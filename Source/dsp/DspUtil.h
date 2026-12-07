#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

/** Small building blocks shared by the effects. Everything allocates in prepare/setSize only. */
namespace md::dsp
{

constexpr float pi = juce::MathConstants<float>::pi;
constexpr float twoPi = juce::MathConstants<float>::twoPi;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float clamp01 (float v) noexcept { return juce::jlimit (0.0f, 1.0f, v); }
inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }

/** Coefficient for a one-pole smoother with time constant `seconds`. */
inline float onePoleCoef (double seconds, double sampleRate) noexcept
{
    return seconds <= 0.0 ? 0.0f : (float) std::exp (-1.0 / (seconds * sampleRate));
}

/** Fast deterministic random generator (xorshift32). */
struct Rng
{
    juce::uint32 state = 0x9E3779B9u;
    void seed (juce::uint32 s) noexcept { state = s != 0 ? s : 0x9E3779B9u; for (int i = 0; i < 4; ++i) next(); }
    juce::uint32 next() noexcept { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    float uniform() noexcept { return (float) (next() >> 8) * (1.0f / 16777216.0f); }          // 0..1
    float bipolar() noexcept { return uniform() * 2.0f - 1.0f; }                                 // -1..1
    int below (int n) noexcept { return n <= 0 ? 0 : (int) (uniform() * (float) n) % n; }
};

/** Smoothly wandering random value (for wow drift, grain jitter, analogue movement). */
struct DriftNoise
{
    void prepare (double sampleRate, float rateHz) { coef = onePoleCoef (1.0 / (twoPi * rateHz), sampleRate); }
    float next (Rng& rng) noexcept
    {
        target = target * 0.9995f + rng.bipolar() * 0.03f;
        target = juce::jlimit (-1.0f, 1.0f, target);
        value = target + (value - target) * coef;
        return value;
    }
    float coef = 0.999f, value = 0.0f, target = 0.0f;
};

/** Paul Kellet's economy pink noise filter. */
struct PinkNoise
{
    float next (Rng& rng) noexcept
    {
        const float white = rng.bipolar();
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        return (b0 + b1 + b2 + white * 0.1848f) * 0.18f;
    }
    float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
};

/** One-pole low-pass / high-pass (topology-preserving, stable under fast modulation). */
struct OnePole
{
    void setCutoff (float hz, double sampleRate) noexcept
    {
        const float g = std::tan (pi * juce::jlimit (5.0f, (float) sampleRate * 0.49f, hz) / (float) sampleRate);
        a = g / (1.0f + g);
    }
    float lowpass (float x) noexcept { const float v = (x - s) * a; const float y = v + s; s = y + v; return y; }
    float highpass (float x) noexcept { return x - lowpass (x); }
    void reset() noexcept { s = 0.0f; }
    float a = 0.5f, s = 0.0f;
};

/** RBJ biquad, transposed direct form II. */
struct Biquad
{
    enum class Type { lowpass, highpass, bandpass, peak, lowShelf, highShelf };

    void set (Type type, double sampleRate, double freq, double q, double gainDb = 0.0) noexcept
    {
        freq = juce::jlimit (10.0, sampleRate * 0.49, freq);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = juce::MathConstants<double>::twoPi * freq / sampleRate;
        const double cw = std::cos (w), sw = std::sin (w), alpha = sw / (2.0 * q);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
        switch (type)
        {
            case Type::lowpass:  b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::highpass: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::bandpass: b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case Type::peak:     b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
            case Type::lowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
                a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s;
                break;
            }
            case Type::highShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
                a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s;
                break;
            }
        }
        c0 = (float) (b0 / a0); c1 = (float) (b1 / a0); c2 = (float) (b2 / a0); d1 = (float) (a1 / a0); d2 = (float) (a2 / a0);
    }

    float process (float x) noexcept
    {
        const float y = c0 * x + z1;
        z1 = c1 * x - d1 * y + z2;
        z2 = c2 * x - d2 * y;
        return y;
    }
    void reset() noexcept { z1 = z2 = 0.0f; }

    float c0 = 1, c1 = 0, c2 = 0, d1 = 0, d2 = 0, z1 = 0, z2 = 0;
};

/** DC blocker (~10 Hz). */
struct DcBlocker
{
    void prepare (double sampleRate) { r = 1.0f - (float) (juce::MathConstants<double>::twoPi * 10.0 / sampleRate); }
    float process (float x) noexcept { const float y = x - x1 + r * y1; x1 = x; y1 = y; return y; }
    void reset() noexcept { x1 = y1 = 0.0f; }
    float r = 0.999f, x1 = 0.0f, y1 = 0.0f;
};

/** Envelope follower with attack / release. */
struct Envelope
{
    void prepare (double sampleRate, double attackS, double releaseS)
    {
        att = onePoleCoef (attackS, sampleRate);
        rel = onePoleCoef (releaseS, sampleRate);
    }
    float process (float x) noexcept
    {
        x = std::abs (x);
        value = x + (value - x) * (x > value ? att : rel);
        return value;
    }
    void reset() noexcept { value = 0.0f; }
    float att = 0.9f, rel = 0.999f, value = 0.0f;
};

/** Circular delay line with cubic (Hermite) fractional reads. */
class DelayLine
{
public:
    void setMaxDelay (int samples)
    {
        int size = 1;
        while (size < samples + 4) size <<= 1;
        buffer.assign ((size_t) size, 0.0f);
        mask = size - 1;
        write = 0;
    }
    void reset() { std::fill (buffer.begin(), buffer.end(), 0.0f); write = 0; }
    int capacity() const noexcept { return mask - 3; }

    void push (float x) noexcept { buffer[(size_t) write] = x; write = (write + 1) & mask; }

    /** Sample written `delay` samples ago (delay >= 1 reads the previous sample). */
    float read (float delay) const noexcept
    {
        delay = juce::jlimit (1.0f, (float) (mask - 3), delay);
        const float pos = (float) write - delay;
        const int i = (int) std::floor (pos);
        const float f = pos - (float) i;
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    float readInt (int delay) const noexcept { return at (write - juce::jlimit (1, mask - 3, delay)); }

private:
    float at (int i) const noexcept { return buffer[(size_t) (i & mask)]; }
    std::vector<float> buffer { 0.0f, 0.0f, 0.0f, 0.0f };
    int mask = 3, write = 0;
};

/** Note divisions used by the tempo-synced controls, in quarter notes. */
inline double divisionBeats (int index) noexcept
{
    static constexpr double table[] { 0.0625, 0.125 * 2.0 / 3.0, 0.125, 0.1875, 0.25 * 2.0 / 3.0, 0.25, 0.375,
                                      0.5 * 2.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 4.0 };
    return table[juce::jlimit (0, (int) std::size (table) - 1, index)];
}
inline juce::StringArray divisionNames()
{
    return { "1/64", "1/32T", "1/32", "1/32D", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1 bar" };
}

/** Reads raw parameter atomics safely (nullptr = fallback). */
inline float load (const std::atomic<float>* p, float fallback = 0.0f) noexcept { return p != nullptr ? p->load() : fallback; }

} // namespace md::dsp
