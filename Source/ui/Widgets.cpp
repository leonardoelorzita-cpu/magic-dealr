#include "Widgets.h"
#include "DepthPainter.h"
#include <melatonin_blur/melatonin_blur.h>

namespace md::ui
{

namespace
{
    CustomLookAndFeel* lnf (juce::Component& c)
    {
        return dynamic_cast<CustomLookAndFeel*> (&c.getLookAndFeel());
    }

    juce::Font uiFont (juce::Component& c, float h, CustomLookAndFeel::Weight w = CustomLookAndFeel::Weight::Light)
    {
        if (auto* l = lnf (c)) return l->font (h, w);
        return juce::Font (juce::FontOptions (h));
    }
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& labelText)
    : label (labelText)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (-2.35f, 2.35f, true);
    slider.setMouseDragSensitivity (180);
    slider.addListener (this);
    addAndMakeVisible (slider);

    param = state.getParameter (paramId);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    if (param != nullptr)
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    slider.setColour (juce::TooltipWindow::textColourId, theme::materials().lcdAccent);
}

Knob::~Knob()
{
    slider.removeListener (this);
}

void Knob::resized()
{
    // The slider overlaps the label/value strips a little so the knob's shadow is never clipped.
    auto r = getLocalBounds().withTrimmedTop (8).withTrimmedBottom (10);
    const int d = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (d, d));
}

juce::Rectangle<float> Knob::getKnobCircle() const
{
    const auto sb = slider.getBounds().toFloat();
    const float d = juce::jmin (sb.getWidth(), sb.getHeight()) - CustomLookAndFeel::knobMargin;
    return juce::Rectangle<float> (d, d).withCentre (sb.getCentre());
}

void Knob::paint (juce::Graphics& g)
{
    // Screen-printed legend above, value printed small below (accent while the knob is being turned).
    const auto& m = theme::materials();
    auto r = getLocalBounds().toFloat();
    DepthPainter::drawPrint (g, label, r.removeFromTop (16), uiFont (*this, 12.0f, CustomLookAndFeel::Weight::Regular), m.print,
                             juce::Justification::centred);

    juce::String value = formatter ? formatter (slider.getValue())
                                   : (param != nullptr ? param->getCurrentValueAsText() : juce::String (slider.getValue(), 2));
    const bool active = slider.isMouseButtonDown();
    DepthPainter::drawPrint (g, value, r.removeFromBottom (15), uiFont (*this, 11.0f, CustomLookAndFeel::Weight::Regular),
                             active ? m.accent.interpolatedWith (m.print, 0.25f) : m.printDim, juce::Justification::centred);
}

//==============================================================================
PillButton::PillButton (const juce::String& buttonText, const juce::String& tooltip)
    : juce::TextButton (buttonText)
{
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void PillButton::attach (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
{
    setClickingTogglesState (true);
    // Drop the old attachment first: the new one pushes its parameter's value into the button while
    // it is built, and an old attachment still listening would write that value into ITS parameter
    // (re-attaching the panel's "activo" button switched the previous effect on or off).
    attachment.reset();
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *this);
}

//==============================================================================
void FlatTextButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    // The preset name is a display window sunk into the top module (Z-1): panel, name, menu mark, glass.
    const auto& m = theme::materials();
    const auto panel = DepthPainter::drawLCD (g, getLocalBounds().toFloat().reduced (3.0f, 6.0f), 5.0f);
    DepthPainter::drawLCDText (g, getButtonText(), panel.reduced (20.0f, 0.0f), uiFont (*this, 14.0f, CustomLookAndFeel::Weight::Medium),
                               highlighted || down ? m.lcdAccent : m.lcdInk, juce::Justification::centred);
    const float ax = panel.getRight() - 12.0f, ay = panel.getCentreY() + 0.5f;
    juce::Path arrow;
    arrow.addTriangle (ax - 3.2f, ay - 1.8f, ax + 3.2f, ay - 1.8f, ax, ay + 1.8f);
    g.setColour (highlighted ? m.lcdAccent : m.lcdDim);
    g.fillPath (arrow);
    DepthPainter::drawLCDGlass (g, panel, 3.5f);
}

//==============================================================================
LabeledCombo::LabeledCombo (const juce::String& c) : caption (c)
{
    box.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible (box);
}

void LabeledCombo::resized()
{
    box.setBounds (getLocalBounds().withTrimmedTop (17));
}

void LabeledCombo::paint (juce::Graphics& g)
{
    DepthPainter::drawPrint (g, caption, getLocalBounds().removeFromTop (17).toFloat(), uiFont (*this, 12.0f, CustomLookAndFeel::Weight::Regular),
                             theme::materials().print, juce::Justification::centred);
}

//==============================================================================
namespace glyphs
{

void lock (juce::Graphics& g, juce::Rectangle<float> r, bool locked, juce::Colour c)
{
    const float w = r.getWidth(), h = r.getHeight();
    auto body = juce::Rectangle<float> (r.getX() + w * 0.18f, r.getY() + h * 0.45f, w * 0.64f, h * 0.48f);
    g.setColour (c);
    if (locked) g.fillRoundedRectangle (body, 1.5f);
    else        g.drawRoundedRectangle (body, 1.5f, 1.1f);

    juce::Path shackle;
    const float sx = body.getX() + body.getWidth() * 0.2f, ex = body.getRight() - body.getWidth() * 0.2f;
    const float top = r.getY() + h * 0.08f;
    shackle.startNewSubPath (sx, body.getY());
    shackle.lineTo (sx, top + (ex - sx) * 0.5f);
    shackle.addCentredArc ((sx + ex) * 0.5f, top + (ex - sx) * 0.5f, (ex - sx) * 0.5f, (ex - sx) * 0.5f, 0.0f,
                           -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi);
    shackle.lineTo (ex, locked ? body.getY() : body.getY() - h * 0.12f);
    g.strokePath (shackle, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void sun (juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour col)
{
    g.setColour (col);
    g.drawEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c), 1.2f);
    for (int i = 0; i < 8; ++i)
    {
        const float a = (float) i * juce::MathConstants<float>::twoPi / 8.0f;
        g.drawLine (juce::Line<float> (c.getPointOnCircumference (radius + 2.0f, a), c.getPointOnCircumference (radius + 4.0f, a)), 1.1f);
    }
}

void moon (juce::Graphics& g, juce::Point<float> c, float radius, juce::Colour col, juce::Colour background)
{
    g.setColour (col);
    g.fillEllipse (juce::Rectangle<float> (radius * 2, radius * 2).withCentre (c));
    g.setColour (background);
    g.fillEllipse (juce::Rectangle<float> (radius * 1.8f, radius * 1.8f).withCentre (c.translated (radius * 0.55f, -radius * 0.35f)));
}

void wave (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float thickness)
{
    // The Magic Dealr mark: a single continuous line, soft rise and fall like a voicing contour.
    juce::Path p;
    const float x = r.getX(), y = r.getCentreY(), w = r.getWidth(), h = r.getHeight() * 0.42f;
    p.startNewSubPath (x, y + h * 0.2f);
    p.cubicTo (x + w * 0.10f, y - h * 1.1f, x + w * 0.20f, y + h * 1.0f, x + w * 0.32f, y);
    p.cubicTo (x + w * 0.42f, y - h * 0.9f, x + w * 0.52f, y + h * 0.9f, x + w * 0.62f, y - h * 0.1f);
    p.cubicTo (x + w * 0.72f, y - h * 1.2f, x + w * 0.84f, y + h * 1.1f, x + w, y - h * 0.4f);
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void play (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    juce::Path p;
    p.addTriangle (r.getX(), r.getY(), r.getX(), r.getBottom(), r.getRight(), r.getCentreY());
    g.setColour (c);
    g.fillPath (p);
}

void dragArrow (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c)
{
    g.setColour (c);
    const float cx = r.getCentreX();
    // Mini MIDI blocks
    for (int i = 0; i < 3; ++i)
        g.fillRoundedRectangle (r.getX() + (float) i * r.getWidth() * 0.34f, r.getY() + (float) (2 - i) * 3.0f,
                                r.getWidth() * 0.28f, 3.0f, 1.5f);
    juce::Path arrow;
    arrow.startNewSubPath (cx, r.getY() + 12.0f);
    arrow.lineTo (cx, r.getBottom());
    arrow.startNewSubPath (cx - 5.0f, r.getBottom() - 5.0f);
    arrow.lineTo (cx, r.getBottom());
    arrow.lineTo (cx + 5.0f, r.getBottom() - 5.0f);
    g.strokePath (arrow, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

} // namespace glyphs
} // namespace md::ui
