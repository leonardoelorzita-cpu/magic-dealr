#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace md::ui
{

/** Sits behind the controls of a panel and paints their Z2 / Z3 shadows and glows, so a shadow is never cut
    by its control's own bounds and always lies under every control (one light, one floor).

    It finds the controls itself: every visible TextButton (a key) and Knob among its siblings.
    A key that changes state (hover, pressed, latched) asks it to repaint around itself (see refreshKey). */
class ShadowLayer : public juce::Component
{
public:
    ShadowLayer();
    void paint (juce::Graphics&) override;

    /** Called by the look-and-feel when it paints a key in a new state: refreshes that key's shadow. */
    static void refreshKey (juce::Component& key);

    static constexpr const char* id = "md.shadowLayer";
};

} // namespace md::ui
