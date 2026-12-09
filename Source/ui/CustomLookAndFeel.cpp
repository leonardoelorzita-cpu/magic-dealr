#include "CustomLookAndFeel.h"
#include "MagicDealrData.h"
#include "FxColours.h"

namespace md::ui
{

//==============================================================================
// Skins
//==============================================================================
namespace skins
{
namespace
{
    juce::Colour c (juce::uint32 argb) { return juce::Colour (argb); }

    int currentIndex = -1;
    juce::Colour accentOverride;   // transparent = the skin's own accent

    std::unique_ptr<juce::PropertiesFile> openSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "Magic Dealr";
        o.filenameSuffix = ".settings";
        o.folderName = "w Dealr" + juce::File::getSeparatorString() + "Magic Dealr";
        o.osxLibrarySubFolder = "Application Support";
        o.commonToAllUsers = false;
        return std::make_unique<juce::PropertiesFile> (o);
    }

    void setColours (const Skin& s)
    {
        using namespace colours;
        background = s.background;   face = s.face;           faceLight = s.faceLight;   raised = s.raised;
        stroke = s.stroke;            strokeDark = s.strokeDark;
        text = s.text;                textDim = s.textDim;     textFaint = s.textFaint;
        accent = s.accent;            accentSoft = s.accentSoft;
        shadow = s.shadow;            highlight = s.highlight;
        insetTop = s.insetTop;        insetBottom = s.insetBottom;
        knobTop = s.knobTop;          knobBottom = s.knobBottom; knobDot = s.knobDot;
        keyWhite = s.keyWhite;        keyBlackTop = s.keyBlackTop; keyBlackBottom = s.keyBlackBottom;
        ribbon = s.ribbon;            ribbonFade = s.ribbonFade;

        if (! accentOverride.isTransparent())
        {
            // Custom accent: the soft tone sits between the accent and the surface, like the skin's own.
            const bool dark = s.face.getPerceivedBrightness() < 0.5f;
            accent = accentOverride;
            accentSoft = accentOverride.interpolatedWith (s.face, dark ? 0.5f : 0.45f);
        }
    }
}

const std::vector<Skin>& all()
{
    static const std::vector<Skin> list {
        // name               background     face          faceLight     raised        stroke        strokeDark
        //                    text           textDim       textFaint     accent        accentSoft
        //                    shadow         highlight     insetTop      insetBottom
        //                    knobTop        knobBottom    knobDot
        //                    keyWhite       keyBlackTop   keyBlackBottom
        //                    ribbon         ribbonFade
        { "Graphite Violet",  c (0xffb8b9be), c (0xffc2c3c8), c (0xffcbccd1), c (0xffdcdde1), c (0xffa3a4ab), c (0xff88898f),
                              c (0xff25262c), c (0xff4f5058), c (0xff75767e), c (0xff8f7ae6), c (0xffad9ff0),
                              c (0xff7b7c84), c (0xffe2e3e7), c (0xffaeafb5), c (0xffc8c9ce),
                              c (0xfff0f0f2), c (0xffb5b6bc), c (0xff222328),
                              c (0xffe6e6e9), c (0xff7d7e86), c (0xff626369),
                              c (0xff97989f), c (0xffc6c7cc) },

        // Purple with orange
        { "Ultraviolet Ember", c (0xff3a3050), c (0xff433857), c (0xff4b405f), c (0xff574a6d), c (0xff5c4f74), c (0xff74668e),
                              c (0xfff4eefc), c (0xffc9bedd), c (0xff9b8fb4), c (0xffff9a3d), c (0xff8f5531),
                              c (0xff1d1629), c (0xff5c4e78), c (0xff2f2641), c (0xff4a3f60),
                              c (0xff625579), c (0xff3b3150), c (0xfffff1e2),
                              c (0xffefe7f7), c (0xff463b5c), c (0xff2e2540),
                              c (0xff7a6a9c), c (0xff433857) },

        { "Midnight",         c (0xff1d1f27), c (0xff242731), c (0xff2a2d38), c (0xff333744), c (0xff363a47), c (0xff4a4f60),
                              c (0xffe3e5ee), c (0xff9ba0b2), c (0xff6c7184), c (0xff9b87f0), c (0xff574a98),
                              c (0xff0b0c10), c (0xff353948), c (0xff191b22), c (0xff2a2e39),
                              c (0xff434858), c (0xff262935), c (0xffdcdee8),
                              c (0xffc6c9d6), c (0xff2b2e39), c (0xff1b1d25),
                              c (0xff4b5065), c (0xff262935) },

        // Blue with beige
        // Harbor Blue: decisión consciente de diseño (diciembre 2026). Se mantiene el azul medio y las superficies
        // solo se oscurecieron un 3 %, así que este skin NO cumple WCAG 4.5:1 en texto secundario ni tenue.
        // Contraste medido sobre las tarjetas (peor caso entre face y faceLight):
        //   texto principal 4.65:1 (cumple), secundario 3.40:1 (no), tenue 2.65:1 (no), punto de perilla 3.33:1 (cumple 3:1).
        // Llegar a 4.5:1 en todos los niveles exige oscurecer el azul ~35 %; se descartó. Ver docs/ARQUITECTURA.md.
        { "Harbor Blue",      c (0xff3b597c), c (0xff436387), c (0xff4b6c91), c (0xff577aa1), c (0xff57789d), c (0xff7191b3),
                              c (0xfff5ecdc), c (0xffd8cbb2), c (0xffa9b6c6), c (0xfff0c27a), c (0xff8d7556),
                              c (0xff20334a), c (0xff6484a9), c (0xff304b68), c (0xff4b6b8f),
                              c (0xff698aaf), c (0xff416086), c (0xfffbf6ee),
                              c (0xfff2e8d4), c (0xff3b5778), c (0xff2b445f),
                              c (0xff708fb1), c (0xff436387) },
    };
    return list;
}

int current()
{
    if (currentIndex < 0) loadSaved();
    return currentIndex;
}

juce::ChangeBroadcaster& changes()
{
    static juce::ChangeBroadcaster broadcaster;
    return broadcaster;
}

const std::vector<std::pair<juce::String, juce::Colour>>& accentChoices()
{
    static const std::vector<std::pair<juce::String, juce::Colour>> list {
        { "violeta", c (0xff8f7ae6) }, { "naranja", c (0xffff9a3d) }, { "coral", c (0xffff6f61) }, { "rosa", c (0xffef6fb4) },
        { "azul", c (0xff4f9cf5) },   { "turquesa", c (0xff2ec4b6) }, { "lima", c (0xff9bd34a) },  { "oro", c (0xffe8b83a) },
    };
    return list;
}

juce::Colour customAccent() { if (currentIndex < 0) loadSaved(); return accentOverride; }

void setCustomAccent (juce::Colour colour)
{
    accentOverride = colour;
    setColours (all()[(size_t) current()]);
    if (auto settings = openSettings())
    {
        settings->setValue ("accent", colour.isTransparent() ? juce::String() : colour.toString());
        settings->saveIfNeeded();
    }
    changes().sendChangeMessage();
}

bool uiFlag (const juce::String& key, bool fallback)
{
    if (auto settings = openSettings()) return settings->getBoolValue (key, fallback);
    return fallback;
}

void setUiFlag (const juce::String& key, bool value)
{
    if (auto settings = openSettings())
    {
        settings->setValue (key, value);
        settings->saveIfNeeded();
    }
}

void loadSaved()
{
    int index = 0;  // Graphite Violet
    if (auto settings = openSettings())
    {
        const auto acc = settings->getValue ("accent");
        accentOverride = acc.isNotEmpty() ? juce::Colour::fromString (acc) : juce::Colour();
        const auto name = settings->getValue ("skin", all().front().name);
        for (size_t i = 0; i < all().size(); ++i)
            if (all()[i].name == name) index = (int) i;
    }
    currentIndex = index;
    setColours (all()[(size_t) index]);
}

void apply (int index)
{
    index = juce::jlimit (0, (int) all().size() - 1, index);
    currentIndex = index;
    setColours (all()[(size_t) index]);
    if (auto settings = openSettings())
    {
        settings->setValue ("skin", all()[(size_t) index].name);
        settings->saveIfNeeded();
    }
    changes().sendChangeMessage();
}

} // namespace skins

//==============================================================================
CustomLookAndFeel::CustomLookAndFeel()
{
    light   = juce::Typeface::createSystemTypefaceFor (MagicDealrData::PoppinsLight_ttf,   (size_t) MagicDealrData::PoppinsLight_ttfSize);
    regular = juce::Typeface::createSystemTypefaceFor (MagicDealrData::PoppinsRegular_ttf, (size_t) MagicDealrData::PoppinsRegular_ttfSize);
    medium  = juce::Typeface::createSystemTypefaceFor (MagicDealrData::PoppinsMedium_ttf,  (size_t) MagicDealrData::PoppinsMedium_ttfSize);
    setDefaultSansSerifTypeface (regular);

    skins::current();   // make sure a skin is loaded
    refreshColours();
}

void CustomLookAndFeel::refreshColours()
{
    using namespace colours;
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::Label::textColourId, text);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::backgroundColourId, faceLight);
    setColour (juce::ComboBox::outlineColourId, stroke);
    setColour (juce::ComboBox::arrowColourId, textDim);
    // Transparent window background: the menu draws its own rounded, shadowed card.
    setColour (juce::PopupMenu::backgroundColourId, faceLight.withAlpha (0.0f));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::headerTextColourId, textDim);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.14f));
    setColour (juce::PopupMenu::highlightedTextColourId, accent);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, accent);
    setColour (juce::TextButton::buttonColourId, face);
    setColour (juce::TextEditor::backgroundColourId, faceLight);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, stroke);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.25f));
    setColour (juce::TextEditor::highlightedTextColourId, text);
    setColour (juce::CaretComponent::caretColourId, accent);
    setColour (juce::AlertWindow::backgroundColourId, face);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, stroke);
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, faceLight);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, stroke);
    setColour (juce::ScrollBar::thumbColourId, strokeDark);
}

juce::Font CustomLookAndFeel::font (float height, Weight weight) const
{
    auto tf = weight == Weight::Medium ? medium : (weight == Weight::Regular ? regular : light);
    return juce::Font (juce::FontOptions (tf).withHeight (height));
}

juce::Font CustomLookAndFeel::titleFont (float height) const
{
    return juce::Font (juce::FontOptions (regular).withHeight (height).withKerningFactor (0.18f));
}

//==============================================================================
void CustomLookAndFeel::drawRaised (juce::Graphics& g, juce::Rectangle<float> r, float radius, float depth)
{
    juce::Path p;
    p.addRoundedRectangle (r, radius);

    juce::DropShadow (colours::shadow.withAlpha (0.45f * depth), juce::roundToInt (16 * depth),
                      { juce::roundToInt (5 * depth), juce::roundToInt (6 * depth) }).drawForPath (g, p);
    juce::DropShadow (colours::highlight.withAlpha (0.9f), juce::roundToInt (12 * depth),
                      { -juce::roundToInt (5 * depth), -juce::roundToInt (5 * depth) }).drawForPath (g, p);

    g.setGradientFill (juce::ColourGradient (colours::faceLight, r.getTopLeft(), colours::face, r.getBottomRight(), false));
    g.fillPath (p);
    g.setColour (colours::stroke.withAlpha (0.85f));
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

void CustomLookAndFeel::drawInset (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    juce::Path p;
    p.addRoundedRectangle (r, radius);

    g.setGradientFill (juce::ColourGradient (colours::insetTop, r.getTopLeft(), colours::insetBottom, r.getBottomRight(), false));
    g.fillPath (p);

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (p);
        juce::Path frame;
        frame.addRectangle (r.expanded (30.0f));
        frame.addRoundedRectangle (r, radius);
        frame.setUsingNonZeroWinding (false);
        juce::DropShadow (colours::shadow.withAlpha (0.5f), 8, { 3, 3 }).drawForPath (g, frame);
        juce::DropShadow (colours::highlight.withAlpha (0.8f), 6, { -2, -2 }).drawForPath (g, frame);
    }

    g.setColour (colours::stroke.withAlpha (0.9f));
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

void CustomLookAndFeel::drawExtruded (juce::Graphics& g, juce::Rectangle<float> r, float radius, bool highlighted)
{
    juce::Path outer;
    outer.addRoundedRectangle (r, radius);

    // Depth: dark shadow below-right, light bloom above-left.
    // Soft, short shadows that stay inside the control's margin, so the edge never looks cut.
    juce::DropShadow (colours::shadow.withAlpha (highlighted ? 0.5f : 0.4f), 4, { 0, 2 }).drawForPath (g, outer);
    juce::DropShadow (colours::highlight.withAlpha (0.8f), 3, { -1, -1 }).drawForPath (g, outer);

    // Bevel: the rim catches light at the top-left and falls into shadow at the bottom-right.
    g.setGradientFill (juce::ColourGradient (colours::highlight, r.getTopLeft(),
                                             colours::shadow.withAlpha (0.85f), r.getBottomRight(), false));
    g.fillPath (outer);

    // Face: a soft vertical gradient, slightly brighter on hover.
    auto inner = r.reduced (1.6f);
    juce::Path face;
    face.addRoundedRectangle (inner, juce::jmax (1.0f, radius - 1.6f));
    g.setGradientFill (juce::ColourGradient (highlighted ? colours::raised : colours::raised.interpolatedWith (colours::faceLight, 0.35f),
                                             inner.getCentreX(), inner.getY(),
                                             colours::face.interpolatedWith (colours::shadow, 0.08f),
                                             inner.getCentreX(), inner.getBottom(), false));
    g.fillPath (face);

    // Specular line on the upper edge
    g.setColour (colours::highlight.withAlpha (0.55f));
    g.drawLine (inner.getX() + radius * 0.6f, inner.getY() + 1.0f, inner.getRight() - radius * 0.6f, inner.getY() + 1.0f, 1.0f);

    g.setColour (colours::stroke.withAlpha (0.7f));
    g.strokePath (outer, juce::PathStrokeType (0.8f));
}

void CustomLookAndFeel::drawSpacedText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                                        const juce::Font& f, float spacing, juce::Justification just)
{
    juce::GlyphArrangement ga;
    float x = 0.0f;
    for (int i = 0; i < text.length(); ++i)
    {
        auto ch = text.substring (i, i + 1);
        ga.addLineOfText (f, ch, x, 0.0f);
        x += juce::GlyphArrangement::getStringWidth (f, ch) + spacing;
    }
    const float width = juce::jmax (0.0f, x - spacing);

    float startX = area.getX();
    if (just.testFlags (juce::Justification::horizontallyCentred)) startX = area.getCentreX() - width * 0.5f;
    else if (just.testFlags (juce::Justification::right)) startX = area.getRight() - width;

    const float baseline = area.getCentreY() + f.getAscent() * 0.5f - f.getDescent() * 0.35f;
    ga.moveRangeOfGlyphs (0, -1, startX, baseline);
    ga.draw (g);
}

//==============================================================================
void CustomLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                          float startAngle, float endAngle, juce::Slider& slider)
{
    const float d = (float) juce::jmin (w, h) - 26.0f;   // leaves room for the shadows inside the bounds
    const auto centre = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).getCentre();
    const auto knob = juce::Rectangle<float> (d, d).withCentre (centre);
    const bool hover = slider.isMouseOverOrDragging();

    juce::Path sphere;
    sphere.addEllipse (knob);
    juce::DropShadow (colours::shadow.withAlpha (0.6f), 9, { 2, 4 }).drawForPath (g, sphere);
    juce::DropShadow (colours::highlight.withAlpha (0.9f), 7, { -2, -2 }).drawForPath (g, sphere);

    // Bevelled rim (extrusion): light from the top-left, shade towards the bottom-right.
    g.setGradientFill (juce::ColourGradient (colours::highlight, knob.getX(), knob.getY(),
                                             colours::shadow, knob.getRight(), knob.getBottom(), false));
    g.fillPath (sphere);

    // Domed face
    const auto faceR = knob.reduced (d * 0.075f);
    juce::ColourGradient face (colours::knobTop, faceR.getX() + faceR.getWidth() * 0.3f, faceR.getY() + faceR.getHeight() * 0.25f,
                               colours::knobBottom, faceR.getRight(), faceR.getBottom(), true);
    g.setGradientFill (face);
    g.fillEllipse (faceR);
    g.setColour (colours::shadow.withAlpha (0.25f));
    g.drawEllipse (faceR, 0.8f);

    if (hover)
    {
        g.setColour (colours::accent.withAlpha (0.28f));
        g.drawEllipse (knob.expanded (1.5f), 1.2f);
    }

    // Effect cards tint their mini knob with the effect's colour.
    const auto& props = slider.getProperties();
    const auto tint = props.contains ("tintColour") ? juce::Colour ((juce::uint32) (juce::int64) props["tintColour"]) : colours::accent;

    // Value bar: a 270-degree track around the knob and an arc from the minimum to the value.
    // It is drawn straight from the slider position in every repaint, with no animation or
    // highlight that switches on and off, so it grows and shrinks continuously with the hand.
    const auto arcAt = [&] (float radius, float from, float to)
    {
        juce::Path p;
        p.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                         startAngle + from * (endAngle - startAngle), startAngle + to * (endAngle - startAngle), true);
        return p;
    };
    const float barR = d * 0.5f + 4.0f;
    const float barW = juce::jmax (2.0f, d * 0.07f);
    const juce::PathStrokeType barStroke (barW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (colours::shadow.withAlpha (0.35f));
    g.strokePath (arcAt (barR, 0.0f, 1.0f), barStroke);
    if (pos > 0.0005f)
    {
        g.setColour (fxcolours::readable (tint));
        g.strokePath (arcAt (barR, 0.0f, pos), barStroke);
    }

    // Macro modulation: a thinner arc just outside, from the knob value to the value the effect
    // really gets (computed with the knob, so it moves in the same frame).
    if (slider.getProperties().contains ("mod"))
    {
        const float mod = juce::jlimit (0.0f, 1.0f, (float) slider.getProperties()["mod"]);
        if (std::abs (mod - pos) > 1.0e-4f)
        {
            g.setColour (tint.withAlpha (0.6f));
            g.strokePath (arcAt (barR + barW * 0.5f + 2.5f, juce::jmin (pos, mod), juce::jmax (pos, mod)),
                          juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
}

//==============================================================================
void CustomLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                              bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (5.0f, 6.0f);
    const float radius = r.getHeight() * 0.5f;

    if (b.getToggleState() || down) drawInset (g, r, radius);
    else                            drawExtruded (g, r, radius, highlighted);
}

void CustomLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat().reduced (6.0f, 4.0f);
    if (down) r = r.translated (0.0f, 0.6f);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (on ? colours::accent : (b.isEnabled() ? colours::text : colours::textFaint));
    g.drawFittedText (b.getButtonText(), r.toNearestInt(), juce::Justification::centred, 1, 0.9f);
}

juce::Font CustomLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (juce::jlimit (11.0f, 14.0f, (float) buttonHeight * 0.42f), Weight::Regular);
}

//==============================================================================
void CustomLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (5.0f, 5.0f);
    const bool open = box.isPopupActive();
    if (open) drawInset (g, r, 8.0f);
    else      drawExtruded (g, r, 8.0f, box.isMouseOver (true));

    // Accent underline under the text
    const auto txt = box.getText();
    const float tw = juce::jmin (r.getWidth() - 30.0f, juce::GlyphArrangement::getStringWidth (getComboBoxFont (box), txt));
    const float cx = r.getCentreX() - 6.0f;
    g.setColour (colours::accent.withAlpha (0.8f));
    g.fillRect (juce::Rectangle<float> (tw * 0.5f, 1.0f).withCentre ({ cx, r.getBottom() - 6.0f }));

    // Chevron
    const float ax = r.getRight() - 13.0f, ay = r.getCentreY();
    juce::Path arrow;
    arrow.startNewSubPath (ax - 3.5f, ay - 1.5f);
    arrow.lineTo (ax, ay + 2.0f);
    arrow.lineTo (ax + 3.5f, ay - 1.5f);
    g.setColour (open ? colours::accent : colours::textDim);
    g.strokePath (arrow, juce::PathStrokeType (1.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font CustomLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return font (juce::jlimit (11.5f, 14.0f, (float) box.getHeight() * 0.4f), Weight::Regular);
}

void CustomLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    // One line only (long names, like the reverb spaces, shrink a little and then end in "...").
    const auto f = getComboBoxFont (box);
    const int lineH = juce::roundToInt (f.getHeight()) + 3;
    label.setBounds (8, (box.getHeight() - lineH) / 2 - 1, box.getWidth() - 28, lineH);
    label.setFont (f);
    label.setMinimumHorizontalScale (0.72f);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, colours::text);
}

juce::PopupMenu::Options CustomLookAndFeel::menuOptionsFor (juce::Component& target)
{
    // No parent component: the menu opens as its own top-level window. Inside the editor it would be
    // clipped by the plug-in window and, on Windows, hidden behind the chamber's OpenGL surface (a native
    // child window that sits above every lightweight component).
    return juce::PopupMenu::Options().withTargetComponent (&target);
}

juce::PopupMenu::Options CustomLookAndFeel::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label)
{
    // Top-level window too (see menuOptionsFor).
    return LookAndFeel_V4::getOptionsForComboBoxPopupMenu (box, label)
               .withParentComponent (nullptr)
               .withStandardItemHeight (30);
}

void CustomLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    drawPopupMenuBackgroundWithOptions (g, w, h, juce::PopupMenu::Options());
}

void CustomLookAndFeel::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int w, int h, const juce::PopupMenu::Options&)
{
    // A clean card that fills the whole menu window: no outline, no shadow, nothing around it.
    // (The plug-in also asks the system for no window shadow: see getMenuWindowFlags.)
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    juce::Path card;
    card.addRoundedRectangle (r, 10.0f);
    g.setGradientFill (juce::ColourGradient (colours::raised, r.getTopLeft(), colours::faceLight, r.getBottomLeft(), false));
    g.fillPath (card);
}

void CustomLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                           bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                                           const juce::String& shortcutKeyText, const juce::Drawable* icon, const juce::Colour* textColour)
{
    juce::ignoreUnused (icon, textColour, shortcutKeyText);

    if (isSeparator)
    {
        g.setColour (colours::stroke);
        g.fillRect (area.reduced ((int) menuCardInset + 10, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }

    // Items span the whole menu width: keep the highlight inside the card's rim.
    auto r = area.toFloat().reduced (menuCardInset + 4.0f, 1.5f);
    if (isHighlighted && isActive)
    {
        g.setColour (colours::accent.withAlpha (0.14f));
        g.fillRoundedRectangle (r, 7.0f);
    }

    if (isTicked)
    {
        g.setColour (colours::accent);
        g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre ({ r.getX() + 10.0f, r.getCentreY() }));
    }

    g.setColour (! isActive ? colours::textFaint : (isHighlighted || isTicked ? colours::accent.interpolatedWith (colours::text, 0.3f) : colours::text));
    g.setFont (getPopupMenuFont());
    g.drawFittedText (text, r.withTrimmedLeft (20.0f).withTrimmedRight (hasSubMenu ? 18.0f : 8.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1);

    if (hasSubMenu)
    {
        const float ax = r.getRight() - 10.0f, ay = r.getCentreY();
        juce::Path arrow;
        arrow.startNewSubPath (ax - 2.0f, ay - 3.5f);
        arrow.lineTo (ax + 1.5f, ay);
        arrow.lineTo (ax - 2.0f, ay + 3.5f);
        g.strokePath (arrow, juce::PathStrokeType (1.2f));
    }
}

void CustomLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name)
{
    g.setColour (colours::textDim);
    drawSpacedText (g, name.toUpperCase(), area.toFloat().withTrimmedLeft (menuCardInset + 12.0f), titleFont (10.5f), 1.4f,
                    juce::Justification::centredLeft);
}

void CustomLookAndFeel::getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                                   int& idealWidth, int& idealHeight)
{
    if (isSeparator) { idealWidth = 50; idealHeight = 9; return; }
    idealHeight = standardMenuItemHeight > 0 ? standardMenuItemHeight : 30;
    idealWidth = (int) juce::GlyphArrangement::getStringWidth (getPopupMenuFont(), text) + 48;
}

juce::Font CustomLookAndFeel::getPopupMenuFont()          { return font (13.5f, Weight::Regular); }
juce::Font CustomLookAndFeel::getLabelFont (juce::Label& l) { return font (juce::jmin (14.0f, (float) l.getHeight() * 0.8f), Weight::Light); }
juce::Font CustomLookAndFeel::getAlertWindowTitleFont()   { return font (17.0f, Weight::Medium); }
juce::Font CustomLookAndFeel::getAlertWindowMessageFont() { return font (14.0f, Weight::Light); }
juce::Font CustomLookAndFeel::getAlertWindowFont()        { return font (13.5f, Weight::Regular); }

void CustomLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    auto r = juce::Rectangle<float> (0, 0, (float) width, (float) height);
    g.setColour (colours::faceLight);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (colours::stroke);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    g.setColour (colours::text);
    g.setFont (font (12.5f, Weight::Regular));
    g.drawFittedText (text, r.reduced (8, 4).toNearestInt(), juce::Justification::centredLeft, 3);
}

juce::Rectangle<int> CustomLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                          juce::Rectangle<int> parentArea)
{
    const int w = juce::jmin (320, (int) juce::GlyphArrangement::getStringWidth (font (12.5f, Weight::Regular), tipText) + 20);
    const int h = w >= 320 ? 46 : 26;
    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
        .constrainedWithin (parentArea);
}

//==============================================================================
void CustomLookAndFeel::drawBubble (juce::Graphics& g, juce::BubbleComponent&, const juce::Point<float>& tip,
                                    const juce::Rectangle<float>& body)
{
    const auto r = body.reduced (0.5f);
    juce::Path p;
    p.addRoundedRectangle (r, r.getHeight() * 0.5f);
    // Small pointer towards the knob
    const float cx = juce::jlimit (r.getX() + 8.0f, r.getRight() - 8.0f, tip.x);
    if (tip.y > r.getBottom())
        p.addTriangle (cx - 5.0f, r.getBottom() - 0.5f, cx + 5.0f, r.getBottom() - 0.5f, cx, juce::jmin (tip.y, r.getBottom() + 5.0f));
    else if (tip.y < r.getY())
        p.addTriangle (cx - 5.0f, r.getY() + 0.5f, cx + 5.0f, r.getY() + 0.5f, cx, juce::jmax (tip.y, r.getY() - 5.0f));

    g.setColour (colours::shadow.withAlpha (0.25f));
    g.fillPath (p, juce::AffineTransform::translation (0.0f, 2.0f));
    g.setGradientFill (juce::ColourGradient (colours::raised, r.getX(), r.getY(), colours::faceLight, r.getX(), r.getBottom(), false));
    g.fillPath (p);
    g.setColour (colours::accent.withAlpha (0.7f));
    g.strokePath (p, juce::PathStrokeType (1.0f));
}

juce::Font CustomLookAndFeel::getSliderPopupFont (juce::Slider&)
{
    return font (13.5f, Weight::Medium);
}

int CustomLookAndFeel::getSliderPopupPlacement (juce::Slider&)
{
    return juce::BubbleComponent::above;
}

} // namespace md::ui
