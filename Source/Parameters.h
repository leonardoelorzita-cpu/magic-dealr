#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Modules.h"

namespace md::params
{
    // Global
    inline constexpr const char* inputGain  = "in_gain";
    inline constexpr const char* outputGain = "out_gain";
    inline constexpr const char* mix        = "mix";
    inline constexpr const char* limiter    = "limiter";

    // Macros
    inline constexpr int numMacros = 4;
    inline constexpr std::array<const char*, numMacros> macros { "macro_color", "macro_space", "macro_motion", "macro_chaos" };
    inline constexpr std::array<const char*, numMacros> macroNames { "color", "space", "motion", "chaos" };

    // Per module: "<key>_on", "<key>_amount", "<key>_mix" (key from moduleTable(), e.g. "sat")
    juce::String onId (ModuleId id);
    juce::String amountId (ModuleId id);
    juce::String mixId (ModuleId id);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}

namespace md
{

/** How much each macro adds to each module's amount (from Resources/data/macros.json). */
class MacroMap
{
public:
    void load (const juce::String& json);
    float depth (int macro, ModuleId id) const { return depths[(size_t) macro][(size_t) id]; }
    /** amount + sum(macro * depth), clamped to 0..1. */
    float apply (ModuleId id, float amount, const std::array<float, params::numMacros>& macroValues) const;

private:
    std::array<std::array<float, numModules>, params::numMacros> depths {};
};

} // namespace md
