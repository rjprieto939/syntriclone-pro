#pragma once
#include <JuceHeader.h>

namespace syntri::fx
{
    /** Formato de los inserts nativos (se cargan en los racks igual que un VST3). */
    constexpr const char* nativeFormatName = "SyntriClone";

    /** Lista de inserts nativos disponibles (descripciones para el menu y para guardar proyectos). */
    juce::Array<juce::PluginDescription> nativeInsertDescriptions();

    /** Crea un insert nativo a partir de su descripcion (fileOrIdentifier = "native:<id>"). */
    std::unique_ptr<juce::AudioPluginInstance> createNativeInsert (const juce::PluginDescription&);

    /** Preajustes de fabrica por insert (nombre -> valores normalizados por id de parametro). */
    struct InsertPreset { juce::String name; std::vector<std::pair<juce::String, float>> values; };
    std::vector<InsertPreset> insertPresets (const juce::String& insertId);
    void applyInsertPreset (juce::AudioProcessor&, const InsertPreset&);
}
