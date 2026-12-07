#include "PresetManager.h"

namespace md
{

void PresetManager::loadFactory (const juce::String& json)
{
    factory.clear();
    juce::var root;
    if (juce::JSON::parse (json, root).failed()) return;

    if (auto* arr = root.getProperty ("presets", juce::var()).getArray())
    {
        for (auto& p : *arr)
        {
            FactoryPreset fp;
            fp.name = p.getProperty ("name", "Preset").toString();
            fp.category = p.getProperty ("category", "Factory").toString();
            fp.order = p.getProperty ("order", "").toString();
            if (auto* obj = p.getProperty ("params", juce::var()).getDynamicObject())
                fp.params = obj->getProperties();
            factory.push_back (fp);
        }
    }
    refresh();
}

void PresetManager::refresh()
{
    entries.clear();
    for (size_t i = 0; i < factory.size(); ++i)
        entries.push_back ({ factory[i].name, factory[i].category, true, (int) i, {} });

    auto files = userFolder().findChildFiles (juce::File::findFiles, false, "*" + extension);
    files.sort();
    for (auto& f : files)
        entries.push_back ({ f.getFileNameWithoutExtension(), "User", false, -1, f });

    if (current >= (int) entries.size()) current = -1;
}

juce::String PresetManager::getCurrentName() const
{
    return current >= 0 && current < (int) entries.size() ? entries[(size_t) current].name : juce::String ("select preset");
}

int PresetManager::indexOfUserFile (const juce::File& f) const
{
    for (size_t i = 0; i < entries.size(); ++i)
        if (! entries[i].isFactory && entries[i].file == f) return (int) i;
    return -1;
}

juce::File PresetManager::userFolder()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("w Dealr").getChildFile ("Magic Dealr").getChildFile ("Presets");
    dir.createDirectory();
    return dir;
}

} // namespace md
