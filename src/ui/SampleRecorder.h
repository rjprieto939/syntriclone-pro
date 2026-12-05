#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"
#include "core/LoopbackCapture.h"

namespace syntri
{
    class CreateView;

    /** SAMPLEAR (como el RECORD de la MPC): graba en un pad lo que suena en la computadora (cualquier
        programa, via WASAPI loopback), la salida de XStudio o las entradas de la tarjeta. Arranque por
        umbral, limite de tiempo, recorte automatico de silencios y normalizado. */
    class SampleRecorder : public juce::Component, private juce::Timer
    {
    public:
        SampleRecorder (seq::SequencerEngine&, CreateView&);
        ~SampleRecorder() override;
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        LoopbackCapture loopback;
        juce::ComboBox sourceBox, padBox, maxBox;
        juce::Slider threshold { juce::Slider::LinearBar, juce::Slider::NoTextBox };
        juce::ToggleButton autoStart { "Empezar al detectar sonido" }, trimBtn { "Quitar silencios" }, normBtn { "Normalizar" };
        juce::TextButton recBtn { "GRABAR" }, listenBtn { "Escuchar" }, saveBtn { "GUARDAR EN EL PAD" };
        juce::Label status;
        juce::AudioBuffer<float> recorded;
        int recordedLen = 0;
        double rate = 44100.0;
        bool armed = false, capturing = false;
        float level = 0;
        void startRec();
        void stopRec();
        juce::AudioBuffer<float> processed() const;
        void timerCallback() override;
    };
}
