#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** TRUNCATE de la MPC: marca inicio y final de la muestra de un pad (arrastrando, con zoom,
        cruce por cero y escucha) y recorta para siempre lo que sobra, con micro-fundidos. */
    class TruncateEditor : public juce::Component
    {
    public:
        TruncateEditor (seq::SequencerEngine&, CreateView&, int pad);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        /** Recorta la muestra (lo usan tambien las pruebas). */
        static juce::AudioBuffer<float> truncate (const juce::AudioBuffer<float>&, int start, int end, double rate, float fadeMs);

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        int pad;
        juce::AudioBuffer<float> data;
        double rate = 44100.0;
        int start = 0, end = 0;
        juce::int64 viewStart = 0, viewLen = 1;
        bool dragEnd = false;
        juce::TextButton playBtn { "Escuchar region" }, applyBtn { "TRUNCATE (recortar)" }, cancelBtn { "Cancelar" }, zoomStartBtn { "Ver inicio" },
                         zoomEndBtn { "Ver final" }, fullBtn { "Ver todo" }, silenceBtn { "Quitar silencios" };
        juce::ToggleButton zeroBtn { "Cruce por cero" };
        juce::Slider fade { juce::Slider::LinearBar, juce::Slider::NoTextBox };
        juce::Label info;
        juce::Rectangle<int> waveArea() const;
        int xToSample (float x) const;
        float sampleToX (juce::int64 s) const;
        int snapZero (int s) const;
        void setView (juce::int64 s, juce::int64 len);
        void updateInfo();
    };
}
