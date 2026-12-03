#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Ventana de grooves: biblioteca (fabrica + analizados), analizador de loops y asignacion por canal. */
    class GrooveWindow : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        GrooveWindow (seq::SequencerEngine&, CreateView&, juce::AudioFormatManager&);
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::AudioFormatManager& formats;
        std::unique_ptr<juce::FileChooser> chooser;

        juce::ListBox list { "grooves", this };
        juce::Label title, info, report, chanLbl { {}, "Canal:" }, amountLbl { {}, "Cantidad (tiempo)" }, velLbl { {}, "Dinamica" },
                    bpmLbl { {}, "BPM del loop (0 = auto):" }, gridLbl { {}, "Rejilla:" }, current;
        juce::TextButton analyzeBtn { "Analizar loop de audio (WAV/AIFF/FLAC/MP3)..." }, applyBtn { "Aplicar al canal" }, applyAllBtn { "Aplicar a todos los canales" },
                         removeBtn { "Quitar del canal" }, removeAllBtn { "Quitar de todos" }, deleteBtn { "Borrar plantilla" }, renameBtn { "Renombrar..." };
        juce::ComboBox chanBox, gridBox;
        juce::Slider amount { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, velAmt { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                     bpmHint { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
        juce::ToggleButton adoptTempo { "Poner el tempo del proyecto al BPM del loop" };
        juce::Rectangle<int> graphArea;
        std::vector<double> lastOnsets;  // del ultimo analisis (para dibujarlos)
        double lastLoopSec = 0;

        int selected() const { return list.getSelectedRow(); }
        int getNumRows() override { return (int) engine.grooves.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool sel) override;
        void selectedRowsChanged (int) override { refreshInfo(); repaint(); }
        void timerCallback() override {}
        void refreshChannels();
        void refreshInfo();
        void analyzeFile (const juce::File&);
        void changed();
        int chosenChannel() const { return chanBox.getSelectedId() - 1; }
    };
}
