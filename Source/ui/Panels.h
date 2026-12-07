#pragma once

#include "../PluginProcessor.h"
#include "Widgets.h"

namespace md::ui
{

/** Right side of the centre band: the selected effect's name, what it does, its on switch and knobs,
    and the "more" drawer (its full controls arrive with the effect's DSP in its build phase). */
class ModulePanel : public juce::Component
{
public:
    explicit ModulePanel (MagicDealrAudioProcessor& processor);

    void setModule (ModuleId id, juce::Component* readoutParent);
    ModuleId getModule() const noexcept { return current; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    MagicDealrAudioProcessor& processor;
    ModuleId current = ModuleId::rebotes;
    std::unique_ptr<Knob> amountKnob, mixKnob;
    PillButton onButton { "on", "switch this effect on or off" };
    PillButton moreButton { "more", {} };
};

/** Input and output level bars (peak, with a falling hold) and the limiter's activity. */
class LevelMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void push (float inL, float inR, float outL, float outR, float limiterGain);
    void paint (juce::Graphics&) override;

private:
    std::array<float, 4> levels {};
    float reduction = 0.0f;
};

} // namespace md::ui
