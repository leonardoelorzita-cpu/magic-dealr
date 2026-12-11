#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <array>

namespace md::ui
{

/** The main board of the instrument, seen through its smoked, frosted chassis and module plates.

    The editor lays the board out from the controls above it, so every part sits where it would on a real unit:
    a potentiometer under every knob (wiper to an analogue multiplexer, outer legs to the rails), a tact switch
    under every key (to a parallel-in shift register, the LEDs from a serial-in one), a pin header under every LCD
    window (to the LCD driver), the main display's flex cable to its connector, the MCU with its crystal, the
    audio codec and op-amp under PREVIEW, the regulator, standoffs under every module screw, and the MIDI lines
    to the port module. The board records its parts and paints them in board order: mask, copper, pads, parts, silk. */
class CircuitBoard
{
public:
    /** An IC package: leads per side (top, right, bottom, left), lead pitch, the body. */
    struct Package
    {
        juce::Rectangle<float> body;
        int leads[4] {};
        float pitch = 2.6f, leadLength = 2.6f;

        /** Tip of lead i on side s (0 top, 1 right, 2 bottom, 3 left), counted left to right / top to bottom. */
        juce::Point<float> lead (int side, int i) const;
    };

    explicit CircuitBoard (juce::Font silkFont) : font (std::move (silkFont)) {}

    // Packages (returned so traces can run to their leads).
    Package soic (juce::Point<float> centre, int pins, bool horizontal, const juce::String& marking, const juce::String& ref);
    Package tssop (juce::Point<float> centre, int pins, bool horizontal, const juce::String& marking, const juce::String& ref);
    Package qfp (juce::Point<float> centre, float bodySize, int leadsPerSide, const juce::String& marking, const juce::String& ref);
    Package sot223 (juce::Point<float> centre, const juce::String& marking, const juce::String& ref);

    // Parts under the controls.
    /** A 9 mm potentiometer under a knob: silk outline, mounting tabs, three legs in a row below it. Returns the legs. */
    std::array<juce::Point<float>, 3> pot (juce::Point<float> centre, float knobRadius, const juce::String& ref);
    /** A 6 mm tact switch under a key (four legs) and, if lit, its SMD LED and resistor. Returns the trace exit point. */
    juce::Point<float> tactSwitch (juce::Rectangle<float> keyBody, const juce::String& ref, bool led);
    /** A row of header pads (a display module's pins); returns the pad centres. */
    std::vector<juce::Point<float>> header (juce::Point<float> start, int pins, float pitch, bool horizontal, const juce::String& ref);
    /** The ribbon of the main display and its connector. */
    void flexCable (juce::Rectangle<float> cable, int conductors, const juce::String& ref);

    // Passives and small parts.
    void chipPassive (juce::Point<float> centre, bool horizontal, bool capacitor, const juce::String& ref = {});
    void electrolytic (juce::Point<float> centre, float diameter, const juce::String& ref);
    void crystal (juce::Point<float> centre, bool horizontal, const juce::String& ref);
    void diode (juce::Point<float> centre, bool horizontal);
    void standoff (juce::Point<float> centre, float diameter);
    void via (juce::Point<float> centre);
    void testPoint (juce::Point<float> centre, const juce::String& label);

    // Copper.
    /** A trace through the points, its corners cut at 45 degrees. */
    void trace (std::initializer_list<juce::Point<float>> points, float width = 1.1f);
    void trace (const std::vector<juce::Point<float>>& points, float width = 1.1f);
    /** Manhattan route: vertical from `from` to `channelY`, along it, then vertical into `to`. */
    void route (juce::Point<float> from, juce::Point<float> to, float channelY, float width = 1.1f);
    /** The same, but horizontal first: along from.y to `channelX`, down it, then horizontal into `to`. */
    void routeH (juce::Point<float> from, juce::Point<float> to, float channelX, float width = 1.1f);
    /** A ground pour (hatched copper under the mask) over an area. */
    void pour (juce::Rectangle<float> area);

    // Silkscreen.
    void silkText (const juce::String&, juce::Rectangle<float>, juce::Justification, float height = 6.0f);
    void silkRect (juce::Rectangle<float>, float corner = 0.0f);
    void silkLine (juce::Point<float> a, juce::Point<float> b);

    /** Paints the board into `area` (the whole board: mask, copper, pads, parts, silk). */
    void paint (juce::Graphics&, juce::Rectangle<float> area, juce::Colour mask, juce::Colour pads) const;

private:
    struct Body
    {
        juce::Path shape;
        enum class Kind { epoxy, metal, ceramic, resistor, electrolytic, ribbon, connector, led, tactSwitch } kind;
        juce::String marking;
        juce::Rectangle<float> markArea;
        float angle = 0.0f;
    };
    struct Text { juce::String text; juce::Rectangle<float> area; juce::Justification just; float height; juce::Colour colour; };

    juce::Font font;
    juce::Path pads, leads, holes, silk, pourArea;
    std::vector<juce::Path> traces;
    std::vector<float> traceWidths;
    std::vector<Body> bodies;
    std::vector<Text> texts;

    Package addPackage (Package, const juce::String& marking, const juce::String& ref, bool wideLeads);
    void addPadRect (juce::Rectangle<float>);
};

} // namespace md::ui
