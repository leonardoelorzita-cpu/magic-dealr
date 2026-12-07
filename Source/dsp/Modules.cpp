#include "Modules.h"

namespace md
{

const std::array<ModuleInfo, numModules>& moduleTable()
{
    static const std::array<ModuleInfo, numModules> table { {
        { ModuleId::rebotes,    "rbt", "rebotes",    "catches pieces of the sound and bounces them in time",          Group::movement, 5 },
        { ModuleId::breaker,    "brk", "breaker",    "rhythmic time, volume and pan lanes synced to the beat",        Group::movement, 5 },
        { ModuleId::pitch,      "pit", "pitch",      "real-time transposition, octaver and glide",                    Group::movement, 4 },
        { ModuleId::saturation, "sat", "saturation", "harmonics and warmth, from a touch to full distortion",         Group::color,    2 },
        { ModuleId::tape,       "tap", "tape+noise", "wow, flutter, tape softness and hiss that follows the signal",  Group::color,    2 },
        { ModuleId::enhancer,   "enh", "enhancer",   "body, clarity, presence and air",                               Group::color,    2 },
        { ModuleId::sparkless,  "spk", "sparkless",  "granular engine: new textures, clouds and atmospheres",         Group::space,    3 },
        { ModuleId::delay,      "dly", "delay",      "tempo-synced echoes with character modes",                      Group::space,    3 },
        { ModuleId::reverb,     "rev", "reverb",     "8-line FDN reverb: room, plate, hall and cloud",                Group::space,    3 },
        { ModuleId::wider,      "wid", "wider",      "mono-safe width with the low end anchored to the centre",       Group::output,   2 },
    } };
    return table;
}

const ModuleInfo& info (ModuleId id)
{
    return moduleTable()[(size_t) juce::jlimit (0, numModules - 1, (int) id)];
}

const char* groupName (Group g)
{
    switch (g)
    {
        case Group::movement: return "movement";
        case Group::color:    return "color";
        case Group::space:    return "space";
        case Group::output:   return "output";
    }
    return "";
}

std::array<int, numModules> defaultOrder()
{
    std::array<int, numModules> o {};
    for (int i = 0; i < numModules; ++i) o[(size_t) i] = i;
    return o;
}

bool isValidOrder (const std::array<int, numModules>& order)
{
    std::array<bool, numModules> seen {};
    for (auto id : order)
    {
        if (id < 0 || id >= numModules || seen[(size_t) id]) return false;
        seen[(size_t) id] = true;
    }
    return true;
}

juce::String orderToString (const std::array<int, numModules>& order)
{
    juce::StringArray parts;
    for (auto id : order) parts.add (juce::String (id));
    return parts.joinIntoString (",");
}

std::array<int, numModules> orderFromString (const juce::String& text)
{
    auto parts = juce::StringArray::fromTokens (text, ",", {});
    parts.trim();
    parts.removeEmptyStrings();
    if (parts.size() != numModules) return defaultOrder();

    std::array<int, numModules> o {};
    for (int i = 0; i < numModules; ++i)
    {
        if (! parts[i].containsOnly ("0123456789")) return defaultOrder();
        o[(size_t) i] = parts[i].getIntValue();
    }
    return isValidOrder (o) ? o : defaultOrder();
}

juce::uint64 packOrder (const std::array<int, numModules>& order)
{
    juce::uint64 packed = 0;
    for (int i = 0; i < numModules; ++i)
        packed |= ((juce::uint64) (order[(size_t) i] & 0xF)) << (4 * i);
    return packed;
}

std::array<int, numModules> unpackOrder (juce::uint64 packed)
{
    std::array<int, numModules> o {};
    for (int i = 0; i < numModules; ++i)
        o[(size_t) i] = (int) ((packed >> (4 * i)) & 0xF);
    return o;
}

std::array<int, numModules> moveInOrder (std::array<int, numModules> order, int from, int to)
{
    from = juce::jlimit (0, numModules - 1, from);
    to = juce::jlimit (0, numModules - 1, to);
    if (from == to) return order;

    const int moving = order[(size_t) from];
    if (from < to)
        for (int i = from; i < to; ++i) order[(size_t) i] = order[(size_t) i + 1];
    else
        for (int i = from; i > to; --i) order[(size_t) i] = order[(size_t) i - 1];
    order[(size_t) to] = moving;
    return order;
}

} // namespace md
