#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "FactoryPresets.h"

namespace bp
{
// Presets als XML-bestanden in de user-appdata map. Werkt met elke APVTS,
// dus nieuwe parameters worden vanzelf meegenomen.
class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& s) : apvts (s) {}

    juce::File getFolder() const
    {
        auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                       .getChildFile ("BroadcastProcessor").getChildFile ("Presets");
        dir.createDirectory();
        return dir;
    }

    juce::StringArray getPresetNames() const
    {
        juce::StringArray names;
        for (auto& f : getFolder().findChildFiles (juce::File::findFiles, false, "*.xml"))
            names.add (f.getFileNameWithoutExtension());
        names.sort (true);
        return names;
    }

    static const std::vector<factory::PresetSpec>& factoryPresets() { return factory::all(); }

    bool loadFactory (int index)
    {
        const auto& list = factory::all();
        if (index < 0 || index >= (int) list.size()) return false;
        factory::apply (apvts, list[(size_t) index]);
        return true;
    }

    bool save (const juce::String& name)
    {
        auto file = getFolder().getChildFile (juce::File::createLegalFileName (name) + ".xml");
        if (auto xml = apvts.copyState().createXml())
            return xml->writeTo (file);
        return false;
    }

    bool load (const juce::String& name)
    {
        auto file = getFolder().getChildFile (juce::File::createLegalFileName (name) + ".xml");
        if (auto xml = juce::XmlDocument::parse (file))
            if (xml->hasTagName (apvts.state.getType()))
            {
                apvts.replaceState (juce::ValueTree::fromXml (*xml));
                return true;
            }
        return false;
    }

private:
    juce::AudioProcessorValueTreeState& apvts;
};
} // namespace bp
