#pragma once
#include "seq/Sequencer.h"

namespace syntri
{
    class CreateView;

    /** Bateria por canales a partir de las piezas separadas con IA (DrumSep): cada pieza con golpes
        se convierte en un canal Sampler del Channel Rack (su mejor golpe como muestra) con sus
        notas MIDI en un patron nuevo, alineado al tempo. Tambien escribe el MIDI por pistas. */
    namespace drumkit
    {
        struct Part
        {
            juce::String id, name;
            int gmNote = 36;
            juce::File audio;
            float rmsDb = -90.0f;
            std::vector<std::pair<double, int>> hits;   // segundos, velocidad 1..127
        };

        /** Lee el resultado de "xs.drums.separate" del motor. */
        std::vector<Part> partsFromResult (const juce::var& result);

        struct Options
        {
            double bpm = 120.0;
            double startSeconds = 0.0;   // segundo que cae en el tiempo 1 del patron
            double lengthSeconds = 0.0;  // duracion a cubrir (0 = hasta el ultimo golpe)
            int maxBars = 256;
            bool fullAudioChannels = false;  // cada pieza con su audio real completo (clon exacto)
            bool midiMuted = false;          // los canales de golpes (MIDI) empiezan silenciados
            bool newPattern = true;          // crear un patron nuevo (si no, usa el actual)
            juce::String patternName = "Bateria por canales";
        };

        /** Crea los canales y el patron. Devuelve cuantos canales se crearon (-1 si el rack esta lleno). */
        int buildChannels (seq::SequencerEngine&, CreateView&, const std::vector<Part>&, const Options&);

        /** Mejor golpe de una pieza como muestra corta (con fundido de salida). */
        juce::AudioBuffer<float> oneShot (const Part&, double& rate);

        /** MIDI estandar (tipo 1) con una pista por pieza en el canal 10 (General MIDI). */
        bool writeMidi (const std::vector<Part>&, double bpm, double startSeconds, const juce::File&);
    }
}
