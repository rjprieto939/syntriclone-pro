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
    };
}
