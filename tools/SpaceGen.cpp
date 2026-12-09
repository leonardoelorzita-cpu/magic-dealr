// SpaceGen: renders the Magic Dealr sound library (Source/dsp/SpaceLibrary.h) from physical models.
// Usage: MagicDealrSpaceGen <output folder> [--only name] [--force]
// Writes 24-bit / 48 kHz stereo FLAC files (lossless) and a version stamp; files of the current version are kept.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "dsp/SpaceLibrary.h"
#include <atomic>
#include <cmath>
#include <complex>
#include <iostream>
#include <mutex>
#include <random>
#include <thread>

using namespace md::library;

namespace
{
constexpr double fs = sampleRate;
constexpr double pi = 3.14159265358979323846;
constexpr double soundSpeed = 343.0;
constexpr int numBands = 7;                                   // octave bands, 125 Hz ... 8 kHz
constexpr double bandCentre[numBands] { 125, 250, 500, 1000, 2000, 4000, 8000 };
// Air absorption (intensity, 1/m) at 20 C, 50 % RH, per band.
constexpr double airM[numBands] { 0.0001, 0.0002, 0.0004, 0.0009, 0.0019, 0.0055, 0.018 };

using Stereo = std::array<std::vector<float>, 2>;

Stereo makeStereo (int length) { return { std::vector<float> ((size_t) length, 0.0f), std::vector<float> ((size_t) length, 0.0f) }; }

int nextPow2Order (int n) { int o = 0; while ((1 << o) < n) ++o; return o; }

/** Raised-cosine band masks on a log-frequency axis that sum to one at every frequency. */
double bandWeight (int band, double f)
{
    if (f <= 0.0) return band == 0 ? 1.0 : 0.0;
    const double x = std::log2 (f / bandCentre[0]);            // 0 at 125 Hz, 6 at 8 kHz
    const double d = x - band;
    if (band == 0 && d <= 0.0) return 1.0;
    if (band == numBands - 1 && d >= 0.0) return 1.0;
    if (std::abs (d) >= 1.0) return 0.0;
    return 0.5 + 0.5 * std::cos (pi * d);
}

/** Sums per-band signals through the band masks (frequency domain, zero phase). Also removes < 20 Hz. */
std::vector<float> combineBands (const std::array<std::vector<float>, numBands>& bands, int length)
{
    const int order = nextPow2Order (length + 16);
    const int n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<std::complex<float>> sum ((size_t) n), in ((size_t) n), out ((size_t) n);
    for (int b = 0; b < numBands; ++b)
    {
        std::fill (in.begin(), in.end(), std::complex<float>());
        for (int i = 0; i < length; ++i) in[(size_t) i] = bands[(size_t) b][(size_t) i];
        fft.perform (in.data(), out.data(), false);
        for (int k = 0; k < n; ++k)
        {
            const int kk = k <= n / 2 ? k : n - k;
            const double f = kk * fs / n;
            double w = bandWeight (b, f);
            if (f < 20.0) w *= std::pow (f / 20.0, 2.0);
            sum[(size_t) k] += out[(size_t) k] * (float) w;
        }
    }
    fft.perform (sum.data(), out.data(), true);
    std::vector<float> result ((size_t) length);
    for (int i = 0; i < length; ++i) result[(size_t) i] = out[(size_t) i].real();   // JUCE's inverse is already scaled by 1/n
    return result;
}

void addFractional (std::vector<float>& v, double pos, float amp)
{
    const int i = (int) std::floor (pos);
    const float f = (float) (pos - i);
    if (i >= 0 && i + 1 < (int) v.size()) { v[(size_t) i] += amp * (1.0f - f); v[(size_t) i + 1] += amp * f; }
}

/** Scales an IR so white noise comes out at about the same level whatever the space (sum of squares per channel). */
void normaliseEnergy (Stereo& ir, double target = 0.12)
{
    double e = 0.0;
    for (auto& ch : ir) for (auto v : ch) e += (double) v * v;
    e *= 0.5;
    if (e <= 0.0) return;
    const float g = (float) std::sqrt (target / e);
    for (auto& ch : ir) for (auto& v : ch) v *= g;
}

void fadeOut (Stereo& ir, double seconds)
{
    const int len = (int) ir[0].size();
    const int f = juce::jmin (len, (int) (seconds * fs));
    for (auto& ch : ir)
        for (int i = 0; i < f; ++i)
            ch[(size_t) (len - f + i)] *= (float) (0.5 + 0.5 * std::cos (pi * (i + 1) / (double) f));
}

//==============================================================================
// Room: image sources + statistical tail
//==============================================================================
struct RoomResult { Stereo ir; std::array<double, numBands> rt {}; };

RoomResult renderRoom (const Space& s, int mic, unsigned seed, double tailSeconds = -1.0)
{
    const double Lx = s.a, Ly = s.b, Lz = s.c;
    const double V = Lx * Ly * Lz, S = 2.0 * (Lx * Ly + Lx * Lz + Ly * Lz);

    std::array<double, numBands> alpha {}, refl {}, rt {};
    for (int b = 0; b < numBands; ++b)
    {
        const double t = juce::jlimit (0.0, 1.2, b / 5.0);    // 125 Hz -> 4 kHz, extrapolated to 8 kHz
        alpha[(size_t) b] = juce::jlimit (0.005, 0.95, s.absLow * std::pow ((double) s.absHigh / s.absLow, t));
        refl[(size_t) b] = std::sqrt (1.0 - alpha[(size_t) b]);
        rt[(size_t) b] = 0.161 * V / (-S * std::log (1.0 - alpha[(size_t) b]) + 4.0 * airM[b] * V);   // Eyring
    }
    if (s.rt > 0.0f && s.model == Model::room)
    {
        // Scale every band's absorption (in the Eyring sense, -ln(1 - alpha)) so the mid band gives the
        // target RT60: the reflections and the tail stay consistent and keep their frequency shape.
        const double target = s.rt;
        const double airTerm = 4.0 * airM[2] * V;
        const double needed = juce::jmax (1.0e-4, 0.161 * V / target - airTerm);
        const double k = needed / (-S * std::log (1.0 - alpha[2]));
        for (int b = 0; b < numBands; ++b)
        {
            const double absorb = -std::log (1.0 - alpha[(size_t) b]) * k;
            alpha[(size_t) b] = juce::jlimit (0.002, 0.98, 1.0 - std::exp (-absorb));
            refl[(size_t) b] = std::sqrt (1.0 - alpha[(size_t) b]);
            rt[(size_t) b] = 0.161 * V / (-S * std::log (1.0 - alpha[(size_t) b]) + 4.0 * airM[b] * V);
        }
    }

    const double rtMax = *std::max_element (rt.begin(), rt.end());
    const double length = tailSeconds > 0.0 ? tailSeconds : juce::jlimit (0.4, 12.0, rtMax * 1.05);
    const int n = (int) (length * fs);
    const double mixTime = juce::jlimit (0.02, 0.12, 1.5e-3 * std::sqrt (V));

    // Source and the two receivers (AB pair). Close / far microphone.
    const double dist = s.distance * (mic == 0 ? 0.45 : 1.0);
    const double spacing = mic == 0 ? 0.4 : 1.1;
    const double margin = 0.3;
    const double sx = juce::jlimit (margin, Lx - margin, 0.28 * Lx), sy = 0.5 * Ly, sz = juce::jlimit (margin, Lz - margin, 1.6);
    const double rxc = juce::jlimit (margin, Lx - margin, sx + dist);
    const double rz = juce::jlimit (margin, Lz - margin, mic == 0 ? 1.7 : 2.6);
    const double rx[2] { rxc, rxc }, ry[2] { juce::jlimit (margin, Ly - margin, sy - spacing * 0.5), juce::jlimit (margin, Ly - margin, sy + spacing * 0.5) };

    std::mt19937 rng (seed);
    std::normal_distribution<double> gauss (0.0, 1.0);
    std::uniform_real_distribution<double> uni (-1.0, 1.0);

    std::array<std::array<std::vector<float>, numBands>, 2> bands;
    for (auto& ch : bands) for (auto& b : ch) b.assign ((size_t) n, 0.0f);

    // Early reflections: every image source within the mixing time (direct sound excluded: wet only).
    const double maxDist = soundSpeed * mixTime * 1.15;
    const int nx = (int) std::ceil (maxDist / (2 * Lx)) + 1, ny = (int) std::ceil (maxDist / (2 * Ly)) + 1, nz = (int) std::ceil (maxDist / (2 * Lz)) + 1;
    for (int r = 0; r < 2; ++r)
        for (int lx = -nx; lx <= nx; ++lx) for (int ux = 0; ux < 2; ++ux)
        for (int ly = -ny; ly <= ny; ++ly) for (int uy = 0; uy < 2; ++uy)
        for (int lz = -nz; lz <= nz; ++lz) for (int uz = 0; uz < 2; ++uz)
        {
            const int order = std::abs (lx - ux) + std::abs (lx) + std::abs (ly - uy) + std::abs (ly) + std::abs (lz - uz) + std::abs (lz);
            if (order == 0) continue;
            const double ix = (1 - 2 * ux) * sx + 2 * lx * Lx, iy = (1 - 2 * uy) * sy + 2 * ly * Ly, iz = (1 - 2 * uz) * sz + 2 * lz * Lz;
            const double d = std::sqrt ((ix - rx[r]) * (ix - rx[r]) + (iy - ry[r]) * (iy - ry[r]) + (iz - rz) * (iz - rz));
            if (d > maxDist) continue;
            double t = d / soundSpeed;
            // Scattering: real walls are not perfect mirrors; higher orders smear in time and level.
            t += uni (rng) * 0.00008 * std::min (order, 6);
            const double scatter = 1.0 + 0.18 * uni (rng) * std::min (1.0, order / 3.0);
            const double fade = t < mixTime * 0.7 ? 1.0 : std::max (0.0, 1.0 - (t - mixTime * 0.7) / (mixTime * 0.35));
            if (fade <= 0.0) continue;
            for (int b = 0; b < numBands; ++b)
            {
                const double amp = std::pow (refl[(size_t) b], order) * std::exp (-0.5 * airM[b] * d) / d * scatter * fade;
                addFractional (bands[(size_t) r][(size_t) b], t * fs, (float) amp);
            }
        }

    // Late field: Gaussian noise whose energy continues the image-source density exactly
    // (one image per room volume: 4 pi c / (V fs) per sample), decaying at each band's own rate.
    // Low bands are more coherent between the two microphones than high ones.
    const double level = std::sqrt (4.0 * pi * soundSpeed / (V * fs));
    const double onset0 = mixTime * 0.6, onset1 = mixTime;
    for (int b = 0; b < numBands; ++b)
    {
        const double coherence = juce::jlimit (0.05, 0.85, 0.85 - 0.13 * b);
        const double k = 6.907755 / rt[(size_t) b];
        for (int i = (int) (onset0 * fs); i < n; ++i)
        {
            const double t = i / fs;
            const double ramp = t >= onset1 ? 1.0 : std::sin (0.5 * pi * (t - onset0) / (onset1 - onset0));
            const double e = level * std::exp (-k * t) * ramp;
            const double common = gauss (rng), own0 = gauss (rng), own1 = gauss (rng);
            const double c = std::sqrt (coherence), o = std::sqrt (1.0 - coherence);
            bands[0][(size_t) b][(size_t) i] += (float) (e * (c * common + o * own0));
            bands[1][(size_t) b][(size_t) i] += (float) (e * (c * common + o * own1));
        }
    }

    RoomResult result;
    result.rt = rt;
    for (int r = 0; r < 2; ++r) result.ir[(size_t) r] = combineBands (bands[(size_t) r], n);
    return result;
}

//==============================================================================
// Plate: modal synthesis of a thin, simply supported steel plate
//==============================================================================
Stereo renderPlate (const Space& s, unsigned seed, std::array<Stereo, 2>& both)
{
    const double Lx = s.a, Ly = s.b, h = s.c * 0.001;
    const double E = 2.0e11, rho = 7850.0, nu = 0.3;
    const double D = E * h * h * h / (12.0 * (1.0 - nu * nu));
    const double kappa = std::sqrt (D / (rho * h));
    const double t60Mid = s.rt, hfDamp = s.absHigh;
    auto t60 = [&] (double f)
    {
        // Thermoelastic + radiation losses: long in the mids, shorter in the highs and the very lows.
        const double high = 1.0 + hfDamp * std::pow (f / 2000.0, 1.3);
        const double low = 1.0 + std::pow (90.0 / std::max (f, 20.0), 2.0);
        return t60Mid / (high * low);
    };
    const double length = juce::jlimit (1.0, 8.0, t60Mid * 1.15);
    const int n = (int) (length * fs);
    const double fMax = 17000.0;

    // Driver and four pickups (close pair, far pair).
    const double dx = 0.37 * Lx, dy = 0.43 * Ly;
    const double px[4] { 0.62 * Lx, 0.66 * Lx, 0.86 * Lx, 0.83 * Lx };
    const double py[4] { 0.36 * Ly, 0.63 * Ly, 0.18 * Ly, 0.80 * Ly };

    struct Mode { double w, r; float g[4]; };
    std::vector<Mode> modes;
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> uni (-1.0, 1.0);
    const int mMax = (int) (Lx / pi * std::sqrt (2.0 * pi * fMax / kappa)) + 1;
    const int nMax = (int) (Ly / pi * std::sqrt (2.0 * pi * fMax / kappa)) + 1;
    for (int m = 1; m <= mMax; ++m)
        for (int q = 1; q <= nMax; ++q)
        {
            const double kx = m * pi / Lx, ky = q * pi / Ly;
            double w = kappa * (kx * kx + ky * ky);
            const double f = w / (2.0 * pi);
            if (f > fMax || f < 30.0) continue;
            w *= 1.0 + 0.0015 * uni (rng);                                         // a real plate is never perfect
            const double sigma = 6.907755 / t60 (f);
            Mode md { w / fs, std::exp (-sigma / fs), {} };
            const double drive = std::sin (kx * dx) * std::sin (ky * dy);
            for (int p = 0; p < 4; ++p) md.g[p] = (float) (drive * std::sin (kx * px[p]) * std::sin (ky * py[p]));
            modes.push_back (md);
        }

    // Each thread renders a slice of the modes into its own buffers (velocity response, cos-phase).
    const int threads = juce::jmax (1, (int) std::thread::hardware_concurrency());
    std::vector<std::array<std::vector<double>, 4>> acc ((size_t) threads);
    for (auto& a : acc) for (auto& v : a) v.assign ((size_t) n, 0.0);
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back ([&, t]
        {
            auto& out = acc[(size_t) t];
            for (size_t k = (size_t) t; k < modes.size(); k += (size_t) threads)
            {
                const auto& md = modes[k];
                const double c = 2.0 * md.r * std::cos (md.w), r2 = md.r * md.r;
                double y1 = 1.0, y2 = md.r * std::cos (-md.w);
                const int life = juce::jmin (n, (int) (13.8 / (-std::log (md.r))) + 1);    // until -120 dB
                for (int i = 0; i < life; ++i)
                {
                    const double y = i == 0 ? 1.0 : c * y1 - r2 * y2;
                    if (i > 0) { y2 = y1; y1 = y; }
                    for (int p = 0; p < 4; ++p) out[(size_t) p][(size_t) i] += md.g[p] * y;
                }
            }
        });
    for (auto& th : pool) th.join();

    for (int v = 0; v < 2; ++v)
    {
        both[(size_t) v] = makeStereo (n);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            {
                double sum = 0.0;
                for (auto& a : acc) sum += a[(size_t) (v * 2 + ch)][(size_t) i];
                both[(size_t) v][(size_t) ch][(size_t) i] = (float) sum;
            }
        // A plate's pickup and preamp roll off the extreme lows and highs.
        for (auto& ch : both[(size_t) v])
        {
            juce::IIRFilter hp, lp;
            hp.setCoefficients (juce::IIRCoefficients::makeHighPass (fs, 70.0, 0.7));
            lp.setCoefficients (juce::IIRCoefficients::makeLowPass (fs, 15000.0, 0.7));
            hp.processSamples (ch.data(), n);
            lp.processSamples (ch.data(), n);
        }
        fadeOut (both[(size_t) v], 0.15);
    }
    return both[0];
}

//==============================================================================
// Spring: parametric model (dispersive allpass chains in a delay loop)
//==============================================================================
Stereo renderSpring (const Space& s, int mic, unsigned seed)
{
    const int springs = juce::jlimit (1, 3, (int) s.a);
    const double transit = s.b * 0.001 * (mic == 0 ? 1.0 : 1.15);
    const double t60 = s.rt;
    const double length = juce::jlimit (1.0, 6.0, t60 * 1.1);
    const int n = (int) (length * fs);
    Stereo out = makeStereo (n);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> uni (-1.0, 1.0);

    for (int sp = 0; sp < springs; ++sp)
    {
        const double delay = transit * (1.0 + 0.11 * sp + 0.03 * uni (rng));
        const int delaySamples = (int) (delay * fs);
        const int stages = 110 + 20 * sp;
        const double a = -0.58 - 0.04 * sp;                        // negative: lows travel slower (descending chirps)
        // One trip round the loop = the transit delay plus what the dispersion chain adds (~(1-a)/(1+a) per stage).
        const double loopTime = delay + stages * (1.0 - a) / (1.0 + a) / fs;
        const double loopGain = std::pow (10.0, -3.0 * loopTime / t60);
        std::vector<double> apX ((size_t) stages, 0.0), apY ((size_t) stages, 0.0);
        std::vector<double> line ((size_t) delaySamples + 2, 0.0);
        int w = 0;
        juce::IIRFilter lp, hp;
        lp.setCoefficients (juce::IIRCoefficients::makeLowPass (fs, 4300.0 + 400.0 * sp, 0.8));
        hp.setCoefficients (juce::IIRCoefficients::makeHighPass (fs, 90.0, 0.7));
        double jitter = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double input = i == 0 ? 1.0 : 0.0;
            // Round trip: the wave leaves the transducer, travels the spring and comes back, dispersed.
            jitter = 0.999 * jitter + 0.001 * uni (rng);
            const int rd = (w - delaySamples + (int) (jitter * 3.0) + (int) line.size() * 2) % (int) line.size();
            double x = line[(size_t) rd];
            for (int k = 0; k < stages; ++k)
            {
                const double y = a * x + apX[(size_t) k] - a * apY[(size_t) k];
                apX[(size_t) k] = x;
                apY[(size_t) k] = y;
                x = y;
            }
            x = lp.processSingleSampleRaw ((float) x);
            const double y = hp.processSingleSampleRaw ((float) x);
            line[(size_t) w] = input + loopGain * x;
            w = (w + 1) % (int) line.size();
            const double panL = sp == 0 ? 1.0 : (sp == 1 ? 0.25 : 0.65), panR = sp == 0 ? 0.25 : (sp == 1 ? 1.0 : 0.65);
            out[0][(size_t) i] += (float) (y * panL);
            out[1][(size_t) i] += (float) (y * panR);
        }
    }
    fadeOut (out, 0.2);
    return out;
}

//==============================================================================
// Cloud: dense, slowly evolving diffuse field
//==============================================================================
Stereo renderCloud (const Space& s, int mic, unsigned seed)
{
    const double rt = s.rt * (mic == 0 ? 1.0 : 1.2);
    const juce::String id (s.file);
    const bool dark = id.contains ("dark"), shimmer = id.contains ("shimmer"), vintage = id.contains ("vintage"), bloom = id.contains ("bloom");
    const double length = juce::jlimit (1.0, 16.0, rt * 1.1);
    const int n = (int) (length * fs);
    std::mt19937 rng (seed);
    std::normal_distribution<double> gauss (0.0, 1.0);
    std::uniform_real_distribution<double> uni (0.0, 1.0);

    std::array<std::array<std::vector<float>, numBands>, 2> bands;
    for (auto& ch : bands) for (auto& b : ch) b.assign ((size_t) n, 0.0f);
    const double attack = bloom ? 0.9 : (mic == 0 ? 0.03 : 0.12);
    for (int b = 0; b < numBands; ++b)
    {
        double bandRt = rt;
        if (dark) bandRt *= b < 3 ? 1.1 : std::pow (0.6, b - 2);
        else if (shimmer) bandRt *= b < 4 ? 0.8 : 1.15;
        else bandRt *= b < 4 ? 1.0 : std::pow (0.85, b - 3);
        double gain = dark ? std::pow (0.55, std::max (0, b - 2)) : (shimmer ? (b >= 4 ? 1.6 : 0.7) : 1.0);
        if (vintage && b == numBands - 1) gain *= 0.15;                      // band-limited like an early digital box
        const double k = 6.907755 / bandRt;
        const double rate1 = 0.05 + 0.12 * uni (rng), rate2 = 0.07 + 0.15 * uni (rng), ph1 = 6.28 * uni (rng), ph2 = 6.28 * uni (rng);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            const double rise = 1.0 - std::exp (-t / attack);
            const double e = gain * std::exp (-k * t) * rise;
            const double c = 0.4 / (1.0 + b);
            const double common = gauss (rng);
            // The field slowly breathes: each band swells and fades on its own.
            const double m0 = 1.0 + 0.25 * std::sin (6.28318 * rate1 * t + ph1), m1 = 1.0 + 0.25 * std::sin (6.28318 * rate2 * t + ph2);
            bands[0][(size_t) b][(size_t) i] = (float) (e * m0 * (std::sqrt (c) * common + std::sqrt (1 - c) * gauss (rng)));
            bands[1][(size_t) b][(size_t) i] = (float) (e * m1 * (std::sqrt (c) * common + std::sqrt (1 - c) * gauss (rng)));
        }
    }
    Stereo out;
    for (int r = 0; r < 2; ++r) out[(size_t) r] = combineBands (bands[(size_t) r], n);
    if (vintage)
    {
        // Early digital reverbs: a few discrete taps before the diffuse field.
        const double taps[] { 0.011, 0.019, 0.027, 0.041, 0.053 };
        for (int ch = 0; ch < 2; ++ch)
            for (size_t k = 0; k < std::size (taps); ++k)
                addFractional (out[(size_t) ch], (taps[k] + 0.003 * ch) * fs, (float) (0.25 / (1 + k)));
    }
    fadeOut (out, 0.3);
    return out;
}

//==============================================================================
Stereo renderSpace (const Space& s, int mic, unsigned seed)
{
    switch (s.model)
    {
        case Model::room:
        {
            auto r = renderRoom (s, mic, seed);
            fadeOut (r.ir, 0.08);
            return r.ir;
        }
        case Model::gated:
        {
            // A live room cut by a gate: a dense plateau, then a hard (but click-free) stop.
            auto r = renderRoom (s, mic, seed, s.rt + 0.05);
            const double natural = r.rt[3];
            for (auto& ch : r.ir)
                for (size_t i = 0; i < ch.size(); ++i)
                {
                    const double t = i / fs;
                    const double lift = std::exp (6.907755 * t / natural * 0.85);
                    const double gate = t < s.rt ? 1.0 : std::max (0.0, 1.0 - (t - s.rt) / 0.02);
                    ch[i] *= (float) (lift * gate);
                }
            return r.ir;
        }
        case Model::reverse:
        {
            // The tail of a big room played backwards: it swells into the sound and stops.
            Space room = s;
            room.model = Model::room;
            room.rt = (float) (s.rt * 1.3);
            auto r = renderRoom (room, mic, seed, s.rt);
            for (auto& ch : r.ir) std::reverse (ch.begin(), ch.end());
            for (auto& ch : r.ir)
                for (size_t i = 0; i < ch.size(); ++i)
                    ch[i] *= (float) std::min (1.0, (ch.size() - i) / (0.01 * fs));
            return r.ir;
        }
        case Model::spring: return renderSpring (s, mic, seed);
        case Model::cloud:  return renderCloud (s, mic, seed);
        case Model::plate:  break;
    }
    return {};
}

//==============================================================================
// Textures
//==============================================================================
struct OnePoleLp { double a = 0, s = 0; void set (double hz) { a = 1.0 - std::exp (-2.0 * pi * hz / fs); } double lp (double x) { s += a * (x - s); return s; } };

Stereo renderTexture (const Texture& tex, unsigned seed)
{
    const juce::String id (tex.file);
    const double seconds = 32.0, crossfade = 2.0;
    const int n = (int) (seconds * fs), xf = (int) (crossfade * fs), total = n + xf;
    Stereo raw = makeStereo (total);
    std::mt19937 rng (seed);
    std::normal_distribution<double> gauss (0.0, 1.0);
    std::uniform_real_distribution<double> uni (0.0, 1.0);

    auto bandNoise = [&] (double lo, double hi, double level, double modDepth, double modRate)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::IIRFilter hp, lp, lp2;
            hp.setCoefficients (juce::IIRCoefficients::makeHighPass (fs, lo, 0.7));
            lp.setCoefficients (juce::IIRCoefficients::makeLowPass (fs, hi, 0.7));
            lp2.setCoefficients (juce::IIRCoefficients::makeLowPass (fs, hi, 0.7));
            OnePoleLp drift; drift.set (modRate);
            for (int i = 0; i < total; ++i)
            {
                const double m = 1.0 + modDepth * drift.lp (gauss (rng) * 6.0);
                const double v = lp2.processSingleSampleRaw (lp.processSingleSampleRaw (hp.processSingleSampleRaw ((float) gauss (rng))));
                raw[(size_t) ch][(size_t) i] += (float) (v * level * m);
            }
        }
    };

    // A vinyl / shellac click: a sharp asymmetric spike that rings briefly, stronger in one groove wall.
    auto click = [&] (int at, double amp, double pan)
    {
        const double f = 1500.0 + 6500.0 * uni (rng), decay = 0.0002 + 0.0012 * uni (rng);
        const int len = (int) (decay * 8.0 * fs);
        for (int k = 0; k < len && at + k < total; ++k)
        {
            const double t = k / fs;
            const double v = amp * std::exp (-t / decay) * (k == 0 ? 1.0 : std::sin (2.0 * pi * f * t + 0.6));
            raw[0][(size_t) (at + k)] += (float) (v * (1.0 - pan));
            raw[1][(size_t) (at + k)] += (float) (v * (1.0 + pan));
        }
    };

    auto crackle = [&] (double perSecond, double amp, double rotation, int periodicPops)
    {
        const int count = (int) (perSecond * seconds);
        for (int k = 0; k < count; ++k)
        {
            const double a = amp * std::pow (uni (rng), 3.0);          // mostly small ticks, a few loud ones
            click ((int) (uni (rng) * total), a, uni (rng) * 1.6 - 0.8);
        }
        // Scratches and dust that come back on every turn of the record.
        for (int p = 0; p < periodicPops; ++p)
        {
            const double start = uni (rng) * rotation, a = amp * (0.4 + 0.6 * uni (rng)), pan = uni (rng) * 1.6 - 0.8;
            for (double t = start; t < seconds + crossfade; t += rotation) click ((int) (t * fs), a * (0.8 + 0.2 * uni (rng)), pan);
        }
    };

    auto rumble = [&] (double level, double rotation)
    {
        OnePoleLp l0, l1; l0.set (25.0); l1.set (25.0);
        for (int i = 0; i < total; ++i)
        {
            const double t = i / fs;
            const double wob = 0.5 + 0.5 * std::sin (2.0 * pi * t / rotation);       // the record is never perfectly flat
            raw[0][(size_t) i] += (float) (l0.lp (gauss (rng)) * level * 6.0 * (0.6 + 0.4 * wob));
            raw[1][(size_t) i] += (float) (l1.lp (gauss (rng)) * level * 6.0 * (0.6 + 0.4 * wob));
        }
    };

    if (id == "tex_tape15")
    {
        bandNoise (30.0, 16000.0, 0.020, 0.06, 2.0);          // broadband hiss
        bandNoise (2500.0, 12000.0, 0.018, 0.10, 4.0);         // the bright part of tape hiss
    }
    else if (id == "tex_cassette")
    {
        bandNoise (60.0, 12500.0, 0.030, 0.12, 3.0);
        bandNoise (3000.0, 11000.0, 0.030, 0.18, 6.0);
        // Dropouts: the oxide is thin in places.
        for (int k = 0; k < 6; ++k)
        {
            const int at = (int) (uni (rng) * total), len = (int) ((0.03 + 0.12 * uni (rng)) * fs);
            for (int i = 0; i < len && at + i < total; ++i)
                for (auto& ch : raw) ch[(size_t) (at + i)] *= (float) (1.0 - 0.6 * std::sin (pi * i / len));
        }
    }
    else if (id.startsWith ("tex_vinyl") || id == "tex_shellac")
    {
        const bool shellac = id == "tex_shellac", dust = id == "tex_vinyl_dust", worn = id == "tex_vinyl_worn";
        const double rotation = shellac ? 60.0 / 78.0 : 60.0 / 33.333;
        bandNoise (shellac ? 300.0 : 120.0, shellac ? 5000.0 : 9000.0, shellac ? 0.06 : (worn ? 0.016 : 0.008), 0.25, 1.0 / rotation);
        crackle (shellac ? 90.0 : (worn ? 70.0 : (dust ? 35.0 : 8.0)), shellac ? 0.9 : (worn ? 0.6 : 0.45), rotation, shellac ? 6 : (dust ? 5 : (worn ? 8 : 2)));
        rumble (shellac ? 0.01 : (worn ? 0.012 : 0.006), rotation);
    }
    else if (id == "tex_hum50")
    {
        OnePoleLp drift; drift.set (0.3);
        for (int i = 0; i < total; ++i)
        {
            const double t = i / fs;
            const double d = 1.0 + 0.15 * drift.lp (gauss (rng) * 20.0);
            double v = 0.0;
            for (int h = 1; h <= 25; ++h)
            {
                // Mains hum plus the buzz of a rectifier: odd harmonics and the 100 Hz ripple.
                const double amp = (h == 1 ? 1.0 : (h == 2 ? 0.55 : (h % 2 == 1 ? 0.35 / h : 0.18 / h)));
                v += amp * std::sin (2.0 * pi * 50.0 * h * t + h * 0.7);
            }
            raw[0][(size_t) i] += (float) (v * 0.03 * d);
            raw[1][(size_t) i] += (float) (v * 0.028 * d);
        }
        bandNoise (40.0, 8000.0, 0.002, 0.1, 1.0);
    }
    else if (id == "tex_radio")
    {
        bandNoise (300.0, 4200.0, 0.05, 0.6, 0.15);          // static that fades in and out
        crackle (25.0, 0.5, 1000.0, 0);
        // Heterodyne whistles of neighbouring stations, slowly drifting.
        for (int w = 0; w < 3; ++w)
        {
            const double f0 = 900.0 + 2600.0 * uni (rng), drift = 40.0 * uni (rng), rate = 0.03 + 0.05 * uni (rng), amp = 0.004 + 0.006 * uni (rng);
            double ph = 0.0;
            for (int i = 0; i < total; ++i)
            {
                const double t = i / fs;
                ph += 2.0 * pi * (f0 + drift * std::sin (2.0 * pi * rate * t)) / fs;
                const float v = (float) (amp * std::sin (ph) * (0.5 + 0.5 * std::sin (2.0 * pi * rate * 0.7 * t)));
                raw[0][(size_t) i] += v; raw[1][(size_t) i] += v;
            }
        }
    }

    // Seamless loop: the extra tail crossfades (equal power) into the head.
    Stereo out = makeStereo (n);
    for (int ch = 0; ch < 2; ++ch)
    {
        for (int i = 0; i < n; ++i) out[(size_t) ch][(size_t) i] = raw[(size_t) ch][(size_t) i];
        for (int i = 0; i < xf; ++i)
        {
            const double t = (i + 0.5) / xf;
            out[(size_t) ch][(size_t) i] = (float) (raw[(size_t) ch][(size_t) i] * std::sin (0.5 * pi * t) + raw[(size_t) ch][(size_t) (n + i)] * std::cos (0.5 * pi * t));
        }
    }
    // Peak-safe: keep the loudest texture under -6 dBFS.
    float peak = 0.0f;
    for (auto& ch : out) for (auto v : ch) peak = std::max (peak, std::abs (v));
    if (peak > 0.5f) for (auto& ch : out) for (auto& v : ch) v *= 0.5f / peak;
    return out;
}

//==============================================================================
bool writeFlac (const juce::File& file, const Stereo& data)
{
    // FLAC is lossless: the 24-bit samples read back exactly as written, at about 40 % of the WAV size.
    file.deleteFile();
    juce::FlacAudioFormat flac;
    std::unique_ptr<juce::OutputStream> stream (file.createOutputStream());
    if (stream == nullptr) return false;
    auto writer = flac.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2)
                                                    .withBitsPerSample (24).withQualityOptionIndex (8));
    if (writer == nullptr) return false;
    const float* chans[2] { data[0].data(), data[1].data() };
    return writer->writeFromFloatArrays (chans, 2, (int) data[0].size());
}

float peakOf (const Stereo& s) { float p = 0; for (auto& ch : s) for (auto v : ch) p = std::max (p, std::abs (v)); return p; }
} // namespace

int main (int argc, char** argv)
{
    juce::StringArray args;
    for (int i = 1; i < argc; ++i) args.add (argv[i]);
    if (args.isEmpty()) { std::cout << "usage: MagicDealrSpaceGen <folder> [--only name] [--force]" << std::endl; return 1; }

    const juce::File folder (juce::File::getCurrentWorkingDirectory().getChildFile (args[0]));
    folder.createDirectory();
    const auto stamp = folder.getChildFile ("version.txt");
    const bool force = args.contains ("--force") || stamp.loadFileAsString().trim().getIntValue() != version;
    // Library version 1 was WAV: never let old files ride along into the bundle.
    for (auto old : folder.findChildFiles (juce::File::findFiles, false, "*.wav")) old.deleteFile();
    const int onlyIndex = args.indexOf ("--only");
    const juce::String only = onlyIndex >= 0 ? args[onlyIndex + 1] : juce::String();

    std::mutex printLock;
    std::atomic<bool> failed { false };
    auto save = [&] (const juce::String& name, const Stereo& data)
    {
        const auto f = folder.getChildFile (name + ".flac");
        const bool ok = writeFlac (f, data);
        const std::lock_guard<std::mutex> lock (printLock);
        std::cout << (ok ? "  " : "  FAILED ") << name << "  " << juce::String (data[0].size() / fs, 2) << " s, peak "
                  << juce::String (peakOf (data), 3) << std::endl;
        if (! ok || peakOf (data) > 1.0f || ! std::isfinite (peakOf (data))) failed = true;
    };
    auto needed = [&] (const juce::String& name)
    {
        if (only.isNotEmpty() && ! name.startsWith (only)) return false;
        return force || ! folder.getChildFile (name + ".flac").existsAsFile();
    };

    // Plates first: each one already uses every core.
    for (size_t i = 0; i < spaces.size(); ++i)
    {
        const auto& s = spaces[i];
        if (s.model != Model::plate) continue;
        const juce::String a = juce::String (s.file) + micSuffix[0], b = juce::String (s.file) + micSuffix[1];
        if (! needed (a) && ! needed (b)) continue;
        std::array<Stereo, 2> both;
        renderPlate (s, 1000u + (unsigned) i, both);
        for (auto& v : both) normaliseEnergy (v);
        save (a, both[0]);
        save (b, both[1]);
    }

    // Everything else in parallel, one file per job.
    struct Job { juce::String name; std::function<Stereo()> render; };
    std::vector<Job> jobs;
    for (size_t i = 0; i < spaces.size(); ++i)
    {
        const auto s = spaces[i];
        if (s.model == Model::plate) continue;
        for (int mic = 0; mic < numMicPositions; ++mic)
        {
            const juce::String name = juce::String (s.file) + micSuffix[mic];
            if (needed (name))
                jobs.push_back ({ name, [s, mic, i] { auto ir = renderSpace (s, mic, 1000u + (unsigned) (i * 7 + (size_t) mic)); normaliseEnergy (ir); return ir; } });
        }
    }
    for (size_t i = 0; i < textures.size(); ++i)
    {
        const auto t = textures[i];
        if (needed (t.file)) jobs.push_back ({ t.file, [t, i] { return renderTexture (t, 5000u + (unsigned) i); } });
    }

    std::atomic<size_t> next { 0 };
    std::vector<std::thread> pool;
    const int threads = juce::jmax (1, (int) std::thread::hardware_concurrency());
    for (int t = 0; t < threads; ++t)
        pool.emplace_back ([&]
        {
            for (size_t k = next++; k < jobs.size(); k = next++)
                save (jobs[k].name, jobs[k].render());
        });
    for (auto& th : pool) th.join();

    if (only.isEmpty() && ! failed) stamp.replaceWithText (juce::String (version));
    std::cout << (failed ? "SpaceGen: some files failed" : "SpaceGen: library ready in ") << folder.getFullPathName() << std::endl;
    return failed ? 1 : 0;
}
