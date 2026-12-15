#pragma once
#include "seq/Sequencer.h"
#include "seq/PolyMemorySynth.h"
#include "PMPanel.h"

namespace syntri
{
    /** Panel de PolyMemory dentro de XStudio (el mismo frontal que el VST3), escalado al ancho disponible. */
    class PolyMemoryEditor : public juce::Component, public pm::Host, private juce::Timer
    {
    public:
        PolyMemoryEditor (seq::SequencerEngine&, int channel);
        ~PolyMemoryEditor() override;
        void resized() override;
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
        std::function<void()> onChanged;
        std::function<void (int, float)> onParamMoved;

    private:
        seq::SequencerEngine& engine;
        int channel;
        seq::PolyMemorySynth* syn = nullptr;
        std::unique_ptr<pm::Panel> panel;
        float getReal (int i) const override { return syn != nullptr ? syn->get (i) : 0.0f; }
        void setReal (int i, float v) override;
        pm::ProgramBank& bank() override { return syn->bank(); }
        void keyboardNote (int note, bool on) override;
        void wheels (float pitch, float mod) override { if (syn) { syn->wheelPitch = pitch; syn->wheelMod = mod; } }
        int activeVoices() const override { return syn ? syn->getActiveVoices() : 0; }
        float voiceLevel (int i) const override { return syn ? syn->voiceLevel (i) : 0.0f; }
        void timerCallback() override;
        int lastProgram = -1;
    };
}
