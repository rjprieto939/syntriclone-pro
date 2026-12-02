#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Auto-chop de loops estilo MPC: carga un loop, lo corta por transitorios o en partes iguales,
        permite ajustar los cortes y los asigna a los pads (opcionalmente crea la secuencia). */
    class ChopEditor : public juce::Component
    {
    public:
        ChopEditor (seq::SequencerEngine&, CreateView&, juce::AudioFormatManager&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        bool loadFile (const juce::File&);
        void setBuffer (const juce::AudioBuffer<float>&, double rate, const juce::String& name);

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::AudioFormatManager& formats;
        juce::AudioBuffer<float> loop;
        double rate = 44100.0;
        juce::String loopName;
        std::vector<int> cuts;
        int dragCut = -1;
        std::unique_ptr<juce::FileChooser> chooser;

        juce::TextButton loadBtn { "Cargar loop..." }, assignBtn { "Asignar a los pads" };
        juce::ComboBox modeBox, partsBox, barsBox, padBox;
        juce::Slider sens { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ToggleButton makeSeq { "Crear secuencia con los cortes" }, setTempo { "Ajustar BPM al loop" };
        juce::Label sensLbl { {}, "Sensibilidad" }, info;

        juce::Rectangle<int> waveArea() const;
        int xToSample (float x) const;
        float sampleToX (int s) const;
        void recompute();
        void assign();
        void updateInfo();
    };
}
