#pragma once
#include "fx/NativeInsertBase.h"

/** Inserts nativos "vintage": compresor optico estilo LA-3A, reverb compacta estilo NanoVerb, caja
    de efectos de las maquinas (ASR-10, Triton, M1, SP-1200, MPC), filtro por frecuencias preciso y
    lo-fi estilo SP-404. Son recreaciones propias basadas en especificaciones publicadas y en el
    comportamiento conocido de cada equipo, no copias de su firmware. */
namespace syntri::fx
{
    std::unique_ptr<juce::AudioPluginInstance> makeOpto3A();
    std::unique_ptr<juce::AudioPluginInstance> makeNanoVerb();
    std::unique_ptr<juce::AudioPluginInstance> makeMachineFx();
    std::unique_ptr<juce::AudioPluginInstance> makePrecisionFilter();
    std::unique_ptr<juce::AudioPluginInstance> makeLoFi404();
    std::vector<InsertPreset> vintageInsertPresets (const juce::String& id);

    /** Reverb FDN de 8 lineas (matriz de Hadamard) con predelay, difusores de entrada, absorcion por
        banda, modulacion, reflexiones tempranas y envolvente "nonlinear" (gated / reverse). */
    class FdnReverb
    {
    public:
        struct Settings
        {
            float size = 1.0f;          // escala de las longitudes (0.3 sala chica .. 2 hall grande)
            float decay = 2.0f;         // RT60 en segundos
            float dampHz = 8000.0f;     // absorcion de agudos en la cola
            float lowMult = 1.0f;       // RT60 de graves relativo (>1 = graves mas largos)
            float predelayMs = 20.0f;
            float diffusion = 0.7f;     // difusores de entrada 0..1
            float modDepth = 0.3f;      // modulacion de las lineas (ms)
            float modRate = 0.7f;       // Hz
            float early = 0.3f;         // nivel de reflexiones tempranas
            float inputLpHz = 16000.0f; // ancho de banda de entrada
            float width = 1.0f;
            int gate = 0;               // 0 normal, 1 gated, 2 reverse (nonlinear)
            float gateMs = 300.0f;
        };
        void prepare (double sampleRate);
        void reset();
        /** Procesa en el sitio: devuelve solo la senal humeda en wetL/wetR (in = mezcla mono de entrada). */
        void process (const float* inL, const float* inR, float* wetL, float* wetR, int n, const Settings&);

    private:
        static constexpr int numLines = 8;
        double sr = 44100.0;
        std::array<std::vector<float>, numLines> lines;
        std::array<int, numLines> writePos {};
        std::array<float, numLines> lpState {}, hpState {};
        std::array<double, numLines> lfoPh {};
        std::array<std::vector<float>, 4> diff;
        std::array<int, 4> diffPos {};
        std::vector<float> pre;
        int prePos = 0;
        std::vector<float> erBuf;
        int erPos = 0;
        float inLp = 0;
        float gateEnv = 0, gateTimer = 0;
        float lastIn = 0;
    };
}
