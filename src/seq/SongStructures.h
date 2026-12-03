#pragma once
#include "seq/SeqTypes.h"
#include <JuceHeader.h>

/** Plantillas de estructura de cancion por genero (guia orientativa de secciones y compases, basada
    en formas habituales de cada estilo; cada cancion puede variar). Se pueden guardar las propias. */
namespace syntri::seq
{
    struct StructurePreset
    {
        juce::String name;                                   // genero / nombre
        std::vector<std::pair<juce::String, int>> parts;     // seccion, compases
        bool factory = true;
        int totalBars() const { int t = 0; for (auto& p : parts) t += p.second; return t; }
    };

    std::vector<StructurePreset> factoryStructures();
    std::vector<StructurePreset> allStructures();
    juce::File userStructureDir();
    juce::File& structureRootOverride();
    bool saveUserStructure (const juce::String& name, const std::vector<SongSection>&);
    bool deleteUserStructure (const juce::String& name);

    /** Sustituye la guia de la cancion por la plantilla, empezando en startBar. */
    void applyStructure (Song&, const StructurePreset&, int startBar = 0);
    /** Vuelve a colocar las secciones una detras de otra (tras cambiar la duracion de alguna). */
    void relayoutSections (Song&);
    /** Seccion que contiene un compas (-1 = ninguna). */
    int sectionAtBar (const Song&, int bar);
    /** Color sugerido por el tipo de seccion. */
    juce::Colour sectionColour (const juce::String& name);
}
