#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Magic Dealr depth system: every value that decides how deep, how lit and how textured the instrument looks.

    One studio light from the upper left (-45 degrees): every shadow falls down and to the right, every highlight
    sits on top / left edges. The instrument is built on exactly five levels:

        Z-1  RECESSED   displays, LCD windows, keybed tray, selector wells, chord-key channel
        Z0   CHASSIS    the moulded housing (grain, outer bevel, big shadow on the desk behind it)
        Z1   MODULES    STYLE, STRUCTURE, VOICING ... raised panels screwed onto the chassis
        Z2   CONTROLS   knobs, keys, chord keys, piano keys, the small arrow keys of the selectors
        Z3   ACTIVE     pressed keys drop back to Z1 (small shadow + inner shadow); active parts glow in the accent

    All sizes are in logical pixels of the 1220 x 712 editor: the editor scales as a whole and the shadows are rendered
    at the physical pixel scale (melatonin_blur), so everything stays crisp on HiDPI screens. Tune by hand here. */
namespace md::ui::theme
{

//==============================================================================
// Light
constexpr float lightAngle = -0.785f;   // radians, 0 = 12 o'clock, clockwise: upper left
constexpr float shadowSkew = 0.30f;     // horizontal offset of every shadow per unit of vertical offset (falls down-right)

/** A CSS-like shadow: offset (y; x follows the light), blur radius, opacity, spread. */
struct Shadow
{
    float x, y;
    int blur;
    float alpha;
    int spread = 0;
};

constexpr Shadow drop (float y, int blur, float alpha, int spread = 0) { return { y * shadowSkew, y, blur, alpha, spread }; }

//==============================================================================
// The five levels
namespace z
{
    // Z-1  RECESSED: shadow of the upper wall falling inside + a lit lip on the lower edge + dark bevel around the cut.
    constexpr Shadow recessInner        = drop (3.0f, 8, 0.45f);
    constexpr float  recessLip          = 0.35f;   // 1 px white highlight on the lower inner edge
    constexpr float  recessBevel        = 2.0f;    // width of the dark outer bevel (px)
    constexpr float  recessBevelAlpha   = 0.30f;
    constexpr float  recessFloorDarken  = 0.22f;   // floor colour = surface.darker (this)

    // Z0  CHASSIS: inset in the window, big soft shadow on the desk, 1 px light top / 1 px dark bottom bevel.
    constexpr float  chassisInset       = 5.0f;
    constexpr float  chassisRadius      = 14.0f;
    constexpr Shadow chassisDrop        = drop (12.0f, 28, 0.70f);
    constexpr float  chassisBevelLight  = 0.55f;
    constexpr float  chassisBevelDark   = 0.45f;
    constexpr float  chassisGradient    = 0.05f;   // top lighter / bottom darker

    // Z1  MODULES: ambient + contact shadow, 2-4 % lighter at the top, 1 px top highlight, 1 px dark bottom line.
    constexpr Shadow moduleAmbient      = drop (10.0f, 24, 0.22f);
    constexpr Shadow moduleContact      = drop (2.0f, 3, 0.40f);
    constexpr float  moduleGradient     = 0.035f;
    constexpr float  moduleTopHighlight = 0.50f;
    constexpr float  moduleBottomLine   = 0.30f;
    constexpr float  moduleRadius       = 9.0f;

    // Z2  CONTROLS: ambient + contact.
    constexpr Shadow controlAmbient     = drop (8.0f, 14, 0.35f);
    constexpr Shadow controlContact     = drop (2.0f, 2, 0.55f);
    constexpr float  hoverLift          = 1.12f;   // hovered controls: shadow opacity x this

    // Z3  ACTIVE / PRESSED: the key drops to Z1 (shadow shrinks, inner shadow appears); active parts glow.
    constexpr Shadow pressedAmbient     = drop (3.0f, 6, 0.24f);
    constexpr Shadow pressedContact     = drop (1.0f, 2, 0.45f);
    constexpr Shadow pressedInner       = drop (2.0f, 4, 0.35f);
    // Keys standing in the keybed tray: a Z2 recipe scaled to the size of a piano key.
    constexpr Shadow keybedContact      = drop (1.5f, 2, 0.55f);
    constexpr Shadow keybedAmbient      = drop (3.0f, 5, 0.30f);
    constexpr Shadow blackKeyAmbient    = drop (4.0f, 5, 0.45f);
    // Chord keys in their channel.
    constexpr Shadow channelAmbient     = drop (5.0f, 9, 0.35f);

    constexpr int    glowBlur           = 15;
    constexpr float  glowAlpha          = 0.40f;
}

//==============================================================================
// Surfaces
namespace grain
{
    constexpr int   tileSize = 128;
    constexpr float chassis  = 0.035f;   // average noise opacity (2-4 %)
    constexpr float module   = 0.025f;
    constexpr float keycap   = 0.0f;     // moulded caps are smooth
}

namespace print
{
    constexpr float offset   = 0.5f;     // silkscreen: a lit copy 0.5 px down-right gives the ink its thickness
    constexpr float lift     = 0.30f;    // opacity of that copy (light surfaces); dark surfaces use a dark copy
}

namespace screw
{
    constexpr float diameter = 7.0f;
    constexpr float inset    = 9.0f;     // from a module corner
}

//==============================================================================
// Parts
namespace keycap
{
    constexpr float radius        = 5.0f;
    constexpr float chamferSide   = 2.2f;   // visible chamfer: left / right
    constexpr float chamferTop    = 1.6f;
    constexpr float chamferFront  = 4.2f;   // the front skirt seen from the slightly raised camera
    constexpr float travel        = 2.4f;   // how far the top face moves when bottomed out
    constexpr float faceGradient  = 0.07f;  // vertical gradient of the top face
    constexpr float sideDarken    = 0.20f;  // chamfer lit side
    constexpr float frontDarken   = 0.42f;  // chamfer front / shaded side
    constexpr float topHighlight  = 0.55f;
    constexpr float outline       = 0.35f;
}

namespace knob
{
    constexpr int   skirtLines     = 56;    // radial knurl lines, alternating light / dark
    constexpr float skirtLineLight = 0.20f;
    constexpr float skirtLineDark  = 0.38f;
    constexpr float bodyGradient   = 0.38f; // light upper-left -> dark lower-right
    constexpr float capRatio       = 0.64f; // cap diameter / knob diameter
    constexpr float capConic       = 0.30f; // brushed metal sheen on the cap
    constexpr float bevelRing      = 1.0f;  // ring between skirt and cap (px)
    constexpr float specular       = 0.42f; // blurred elliptical highlight, upper left
    constexpr float indicatorShadow= 0.45f;
    constexpr float scaleGap       = 3.0f;  // printed tick ring: gap from the skirt
    constexpr float scaleLength    = 4.5f;
}

namespace card
{
    // Magic Dealr's effect cartridges cast their own shadow inside an 8 px margin (they slide around the bay).
    constexpr Shadow ambient       = drop (3.5f, 6, 0.34f);
    constexpr Shadow contact       = drop (1.5f, 2, 0.50f);
    constexpr Shadow liftedAmbient = drop (5.0f, 8, 0.42f);
    constexpr Shadow liftedContact = drop (2.5f, 4, 0.30f);
}

namespace ring
{
    // The light ring around Magic Dealr's knobs: a groove moulded round the knob with a diffused light pipe in it.
    constexpr float gap        = 4.5f;    // from the knob's edge to the middle of the groove
    constexpr float width      = 3.4f;    // groove width (compact knobs: x 0.75)
    constexpr float segments   = 24.0f;   // light-pipe cells over the 270 degree travel (dividers between them)
    constexpr float unlit      = 0.10f;   // the pipe's own colour when dark
    constexpr float glowAlpha  = 0.55f;
    constexpr float modWidth   = 1.6f;    // the macro ring, just outside
    constexpr float modGap     = 3.2f;
}

namespace lcd
{
    constexpr float backlight   = 0.20f;  // centre brighter than the edges
    constexpr float pixelPitch  = 3.0f;
    constexpr float pixelGrid   = 0.05f;  // 1 px grid, 4-6 %
    constexpr float ghost       = 0.08f;  // unlit 7-segment segments
    constexpr float textGlow    = 0.30f;
    constexpr float reflection  = 0.08f;  // diagonal band on the cover glass (6-10 %)
    constexpr float gasket      = 1.6f;   // black gasket between the frame and the panel
    constexpr float wall        = 2.5f;   // sloped wall of a small display window
    constexpr float mainWall    = 6.0f;   // ... of the progression display
}

namespace acrylic
{
    constexpr float fill        = 0.36f;  // white over the blurred board (35-55 %)
    constexpr int   blur        = 2;      // blur of what is seen through it
    constexpr float edge        = 2.5f;   // thick bright edge
    constexpr float innerEdge   = 3.0f;   // second edge, inset, for the thickness
    constexpr float edgeAlpha   = 0.85f;
    constexpr float streak      = 0.16f;  // one diagonal specular streak
    constexpr float chamfer     = 7.0f;   // chamfered corners
}

namespace smoke
{
    // The chassis is moulded in smoked clear polycarbonate: the main board shows through it, a little darkened.
    // The module plates are frosted (bead-blasted, porous) translucent plastic: the parts under them read as soft
    // ghosts, and where a plate has no controls it is cut open onto the board (a window with the plate's wall).
    constexpr float chassisBlur   = 0.5f;   // the board is just under the chassis
    constexpr float chassisSmoke  = 0.30f;  // black in the moulding (smoked)
    constexpr float chassisTint   = 0.14f;  // the moulding's own colour over the board
    constexpr float chassisGloss  = 0.07f;  // the clear moulding's diagonal sheen
    constexpr float moduleBlur    = 3.0f;   // frosted: further away and scattered
    constexpr float moduleSmoke   = 0.0f;
    constexpr float moduleTint    = 0.78f;
    constexpr float pores         = 0.035f;  // the bead-blasted texture (fine dark/light speckle)
    constexpr float edgeGlow      = 0.18f;  // light piped along the moulded edges
    constexpr float windowRadius  = 6.0f;
    constexpr Shadow windowWall   = drop (2.0f, 4, 0.45f);   // the plate's wall shading the board in a window
}

namespace sticker
{
    constexpr float angle  = -0.035f;     // about -2 degrees
    constexpr Shadow shadow = drop (1.5f, 3, 0.35f);
}

//==============================================================================
/** The materials of the current edition (skin). Derived from the skin's own palette and accent. */
struct Materials
{
    juce::Colour desk;                          // behind the chassis (the window background)
    juce::Colour chassis, module;               // Z0, Z1
    juce::Colour print, printDim, printFaint;   // silkscreen
    juce::Colour glass, lcdInk, lcdDim, lcdFaint, lcdLine, lcdRibbon;   // displays
    bool positiveLcd = false;                   // dark ink on a light backlit panel (STN)
    juce::Colour knobSkirt, knobCap, knobInk;   // knurled skirt, machined cap, indicator
    juce::Colour keyCap, keyInk;                // keys and their print
    juce::Colour ivory, ebony;                  // keybed
    juce::Colour acrylic, pcb, pads, metal;     // port module
    juce::Colour paper, paperInk;               // stickers

    // From the accent (custom accents included).
    juce::Colour accent, led, activeCap, activeInk, lcdAccent, segment;
};

const Materials& materials();
void refresh (const juce::String& skinName, juce::Colour accent);

} // namespace md::ui::theme
