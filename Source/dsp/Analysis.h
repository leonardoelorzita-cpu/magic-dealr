#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <cmath>

namespace md
{

/** Values the audio thread publishes for the UI (Matter Chamber and meters). Lock-free: plain atomics. */
struct AnalysisData
{
    std::atomic<float> low { 0.0f }, mid { 0.0f }, high { 0.0f }, level { 0.0f };
    std::atomic<float> inLow { 0.0f }, inMid { 0.0f }, inHigh { 0.0f }, inLevel { 0.0f };   // the input, before the chain
    std::atomic<float> levelL { 0.0f }, levelR { 0.0f };   // envelope of each channel (wider bodies)
    std::atomic<float> inPeakL { 0.0f }, inPeakR { 0.0f }, outPeakL { 0.0f }, outPeakR { 0.0f };
    std::atomic<float> limiterReduction { 0.0f };   // linear gain the limiter applied (1 = none)
    std::atomic<double> bpm { 120.0 }, ppq { 0.0 };
    std::atomic<bool> playing { false };

    // Published by the effects for the Matter Chamber
    std::atomic<int> rebotesHits { 0 };          // increments on every bounce hit
    std::atomic<float> rebotesLastGain { 0.0f };
    std::atomic<float> breakerGain { 1.0f }, breakerPan { 0.0f }, breakerFlow { 1.0f };
    std::atomic<int> activeGrains { 0 };
    std::atomic<float> delayEcho { 0.0f }, reverbLevel { 0.0f };
};

/** Splits the (mono-summed) output into lows (< ~200 Hz), mids and highs (> ~3.5 kHz)
    and follows each band's envelope. Cheap: three one-pole filters and three peak followers. */
class BandFollower
{
public:
    void prepare (double sampleRate)
    {
        auto coef = [sampleRate] (double hz) { return (float) std::exp (-juce::MathConstants<double>::twoPi * hz / sampleRate); };
        auto time = [sampleRate] (double seconds) { return (float) std::exp (-1.0 / (seconds * sampleRate)); };
        lowCoef = coef (200.0);
        highCoef = coef (3500.0);
        attack = time (0.004);
        release = time (0.180);
        reset();
    }

    void reset() { lp1 = lp2 = hpState = 0.0f; envLow = envMid = envHigh = envLevel = envL = envR = 0.0f; }

    void process (const juce::AudioBuffer<float>& buffer, int numSamples)
    {
        const int channels = buffer.getNumChannels();
        const float scale = channels > 0 ? 1.0f / (float) channels : 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            float x = 0.0f;
            for (int ch = 0; ch < channels; ++ch) x += buffer.getSample (ch, i);
            x *= scale;
            if (channels > 0)
            {
                follow (envL, std::abs (buffer.getSample (0, i)));
                follow (envR, std::abs (buffer.getSample (juce::jmin (1, channels - 1), i)));
            }

            lp1 = x + (lp1 - x) * lowCoef;              // two one-poles: lows
            lp2 = lp1 + (lp2 - lp1) * lowCoef;
            hpState = x + (hpState - x) * highCoef;     // lowpass at 3.5 kHz; highs = x - that
            const float lo = lp2, hi = x - hpState, mi = x - lo - hi;

            follow (envLow, std::abs (lo));
            follow (envMid, std::abs (mi));
            follow (envHigh, std::abs (hi));
            follow (envLevel, std::abs (x));
        }
    }

    void publish (AnalysisData& d) const
    {
        // Perceptual scaling: highs are naturally quieter, so they get more gain.
        d.low.store (juce::jlimit (0.0f, 1.0f, envLow * 1.6f));
        d.mid.store (juce::jlimit (0.0f, 1.0f, envMid * 2.2f));
        d.high.store (juce::jlimit (0.0f, 1.0f, envHigh * 4.0f));
        d.level.store (juce::jlimit (0.0f, 1.0f, envLevel * 1.4f));
        d.levelL.store (juce::jlimit (0.0f, 1.0f, envL * 1.4f));
        d.levelR.store (juce::jlimit (0.0f, 1.0f, envR * 1.4f));
    }

    /** The same bands, published as the input's (the chamber's material follows the sound that comes in). */
    void publishInput (AnalysisData& d) const
    {
        d.inLow.store (juce::jlimit (0.0f, 1.0f, envLow * 1.6f));
        d.inMid.store (juce::jlimit (0.0f, 1.0f, envMid * 2.2f));
        d.inHigh.store (juce::jlimit (0.0f, 1.0f, envHigh * 4.0f));
        d.inLevel.store (juce::jlimit (0.0f, 1.0f, envLevel * 1.4f));
    }

    float getLow() const noexcept  { return envLow; }
    float getMid() const noexcept  { return envMid; }
    float getHigh() const noexcept { return envHigh; }

private:
    void follow (float& env, float v) const noexcept
    {
        const float c = v > env ? attack : release;
        env = v + (env - v) * c;
    }

    float lowCoef = 0.0f, highCoef = 0.0f, attack = 0.0f, release = 0.0f;
    float lp1 = 0.0f, lp2 = 0.0f, hpState = 0.0f;
    float envLow = 0.0f, envMid = 0.0f, envHigh = 0.0f, envLevel = 0.0f, envL = 0.0f, envR = 0.0f;
};

/** Safety limiter at the very end: instant attack, 120 ms release, ceiling -0.3 dBFS.
    It is a guard against runaway feedback or random peaks, not a mastering limiter. */
class SafetyLimiter
{
public:
    void prepare (double sampleRate)
    {
        releaseCoef = (float) std::exp (-1.0 / (0.120 * sampleRate));
        reset();
    }
    void reset() { gain = 1.0f; minGain = 1.0f; }

    void process (juce::AudioBuffer<float>& buffer, int numSamples)
    {
        const int channels = buffer.getNumChannels();
        minGain = 1.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            float peak = 0.0f;
            for (int ch = 0; ch < channels; ++ch) peak = juce::jmax (peak, std::abs (buffer.getSample (ch, i)));

            const float target = peak > ceiling ? ceiling / peak : 1.0f;
            gain = target < gain ? target : target + (gain - target) * releaseCoef;
            minGain = juce::jmin (minGain, gain);

            for (int ch = 0; ch < channels; ++ch)
            {
                float v = buffer.getSample (ch, i) * gain;
                if (! std::isfinite (v)) v = 0.0f;
                buffer.setSample (ch, i, juce::jlimit (-ceiling, ceiling, v));
            }
        }
    }

    float getBlockMinGain() const noexcept { return minGain; }
    static constexpr float ceiling = 0.966f;   // -0.3 dBFS

private:
    float releaseCoef = 0.0f, gain = 1.0f, minGain = 1.0f;
};

} // namespace md
