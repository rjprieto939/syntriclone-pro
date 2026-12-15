#pragma once
#include "seq/NativeSynths.h"
#include "PMEngine.h"

/** PolyMemory dentro de XStudio: el mismo motor que el VST3 (6 voces x 3 VCO, filtro escalera, 2 contornos,
    LFO, Voice Modulation, modos mono/unisono, Hold, arpegiador) con sus 100 programas de fabrica. */
namespace syntri::seq
{
    class PolyMemorySynth : public ParamInstrument
    {
    public:
        PolyMemorySynth();
        juce::String getTypeName() const override { return "PolyMemory"; }
        juce::String getTypeId() const override { return "polymemory"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int maxBlock) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        void setTempo (double bpm) override { tempo = bpm; }
        void setTransport (bool playing, double beat) override { isPlaying = playing; beatPos = beat; }
        int getActiveVoices() const override { return synth.activeVoices(); }
        bool isIdle() const override { return synth.idle() && pending.load() == 0; }
        void pitchBend (float semis) override { wheelPitch = semis / juce::jmax (1.0f, get ("bendRange")); }   // semitonos exactos del secuenciador
        void controller (int cc, int value) override;
        juce::String getExtraState() const override;
        void setExtraState (const juce::String&) override;

        /** Rueda del panel (-1..1) y modulacion (0..1). */
        std::atomic<float> wheelPitch { 0 }, wheelMod { 0 };
        float voiceLevel (int i) const { return synth.voiceLevel[(size_t) juce::jlimit (0, 5, i)].load(); }
        pm::ProgramBank& bank() { return programs; }
        int program = 0;

    private:
        pm::Synth synth;
        pm::ProgramBank programs;
        std::vector<float> buf;
        juce::AudioBuffer<float> tmp;
        double tempo = 120, beatPos = 0; bool isPlaying = false;
        float lastPitch = 0, lastMod = 0;
        std::atomic<int> pending { 0 };
        std::atomic<bool> sustainDown { false }, sustainChanged { false };
        juce::SpinLock eventLock;
        struct Ev { int note; bool on; };
        std::vector<Ev> events;
    };
}
