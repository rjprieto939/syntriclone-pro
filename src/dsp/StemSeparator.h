#pragma once
#include <JuceHeader.h>
#include <functional>

/** Separacion de stems ligera por DSP (sin redes neuronales):
    - Bateria: componente percusiva (HPSS por filtrado de mediana del espectrograma).
    - Bajo: componente armonica por debajo de ~150-250 Hz.
    - Voz: componente armonica centrada en el estereo (mascara de similitud L/R) en la banda vocal.
    - Resto: todo lo demas (los cuatro stems suman exactamente la mezcla original). */
namespace syntri::dsp
{
    struct StemSettings
    {
        float bassCutoffHz = 180.0f;
        float vocalLowHz = 180.0f, vocalHighHz = 9000.0f;
        float centerFocus = 2.0f;      // exponente de la mascara de centro (mayor = mas estricto)
        float percussiveBias = 1.0f;   // >1 favorece la bateria
        int fftOrder = 11;             // 2048
    };

    struct Stems { juce::AudioBuffer<float> vocals, drums, bass, other; };

    Stems separateStems (const juce::AudioBuffer<float>& mix, double sampleRate, const StemSettings&,
                         const std::function<bool (double)>& progress);
    juce::StringArray stemNames();
}
