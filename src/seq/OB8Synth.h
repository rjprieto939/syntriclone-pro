#pragma once
#include "seq/NativeSynths.h"

/** OB-8 (estilo Oberheim OB-8): sintetizador analogico virtual de 8 voces con la arquitectura del
    original: 2 VCO por voz (sierra, pulso y triangulo a la vez), sync, envolvente del filtro al VCO 2,
    ruido, filtro paso bajo conmutable de 2 o 4 polos con resonancia y seguimiento de teclado,
    ADSR de filtro y de amplitud, LFO (seno, cuadrada, triangulo, S&H) con retardo a los VCO, PW y
    filtro, vibrato independiente y funciones "Page 2": desafinacion entre voces, portamento,
    unisono, modo doble y division del teclado, reparto estereo. Diseno y presets propios. */
namespace syntri::seq
{
    class OB8Synth : public ParamInstrument
    {
    public:
        static constexpr int numVoices = 8;
        OB8Synth();
        juce::String getTypeName() const override { return "OB-8"; }
        juce::String getTypeId() const override { return "ob8"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }

    private:
        struct Env { int stage = 0; float v = 0; };
        struct Voice
        {
            bool on = false, held = false;
            int note = 0, layer = 0;
            float vel = 0, pan = 0, drift = 0, driftTarget = 0;
            double freq = 440, target = 440, ph1 = 0, ph2 = 0;
            float tri1 = 0, tri2 = 0;
            float f[4] {}, y[4] {}, svfA = 0, svfB = 0;
            Env fenv, aenv;
            juce::uint64 age = 0;
        };
        std::array<Voice, numVoices> voices;
        double sr = 44100.0, lfoPh = 0, vibPh = 0;
        float sh = 0, lfoDelayT = 0;
        juce::uint64 counter = 0;
        juce::Random rng;
        std::atomic<int> active { 0 };
        int heldCount = 0;
        void startVoice (Voice&, int note, int velocity, int tune, int layer, float detune, float pan);
    };
}
