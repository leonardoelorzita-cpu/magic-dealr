#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace md
{

/** Lists factory presets (presets.json, embedded) and user presets
    ("Documents/w Dealr/Magic Dealr/Presets", files ending in .mdpreset). Applying them is done by the processor. */
class PresetManager
{
public:
    /** Shown when no preset is selected. */
    static constexpr const char* noPresetName = "elige un preset";

    struct FactoryPreset
    {
        juce::String name, category;
        juce::String order;   // chain order, "0,1,..." (empty = default)
        juce::NamedValueSet params;
    };

    struct Entry
    {
        juce::String name, category;
        bool isFactory = true;
        int factoryIndex = -1;
        juce::File file;
    };

    void loadFactory (const juce::String& json);
    void refresh();

    const std::vector<Entry>& getEntries() const noexcept { return entries; }
    const FactoryPreset& getFactory (int index) const    { return factory[(size_t) index]; }

    int getCurrentIndex() const noexcept       { return current; }
    void setCurrentIndex (int index) noexcept  { current = index; }
    juce::String getCurrentName() const;
    int indexOfUserFile (const juce::File& f) const;

    static juce::File userFolder();
    static inline const juce::String extension { ".mdpreset" };

private:
    std::vector<FactoryPreset> factory;
    std::vector<Entry> entries;
    int current = -1;
};

} // namespace md
