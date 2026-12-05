#pragma once
#include "seq/SeqTypes.h"
#include "seq/LoopCloner.h"

/** Resintesis de loops completos: separa un loop mezclado en bateria (parte percusiva), bajo y parte
    armonica (acordes / melodia), transcribe las notas (bajo monofonico con YIN, armonia polifonica por
    saliencia de armonicos), mide el timbre de cada parte (brillo, ataque, caida, sostenido, ruido,
    reverb) y propone el instrumento nativo mas parecido. Todo es analisis de senal propio (sin IA):
    funciona mejor con loops claros; en mezclas densas la separacion y las notas son aproximadas. */
namespace syntri::seq
{
    struct ResynthFeatures
    {
        float brightness = 0;   // centroide espectral (Hz)
        float attackMs = 0;     // tiempo medio de ataque de las notas
        float decayMs = 0;      // tiempo hasta -20 dB tras el pico
        float sustain = 0;      // 0..1 (nivel sostenido relativo al pico)
        float noisiness = 0;    // planitud espectral 0..1
        float reverb = 0;       // cola relativa tras las notas 0..1
    };

    struct ResynthPart
    {
        enum Kind { drums = 0, bass, chords, lead, numKinds };
        Kind kind = bass;
        juce::String name;
        juce::AudioBuffer<float> audio;        // la parte aislada (para escucharla o usarla como sonido)
        std::vector<Note> notes;               // notas (ticks a 96 PPQ, desde el inicio del loop)
        ResynthFeatures features;
        juce::String suggestedPreset;          // preset del LX-8 que mas se parece
        juce::String instrumentFamily;         // "Bajo", "Pluck", "Pad", "Organo", "Campanas", "Guitarra", "Metales", "Lead"...
        int sampleRoot = 60;                   // nota del fragmento mas limpio (para tocarlo en un Sampler)
        int sampleStart = 0, sampleEnd = 0;    // fragmento mas limpio dentro de 'audio'
        float level = 0;                       // nivel RMS de la parte
    };

    struct ResynthResult
    {
        std::vector<ResynthPart> parts;        // bateria, bajo, acordes, melodia (las que tengan contenido)
        std::vector<ClonedHit> drumHits;       // golpes de la bateria (papel y tiempo)
        int bars = 1;
        double bpm = 120.0;
        int startSample = 0;                   // primer tiempo del loop (silencio inicial recortado)
        int key = -1;                          // tonalidad estimada (0 = Do ... 11 = Si), -1 si no se sabe
        bool minor = false;
    };

    struct ResynthSettings
    {
        int bars = 0;                  // 0 = automatico
        float sensitivity = 0.5f;      // notas: 0 = solo las claras, 1 = todas
        int maxPolyphony = 4;
        bool quantize = true;          // notas a 1/16
    };

    ResynthResult resynthAnalyse (const juce::AudioBuffer<float>& loop, double sampleRate, const ResynthSettings&);

    /** Separacion armonico/percusiva (Fitzgerald, filtros de mediana en el espectrograma). */
    void separateHarmonicPercussive (const juce::AudioBuffer<float>& mono, double sampleRate, juce::AudioBuffer<float>& harmonic, juce::AudioBuffer<float>& percussive,
                                     float lowSplitHz, juce::AudioBuffer<float>* harmonicLow);

    /** Frecuencia fundamental (YIN) de un fragmento; 0 si no hay tono claro. */
    float yinPitch (const float* x, int n, double sampleRate, float minHz, float maxHz, float threshold = 0.15f);

    /** Presets del LX-8 por familia de instrumento (para el selector). */
    juce::StringArray resynthFamilies();
}
