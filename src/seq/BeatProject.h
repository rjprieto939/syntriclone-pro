#pragma once
#include "seq/Sequencer.h"

namespace syntri::seq
{
    /** Proyecto de la vista Crear (.scbeat, XML): secuencias, cancion, canales, pads y ajustes MPC. */
    struct BeatProject
    {
        using MakePlugin = std::function<std::unique_ptr<juce::AudioPluginInstance> (const juce::PluginDescription&, juce::String& error)>;
        static bool save (const SequencerEngine&, const juce::File&, juce::String& error);
        static bool load (SequencerEngine&, const juce::File&, juce::AudioFormatManager&, MakePlugin, juce::String& error);
        /** Carga un archivo de audio en un pad (lo convierte con el motor activo). */
        static bool loadPadSample (SequencerEngine&, int pad, const juce::File&, juce::AudioFormatManager&, juce::String& error);
        /** Carga en 16 pads (desde firstPad) un kit de caja de ritmos nativa ("dm808", "dm909", "dm707") con su preset. */
        static void loadDrumKitToPads (SequencerEngine&, const juce::String& typeId, const juce::String& preset, int firstPad);
        /** Carga en un pad un sonido de caja de ritmos descrito como "synth:<tipo>|<preset>|<sonido>". */
        static bool loadSynthPad (SequencerEngine&, int pad, const juce::String& source);
        /** Programa de la MPC (.xsprog): los 64 pads con sus muestras y ajustes (afinacion, nivel, paneo,
            envolvente, ONE SHOT / NOTE ON, POLY / MONO, grupos de silencio (choke), filtro, sample rate,
            bits, reverse y envio a reverb). Las muestras se copian junto al programa. */
        static bool saveProgram (SequencerEngine&, const juce::File&, juce::String& error);
        static bool loadProgram (SequencerEngine&, const juce::File&, juce::AudioFormatManager&, juce::String& error);
        static juce::File programDir();
        /** Los kits del usuario ya hechos (Documentos/XStudio/Kits XStudio): "Programas" con un .xsprog por kit y "Sonidos" con una carpeta por categoria. */
        static juce::File kitLibraryDir();
        static juce::Array<juce::File> kitLibraryPrograms();
        static void writePads (SequencerEngine&, juce::XmlElement& pads, const juce::File& anchor, bool copySamples);
        static void readPads (SequencerEngine&, const juce::XmlElement& pads, const juce::File& anchor, juce::AudioFormatManager&, juce::StringArray& problems);
    };
}
