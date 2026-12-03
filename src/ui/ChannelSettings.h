#pragma once
#include "seq/Sequencer.h"
#include "seq/SampleChannel.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Ajustes de canal (como "Channel settings" de FL Studio): volumen, paneo y pista de la mezcladora
        para cualquier canal; para los canales Sampler ademas la muestra (inicio/final/bucle/reverse),
        teclado para la nota raiz, afinacion, polifonia, envolvente de volumen, seguimiento de teclado,
        filtro paso bajo / alto / banda, eco (delay) y arpegiador. */
    class ChannelSettings : public juce::Component, private juce::Timer
    {
    public:
        ChannelSettings (seq::SequencerEngine&, CreateView&, int channel);
        ~ChannelSettings() override;
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        const int channel;
        seq::SampleChannel* sampler = nullptr;

        juce::Label title;
        juce::Slider volKnob, panKnob;
        juce::Label volLbl { {}, "VOL" }, panLbl { {}, "PAN" }, mixLbl { {}, "Mezcladora" };
        juce::ComboBox mixBox;
        juce::TextButton editorBtn { "Editor del instrumento" }, rollBtn { "Piano roll" };
        std::unique_ptr<juce::TabbedComponent> tabs;
        std::unique_ptr<juce::FileChooser> chooser;

        void timerCallback() override;
    };
}
