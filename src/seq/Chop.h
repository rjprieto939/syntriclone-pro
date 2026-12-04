#pragma once
#include <JuceHeader.h>
#include <vector>

/** Auto-chop de loops (como el "Chop Sample" de la MPC): detecta transitorios o divide en partes iguales. */
namespace syntri::seq::chop
{
    /** Posiciones (muestras) de inicio de cada corte; siempre incluye 0. sensitivity 0..1. */
    std::vector<int> transients (const juce::AudioBuffer<float>&, double sampleRate, float sensitivity, float minGapMs = 60.0f);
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
