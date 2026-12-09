#pragma once

#include <juce_graphics/juce_graphics.h>
#include "../dsp/Modules.h"

/** The representative colour of each effect: its card border, light and label, its tag in the panel,
    and the colour it injects into the Matter Chamber. */
namespace md::ui::fxcolours
{

/** Luminous tone: dark skins and the chamber (always on black). */
juce::Colour glow (ModuleId id);
/** Deep tone of the same hue, readable on the light skin. */
juce::Colour ink (ModuleId id);
/** The tone that reads on the active skin. */
juce::Colour forSkin (ModuleId id);
/** A colour (the accent, for instance) eased only as far as needed to read at 3:1 on the cards. */
juce::Colour readable (juce::Colour c);
/** Very faint, desaturated tone for a card that is off. */
juce::Colour dormant (ModuleId id);
bool isLightSkin();

} // namespace md::ui::fxcolours
