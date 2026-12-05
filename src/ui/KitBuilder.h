#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Creador de kits: arma tus propios kits arrastrando samples (del navegador de la izquierda o del
        explorador de Windows) a los 16 pads de cada banco, ajusta nivel / afinacion / paneo / grupo de
        silencio de cada pad, y guarda el kit en "Mis kits" para cargarlo cuando quieras. Trabaja
        directamente sobre los pads de la MPC (lo que suena es lo que ves). */
    class KitBuilder : public juce::Component, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget,
                       private juce::ListBoxModel, private juce::Timer
    {
    public:
        KitBuilder (seq::SequencerEngine&, CreateView&, juce::AudioFormatManager&);
        ~KitBuilder() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;

        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("sample:"); }
        void itemDragMove (const SourceDetails& d) override { hoverPad = padAt (d.localPosition); repaint(); }
        void itemDragExit (const SourceDetails&) override { hoverPad = -1; repaint(); }
        void itemDropped (const SourceDetails& d) override;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void fileDragMove (const juce::StringArray&, int x, int y) override { hoverPad = padAt ({ x, y }); repaint(); }
        void fileDragExit (const juce::StringArray&) override { hoverPad = -1; repaint(); }
        void filesDropped (const juce::StringArray&, int x, int y) override;

        /** Pone un sample en un pad (tambien lo usan las pruebas). */
        bool assign (int pad, const juce::File&);
        /** Guarda el kit actual en "Mis kits" con ese nombre. */
        bool saveKit (const juce::String& name);
        static juce::File kitsDir();

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::AudioFormatManager& formats;
        int bank = 0, selected = 0, hoverPad = -1;
        juce::Array<juce::File> kits;

        juce::TextEditor kitName;
        juce::TextButton newBtn { "Kit nuevo (vacio)" }, saveBtn { "GUARDAR KIT" }, folderBtn { "Cargar carpeta (auto)..." }, loadSampleBtn { "Sample al pad..." },
                         clearPadBtn { "Vaciar pad" }, deleteKitBtn { "Borrar kit" }, loadKitBtn { "Cargar kit" };
        std::array<juce::TextButton, 4> bankBtns;
        juce::ListBox kitList { "mis kits", this };
        juce::Slider level { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, tune { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                     pan { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ComboBox muteGroup;
        juce::ToggleButton oneShot { "ONE SHOT" };
        juce::Label levelLbl { {}, "Nivel" }, tuneLbl { {}, "Afinar" }, panLbl { {}, "Paneo" }, groupLbl { {}, "Grupo mute" }, status;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::Rectangle<int> gridArea;

        int padAt (juce::Point<int>) const;
        juce::Rectangle<int> padRect (int i) const;
        void selectPad (int pad);
        void syncControls();
        void applyControls();
        void refreshKits();
        void loadKit (int row);

        int getNumRows() override { return kits.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool sel) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { loadKit (row); }
        void timerCallback() override { repaint (gridArea); }
    };
}
