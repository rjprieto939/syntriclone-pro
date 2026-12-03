#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace syntri::PluginPresets
{
    /** Presets propios de cualquier plugin (VST3 o efecto nativo): se guarda el estado completo del plugin. */
    juce::File dirFor (const juce::AudioPluginInstance&);
    juce::StringArray list (const juce::AudioPluginInstance&);
    bool save (juce::AudioPluginInstance&, const juce::String& name);
    bool load (juce::AudioPluginInstance&, const juce::String& name);
    bool remove (const juce::AudioPluginInstance&, const juce::String& name);
    /** Anade al menu: presets propios (cargar), "Guardar preset actual..." y "Borrar preset propio". */
    void addToMenu (juce::PopupMenu&, juce::AudioPluginInstance&, juce::Component* parent, std::function<void()> onChanged = {});
    /** Carpeta raiz (se puede cambiar para las pruebas). */
    juce::File& rootOverride();
}
