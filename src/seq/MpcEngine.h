#pragma once
#include "seq/SeqTypes.h"

/** Motores de sonido clasicos conmutables (especificaciones publicadas de la MPC60 y la MPC3000). */
namespace syntri::seq
{
    enum class EngineModel { model60 = 0, model3000, modern };

    struct EngineSpec
    {
        EngineModel model;
        juce::String name;
        double sampleRate;     // frecuencia interna de muestreo y reproduccion
        int bits;              // resolucion de amplitud
        bool nonLinear;        // 12 bits no lineal (modo 60)
        int voices;            // polifonia
        bool voiceFilter;      // filtro resonante de 12 dB/oct por voz (modo 3000)
        float outputFilterHz;  // filtro analogico de reconstruccion
        float inputDrive;      // saturacion suave del previo de entrada (0 = limpio)
    };

    inline EngineSpec getSpec (EngineModel m, bool linear60 = false)
    {
        switch (m)
        {
            case EngineModel::model60:
                return { m, linear60 ? "60  - 12 bits lineal / 40 kHz" : "60  - 12 bits no lineal / 40 kHz",
                         40000.0, 12, ! linear60, 16, false, 18000.0f, 0.35f };
            case EngineModel::model3000:
                return { m, "3000 - 16 bits lineal / 44,1 kHz", 44100.0, 16, false, 32, true, 20000.0f, 0.15f };
            default:
                return { m, "Moderno - 32 bits coma flotante", 0.0, 32, false, 64, true, 0.0f, 0.0f };
        }
    }

    /** Cuantiza la amplitud como el convertidor del modelo (sin dither, como el hardware). */
    float quantizeSample (float x, const EngineSpec&);

    /** Cadena de muestreo: previo con saturacion suave -> antialias + conversion a la frecuencia del
        motor -> cuantizacion de amplitud. Devuelve el audio a la frecuencia interna del motor. */
    juce::AudioBuffer<float> convertForEngine (const juce::AudioBuffer<float>& src, double srcRate, const EngineSpec&,
                                               float inputGainDb = 0.0f);

    /** Filtro paso bajo resonante de 2 polos (12 dB/oct) de las voces del modelo 3000. */
    class VoiceFilter
    {
    public:
        void setup (double sr, float cutoffHz, float resonance);
        float process (float x);
        void reset() { ic1 = ic2 = 0.0f; }

    private:
        float g = 0, k = 0, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    };

    /** Filtro analogico de salida (reconstruccion) + leve saturacion de etapa de salida. */
    class OutputStage
    {
    public:
        void prepare (double deviceRate, const EngineSpec&);
        void process (juce::AudioBuffer<float>&, int start, int n);

    private:
        std::array<juce::IIRFilter, 4> lp; // 2 secciones por canal (4 polos suaves)
        bool active = false;
        float drive = 0.0f;
    };
}
