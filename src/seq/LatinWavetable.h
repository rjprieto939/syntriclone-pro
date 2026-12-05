#pragma once
#include "seq/NativeSynths.h"

/** LX-8 Latin Workstation: sinte de tablas de onda (wavetable) pensado para reggaeton, dancehall,
    reggae y musica tropical. Dos osciladores de tabla (11 familias: analogica, pulso, organo, vocal,
    campana, steel pan, marimba, metales, cuerda pulsada, digital y acordeon) con posicion modulable por
    envolvente y LFO, unisono, sub, ruido, filtro multimodo con envolvente, LFO y presets por categoria
    (bajos del dembow, plucks, organo "bubble" del reggae, steel pan, marimba, metales, leads...).
    Los timbres son sintesis propia que imita esos instrumentos; no hay muestras grabadas. */
namespace syntri::seq
{
    class LatinWavetable : public ParamInstrument
    {
    public:
        static constexpr int numVoices = 16, tableSize = 2048, numFrames = 16, numLevels = 9, maxUnison = 5;
        LatinWavetable();
        juce::String getTypeName() const override { return "LX-8 Latin Workstation"; }
        juce::String getTypeId() const override { return "latinws"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }
        static juce::StringArray tableNames();
        /** Una forma de onda de la tabla (para dibujarla en la pantalla). */
        static const float* frameData (int table, int frame, int level = 0);

    private:
        struct Env { int stage = 0; float v = 0; };
        struct Voice
        {
            bool on = false, held = false;
            int note = 0;
            float vel = 0;
            double freq = 440, target = 440;
            std::array<double, maxUnison> phA {}, phB {};
            double subPh = 0;
            float s1L = 0, s2L = 0, s1R = 0, s2R = 0;   // filtro (estereo)
            Env fenv, aenv;
            juce::uint64 age = 0;
        };
        std::array<Voice, numVoices> voices;
        double sr = 44100.0, lfoPh = 0;
        float sh = 0;
        juce::uint64 counter = 0;
        juce::Random rng;
        std::atomic<int> active { 0 };
        void startVoice (Voice&, int note, int velocity, int tune);
    };
}
