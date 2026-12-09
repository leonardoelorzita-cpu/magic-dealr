#pragma once

#include "FxModule.h"
#include "Modules.h"
#include "DspUtil.h"
#include <atomic>
#include <memory>

namespace md
{

/** Runs the ten modules in a user-defined order.
    - Each module fades in and out (20 ms) when switched on or off; a module that is off and silent is skipped.
    - Each module has its own dry/wet mix, applied here.
    - Reordering is lock-free: the new order is picked up at the next block, crossfading the chain output
      through the dry signal for a few milliseconds so the swap never clicks. */
class FxChain
{
public:
    FxChain();

    /** Replaces a module (message thread, before prepare / while not playing). */
    void setModule (ModuleId id, std::unique_ptr<FxModule> module);
    FxModule& getModule (ModuleId id) { return *modules[(size_t) id]; }

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Any thread. Takes effect at the next block. */
    void setOrder (const std::array<int, numModules>& order) { pendingOrder.store (packOrder (order)); }
    std::array<int, numModules> getActiveOrder() const { return unpackOrder (activeOrder.load()); }

    struct ModuleControls { bool on = false; float amount = 0.0f, mix = 1.0f; };

    /** Audio thread. `controls` are indexed by ModuleId. */
    void process (juce::AudioBuffer<float>& buffer, int numSamples, const BlockContext& context,
                  const std::array<ModuleControls, numModules>& controls);

    /** Latency of the modules that are running now (what the host must compensate). */
    int getLatencySamples() const;
    /** Latency with every module running: the most the chain can ever add. */
    int getMaxLatencySamples() const { int t = 0; for (auto l : latency) t += l; return t; }
    double getTailSeconds() const;
    bool isModuleRunning (ModuleId id) const { return running[(size_t) id]; }

private:
    void runModule (int id, juce::AudioBuffer<float>& buffer, int numSamples, const BlockContext& context,
                    const ModuleControls& c);

    std::array<std::unique_ptr<FxModule>, numModules> modules;
    std::array<juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>, numModules> onGain, mixGain;
    std::array<bool, numModules> running {};

    juce::AudioBuffer<float> dry, chainInput;
    std::array<std::array<dsp::DelayLine, 2>, numModules> dryDelay;   // aligns each module's dry with its latency
    std::array<int, numModules> latency {};
    std::atomic<juce::uint64> pendingOrder, activeOrder;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> swapGain;
    bool swapping = false;
    double sampleRate = 48000.0;
};

} // namespace md
