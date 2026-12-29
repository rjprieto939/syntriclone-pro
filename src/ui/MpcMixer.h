#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;
    class PluginRack;

    /** Consola de Crear: maestro a la izquierda, una tira por canal del rack (o por pad) con su color,
        y a la derecha los efectos y el ecualizador del canal elegido. */
    class MpcMixer : public juce::Component, private juce::Timer
    {
    public:
        MpcMixer (seq::SequencerEngine&, CreateView&);
        ~MpcMixer() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

    private:
        struct Strip : public juce::Component
        {
            Strip (MpcMixer& m, int c, int p) : mixer (m), channel (c), pad (p) {}
            MpcMixer& mixer;
            int channel, pad;          // canal del rack (64 = maestro); pad = -1 si no es un pad
            juce::String number, name;
            juce::Colour colour;
            juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
            juce::Slider pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
            juce::Slider lo { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox }, hi { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
            juce::TextButton mute { "M" }, solo { "S" }, fx { "FX" };
            float meter[2] {}, hold[2] {};
            int holdTicks[2] {};
            bool master() const { return channel == 64; }
            void resized() override;
            void paint (juce::Graphics&) override;
            void mouseDown (const juce::MouseEvent&) override;
            juce::Rectangle<int> slotRect (int) const, meterArea() const;
        };
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::TextButton channelsTab { "CANALES" }, padsTab { "PADS" }, resetBtn { "Mixer a cero" }, playBtn { "PLAY" }, addFxBtn { "+ EFECTO / ABRIR LA CADENA" };
        juce::Viewport viewport;
        juce::Component holder;
        std::unique_ptr<Strip> masterStrip;
        std::vector<std::unique_ptr<Strip>> strips;
        juce::Slider eq[4];                    // graves, medios, frecuencia, agudos del canal elegido
        juce::Rectangle<int> sideArea, headArea, curveArea;
        bool showPads = false;
        int builtBank = -1, builtChannels = -1, selected = 0;   // canal elegido (64 = maestro)
        std::vector<float> scope;
        std::array<float, 40> bands {};
        juce::dsp::FFT fft { 10 };
        void rebuild();
        void select (int channel);
        void syncEq();
        juce::Rectangle<int> fxRect (int i) const { return { sideArea.getX() + 10, sideArea.getY() + 34 + i * 27, sideArea.getWidth() - 20, 24 }; }
        void timerCallback() override;
        void changed();
    };
}
