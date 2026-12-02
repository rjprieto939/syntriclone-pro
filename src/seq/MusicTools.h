#pragma once
#include "seq/SeqTypes.h"

/** Teoria musical para el secuenciador: escalas, correccion a escala, arpegiador,
    generador de melodias y biblioteca de patrones MIDI (generados por el programa). */
namespace syntri::seq
{
    struct Scale { const char* name; std::vector<int> steps; };
    const std::vector<Scale>& scales();
    juce::StringArray noteNames();

    /** Lleva una nota a la nota mas cercana de la escala (empate: hacia abajo). */
    int snapToScale (int note, int root, int scaleIndex);
    bool inScale (int note, int root, int scaleIndex);

    // ------------------------------------------------------------------ Arpegiador
    enum class ArpMode { up = 0, down, upDown, downUp, random, asPlayed, chord };
    juce::StringArray arpModeNames();
    /** Siguiente nota del arpegio dado el paso (las notas mantenidas ordenadas por entrada). */
    std::vector<int> arpStep (const std::vector<int>& heldAsPlayed, ArpMode mode, int octaves, int step, juce::Random& rng);

    // ------------------------------------------------------------------ Generador
    struct MelodyParams
    {
        int style = 0;          // indice de melodyStyles()
        int root = 0;           // 0 = Do
        int scale = 1;          // indice de scales()
        int octave = 4;         // octava base (4 = C4)
        int bars = 2;
        float density = 0.6f;   // 0..1
        float range = 0.5f;     // 0..1 (amplitud melodica)
        int seed = 1;
    };
    juce::StringArray melodyStyles();
    std::vector<Note> generateMelody (const MelodyParams&, int beatsPerBar = 4);

    /** Patron MIDI de la biblioteca: notas para el sampler de pads (bateria) o para un instrumento. */
    struct PatternPreset { juce::String name; bool drums; std::function<std::vector<Note> (int bars)> make; };
    const std::vector<PatternPreset>& patternLibrary();
}
