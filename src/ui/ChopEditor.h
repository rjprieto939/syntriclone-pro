#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Auto-chop de loops estilo MPC / Slicex: carga un loop, lo corta por transitorios o en partes
        iguales y permite ajustar todo a mano (zoom, rejilla, mover / anadir / borrar / dividir cortes,
        escuchar cada corte, ganancia, reverse y fundidos por corte). Los cortes se asignan a los pads
        o se "explotan" a canales del Channel Rack (un canal Sampler por corte). */
    class ChopEditor : public juce::Component, private juce::ScrollBar::Listener
    {
    public:
        ChopEditor (seq::SequencerEngine&, CreateView&, juce::AudioFormatManager&);
        ~ChopEditor() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool keyPressed (const juce::KeyPress&) override;
        bool loadFile (const juce::File&);
        void setBuffer (const juce::AudioBuffer<float>&, double rate, const juce::String& name);

        // Acceso para las pruebas
        const std::vector<int>& getCuts() const { return cuts; }
        juce::AudioBuffer<float> makeSlice (int index) const;
        int explodeToChannels();

    private:
        struct SliceOpt { float gainDb = 0.0f, fadeInMs = 0.0f, fadeOutMs = 2.0f; bool reverse = false; };

        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::AudioFormatManager& formats;
        juce::AudioBuffer<float> loop;
        double rate = 44100.0;
        juce::String loopName;
        std::vector<int> cuts;
        std::vector<SliceOpt> opts;
        int dragCut = -1, selected = 0;
        juce::int64 viewStart = 0, viewLen = 1;
        std::unique_ptr<juce::FileChooser> chooser;

        juce::TextButton loadBtn { "Cargar loop..." }, assignBtn { "Asignar a los pads" }, explodeBtn { "Explotar a canales del rack" },
                         quantBtn { "Cuantizar cortes" }, zoomInBtn { "+" }, zoomOutBtn { "-" }, zoomAllBtn { "Ver todo" },
                         playBtn { "Escuchar corte" }, splitBtn { "Dividir" }, delBtn { "Borrar corte" };
        juce::ComboBox modeBox, partsBox, barsBox, padBox, gridBox;
        juce::Slider sens { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::Slider gainS { juce::Slider::LinearBar, juce::Slider::NoTextBox }, fadeInS { juce::Slider::LinearBar, juce::Slider::NoTextBox },
                     fadeOutS { juce::Slider::LinearBar, juce::Slider::NoTextBox };
        juce::ToggleButton makeSeq { "Crear secuencia con los cortes" }, setTempo { "Ajustar BPM al loop" },
                           zeroSnap { "Cruce por cero" }, revBtn { "Reverse" };
        juce::Label sensLbl { {}, "Sensibilidad" }, info, sliceLbl;
        juce::ScrollBar scroll { false };

        juce::Rectangle<int> waveArea() const;
        int xToSample (float x) const;
        float sampleToX (juce::int64 s) const;
        int sliceAt (int sample) const;
        int sliceEnd (int i) const { return i + 1 < (int) cuts.size() ? cuts[(size_t) i + 1] : loop.getNumSamples(); }
        int snap (int s) const;
        void recompute();
        void addCut (int s);
        void removeCut (int index);
        void select (int slice, bool audition);
        void audition (int slice);
        void startTimerAudition();
        int auditionToken = 0;
        void syncSliceControls();
        void setView (juce::int64 start, juce::int64 len);
        void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;
        void assign();
        void updateInfo();
    };
}
