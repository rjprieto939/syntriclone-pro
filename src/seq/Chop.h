#pragma once
#include <JuceHeader.h>
#include <vector>

/** Auto-chop de loops (como el "Chop Sample" de la MPC): detecta transitorios o divide en partes iguales. */
namespace syntri::seq::chop
{
    /** Posiciones (muestras) de inicio de cada corte; siempre incluye 0. sensitivity 0..1. */
    std::vector<int> transients (const juce::AudioBuffer<float>&, double sampleRate, float sensitivity, float minGapMs = 60.0f, int band = 0);
    /** band: 0 todo, 1 solo graves (bombos/bajos), 2 solo agudos (cajas, charles). Cada corte se afina a la muestra exacta del ataque. */
    /** Afina una posicion aproximada al inicio real del golpe (primera muestra por encima del 15 % del pico local). */
    int refineOnset (const juce::AudioBuffer<float>&, int approx, int searchBack, int searchFwd);
    /** Cortes en la rejilla musical: 'steps' cortes por compas en un loop de 'bars' compases. */
    std::vector<int> grid (int lengthSamples, int bars, int stepsPerBar);
    /** Golpes detectados y llevados a la linea de rejilla mas cercana (sin duplicados). */
    std::vector<int> transientsOnGrid (const juce::AudioBuffer<float>&, double sampleRate, float sensitivity, int bars, int stepsPerBar);
    /** Regiones separadas por silencio (frases, one-shots): umbral en dB y silencio minimo. */
    std::vector<int> bySilence (const juce::AudioBuffer<float>&, double sampleRate, float thresholdDb = -40.0f, float minSilenceMs = 60.0f);
    std::vector<int> equal (int lengthSamples, int parts);
    /** Ajusta cada posicion al cruce por cero mas cercano hacia atras (evita clics). */
    void snapToZeroCrossings (const juce::AudioBuffer<float>&, std::vector<int>& positions, int searchSamples = 256);
    /** Extrae el tramo [start, end) con micro-fundidos de 2 ms en los bordes. */
    juce::AudioBuffer<float> slice (const juce::AudioBuffer<float>&, int start, int end, double sampleRate);
    /** TRUNCATE (MPC): se queda con [start, end) con fundidos de fadeMs en los bordes. */
    juce::AudioBuffer<float> truncate (const juce::AudioBuffer<float>&, int start, int end, double sampleRate, float fadeMs);
    /** Tempo estimado si el loop dura 'bars' compases de 4/4. */
    inline double loopBpm (int lengthSamples, double sampleRate, int bars) { return bars * 4 * 60.0 * sampleRate / juce::jmax (1, lengthSamples); }
}
