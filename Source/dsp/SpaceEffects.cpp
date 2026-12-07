// Space group: Delay, Reverb (FDN) and Sparkless (granular engine).

#include "Effects.h"

namespace md::fx
{

using namespace md::dsp;

namespace
{
    /** Soft limit used inside feedback loops: transparent below ~1, never lets a loop run away. */
    inline float loopGuard (float x) noexcept
    {
        const float a = std::abs (x);
        return a < 1.0f ? x : std::copysign (1.0f + std::tanh (a - 1.0f) * 0.5f, x);
    }

    inline void stereoPointers (juce::AudioBuffer<float>& b, float*& l, float*& r) noexcept
    {
        l = b.getWritePointer (0);
        r = b.getNumChannels() > 1 ? b.getWritePointer (1) : nullptr;
    }
}

//==============================================================================
// Delay
//==============================================================================
void Delay::bind (juce::AudioProcessorValueTreeState& s)
{
    time = param (s, "dly_time"); feedback = param (s, "dly_feedback"); mode = param (s, "dly_mode");
    hp = param (s, "dly_hp"); lp = param (s, "dly_lp"); sync = param (s, "dly_sync"); msTime = param (s, "dly_ms");
    duck = param (s, "dly_duck"); mod = param (s, "dly_mod"); width = param (s, "dly_width"); freeze = param (s, "dly_freeze");
}

void Delay::prepare (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& l : line) l.setMaxDelay ((int) (sr * 6.5));
    env.prepare (sr, 0.005, 0.25);
    drift.prepare (sr, 0.35f);
    rng.seed (0x51A7u);
    reset();
}

void Delay::reset()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        line[(size_t) ch].reset(); loopHp[(size_t) ch].reset(); loopLp[(size_t) ch].reset(); lofiBand[(size_t) ch].reset();
        fb[(size_t) ch] = hold[(size_t) ch] = holdCount[(size_t) ch] = 0.0f;
    }
    env.reset();
    delaySamples = 0.0f;
    lastHp = lastLp = -1.0f;
}

void Delay::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext& ctx, float amount)
{
    float *L, *R;
    stereoPointers (buffer, L, R);

    const bool synced = load (sync, 1.0f) > 0.5f;
    const double seconds = synced ? divisionBeats ((int) load (time, 9.0f)) * 60.0 / juce::jmax (20.0, ctx.bpm)
                                  : load (msTime, 350.0f) * 0.001;
    const float maxDelay = (float) line[0].capacity() - 8.0f;
    const float target = juce::jlimit (16.0f, maxDelay, (float) (seconds * sr));
    if (delaySamples <= 0.0f) delaySamples = target;

    const int m = (int) load (mode, 1.0f);
    const bool frozen = load (freeze) > 0.5f;
    const float fbGain = frozen ? 1.0f : load (feedback, 0.4f);
    const float inGain = frozen ? 0.0f : 1.0f;
    const float duckAmt = load (duck, 0.3f);
    const float modAmt = load (mod, 0.2f);
    const float w = load (width, 1.0f);

    const float hpHz = load (hp, 150.0f), lpHz = m == 3 ? juce::jmin (load (lp, 7000.0f), 3200.0f) : load (lp, 7000.0f);
    if (! juce::exactlyEqual (hpHz, lastHp) || ! juce::exactlyEqual (lpHz, lastLp))
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            loopHp[(size_t) ch].set (Biquad::Type::highpass, sr, hpHz, 0.707);
            loopLp[(size_t) ch].set (Biquad::Type::lowpass, sr, lpHz, 0.707);
            lofiBand[(size_t) ch].set (Biquad::Type::bandpass, sr, 950.0, 0.55);
        }
        lastHp = hpHz; lastLp = lpHz;
    }

    // Tape mode glides the time like a real tape delay (pitch bends); the others glide faster.
    const float glide = 1.0f - onePoleCoef (m == 1 ? 0.25 : 0.06, sr);
    const float lfoInc = twoPi * (m == 1 ? 0.55f : 0.4f) / (float) sr;
    const float modDepth = modAmt * (float) sr * (m == 1 ? 0.0025f : 0.0012f);
    const int holdLen = 1 + (int) (sr / 11025.0);   // lo-fi: ~11 kHz sample-and-hold
    float energy = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R != nullptr ? R[i] : inL;
        env.process (juce::jmax (std::abs (inL), std::abs (inR)));
        delaySamples += (target - delaySamples) * glide;

        lfo += lfoInc;
        if (lfo > twoPi) lfo -= twoPi;
        const float wob = std::sin (lfo) * 0.7f + drift.next (rng) * 0.3f;
        const float dl = juce::jlimit (2.0f, maxDelay, delaySamples + wob * modDepth);
        const float dr = juce::jlimit (2.0f, maxDelay, delaySamples - wob * modDepth * 0.8f);

        float echoL = line[0].read (dl), echoR = line[1].read (dr);

        // The feedback path colours each repeat.
        float xL = echoL, xR = echoR;
        if (! frozen)
        {
            xL = loopLp[0].process (loopHp[0].process (xL));
            xR = loopLp[1].process (loopHp[1].process (xR));
            if (m == 1)
            {
                xL = std::tanh (xL * 1.25f) * 0.8f;
                xR = std::tanh (xR * 1.25f) * 0.8f;
            }
            else if (m == 3)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    float& x = ch == 0 ? xL : xR;
                    if (holdCount[(size_t) ch] <= 0.0f) { hold[(size_t) ch] = std::round (x * 48.0f) / 48.0f; holdCount[(size_t) ch] = (float) holdLen; }
                    holdCount[(size_t) ch] -= 1.0f;
                    x = lofiBand[(size_t) ch].process (hold[(size_t) ch]) * 1.6f;
                }
            }
        }
        fb[0] = xL; fb[1] = xR;

        if (m == 2)   // ping-pong: the input enters on the left, every repeat crosses sides
        {
            line[0].push (loopGuard ((inL + inR) * 0.5f * inGain + fbGain * xR));
            line[1].push (loopGuard (fbGain * xL));
        }
        else
        {
            line[0].push (loopGuard (inL * inGain + fbGain * xL));
            line[1].push (loopGuard (inR * inGain + fbGain * xR));
        }

        // Width on the echoes only, then ducking under the dry signal.
        const float mid = (echoL + echoR) * 0.5f, side = (echoL - echoR) * 0.5f * w;
        const float duckGain = 1.0f - duckAmt * clamp01 (env.value * 4.0f);
        echoL = (mid + side) * duckGain;
        echoR = (mid - side) * duckGain;
        energy += echoL * echoL + echoR * echoR;

        L[i] = inL + echoL * amount;
        if (R != nullptr) R[i] = inR + echoR * amount;
    }

    if (analysis != nullptr && n > 0)
        analysis->delayEcho.store (std::sqrt (energy / (float) (2 * n)) * amount);
}

//==============================================================================
// Reverb
//==============================================================================
namespace
{
    constexpr float fdnBaseMs[8] { 31.7f, 37.1f, 41.9f, 47.3f, 53.9f, 61.3f, 67.9f, 73.7f };
    constexpr float diffuserMs[2][4] { { 4.71f, 3.59f, 2.53f, 1.69f }, { 4.37f, 3.83f, 2.29f, 1.87f } };
    constexpr float modeScale[4] { 0.6f, 0.85f, 1.4f, 2.0f };      // room, plate, hall, cloud
    constexpr float modeDiffusion[4] { 0.55f, 0.72f, 0.62f, 0.7f };
    constexpr float modeMod[4] { 0.4f, 0.6f, 1.0f, 2.2f };
}

void Reverb::bind (juce::AudioProcessorValueTreeState& s)
{
    mode = param (s, "rev_mode"); size = param (s, "rev_size"); decay = param (s, "rev_decay"); predelay = param (s, "rev_predelay");
    damp = param (s, "rev_damp"); mod = param (s, "rev_mod"); lowCut = param (s, "rev_lowcut"); width = param (s, "rev_width");
    duck = param (s, "rev_duck"); freeze = param (s, "rev_freeze");
}

void Reverb::prepare (double sampleRate, int)
{
    sr = sampleRate;
    const float maxScale = 2.0f * 1.6f;
    for (auto& l : fdn) l.setMaxDelay ((int) (sr * (73.7 * maxScale + 8.0) * 0.001) + 64);
    for (auto& ch : diffusion)
        for (auto& a : ch) a.d.setMaxDelay ((int) (sr * 0.012) + 8);
    for (auto& p : pre) p.setMaxDelay ((int) (sr * 0.26) + 8);
    env.prepare (sr, 0.005, 0.3);
    sizeSmooth.reset (sr / 64.0, 0.25);   // advanced once per 64-sample sub-block

    Rng r;
    r.seed (0xFD17u);
    for (int i = 0; i < lines; ++i)
    {
        lfoPhase[(size_t) i] = r.uniform() * twoPi;
        lfoRate[(size_t) i] = 0.11f + 0.8f * r.uniform();
    }
    reset();
}

void Reverb::reset()
{
    for (auto& l : fdn) l.reset();
    for (auto& d : damping) d.reset();
    for (auto& ch : diffusion) for (auto& a : ch) a.d.reset();
    for (auto& p : pre) p.reset();
    for (auto& f : inputHp) f.reset();
    for (auto& f : outputHp) f.reset();
    env.reset();
    sizeSmooth.setCurrentAndTargetValue (-1.0f);
}

void Reverb::process (juce::AudioBuffer<float>& buffer, int n, const BlockContext&, float amount)
{
    float *L, *R;
    stereoPointers (buffer, L, R);

    const int m = juce::jlimit (0, 3, (int) load (mode, 2.0f));
    const bool frozen = load (freeze) > 0.5f;
    const float rt60 = load (decay, 2.5f) * (m == 3 ? 1.5f : 1.0f);
    const float sizeTarget = modeScale[m] * (0.4f + 1.2f * load (size, 0.6f));
    if (sizeSmooth.getCurrentValue() < 0.0f) sizeSmooth.setCurrentAndTargetValue (sizeTarget);
    sizeSmooth.setTargetValue (sizeTarget);

    const float dampHz = lerp (m == 1 ? 19000.0f : 16000.0f, 1400.0f, std::pow (load (damp, 0.4f), 0.7f));
    for (auto& d : damping) d.setCutoff (dampHz, sr);
    const float cut = load (lowCut, 120.0f);
    for (int ch = 0; ch < 2; ++ch) { inputHp[(size_t) ch].setCutoff (cut, sr); outputHp[(size_t) ch].setCutoff (cut * 0.7f, sr); }

    const float g = modeDiffusion[m];
    for (int ch = 0; ch < 2; ++ch)
        for (int k = 0; k < diffusers; ++k)
            diffusion[(size_t) ch][(size_t) k].delay = diffuserMs[ch][k] * (m == 3 ? 2.2f : 1.0f) * (float) sr * 0.001f;

    const float preSamples = juce::jmax (1.0f, load (predelay, 20.0f) * 0.001f * (float) sr);
    const float modDepth = load (mod, 0.3f) * modeMod[m] * 8.0f * (float) (sr / 48000.0);
    const float duckAmt = load (duck);
    const float w = load (width, 1.0f);
    const float inGain = frozen ? 0.0f : 0.3f;
    const float householder = 2.0f / (float) lines;
    float energy = 0.0f;

    for (int start = 0; start < n; start += 64)
    {
        const int end = juce::jmin (n, start + 64);
        const float scale = sizeSmooth.getNextValue();
        for (int i = 0; i < lines; ++i)
        {
            const float len = fdnBaseMs[i] * scale * (float) sr * 0.001f;
            lengths[(size_t) i] = len;
            gains[(size_t) i] = frozen ? 1.0f : std::pow (10.0f, -3.0f * len / (rt60 * (float) sr));
        }

        for (int s = start; s < end; ++s)
        {
            const float inL = L[s], inR = R != nullptr ? R[s] : inL;
            env.process (juce::jmax (std::abs (inL), std::abs (inR)));

            // Low-cut, pre-delay, then four allpass diffusers per side smear the attack into a dense cloud.
            float x[2] { inputHp[0].highpass (inL), inputHp[1].highpass (inR) };
            for (int ch = 0; ch < 2; ++ch)
            {
                pre[(size_t) ch].push (x[ch]);
                float v = pre[(size_t) ch].read (preSamples);
                for (auto& a : diffusion[(size_t) ch])
                {
                    const float delayed = a.d.readInt ((int) a.delay);
                    const float wv = v - g * delayed;
                    a.d.push (wv);
                    v = delayed + g * wv;
                }
                x[ch] = v * inGain;
            }

            // FDN: modulated reads, damping, RT60 gain, Householder feedback.
            float y[lines];
            float sum = 0.0f;
            for (int i = 0; i < lines; ++i)
            {
                lfoPhase[(size_t) i] += twoPi * lfoRate[(size_t) i] / (float) sr;
                if (lfoPhase[(size_t) i] > twoPi) lfoPhase[(size_t) i] -= twoPi;
                float v = fdn[(size_t) i].read (lengths[(size_t) i] + modDepth * (1.0f + std::sin (lfoPhase[(size_t) i])));
                if (! frozen) v = damping[(size_t) i].lowpass (v);
                y[i] = v * gains[(size_t) i];
                sum += y[i];
            }
            sum *= householder;
            for (int i = 0; i < lines; ++i)
                fdn[(size_t) i].push (loopGuard (y[i] - sum + x[i & 1]));

            float wl = (y[0] - y[2] + y[4] - y[6] + y[1] * 0.3f) * 0.6f;
            float wr = (y[1] - y[3] + y[5] - y[7] + y[0] * 0.3f) * 0.6f;
            wl = outputHp[0].highpass (wl);
            wr = outputHp[1].highpass (wr);

            const float mid = (wl + wr) * 0.5f, side = (wl - wr) * 0.5f * w;
            const float duckGain = 1.0f - duckAmt * clamp01 (env.value * 4.0f);
            wl = (mid + side) * duckGain;
            wr = (mid - side) * duckGain;
            energy += wl * wl + wr * wr;

            L[s] = inL + wl * amount;
            if (R != nullptr) R[s] = inR + wr * amount;
        }
    }

    if (analysis != nullptr && n > 0)
        analysis->reverbLevel.store (std::sqrt (energy / (float) (2 * n)) * amount);
}

//==============================================================================
// Sparkless (granular)
//==============================================================================
void Sparkless::bind (juce::AudioProcessorValueTreeState& s)
{
    grainSize = param (s, "spk_grain"); density = param (s, "spk_density"); pitch = param (s, "spk_pitch");
    spray = param (s, "spk_spray"); position = param (s, "spk_position"); pitchRand = param (s, "spk_pitchrand");
    reverse = param (s, "spk_reverse"); spread = param (s, "spk_spread"); feedback = param (s, "spk_feedback");
    freeze = param (s, "spk_freeze"); sync = param (s, "spk_sync");
}

void Sparkless::prepare (double sampleRate, int)
{
    sr = sampleRate;
    bufferSize = (int) (sr * 4.0);
    for (auto& b : buffer) b.assign ((size_t) bufferSize, 0.0f);
    window.resize (2049);
    for (size_t i = 0; i < window.size(); ++i)
        window[i] = 0.5f - 0.5f * std::cos (twoPi * (float) i / 2048.0f);
    for (auto& d : dc) d.prepare (sr);
    rng.seed (0x5A4Bu);
    reset();
}

void Sparkless::reset()
{
    for (auto& b : buffer) std::fill (b.begin(), b.end(), 0.0f);
    for (auto& g : grains) g.active = false;
    for (auto& d : dc) d.reset();
    writePos = 0;
    untilNext = 0.0;
    lastGridIndex = -1.0;
    lastOutL = lastOutR = 0.0f;
}

float Sparkless::readBuffer (int ch, double pos) const noexcept
{
    const auto& b = buffer[(size_t) ch];
    const int i = (int) std::floor (pos);
    const float f = (float) (pos - (double) i);
    auto at = [&] (int k) { k %= bufferSize; if (k < 0) k += bufferSize; return b[(size_t) k]; };
    const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

void Sparkless::spawn (const BlockContext&, float sizeMs, float sprayAmt, float positionMs, int semis,
                       float randChance, float reverseChance, float spreadAmt)
{
    Grain* g = nullptr;
    for (auto& candidate : grains)
        if (! candidate.active) { g = &candidate; break; }
    if (g == nullptr) return;

    static constexpr int intervals[] { -12, 0, 7, 12, 19, 24 };
    float st = (float) semis;
    if (rng.uniform() < randChance) st += (float) intervals[rng.below ((int) std::size (intervals))];
    st += rng.bipolar() * sprayAmt * 0.12f;                    // a few cents of shimmer
    const bool rev = rng.uniform() < reverseChance;
    const float rate = std::pow (2.0f, juce::jlimit (-36.0f, 36.0f, st) / 12.0f) * (rev ? -1.0f : 1.0f);

    const int length = juce::jmax (32, (int) (sizeMs * 0.001f * (float) sr * (1.0f + rng.bipolar() * sprayAmt * 0.3f)));
    // Where the grain starts reading: behind the write head by "position" plus spray, and never so close
    // that a faster-than-real-time grain overtakes the write head.
    const double guard = (double) length * juce::jmax (0.0f, std::abs (rate) - (rev ? 0.0f : 1.0f)) + 64.0;
    double back = positionMs * 0.001 * sr + (double) rng.uniform() * sprayAmt * sr * 0.5;
    if (! rev) back = juce::jmax (back, guard);
    back = juce::jmin (back, (double) bufferSize - (double) length * std::abs (rate) - 128.0);
    back = juce::jmax (back, rev ? 64.0 : guard);

    double startPos = (double) writePos - back;
    while (startPos < 0.0) startPos += bufferSize;

    const float pan = juce::jlimit (-1.0f, 1.0f, rng.bipolar() * spreadAmt);
    const float angle = (pan + 1.0f) * pi * 0.25f;

    g->active = true;
    g->pos = startPos;
    g->rate = rate;
    g->age = 0;
    g->length = length;
    g->gainL = std::cos (angle) * juce::MathConstants<float>::sqrt2;
    g->gainR = std::sin (angle) * juce::MathConstants<float>::sqrt2;
}

void Sparkless::process (juce::AudioBuffer<float>& buffer_, int n, const BlockContext& ctx, float amount)
{
    float *L, *R;
    stereoPointers (buffer_, L, R);

    const float sizeMs = load (grainSize, 90.0f), dens = juce::jmax (0.5f, load (density, 18.0f));
    const int semis = (int) load (pitch, 12.0f);
    const float sprayAmt = load (spray, 0.4f), posMs = load (position, 150.0f), randChance = load (pitchRand, 0.3f);
    const float revChance = load (reverse, 0.2f), spreadAmt = load (spread, 0.8f);
    const bool frozen = load (freeze) > 0.5f;
    const float fbAmt = frozen ? 0.0f : load (feedback, 0.2f);
    const bool synced = load (sync) > 0.5f;

    // Tempo grid: the step (1/16, 1/32 or 1/64) closest to the requested density.
    const double beatSeconds = 60.0 / juce::jmax (20.0, ctx.bpm);
    double stepBeats = 0.25;
    while (stepBeats > 0.0625 && (stepBeats * 0.5) * beatSeconds >= 1.0 / dens) stepBeats *= 0.5;
    const double beatsPerSample = 1.0 / (beatSeconds * sr);
    const bool gridFromHost = synced && ctx.hostPlaying;

    const float overlap = dens * sizeMs * 0.001f;
    const float norm = 1.0f / std::sqrt (juce::jmax (1.0f, overlap));
    const float winScale = 2048.0f;

    int active = 0;
    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R != nullptr ? R[i] : inL;

        if (! frozen)
        {
            buffer[0][(size_t) writePos] = inL + std::tanh (lastOutL * fbAmt);
            buffer[1][(size_t) writePos] = inR + std::tanh (lastOutR * fbAmt);
            writePos = (writePos + 1) % bufferSize;
        }

        // Scheduler
        if (gridFromHost)
        {
            const double idx = std::floor ((ctx.ppqPosition + (double) i * beatsPerSample) / stepBeats);
            if (! juce::exactlyEqual (idx, lastGridIndex))
            {
                lastGridIndex = idx;
                spawn (ctx, sizeMs, sprayAmt, posMs, semis, randChance, revChance, spreadAmt);
            }
        }
        else if ((untilNext -= 1.0) <= 0.0)
        {
            spawn (ctx, sizeMs, sprayAmt, posMs, semis, randChance, revChance, spreadAmt);
            if (synced)
                untilNext = stepBeats * beatSeconds * sr;
            else
                untilNext = sr / dens * (1.0 + (double) rng.bipolar() * sprayAmt * 0.6);
            untilNext = juce::jmax (8.0, untilNext);
        }

        float outL = 0.0f, outR = 0.0f;
        for (auto& g : grains)
        {
            if (! g.active) continue;
            const float w = window[(size_t) juce::jlimit (0, 2048, (int) ((float) g.age * winScale / (float) g.length))];
            outL += readBuffer (0, g.pos) * w * g.gainL;
            outR += readBuffer (1, g.pos) * w * g.gainR;
            g.pos += g.rate;
            if (g.pos >= bufferSize) g.pos -= bufferSize;
            else if (g.pos < 0.0) g.pos += bufferSize;
            if (++g.age >= g.length) g.active = false;
        }

        outL = dc[0].process (outL * norm);
        outR = dc[1].process (outR * norm);
        lastOutL = outL; lastOutR = outR;

        L[i] = inL + outL * amount * 1.4f;
        if (R != nullptr) R[i] = inR + outR * amount * 1.4f;
    }

    for (auto& g : grains) active += g.active ? 1 : 0;
    if (analysis != nullptr) analysis->activeGrains.store (active);
}

} // namespace md::fx
