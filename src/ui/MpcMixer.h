#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Mixer de la MPC: canales del rack (volumen, paneo, mute, solo y EQ de 3 bandas) y pads del banco
        (nivel, paneo, mute y solo), con medidores. */
    class MpcMixer : public juce::Component, private juce::Timer
    {
    public:
        MpcMixer (seq::SequencerEngine&, CreateView&);
        ~MpcMixer() override { stopTimer(); }
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Strip : public juce::Component
        {
            juce::Label name;
            juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
            juce::Slider pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
            juce::Slider eqHi, eqMid, eqHz, eqLo;
            juce::TextButton mute { "M" }, solo { "S" }, fx { "FX" };
            bool hasFx = false;
            juce::Label eqLbl[4];
            bool hasEq = true;
            float meter = 0;
            std::function<float()> peak;
            void resized() override;
            void paint (juce::Graphics&) override;
        };
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::TextButton channelsTab { "CANALES DEL RACK" }, padsTab { "PADS (PROGRAMA)" }, resetBtn { "Mixer a cero" }, masterFxBtn { "FX MAESTRO" };
        juce::Viewport viewport;
        juce::Component holder;
        std::vector<std::unique_ptr<Strip>> strips;
        bool showPads = false;
        int builtBank = -1, builtChannels = -1;
        void rebuild();
        void timerCallback() override;
        void changed();
    };
}
