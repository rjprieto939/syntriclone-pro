#pragma once
#include "seq/SeqTypes.h"

/** Motores de sonido y de secuenciador clasicos conmutables, segun especificaciones publicadas
    (MPC60, MPC3000, SP-1200, ASR-10, M1, Triton; las de los cuatro ultimos son aproximaciones). */
namespace syntri::seq
{
    enum class EngineModel { model60 = 0, model3000, modern, sp1200, asr10, m1, triton };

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
        int seqPPQ = 96;       // resolucion del reloj del secuenciador (pulsos por negra)
        int defaultSwing = 50; // swing tipico de fabrica para la rejilla
    };

    inline EngineSpec getSpec (EngineModel m, bool linear60 = false)
    {
        switch (m)
        {
            case EngineModel::model60:
                return { m, linear60 ? "60  - 12 bits lineal / 40 kHz" : "60  - 12 bits no lineal / 40 kHz",
                         40000.0, 12, ! linear60, 16, false, 18000.0f, 0.35f, 96, 50 };
            case EngineModel::model3000:
                return { m, "3000 - 16 bits lineal / 44,1 kHz", 44100.0, 16, false, 32, true, 20000.0f, 0.15f, 96, 50 };
            case EngineModel::sp1200:
                // 26,04 kHz, 12 bits, 8 voces, reloj de 24 PPQ; filtros de salida con caida desde ~13 kHz
                return { m, "SP-1200 - 12 bits / 26,04 kHz / 24 PPQ", 26040.0, 12, false, 8, false, 12500.0f, 0.4f, 24, 50 };
            case EngineModel::asr10:
                return { m, "ASR-10 - 16 bits / 44,1 kHz / 96 PPQ (aprox.)", 44100.0, 16, false, 31, true, 19000.0f, 0.12f, 96, 50 };
            case EngineModel::m1:
                return { m, "M1 - 16 bits / 32 kHz / 48 PPQ (aprox.)", 32000.0, 16, false, 16, true, 14000.0f, 0.1f, 48, 50 };
            case EngineModel::triton:
                return { m, "Triton - 16 bits / 48 kHz / 480 PPQ (aprox.)", 48000.0, 16, false, 62, true, 22000.0f, 0.05f, 480, 50 };
            default:
                return { m, "Moderno - 32 bits coma flotante", 0.0, 32, false, 64, true, 0.0f, 0.0f, 960, 50 };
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

    /** "Color" sonoro de cada maquina (aproximacion a partir de sus especificaciones publicadas y de
        como se describe su sonido; no es una medicion del hardware original):
        convertidor de salida sin interpolacion (retencion de orden cero) a la frecuencia del motor,
        bits del DAC, curvas de la etapa analogica (graves/agudos), saturacion de la etapa de salida
        (asimetrica = armonicos pares, "calidez") y ruido de fondo. */
    struct EngineColour
    {
        bool zeroOrderHold = false; // DAC con retencion: imagenes/aliasing ("crujido" del SP-1200)
        int dacBits = 32;
        float lowShelfHz = 100.0f, lowShelfDb = 0.0f;
        float highShelfHz = 8000.0f, highShelfDb = 0.0f;
        float saturation = 0.0f;    // 0..1
        float asymmetry = 0.0f;     // 0..1 (armonicos pares)
        float noiseDb = -200.0f;    // ruido de fondo de la salida
        juce::String description;
    };
    EngineColour getColour (EngineModel);

    /** Etapa de salida del motor: color de la maquina + filtro analogico de reconstruccion. */
    class OutputStage
    {
    public:
        void prepare (double deviceRate, const EngineSpec&);
        void process (juce::AudioBuffer<float>&, int start, int n);
        /** Cantidad de color 0..1 (0 = solo el filtro de reconstruccion de antes). */
        void setColourAmount (float a) noexcept { amount = juce::jlimit (0.0f, 1.0f, a); }

    private:
        std::array<juce::IIRFilter, 4> lp; // 2 secciones por canal (4 polos suaves)
        std::array<juce::IIRFilter, 4> shelves; // grave + agudo por canal
        bool active = false;
        float drive = 0.0f;
        EngineColour colour;
        EngineSpec spec;
        double rate = 44100.0, holdStep = 1.0;
        std::array<double, 2> holdPhase {};
        std::array<float, 2> held {}, dcX {}, dcY {}, env {};
        float dcCoef = 0.999f;
        float amount = 1.0f;
        juce::Random noise { 0x5eed };
    };
}
