#pragma once
#include <JuceHeader.h>
#include <functional>

namespace syntri
{
    /** Perfil de ruido capturado de una seleccion (magnitud media por banda FFT). */
    struct NoiseProfile
    {
        int fftOrder = 0;
        double sampleRate = 0.0;
        std::vector<std::vector<float>> magnitude; // [canal][bin]
        bool isValid() const { return fftOrder > 0 && ! magnitude.empty(); }
        std::vector<float> getChannel (int ch, int wantedOrder) const;
    };

    /** Perfil global (Cool Edit conserva el ultimo perfil capturado). */
    NoiseProfile& getNoiseProfile();
    /** Lo asigna la ventana principal: captura el perfil de la seleccion actual. Devuelve mensaje de error o vacio. */
    extern std::function<juce::String (int fftOrder)> captureNoiseProfileFromSelection;

    NoiseProfile computeNoiseProfile (const juce::AudioBuffer<float>& noise, double sampleRate, int fftOrder);

    struct NoiseReductionSettings
    {
        int fftOrder = 12;
        float reductionDb = 30.0f;   // cuanto se atenua el ruido como maximo
        float sensitivity = 1.5f;    // multiplicador del umbral sobre el perfil
        float freqSmoothing = 2.0f;  // bins
        float attackMs = 5.0f, releaseMs = 80.0f;
        bool keepNoiseOnly = false;
    };

    /** Reduccion espectral (STFT con ventana de Hann, solapamiento del 75 %). Devuelve false si se cancela. */
    bool applyNoiseReduction (juce::AudioBuffer<float>&, double sampleRate, const NoiseProfile&,
                              const NoiseReductionSettings&, const std::function<bool (double)>& progress);
}
