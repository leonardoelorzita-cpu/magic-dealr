#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace md
{

/** What every effect gets for each block, besides the audio. */
struct BlockContext
{
    double sampleRate = 48000.0;
    double bpm = 120.0;          // host tempo (FL Studio), or 120 when the host gives none
    double ppqPosition = 0.0;    // host position in quarter notes at the start of the block
    bool hostPlaying = false;
};

/** One effect of the chain. All memory is reserved in prepare(); process() must not allocate or lock.
    The chain handles on/off fades and the per-module dry/wet mix, so a module always renders 100% wet. */
class FxModule
{
public:
    virtual ~FxModule() = default;

    virtual void prepare (double sampleRate, int maxBlockSize) { juce::ignoreUnused (sampleRate, maxBlockSize); }
    virtual void reset() {}

    /** `amount` is the card knob (0..1) with the macros already applied. */
    virtual void process (juce::AudioBuffer<float>& buffer, int numSamples, const BlockContext& context, float amount)
    {
        juce::ignoreUnused (buffer, numSamples, context, amount);
    }

    /** Latency added by this module (reported to the host). Pitch uses it from phase 4. */
    virtual int getLatencySamples() const { return 0; }
    /** How long the module keeps sounding after the input stops (delay and reverb tails). */
    virtual double getTailSeconds() const { return 0.0; }
};

/** Placeholder used until a module's DSP arrives in its build phase: passes the audio through unchanged. */
class PassThroughModule final : public FxModule {};

} // namespace md
