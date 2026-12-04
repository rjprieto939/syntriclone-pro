#pragma once
#include "seq/Sequencer.h"
#include "seq/SampleChannel.h"
#include "ui/Theme.h"
#include "ui/HardwareLook.h"

namespace syntri
{
    class CreateView;

    /** Ventana de ajustes de canal (como "Channel settings" de FL Studio), para cualquier canal del rack:
        franja superior con PAN, VOL y PITCH, display de la pista FX de la mezcladora y pestanas.
        La primera pestana es el instrumento (el panel del sinte o caja de ritmos nativo, el VSTi o,
        en el Sampler, la muestra); luego envolvente/filtro y eco/arpegiador del Sampler, y MISC
        (pista de mezcladora, efectos del canal, piano roll, cambiar instrumento). */
    class ChannelSettings : public juce::Component, private juce::Timer
    {
    public:
        ChannelSettings (seq::SequencerEngine&, CreateView&, int channel);
        ~ChannelSettings() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        int getChannel() const noexcept { return channel; }

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        const int channel;
        seq::SampleChannel* sampler = nullptr;
        const void* instrument = nullptr;
        hw::Skin skin;
        hw::Look look;

        juce::Slider volKnob, panKnob, pitchKnob;
        juce::TextButton fxBtn { "FX" }, rollBtn { "PIANO ROLL" };
        struct Page { juce::String name; std::unique_ptr<juce::Component> comp; std::unique_ptr<juce::TextButton> tab; };
        std::vector<Page> pages;
        int current = 0;
        juce::Rectangle<int> topArea, nameArea, fxDisplay, tabArea, labelVol, labelPan, labelPitch;
        std::unique_ptr<juce::FileChooser> chooser;

        void addPage (const juce::String& name, juce::Component* c);
        void showPage (int i);
        juce::Component* makeMiscPage();
        void chooseMixerTrack();
        void timerCallback() override;
        static constexpr int topH = 78, tabH = 28;
    };
}
