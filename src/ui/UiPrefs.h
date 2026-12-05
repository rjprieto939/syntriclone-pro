#pragma once
#include <JuceHeader.h>

namespace syntri
{
    /** Preferencias de la interfaz que se recuerdan entre sesiones (metronomo, paneles acoplados...). */
    struct UiPrefs
    {
        static juce::PropertiesFile& get()
        {
            static juce::PropertiesFile file (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                                  .getChildFile ("SyntriClonePro").getChildFile ("PreferenciasUI.settings"),
                                              juce::PropertiesFile::Options());
            return file;
        }
        static void set (const juce::String& key, const juce::var& v)
        {
            get().setValue (key, v);
            get().saveIfNeeded();
        }
    };
}
