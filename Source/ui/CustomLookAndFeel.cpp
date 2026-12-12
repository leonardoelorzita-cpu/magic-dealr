#include "CustomLookAndFeel.h"
#include "DepthPainter.h"
#include "ShadowLayer.h"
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

        // The materials of this edition (chassis, modules, displays, controls), keyed on the accent.
        theme::refresh (s.name, accent);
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
    setColour (juce::ComboBox::textColourId, juce::Colours::transparentBlack);   // drawn on the display by drawComboBox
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
// Rotary controls (Z2): the knurled knob with a machined, brushed cap and a painted indicator, sitting in a
// light ring. Magic Dealr's knobs show their value as light, not print: the ring is a recessed light pipe around
// the knob (Z-1 groove) lit from the minimum to the value, continuously, in the effect's colour (or the accent).
// The macro ring is a second, thinner light pipe just outside it: from the knob's value to what the effect really gets.
// The slider property "main" puts the indicator in the accent colour.
void CustomLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                          float startAngle, float endAngle, juce::Slider& slider)
{
    const auto& m = theme::materials();
    const float d = (float) juce::jmin (w, h) - knobMargin;   // room for the light ring around the knob
    const auto centre = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const auto& props = slider.getProperties();
    const bool main = (bool) props["main"];
    const auto tint = props.contains ("tintColour") ? juce::Colour ((juce::uint32) (juce::int64) props["tintColour"]) : m.accent;

    DepthPainter::drawLightRing (g, centre, d * 0.5f + theme::ring::gap, startAngle, endAngle, pos, tint,
                                 props.contains ("mod") ? juce::jlimit (0.0f, 1.0f, (float) props["mod"]) : -1.0f,
                                 d < 40.0f);
    DepthPainter::drawKnob (g, centre, d, angle, DepthPainter::KnobStyle::continuous, main);
}

//==============================================================================
// Keys (Z2): moulded keycaps with a visible chamfer. Pressed = bottomed out (drops to Z1, inner shadow);
// latching keys stay half-way down while on, turn the accent colour and glow (Z3). Their shadows are painted
// by the ShadowLayer behind the controls, so they are never cut by the key's own bounds.
namespace
{
    bool hasLed (const juce::Button& b)    { return b.getClickingTogglesState() || (bool) b.getProperties()["led"]; }
    bool isPrimary (const juce::Button& b) { return (bool) b.getProperties()["primary"]; }
}

bool CustomLookAndFeel::keyIsActive (const juce::Button& b)
{
    return b.isEnabled() && b.getToggleState() && hasLed (b);
}

float CustomLookAndFeel::keyTravel (const juce::Button& b)
{
    if (b.isDown() && b.isEnabled()) return 1.0f;
    return keyIsActive (b) ? 0.5f : 0.0f;
}

void CustomLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool)
{
    const auto& m = theme::materials();
    const auto body = DepthPainter::keycapBody (b.getLocalBounds().toFloat());
    const bool active = keyIsActive (b);
    const float travel = keyTravel (b);
    DepthPainter::drawKeycap (g, body, theme::keycap::radius,
                              { active || isPrimary (b) ? m.activeCap : m.keyCap, travel, highlighted, b.isEnabled() });

    if (hasLed (b))
    {
        const auto face = DepthPainter::keycapFace (body, travel);
        DepthPainter::drawLED (g, { face.getX() + 8.0f, face.getCentreY() }, 5.0f, active ? juce::Colours::white.interpolatedWith (m.led, 0.35f) : m.led,
                               active ? 1.0f : 0.0f);
    }

    // Tell the shadow layer when the key's depth changed (hover, pressed, latched, enabled).
    const int state = (int) (travel * 2.0f) + (highlighted ? 4 : 0) + (active ? 8 : 0) + (b.isEnabled() ? 16 : 0);
    if ((int) b.getProperties().getWithDefault ("zState", -1) != state)
    {
        b.getProperties().set ("zState", state);
        ShadowLayer::refreshKey (b);
    }
}

void CustomLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto& m = theme::materials();
    const auto face = DepthPainter::keycapFace (DepthPainter::keycapBody (b.getLocalBounds().toFloat()), keyTravel (b));
    auto r = face.reduced (3.0f, 0.0f);
    if (hasLed (b)) r = r.withTrimmedLeft (11.0f);

    const auto ink = keyIsActive (b) || isPrimary (b) ? m.activeInk : m.keyInk;
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.isEnabled() ? ink : ink.withAlpha (0.35f));
    g.drawFittedText (b.getButtonText(), r.toNearestInt(), juce::Justification::centred, 1, 0.85f);
}

juce::Font CustomLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return font (juce::jlimit (11.0f, 13.5f, (float) buttonHeight * 0.37f), Weight::Medium);
}

//==============================================================================
// Selectors: a Z-1 well holding a small LCD with the value and a small Z2 key with the arrow.
juce::Rectangle<float> CustomLookAndFeel::comboWell (int w, int h)
{
    return juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (3.0f, 3.5f);
}

void CustomLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto& m = theme::materials();
    const auto well = comboWell (w, h);
    const bool open = box.isPopupActive();
    const bool hover = box.isMouseOver (true);
    DepthPainter::drawRecessed (g, well, 6.0f, m.module.darker (theme::z::recessFloorDarken));

    auto inner = well.reduced (2.5f);
    const float keyW = juce::jmin (24.0f, inner.getHeight() + 2.0f);
    auto keyArea = inner.removeFromRight (keyW);
    inner.removeFromRight (2.5f);

    // The display. Long names (the reverb spaces) shrink a little, then end in "...".
    const auto panel = DepthPainter::drawLCD (g, inner, 4.0f);
    if (hover || open)
    {
        g.setColour ((m.positiveLcd ? juce::Colours::white : m.lcdInk).withAlpha (open ? 0.10f : 0.05f));
        g.fillRoundedRectangle (panel, 3.0f);
    }
    auto txt = box.getText();
    if (txt.isEmpty()) txt = box.getTextWhenNothingSelected();
    DepthPainter::drawLCDText (g, txt, panel.reduced (4.0f, 0.0f), getComboBoxFont (box), open ? m.lcdAccent : m.lcdInk,
                               juce::Justification::centred, 0.72f);
    DepthPainter::drawLCDGlass (g, panel, 3.0f);

    // The arrow key, standing in the well (its shadow falls on the well floor).
    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (DepthPainter::rounded (well, 6.0f));
        const auto body = keyArea.withTrimmedBottom (0.5f);
        const float travel = open ? 1.0f : 0.0f;
        DepthPainter::drawShadow (g, DepthPainter::rounded (body, 3.5f), open ? DepthPainter::Level::pressed : DepthPainter::Level::control, 0.8f);
        DepthPainter::drawKeycap (g, body, 3.5f, { m.keyCap, travel, hover, box.isEnabled() });
        const auto face = DepthPainter::keycapFace (body, travel);
        const float ax = face.getCentreX(), ay = face.getCentreY() + 0.5f;
        juce::Path arrow;
        arrow.addTriangle (ax - 3.4f, ay - 2.0f, ax + 3.4f, ay - 2.0f, ax, ay + 2.2f);
        g.setColour (open ? m.accent : m.keyInk);
        g.fillPath (arrow);
    }
}

juce::Font CustomLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return font (juce::jlimit (11.0f, 13.0f, (float) box.getHeight() * 0.36f), Weight::Medium);
}

void CustomLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    // The value is drawn on the display (drawComboBox): the label stays for editing and accessibility only.
    const auto f = getComboBoxFont (box);
    const int lineH = juce::roundToInt (f.getHeight()) + 3;
    label.setBounds (8, (box.getHeight() - lineH) / 2 - 1, box.getWidth() - 36, lineH);
    label.setFont (f);
    label.setMinimumHorizontalScale (0.72f);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, juce::Colours::transparentBlack);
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
    // Menus come up on a display: black gasket, backlit panel. Nothing around it.
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 7.0f);
    DepthPainter::drawLCDPanel (g, r.reduced (2.0f), 5.5f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawRoundedRectangle (r.reduced (0.5f), 7.0f, 1.0f);
}

void CustomLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                           bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                                           const juce::String& shortcutKeyText, const juce::Drawable* icon, const juce::Colour* textColour)
{
    juce::ignoreUnused (icon, textColour, shortcutKeyText);
    const auto& m = theme::materials();

    if (isSeparator)
    {
        g.setColour (m.lcdFaint);
        g.fillRect (area.reduced ((int) menuCardInset + 10, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }

    // The selection is drawn the way a display does it: an inverted bar inside the panel.
    auto r = area.toFloat().reduced (menuCardInset + 5.0f, 1.5f);
    const bool inverted = isHighlighted && isActive;
    if (inverted)
    {
        g.setColour (m.positiveLcd ? m.lcdInk : m.lcdInk.withAlpha (0.92f));
        g.fillRoundedRectangle (r, 3.0f);
    }

    const auto ink = inverted ? m.glass : (! isActive ? m.lcdFaint.brighter (0.3f) : (isTicked ? m.lcdAccent : m.lcdInk));
    if (isTicked)
    {
        g.setColour (inverted ? m.glass : m.lcdAccent);
        g.fillRect (juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ r.getX() + 10.0f, r.getCentreY() }));
    }

    g.setColour (ink);
    g.setFont (getPopupMenuFont());
    g.drawFittedText (text, r.withTrimmedLeft (20.0f).withTrimmedRight (hasSubMenu ? 18.0f : 8.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1);

    if (hasSubMenu)
    {
        const float ax = r.getRight() - 10.0f, ay = r.getCentreY();
        juce::Path arrow;
        arrow.addTriangle (ax - 1.8f, ay - 3.2f, ax - 1.8f, ay + 3.2f, ax + 1.8f, ay);
        g.fillPath (arrow);
    }
}

void CustomLookAndFeel::drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name)
{
    g.setColour (theme::materials().lcdDim);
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
    // A small printed help card, the same paper-white for every edition.
    auto r = juce::Rectangle<float> (0, 0, (float) width, (float) height);
    g.setColour (juce::Colour (0xfff3f1ea));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colour (0xff2a2a2f).withAlpha (0.55f));
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (juce::Colour (0xff2a2a2f));
    g.setFont (font (12.5f, Weight::Regular));
    g.drawFittedText (text, r.reduced (8, 4).toNearestInt(), juce::Justification::centredLeft, 3);
}

void CustomLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging)
{
    // Moulded grip ridges in the corner of the housing.
    const auto& m = theme::materials();
    for (int i = 1; i <= 3; ++i)
    {
        const float o = (float) i * 4.0f;
        g.setColour (juce::Colours::black.withAlpha (isMouseOver || isMouseDragging ? 0.6f : 0.4f));
        g.drawLine ((float) w - o, (float) h - 2.0f, (float) w - 2.0f, (float) h - o, 1.2f);
        g.setColour ((isMouseDragging ? m.accent : juce::Colours::white).withAlpha (isMouseDragging ? 0.8f : 0.3f));
        g.drawLine ((float) w - o + 1.0f, (float) h - 2.0f, (float) w - 2.0f, (float) h - o + 1.0f, 0.8f);
    }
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
    // Value readout while turning: a small display tag pointing at the knob.
    const auto& m = theme::materials();
    const auto r = body.reduced (0.5f);
    juce::Path p;
    p.addRoundedRectangle (r, 4.0f);
    const float cx = juce::jlimit (r.getX() + 8.0f, r.getRight() - 8.0f, tip.x);
    if (tip.y > r.getBottom())
        p.addTriangle (cx - 5.0f, r.getBottom() - 0.5f, cx + 5.0f, r.getBottom() - 0.5f, cx, juce::jmin (tip.y, r.getBottom() + 5.0f));
    else if (tip.y < r.getY())
        p.addTriangle (cx - 5.0f, r.getY() + 0.5f, cx + 5.0f, r.getY() + 0.5f, cx, juce::jmax (tip.y, r.getY() - 5.0f));

    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.fillPath (p, juce::AffineTransform::translation (0.0f, 2.0f));
    g.setColour (juce::Colours::black);
    g.fillPath (p);
    juce::ignoreUnused (m);
    DepthPainter::drawLCDPanel (g, r.reduced (1.5f), 3.0f);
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
