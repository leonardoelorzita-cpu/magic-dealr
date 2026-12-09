#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "PresetManager.h"
#include "dsp/FxChain.h"
#include "dsp/Analysis.h"
#include "dsp/DspUtil.h"

/** Magic Dealr: a stereo creative multi-effect (10 modules in a reorderable chain, 4 macros). */
class MagicDealrAudioProcessor : public juce::AudioProcessor,
                                 public juce::ChangeBroadcaster,
                                 private juce::ValueTree::Listener
{
public:
    MagicDealrAudioProcessor();
    ~MagicDealrAudioProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return chain.getTailSeconds(); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    juce::UndoManager& getUndoManager() noexcept { return undoManager; }
    md::AnalysisData& getAnalysis() noexcept { return analysis; }
    const md::MacroMap& getMacroMap() const noexcept { return macroMap; }
    md::FxChain& getChain() noexcept { return chain; }

    // Chain order (message thread). Undoable.
    std::array<int, md::numModules> getOrder() const;
    void setOrder (const std::array<int, md::numModules>& order);
    void moveModule (int fromSlot, int toSlot);

    // Cards locked from the dice (message thread, saved with the session).
    bool isLocked (md::ModuleId id) const;
    void setLocked (md::ModuleId id, bool locked);

    bool isModuleOn (md::ModuleId id) const;
    void setModuleOn (md::ModuleId id, bool on);
    /** The amount the module is really getting (card knob + macros), for the UI rings. */
    float getEffectiveAmount (md::ModuleId id) const { return effectiveAmount[(size_t) id].load(); }
    /** The same amount, computed on the spot from a knob value and the current macros, so the UI
        ring moves in the same frame as the knob instead of following the audio thread. */
    float computeEffectiveAmount (md::ModuleId id, float knobAmount) const
    {
        std::array<float, md::params::numMacros> macroValues {};
        for (size_t m = 0; m < macroValues.size(); ++m) macroValues[m] = macroParams[m]->load();
        return macroMap.apply (id, knobAmount, macroValues);
    }

    /** Dice: a new variation of the unlocked modules that are on, inside musical ranges. */
    void randomize();
    /** A/B comparison: the slot that is not shown keeps its own settings. */
    void selectAB (int slot);
    int getABSlot() const noexcept { return abSlot; }

    // Presets
    md::PresetManager& getPresets() noexcept { return presets; }
    void loadPreset (int entryIndex);
    void stepPreset (int delta);
    bool saveUserPreset (const juce::String& name);

    /** Sets a parameter from the message thread as one host gesture. */
    void setParameterValue (const juce::String& id, float plainValue);

private:
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { syncFromTree(); }
    juce::ValueTree chainTree();
    void syncFromTree();
    void resetToDefaults();

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState state;
    md::FxChain chain;
    md::MacroMap macroMap;
    md::PresetManager presets;
    md::AnalysisData analysis;
    md::BandFollower bands, inputBands;
    md::SafetyLimiter limiter;

    juce::SmoothedValue<float> inGain, outGain, globalMix;
    juce::AudioBuffer<float> globalDry;

    std::atomic<float>* inGainParam = nullptr;
    std::atomic<float>* outGainParam = nullptr;
    std::atomic<float>* mixParam = nullptr;
    std::atomic<float>* limiterParam = nullptr;
    std::atomic<float>* lowCutParam = nullptr;
    std::atomic<float>* highCutParam = nullptr;
    std::array<md::dsp::Biquad, 2> masterHp, masterLp;
    float lastLowCut = -1.0f, lastHighCut = -1.0f;
    int reportedLatency = 0;
    std::array<std::atomic<float>*, md::params::numMacros> macroParams {};
    std::array<std::atomic<float>*, md::numModules> onParams {}, amountParams {}, mixParams {};
    std::array<std::atomic<float>, md::numModules> effectiveAmount {};

    std::array<juce::ValueTree, 2> abStates;

    // The global dry, delayed like the chain so the mix knob never comb-filters.
    std::array<md::dsp::DelayLine, 2> globalDryDelay;
    int dryLatency = 0, dryLatencyOld = 0;
    juce::SmoothedValue<float> dryLatencyFade;
    int abSlot = 0;
    juce::Random random;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MagicDealrAudioProcessor)
};
