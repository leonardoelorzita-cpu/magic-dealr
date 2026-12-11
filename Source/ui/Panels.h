#pragma once

#include "../PluginProcessor.h"
#include "../Text.h"
#include "Widgets.h"
#include "ShadowLayer.h"

namespace md::ui
{

/** Right side of the centre band: the selected effect's name, what it does, its on switch, and its
    controls on two pages: the main page (amount, mix and the essentials) and "more" (fine tuning). */
class ModulePanel : public juce::Component
{
public:
    explicit ModulePanel (MagicDealrAudioProcessor& processor);

    void setModule (ModuleId id, juce::Component* readoutParent);
    ModuleId getModule() const noexcept { return current; }
    void setMorePage (bool more) { showPage (more); }
    /** Repaints when the effect is switched on or off (the name lights up in its colour). */
    void refresh();

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Control
    {
        std::unique_ptr<juce::Component> component;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttachment;
        enum class Kind { knob, combo, toggle } kind = Kind::knob;
        bool advanced = false;
    };

    static void addSpaceMenu (juce::ComboBox& box, const juce::StringArray& names);
    void addKnob (const juce::String& id, const juce::String& label, const juce::String& tooltip, bool advanced, juce::Component* readoutParent);
    void showPage (bool more);
    int countControls (bool advanced) const;

    MagicDealrAudioProcessor& processor;
    ModuleId current = ModuleId::rebotes;
    std::vector<Control> controls;
    bool showingMore = false, shownOn = false;
    ShadowLayer shadowLayer;
    PillButton onButton { "activo", "enciende o apaga este efecto" };
    PillButton moreButton { "más"_u, "ajuste fino de este efecto" };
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
