#pragma once
#include <JuceHeader.h>
#include <functional>

namespace syntri::dsp
{
    using Progress = std::function<bool (double)>;

    // ------------------------------------------------------------------ Dinamica
    /** Curva de transferencia: puerta + expansor + compresor + limitador, con codo suave. */
    struct DynamicsCurve
    {
        float gateThresh = -70.0f;      // por debajo: silencio (atenuacion gateRange)
        float gateRange = 80.0f;
        float expThresh = -50.0f, expRatio = 2.0f;   // expansor hacia abajo
        float compThresh = -20.0f, compRatio = 4.0f; // compresor
        float limitThresh = -1.0f;      // limitador (ratio infinito)
        float knee = 6.0f;
        float makeup = 0.0f;

        /** Nivel de salida (dB) para un nivel de entrada (dB). */
        float outputFor (float inDb) const;
    };

    struct DynamicsSettings
    {
        DynamicsCurve curve;
        float attackMs = 5.0f, releaseMs = 120.0f;
        bool rmsDetector = false;
        bool linkChannels = true;
        float lookaheadMs = 0.0f;
    };

    void processDynamics (juce::AudioBuffer<float>&, double sr, const DynamicsSettings&, const Progress&);

    // ------------------------------------------------------------------ Hard Limiting
    void hardLimit (juce::AudioBuffer<float>&, double sr, float ceilingDb, float boostDb, float lookaheadMs,
                    float releaseMs, bool link);

    // ------------------------------------------------------------------ Retardos
    void simpleDelay (juce::AudioBuffer<float>&, double sr, float delayMsL, float delayMsR, float mixL, float mixR,
                      float dryPct, bool invertL, bool invertR);

    void echo (juce::AudioBuffer<float>&, double sr, float delayMsL, float delayMsR, float decayPct,
               float initialPct, float dampHz, bool pingPong, float dryPct);

    void reverb (juce::AudioBuffer<float>&, double sr, float roomSize, float damping, float width, float wetPct,
                 float dryPct, float preDelayMs, float lowCutHz, float highCutHz);

    void chorus (juce::AudioBuffer<float>&, double sr, int voices, float rateHz, float depthMs, float delayMs,
                 float feedbackPct, float mixPct, float stereoSpread);

    void flanger (juce::AudioBuffer<float>&, double sr, float minDelayMs, float maxDelayMs, float rateHz,
                  float feedbackPct, float mixPct, float stereoPhaseDeg, bool triangle, bool invertWet);

    // ------------------------------------------------------------------ Ecualizadores
    struct EqBand { int type = 0; float freq = 1000.0f, gainDb = 0.0f, q = 1.0f; bool enabled = true; };
    /** type: 0 pico, 1 shelf grave, 2 shelf agudo, 3 paso alto, 4 paso bajo */
    juce::dsp::IIR::Coefficients<float>::Ptr makeBandCoefficients (const EqBand&, double sr);
    void applyEq (juce::AudioBuffer<float>&, double sr, const std::vector<EqBand>&, float masterGainDb);
    /** Magnitud en dB de la cascada a una frecuencia (para dibujar la curva). */
    float eqResponseDb (const std::vector<EqBand>&, double sr, double freq);

    /** Frecuencias centrales ISO de los ecualizadores graficos de 10/20/30 bandas. */
    std::vector<float> graphicEqFrequencies (int numBands);
    float graphicEqQ (int numBands);

    // ------------------------------------------------------------------ Tiempo / tono
    /** Vocoder de fase con bloqueo de fase en picos. ratio > 1 alarga. */
    juce::AudioBuffer<float> timeStretch (const juce::AudioBuffer<float>&, double ratio, int fftOrder, const Progress&);
    juce::AudioBuffer<float> pitchShift (const juce::AudioBuffer<float>&, double semitones, int fftOrder, const Progress&);
}
