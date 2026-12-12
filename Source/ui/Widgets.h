#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "CustomLookAndFeel.h"
#include "DepthPainter.h"

namespace md::ui
{

/** Rotary control with its printed legend and value. The knob family follows the slider property "knob"
    ("selector" = stepped pointer knob, otherwise the continuous knurled knob; see DepthPainter::drawKnob). */
class Knob : public juce::Component, private juce::Slider::Listener
{
public:
    Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& label);
    ~Knob() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider& getSlider() noexcept { return slider; }
    void setValueFormatter (std::function<juce::String (double)> f)
    {
        formatter = std::move (f);
        if (formatter) slider.textFromValueFunction = formatter;   // the readout bubble shows the same text
        repaint();
    }
    /** Shows a value bubble above the knob while it is turned (added to `parent`). */
    /** Value bubble while dragging. It is a desktop window of its own, so nothing (the OpenGL chamber,
        the plug-in window's edge) can cover or clip it; the argument is kept for the callers. */
    void enableValueReadout (juce::Component*) { slider.setPopupDisplayEnabled (true, false, nullptr, 900); }
    void lookAndFeelChanged() override { slider.setColour (juce::TooltipWindow::textColourId, theme::materials().lcdAccent); }
    /** The knob itself (without its printed scale), in this component's coordinates: its shadow is cast from here. */
    juce::Rectangle<float> getKnobCircle() const;

private:
    void sliderValueChanged (juce::Slider*) override { repaint(); }
    void sliderDragStarted (juce::Slider*) override  { repaint(); }
    void sliderDragEnded (juce::Slider*) override    { repaint(); }

    juce::Slider slider;
    juce::String label;
    std::function<juce::String (double)> formatter;
    juce::RangedAudioParameter* param = nullptr;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** Soft pill button. Optionally toggles a bool/choice parameter. */
class PillButton : public juce::TextButton
{
public:
    explicit PillButton (const juce::String& text, const juce::String& tooltip = {});
    void attach (juce::AudioProcessorValueTreeState& state, const juce::String& paramId);

private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

/** Borderless text button (preset name). */
class FlatTextButton : public juce::Button
{
public:
    FlatTextButton() : juce::Button ({}) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

/** Invisible click area (the ≡ / brand in the top bar) with a subtle hover underline. */
class HotspotButton : public juce::Button
{
public:
    HotspotButton() : juce::Button ({}) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        if (highlighted || down)
        {
            g.setColour (colours::accent.withAlpha (down ? 0.9f : 0.6f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().removeFromBottom (2.0f).reduced (4.0f, 0.0f), 1.0f);
        }
    }
};

/** Combo box with a small lowercase caption above it. */
class LabeledCombo : public juce::Component
{
public:
    explicit LabeledCombo (const juce::String& caption);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::ComboBox& combo() noexcept { return box; }

private:
    juce::String caption;
    juce::ComboBox box;
};

/** Small drawn glyphs used across the UI. */
namespace glyphs
{
    void lock (juce::Graphics& g, juce::Rectangle<float> r, bool locked, juce::Colour c);
    void sun (juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour col);
    void moon (juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour col, juce::Colour background);
    void wave (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float thickness);
    void play (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c);
    void dragArrow (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c);
}

} // namespace md::ui
