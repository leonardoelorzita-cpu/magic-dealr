#include "Parameters.h"

namespace md::params
{

juce::String onId (ModuleId id)     { return juce::String (info (id).key) + "_on"; }
juce::String amountId (ModuleId id) { return juce::String (info (id).key) + "_amount"; }
juce::String mixId (ModuleId id)    { return juce::String (info (id).key) + "_mix"; }

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    constexpr int version = 1;

    auto percent = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })
                                                  .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue() / 100.0f; });
    auto decibels = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                                   {
                                                       const auto s = String (v, 1);
                                                       return (v > 0.04f ? "+" : "") + s + " dB";
                                                   })
                                                   .withLabel ("dB");

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { inputGain, version }, "Input",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, decibels));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { outputGain, version }, "Output",
                                                       NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, decibels));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { mix, version }, "Mix",
                                                       NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { limiter, version }, "Safety Limiter", true));

    for (size_t m = 0; m < macros.size(); ++m)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { macros[m], version },
                                                           "Macro " + String (macroNames[m]).toUpperCase(),
                                                           NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent));

    for (auto& mod : moduleTable())
    {
        const auto name = String (mod.name).toUpperCase();
        auto group = std::make_unique<AudioProcessorParameterGroup> (mod.key, name, "|");
        group->addChild (std::make_unique<AudioParameterBool> (ParameterID { onId (mod.id), version }, name + " On", false));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { amountId (mod.id), version }, name + " Amount",
                                                                NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent));
        group->addChild (std::make_unique<AudioParameterFloat> (ParameterID { mixId (mod.id), version }, name + " Mix",
                                                                NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent));
        layout.add (std::move (group));
    }
    return layout;
}

} // namespace md::params

namespace md
{

void MacroMap::load (const juce::String& json)
{
    for (auto& row : depths) row.fill (0.0f);

    juce::var root;
    if (juce::JSON::parse (json, root).failed()) return;
    auto* list = root.getProperty ("macros", {}).getArray();
    if (list == nullptr) return;

    for (auto& macro : *list)
    {
        const auto id = macro.getProperty ("id", "").toString();
        int index = -1;
        for (size_t m = 0; m < params::macros.size(); ++m)
            if (id == params::macros[m]) index = (int) m;
        if (index < 0) continue;

        if (auto* targets = macro.getProperty ("targets", {}).getArray())
            for (auto& t : *targets)
            {
                const auto key = t.getProperty ("module", "").toString();
                for (auto& mod : moduleTable())
                    if (key == mod.key)
                        depths[(size_t) index][(size_t) mod.id] = juce::jlimit (-1.0f, 1.0f, (float) (double) t.getProperty ("depth", 0.0));
            }
    }
}

float MacroMap::apply (ModuleId id, float amount, const std::array<float, params::numMacros>& macroValues) const
{
    for (size_t m = 0; m < macroValues.size(); ++m)
        amount += macroValues[m] * depths[m][(size_t) id];
    return juce::jlimit (0.0f, 1.0f, amount);
}

} // namespace md
