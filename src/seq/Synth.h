#pragma once
#include "seq/Instruments.h"

namespace syntri::seq
{
    /** Parametros del sintetizador nativo (2 osciladores, filtro resonante, 2 envolventes, LFO). */
    struct SynthParams
    {
        int wave1 = 1, wave2 = 2;        // 0 seno, 1 sierra, 2 cuadrada, 3 triangulo, 4 ruido
        float detune2 = 7.0f;            // cents
        int octave2 = 0;
        float mix2 = 0.5f;
        float cutoff = 2500.0f, resonance = 0.2f, filterEnvAmt = 0.5f, keyTrack = 0.3f;
        float attack = 0.005f, decay = 0.3f, sustain = 0.7f, release = 0.3f;        // amplitud (s)
        float fAttack = 0.005f, fDecay = 0.25f, fSustain = 0.3f, fRelease = 0.3f;   // filtro (s)
        float lfoRate = 5.0f, lfoPitch = 0.0f, lfoFilter = 0.0f;
        float glide = 0.0f;              // s (solo monofonico)
        bool mono = false;
        float drive = 0.0f;
        float level = 0.6f;
    };

    struct SynthPreset { juce::String name; SynthParams p; };
    std::vector<SynthPreset> synthPresets();

    /** Sintetizador sustractivo polifonico (8 voces). */
    class SubSynth : public Instrument
    {
    public:
        SubSynth();
        juce::String getTypeName() const override { return "Sintetizador"; }
        void prepare (double rate, int maxBlock) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>& out, int start, int n) override;
        void setEngine (const EngineSpec& s) override { spec = s; }
        int getActiveVoices() const override { return active.load(); }
        bool isIdle() const override { return active.load() == 0; }

        void setParams (const SynthParams& p);
        SynthParams getParams() const;
        juce::String presetName { "Init" };

    private:
        struct Env
        {
            enum Stage { idle, att, dec, sus, rel } stage = idle;
            float v = 0;
            float process (float a, float d, float s, float r, double sr);
        };
        struct Voice
        {
            bool on = false, held = false;
            int note = 0;
            float vel = 0;
            double p1 = 0, p2 = 0, freq = 440, target = 440;
            Env amp, filt;
            VoiceFilter f[1];
            juce::uint64 age = 0;
        };
        std::array<Voice, 8> voices;
        SynthParams params, audioParams;
        juce::SpinLock paramLock;
        EngineSpec spec = getSpec (EngineModel::modern);
        double rate = 44100.0, lfoPhase = 0;
        juce::uint64 counter = 0;
        juce::Random rng;
        std::atomic<int> active { 0 };
        static float osc (int wave, double phase, juce::Random&);
    };
}
