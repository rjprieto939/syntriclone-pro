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
    };
}
