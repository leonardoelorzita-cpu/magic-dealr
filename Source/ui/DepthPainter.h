#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

namespace md::ui
{

/** Paints the parts of the instrument on the five depth levels of Theme.h.

    Shadows (drop, inner, glow) are melatonin_blur shadows kept in a small cache keyed by shape and level, so
    a control that repaints (a knob turning, a key going down) re-uses its blurred shadow instead of blurring again. */
/** Keeps DepthPainter's caches (blurred shadows, knob caps, tiles) alive while it exists. CustomLookAndFeel holds
    one, so the caches live exactly as long as an editor is open and are released on the message thread when the
    last editor closes. Nothing is cached while no scope exists: everything is then drawn directly.

    They must never be process-wide statics: on Windows the images are Direct2D (GPU) bitmaps, and releasing them
    from a static destructor while the host unloads the plug-in, after JUCE has shut down, hangs the host
    (FL Studio froze when the plug-in was removed from a channel or a mixer slot). */
class DepthCacheScope
{
public:
    DepthCacheScope();
    ~DepthCacheScope();

private:
    struct Holder;
    std::unique_ptr<Holder> holder;
    JUCE_DECLARE_NON_COPYABLE (DepthCacheScope)
};

struct DepthPainter
{
    enum class Level { recessed = -1, chassis = 0, module = 1, control = 2, pressed = 3 };

    //==========================================================================
    // Shadows
    static void drawShadow (juce::Graphics&, const juce::Path& shape, Level level, float opacity = 1.0f);
    static void drawShadow (juce::Graphics&, const juce::Path& shape, std::initializer_list<theme::Shadow> layers, float opacity = 1.0f);
    static void drawInnerShadow (juce::Graphics&, const juce::Path& shape, theme::Shadow, juce::Colour colour = juce::Colours::black);
    static void drawGlow (juce::Graphics&, const juce::Path& shape, juce::Colour colour, float strength = 1.0f);

    //==========================================================================
    // Levels
    /** What a translucent moulding shows through it: an image of what lies beneath (already blurred), drawn at
        1 / scale, darkened by the smoke in the plastic and veiled by the plastic's own colour. */
    struct SeeThrough
    {
        const juce::Image* below = nullptr;
        float scale = 1.0f;
        float smoke = 0.0f, tint = 1.0f, gloss = 0.0f;
    };
    /** Z0: the desk, then the chassis inset in it (grain, outer bevel, shadow). */
    static void drawChassis (juce::Graphics&, juce::Rectangle<float> window, const SeeThrough* = nullptr);
    /** Z1 (or Z2) raised slab: shadows, top-lit gradient, grain, top highlight, dark bottom line. */
    static void drawRaised (juce::Graphics&, juce::Rectangle<float>, float radius, Level, juce::Colour surface, bool shadow = true,
                            const SeeThrough* = nullptr);
    /** A window cut in a translucent module plate onto the chassis and the board: the board seen through the
        chassis, the plate's wall shading it from the top left, the cut edge lit at the bottom right. */
    static void drawWindow (juce::Graphics&, juce::Rectangle<float>, float radius, const SeeThrough& chassisView);
    /** Fills a shape with a translucent moulding (see SeeThrough); the gradient runs top to bottom. */
    static void fillTranslucent (juce::Graphics&, const juce::Path&, juce::Rectangle<float> r, juce::Colour top, juce::Colour bottom, const SeeThrough&);
    /** Z-1 cut-out: dark bevel around it, floor, inner shadow from the upper wall, lit lower lip. */
    static void drawRecessed (juce::Graphics&, juce::Rectangle<float>, float radius, juce::Colour floor);
    static void applyGrain (juce::Graphics&, const juce::Path& area, float amount);

    //==========================================================================
    // Displays (Z-1 with glass). drawLCD draws the frame, gasket and the backlit panel and returns the panel;
    // draw the content, then drawLCDGlass over it.
    static juce::Rectangle<float> drawLCD (juce::Graphics&, juce::Rectangle<float> window, float radius, float wall = theme::lcd::wall);
    static void drawLCDPanel (juce::Graphics&, juce::Rectangle<float> panel, float radius);
    static void drawLCDGlass (juce::Graphics&, juce::Rectangle<float> panel, float radius);
    static void drawLCDText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, const juce::Font&, juce::Colour,
                             juce::Justification, float minimumScale = 0.8f);
    static void drawSevenSegment (juce::Graphics&, const juce::String& digits, juce::Rectangle<float> area, juce::Colour on);

    //==========================================================================
    // Parts
    struct Key
    {
        juce::Colour cap;
        float travel = 0.0f;      // 0 = at rest (Z2), 1 = bottomed out (Z1)
        bool hover = false, enabled = true;
    };
    /** The key's footprint inside a component's bounds (also used for its shadow). */
    static juce::Rectangle<float> keycapBody (juce::Rectangle<float> componentBounds);
    /** Where the top face sits for a given travel (print, LEDs). */
    static juce::Rectangle<float> keycapFace (juce::Rectangle<float> body, float travel);
    static void drawKeycap (juce::Graphics&, juce::Rectangle<float> body, float radius, const Key&);

    enum class KnobStyle { continuous, selector };
    static void drawKnob (juce::Graphics&, juce::Point<float> centre, float diameter, float angle, KnobStyle, bool main);
    /** Magic Dealr's value ring: a recessed light pipe (Z-1 groove) around a knob, lit from the minimum to `value`
        (continuous, the end segment partly lit) in `colour`. `mod` >= 0 adds the macro ring: a thinner pipe just outside,
        lit between the value and `mod`. Compact = the small knobs of the effect cards. */
    static void drawLightRing (juce::Graphics&, juce::Point<float> centre, float radius, float start, float end, float value,
                               juce::Colour colour, float mod, bool compact);
    static void drawKnobScale (juce::Graphics&, juce::Point<float> centre, float knobRadius, float start, float end, int ticks, bool dots,
                               const juce::String& minText, const juce::String& maxText, const juce::Font&);

    static void drawScrew (juce::Graphics&, juce::Point<float> centre, float diameter, float rotation);
    static void drawLED (juce::Graphics&, juce::Point<float> centre, float diameter, juce::Colour, float level);
    /** Silkscreen print: the ink with a lit copy 0.5 px down-right (the thickness of the ink). */
    static void drawPrint (juce::Graphics&, const juce::String&, juce::Rectangle<float>, const juce::Font&, juce::Colour ink,
                           juce::Justification, float letterSpacing = 0.0f);
    /** A paper sticker, rotated a little, with its own shadow. printOn draws on it (in the sticker's own space). */
    static void drawSticker (juce::Graphics&, juce::Rectangle<float>, float angle,
                             const std::function<void (juce::Graphics&, juce::Rectangle<float>)>& printOn);
    /** Clear acrylic over a blurred copy of what is beneath it (blurredBelow covers `area`). */
    static void drawAcrylic (juce::Graphics&, juce::Rectangle<float> area, float chamfer, const juce::Image& blurredBelow);

    static juce::Path rounded (juce::Rectangle<float>, float radius);
    static juce::Path chamfered (juce::Rectangle<float>, float chamfer);
};

/** Inside a display every md::ui::colours entry temporarily reads as the display's own palette,
    so the viewer, menus and the swap panel draw on the glass with the same code. */
class ScopedDisplayColours
{
public:
    ScopedDisplayColours();
    ~ScopedDisplayColours();
private:
    std::vector<juce::Colour> saved;
};

} // namespace md::ui
