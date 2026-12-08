#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>

namespace md
{

/** The ten effects. The numbers are stable ids (saved in presets and in the chain order). */
enum class ModuleId : int
{
    rebotes = 0, breaker, pitch, saturation, tape, enhancer, sparkless, delay, reverb, wider
};

constexpr int numModules = 10;

/** The four groups. Each macro mainly drives the group with the same name (Chaos is the fourth macro). */
enum class Group : int { movement = 0, color, space, output };

struct ModuleInfo
{
    ModuleId id;
    const char* key;          // parameter prefix, e.g. "sat" -> "sat_on", "sat_amount", "sat_mix" (never changes)
    const char* name;         // shown on the card (lowercase UI)
    const char* description;  // one line under the name in the detail panel
    Group group;
    int phase;                // build phase that brings its DSP (see README)
};

/** Static table, in the default chain order. */
const std::array<ModuleInfo, numModules>& moduleTable();
const ModuleInfo& info (ModuleId id);
inline const ModuleInfo& info (int id) { return info ((ModuleId) id); }
const char* groupName (Group g);

/** Default order: time-slicing first so delay and reverb tails fall naturally over the stutters,
    then colour, then space, then the stereo stage. */
std::array<int, numModules> defaultOrder();

/** Order <-> text ("0,1,2,...") for the saved state. Invalid or incomplete text gives the default order. */
juce::String orderToString (const std::array<int, numModules>& order);
std::array<int, numModules> orderFromString (const juce::String& text);
bool isValidOrder (const std::array<int, numModules>& order);

/** Packs an order into one 64-bit word (4 bits per slot) so the audio thread can read it atomically. */
juce::uint64 packOrder (const std::array<int, numModules>& order);
std::array<int, numModules> unpackOrder (juce::uint64 packed);

/** Moves the module at slot `from` to slot `to` (the others shift), returning the new order. */
std::array<int, numModules> moveInOrder (std::array<int, numModules> order, int from, int to);

} // namespace md
