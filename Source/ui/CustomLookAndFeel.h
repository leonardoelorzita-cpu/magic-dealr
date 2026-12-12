#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>
#include "DepthPainter.h"

namespace md::ui
{

/** A complete colour palette. Every colour drawn by the UI comes from the active skin. */
struct Skin
{
    juce::String name;
    juce::Colour background, face, faceLight, raised, stroke, strokeDark,
                 text, textDim, textFaint, accent, accentSoft,
                 shadow, highlight, insetTop, insetBottom,
                 knobTop, knobBottom, knobDot,
                 keyWhite, keyBlackTop, keyBlackBottom,
                 ribbon, ribbonFade;
};

/** The active skin's colours (message thread only). Updated by skins::apply(). */
namespace colours
{
    inline juce::Colour background, face, faceLight, raised, stroke, strokeDark,
                        text, textDim, textFaint, accent, accentSoft,
                        shadow, highlight, insetTop, insetBottom,
                        knobTop, knobBottom, knobDot,
                        keyWhite, keyBlackTop, keyBlackBottom,
                        ribbon, ribbonFade;
}

/** Skin selection, shared by every Magic Dealr instance and saved in the user settings file
    (w Dealr/Magic Dealr/Magic Dealr.settings). */
namespace skins
{
    const std::vector<Skin>& all();
    int current();
    void apply (int index);              // sets colours::*, saves, and notifies listeners
    void loadSaved();                    // applies the saved skin (default: Graphite Violet)

    /** Custom accent colour over any skin (transparent = the skin's own); saved with the skin. */
    const std::vector<std::pair<juce::String, juce::Colour>>& accentChoices();
    juce::Colour customAccent();
    void setCustomAccent (juce::Colour colour);

    /** Small UI preferences kept in the same settings file (e.g. the voice-leading view). */
    bool uiFlag (const juce::String& key, bool fallback);
    void setUiFlag (const juce::String& key, bool value);
    juce::ChangeBroadcaster& changes();
}

/** "w Dealr" hardware look: every control is a manufactured part drawn by DepthPainter on the five depth levels
    of Theme.h (knob families, moulded keys with LEDs, display windows, menus on the display glass). */
class CustomLookAndFeel : public juce::LookAndFeel_V4
{
public:
    enum class Weight { Light, Regular, Medium };

    CustomLookAndFeel();

    /** Re-reads colours:: into the JUCE colour IDs (call after a skin change). */
    void refreshColours();

    juce::Font font (float height, Weight weight = Weight::Light) const;
    juce::Font titleFont (float height) const;   // spaced uppercase section titles

    static void drawInset (juce::Graphics& g, juce::Rectangle<float> r, float radius);
    static void drawExtruded (juce::Graphics& g, juce::Rectangle<float> r, float radius, bool highlighted);
    static void drawSpacedText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                                const juce::Font& f, float spacing, juce::Justification just);

    // Sliders (knobs)
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    // Pill buttons
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    /** Key depth: 0 = at rest (Z2), 0.5 = latched, 1 = bottomed out. Active = latched on (accent cap + glow). */
    static float keyTravel (const juce::Button&);
    static bool keyIsActive (const juce::Button&);
    /** Space around a knob for its printed scale (slider size - knob diameter). */
    static constexpr float knobMargin = 24.0f;
    /** The recessed well a selector sits in, inside its bounds. */
    static juce::Rectangle<float> comboWell (int w, int h);

    // Combo boxes & menus
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int w, int h, const juce::PopupMenu::Options&) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon, const juce::Colour* textColour) override;
    void drawPopupMenuSectionHeader (juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardMenuItemHeight,
                                    int& idealWidth, int& idealHeight) override;
    juce::Font getPopupMenuFont() override;
    static constexpr float menuCardInset = 0.0f;   // the popup card fills its window (no outline / shadow around it)
    int getMenuWindowFlags() override { return 0; } // no native window shadow around menus
    int getPopupMenuBorderSize() override { return 8; }
    int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override { return 8; }

    /** Menu options that keep popups inside the plug-in window (consistent look & scale in hosts). */
    static juce::PopupMenu::Options menuOptionsFor (juce::Component& target);

    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getAlertWindowTitleFont() override;
    juce::Font getAlertWindowMessageFont() override;
    juce::Font getAlertWindowFont() override;

    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;

    // Knob value readout while turning (slider popup bubble)
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip, const juce::Rectangle<float>& body) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;
    int getSliderPopupPlacement (juce::Slider&) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override;

private:
    DepthCacheScope depthCaches;   // the painter's caches live while this look (the editor) does
    juce::Typeface::Ptr light, regular, medium;
};

} // namespace md::ui
