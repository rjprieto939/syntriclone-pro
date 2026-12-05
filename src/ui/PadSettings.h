#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"
#include "ui/HardwareLook.h"

namespace syntri
{
    class CreateView;

    /** Ventana de ajustes de un pad (como los ajustes de canal de FL Studio): franja con PAN, VOL y PITCH,
        pestanas SMP (forma de onda con marcadores de inicio y final arrastrables, zoom, escuchar la
        region, quitar silencios, reverse, normalizar, recortar), INS (envolvente, filtro, disparo,
        voz, choke y grupo de mute) y FUNC (sample rate, bits, reverb, velocidad), y un teclado que toca
        el pad afinado. */
    class PadSettings : public juce::Component, private juce::Timer
    {
    public:
        PadSettings (seq::SequencerEngine&, CreateView&, int pad);
        ~PadSettings() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        int getPad() const noexcept { return pad; }

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        const int pad;
        hw::Skin skin;
        hw::Look look;
        juce::Slider panKnob, volKnob, pitchKnob;
        juce::Rectangle<int> topArea, nameArea, tabArea, keysArea, labelPan, labelVol, labelPitch;
        juce::TextButton tabs[3] { juce::TextButton ("SMP"), juce::TextButton ("INS"), juce::TextButton ("FUNC") };
        int current = 0;
        struct WaveView;
        std::unique_ptr<WaveView> wave;
        std::unique_ptr<juce::Component> insPage, funcPage;
        juce::TextButton playBtn { "ESCUCHAR" }, resetBtn { "TODO" }, silenceBtn { "QUITAR SILENCIOS" }, revBtn { "REVERSE" },
                         normBtn { "NORMALIZAR" }, cropBtn { "RECORTAR" }, loadBtn { "CARGAR..." }, waveBtn { "EDITAR EN ONDA" };
        juce::MidiKeyboardState keyState;
        std::unique_ptr<juce::MidiKeyboardComponent> keyboard;
        struct KeyListener;
        std::unique_ptr<KeyListener> keyListener;

        seq::Pad getPadData() const;
        void setPadData (const seq::Pad&);
        void showTab (int);
        void playRegion (int semis);
        void timerCallback() override;
        static constexpr int topH = 78, tabH = 28, keysH = 64;
    };
}
