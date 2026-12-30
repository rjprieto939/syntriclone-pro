#pragma once
#include "seq/NativeSynths.h"

/** Canal de muestra del Channel Rack (como el "Sampler" de cada canal de FL Studio):
    una muestra por canal con nota raiz, afinacion, polifonia, envolvente de volumen, seguimiento
    de teclado, filtro paso bajo / alto / banda, eco (delay sincronizado al tempo), arpegiador,
    inicio / final / bucle / reverse y salida a una pista de la mezcladora. */
namespace syntri::seq
{
    class SampleChannel : public ParamInstrument
    {
    public:
        SampleChannel();
        juce::String getTypeName() const override { return "Sampler"; }
        juce::String getTypeId() const override { return "sampler"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int maxBlock) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOnFrom (int note, int velocity, int tuneSemis, double seconds) override { skipSeconds = seconds; noteOn (note, velocity, tuneSemis); skipSeconds = 0; }
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }
        bool isIdle() const override;
        void setTempo (double bpm) override { tempo = bpm; }

        /** Muestra del canal (se puede cambiar mientras suena). */
        void setSample (juce::AudioBuffer<float> data, double rate, const juce::String& name, const juce::String& path = {});
        std::shared_ptr<const juce::AudioBuffer<float>> getSample() const;
        double getSampleRate() const { return sampleRate.load(); }
        juce::String sampleName, samplePath;

        // Indices de parametros (en el orden de getParamInfo)
        enum P { vol, pan, root, tune, fine, poly, keyTrack, attack, hold, decay, sustain, release,
                 startPct, endPct, loopOn, reverse, fType, cutoff, reso, fEnv,
                 arpMode, arpRate, arpOct, arpGate, echoMix, echoTime, echoFb, echoPing, numP };

    private:
        struct Voice
        {
            bool on = false, released = false;
            int note = 0, src = 0;  // src: nota que la disparo (para el arpegiador)
            double pos = 0, step = 1;
            float vel = 0, env = 0, envStage = 0; // 0 ataque 1 hold 2 decay 3 sustain 4 release
            float holdLeft = 0;
            float ic1[2] {}, ic2[2] {};
            juce::uint64 age = 0;
        };
        std::array<Voice, 32> voices;
        std::shared_ptr<const juce::AudioBuffer<float>> sample;
        mutable juce::SpinLock sampleLock;
        std::atomic<double> sampleRate { 44100.0 };
        double skipSeconds = 0, sr = 44100.0, tempo = 120.0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        // Arpegiador
        std::vector<std::pair<int, int>> held; // nota, velocidad (orden de pulsacion)
        int arpIndex = 0, arpNote = -1, arpDir = 1;
        double arpPhase = 0, arpGateLeft = 0;
        juce::Random rng;
        // Eco
        juce::AudioBuffer<float> echoBuf;
        int echoWrite = 0;
        float echoTail = 0;

        void startVoice (int note, int velocity, int srcNote);
        void releaseNote (int note);
        void arpStep (int n, int& i, int start, juce::AudioBuffer<float>& out);
        void renderVoices (juce::AudioBuffer<float>& out, int start, int n);
    };
}
