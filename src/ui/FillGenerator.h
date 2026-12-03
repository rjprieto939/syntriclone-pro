#pragma once
#include "seq/Sequencer.h"
#include "seq/Fills.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Generador de fills y redobles: presets por estilo, rejilla para crear / editar el fill a mano,
        generador aleatorio, crescendo / humanizar / plato final, e insercion en el patron actual. */
    class FillGenerator : public juce::Component, private juce::ListBoxModel
    {
    public:
        FillGenerator (seq::SequencerEngine&, CreateView&);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;

        /** Inserta el fill actual en la pista del canal (lo usan tambien las pruebas). Devuelve las notas anadidas. */
        int insertIntoPattern();

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        std::vector<seq::FillPattern> presets;
        seq::FillPattern current;
        int paintVel = 96;
        bool paintErase = false;

        juce::ListBox list { "fills", this };
        juce::ComboBox resBox, beatsBox, channelBox, posBox, genStyleBox;
        juce::Slider density, crescendo, humanize;
        juce::ToggleButton crashBtn { "Plato + bombo al terminar" }, replaceBtn { "Reemplazar notas en esa zona" };
        juce::TextButton insertBtn { "Insertar en el patron" }, genBtn { "Generar" }, saveBtn { "Guardar como preset..." },
                         delBtn { "Borrar preset" }, captureBtn { "Capturar del patron" }, clearBtn { "Limpiar" };
        juce::Label title, hint;

        int getNumRows() override { return (int) presets.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override;

        juce::Rectangle<int> gridArea() const;
        bool cellAt (juce::Point<int>, int& step, int& role) const;
        void setCell (int step, int role, int vel);
        void setResolution (int spb);
        void setBeats (int beats);
        void reloadPresets (const juce::String& select = {});
        void syncControls();
        seq::DrumMap mapFor (int channel) const;
        juce::int64 fillStart() const;
    };
}
