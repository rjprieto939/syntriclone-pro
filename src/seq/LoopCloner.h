#pragma once
#include "seq/SeqTypes.h"
#include <JuceHeader.h>

/** Clonador de loops de bateria: detecta cada golpe del loop, lo clasifica (bombo, caja, palmada,
    charles cerrado / abierto, tom, plato, percusion) por su contenido en frecuencia y su caida, y
    devuelve el patron con el tiempo y la dinamica originales (el groove del loop) para recrearlo con
    otros sonidos. */
namespace syntri::seq
{
    enum class CloneRole { kick, snare, clap, closedHat, openHat, tom, cymbal, perc, numRoles };
    juce::StringArray cloneRoleNames();

    struct ClonedHit
    {
        int sample = 0;          // posicion en el loop
        juce::int64 tick = 0;    // posicion en el patron (96 PPQ)
        CloneRole role = CloneRole::perc;
        int velocity = 100;
        float low = 0, mid = 0, high = 0, decayMs = 0;   // rasgos medidos (para mostrar / depurar)
    };

    struct CloneSettings
    {
        int bars = 1;                 // compases de 4/4 que dura el loop
        float sensitivity = 0.55f;    // deteccion de golpes 0..1
        int quantize = 0;             // 0 = conserva el groove exacto; si no, ticks de la rejilla (24 = 1/16)
        float quantizeStrength = 1.0f;
        bool layeredHats = true;      // tambien charles cuando suena encima de un bombo o caja
    };

    /** Analiza el loop y devuelve los golpes ordenados en el tiempo. */
    std::vector<ClonedHit> cloneDrumLoop (const juce::AudioBuffer<float>& loop, double sampleRate, const CloneSettings&);
    /** Tempo del loop segun su duracion y compases. */
    double cloneLoopBpm (int lengthSamples, double sampleRate, int bars);
    /** Estimacion de compases (1, 2, 4 u 8) para que el tempo quede entre 70 y 180 BPM. */
    int guessLoopBars (int lengthSamples, double sampleRate);
}
