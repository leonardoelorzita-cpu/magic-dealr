#include "FxColours.h"
#include "CustomLookAndFeel.h"
#include <cmath>

namespace md::ui::fxcolours
{

namespace
{
    struct Entry { const char* name; juce::uint32 glow, ink; };

    // One hue per effect, spread around the colour wheel (~36 degrees apart) so no two cards read
    // alike. "glow" is the luminous tone (dark skins and the Matter Chamber), "ink" the deep tone
    // that keeps the same hue readable on the light skin. The reasons behind each colour are in
    // the README (Colours of the effects); tools/palette_check.py verifies contrast and distance.
    const std::array<Entry, numModules> table { {
        { "bounces",    0xffdaff41, 0xff505400 },   // lime: elastic, bouncy energy, the hue of a tennis ball
        { "breaker",    0xffff4d4f, 0xffa11600 },   // signal red: the cut, the gate, a sudden stop
        { "pitch",      0xffff54bb, 0xffa1004d },   // magenta: the hue that is not in the spectrum, a shifted spectrum
        { "saturation", 0xffff9835, 0xff8a3800 },   // incandescent orange: a glowing valve filament, heat
        { "tape",       0xffffd743, 0xff704900 },   // aged gold: oxide on a reel, vintage warmth
        { "enhancer",   0xff4fff9b, 0xff005c30 },   // mint: clarity, freshness, presence that cuts through
        { "sparkless",  0xff86fffd, 0xff005958 },   // ice aqua: crystals, glitter, very high and very fine
        { "delay",      0xff4db8ff, 0xff00538a },   // azure: distance, echoes travelling through air
        { "reverb",     0xff6073ff, 0xff001eff },   // indigo: depth of a large, dark space
        { "wider",      0xffc36bff, 0xff7400cc },   // violet: the widest colour of the visible range, the edges
    } };

    bool lightSkin() { return colours::face.getPerceivedBrightness() > 0.5f; }

    float luminance (juce::Colour c)   // WCAG relative luminance
    {
        auto lin = [] (float v) { return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * lin (c.getFloatRed()) + 0.7152f * lin (c.getFloatGreen()) + 0.0722f * lin (c.getFloatBlue());
    }

    float contrast (juce::Colour a, juce::Colour b)
    {
        const float la = luminance (a), lb = luminance (b);
        return (juce::jmax (la, lb) + 0.05f) / (juce::jmin (la, lb) + 0.05f);
    }
}

juce::Colour glow (ModuleId id)   { return juce::Colour (table[(size_t) juce::jlimit (0, numModules - 1, (int) id)].glow); }
juce::Colour ink (ModuleId id)    { return juce::Colour (table[(size_t) juce::jlimit (0, numModules - 1, (int) id)].ink); }
juce::Colour forSkin (ModuleId id)
{
    // The skin's tone, eased towards white (dark skins) or black (light skins) only as far as needed
    // for 3:1 on the card surface (a gradient from faceLight to face). Same rule as tools/palette_check.py.
    const bool light = lightSkin();
    const auto base = light ? ink (id) : glow (id);
    const auto target = light ? juce::Colours::black : juce::Colours::white;
    for (int step = 0; step <= 20; ++step)
    {
        const auto c = base.interpolatedWith (target, (float) step * 0.05f);
        if (juce::jmin (contrast (c, colours::face), contrast (c, colours::faceLight)) >= 3.0f) return c;
    }
    return target;
}
bool isLightSkin()                 { return lightSkin(); }

juce::Colour readable (juce::Colour c)
{
    // Any colour, eased towards black (light skins) or white (dark skins) until it reads at 3:1 on the cards.
    const auto target = lightSkin() ? juce::Colours::black : juce::Colours::white;
    for (int step = 0; step <= 20; ++step)
    {
        const auto e = c.interpolatedWith (target, (float) step * 0.05f);
        if (juce::jmin (contrast (e, colours::face), contrast (e, colours::faceLight)) >= 3.0f) return e;
    }
    return target;
}

juce::Colour dormant (ModuleId id)
{
    // Off: a whisper of the hue, pulled towards the card's own hairline so it never shouts.
    const auto c = forSkin (id);
    return c.withMultipliedSaturation (0.55f).interpolatedWith (colours::stroke, 0.45f);
}

} // namespace md::ui::fxcolours
