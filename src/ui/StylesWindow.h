#pragma once
#include "seq/GenreStyles.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** ESTILOS: elige un genero y un estilo y se crea el beat completo en el Channel Rack (bateria,
        bajo, acordes y el resto de instrumentos, con sus efectos), el tempo y la cancion en la Playlist
        (intro, versos, coros, puente...). Son puntos de partida "al estilo de" cada genero, escritos en
        el programa: no contienen grabaciones, melodias ni letras de nadie. */
    class StylesWindow : public juce::Component
    {
    public:
        StylesWindow (seq::SequencerEngine&, CreateView&);
        void paint (juce::Graphics&) override;
        void resized() override;
        /** Crea el estilo elegido (tambien lo usan las pruebas). Devuelve el numero de canales creados. */
        int apply (bool thenPlay);
        void selectStyle (int index);

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::StringArray families;
        std::vector<int> visible;   // indices de genreStyles() de la familia elegida (o de la busqueda)
        int family = 0, current = -1;
        juce::TextEditor search;
        juce::ListBox familyList, styleList;
        juce::ToggleButton drums { "Bateria" }, instruments { "Instrumentos" }, song { "Cancion en la Playlist" },
                           replaceSong { "Reemplazar la cancion" }, tempo { "Tempo del estilo" };
        juce::ComboBox bank;
        juce::Slider transpose;
        juce::TextButton createBtn { "CREAR BEAT" }, listenBtn { "CREAR Y ESCUCHAR" }, randomBtn { "SORPRENDEME" };
        juce::Label info;

        void refilter();

        struct FamilyModel : juce::ListBoxModel
        {
            StylesWindow* w = nullptr;
            int getNumRows() override { return w->families.size(); }
            void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool sel) override;
            void selectedRowsChanged (int row) override { if (row >= 0) { w->family = row; w->search.clear(); w->refilter(); } }
        } familyModel;
        struct StyleModel : juce::ListBoxModel
        {
            StylesWindow* w = nullptr;
            int getNumRows() override { return (int) w->visible.size(); }
            void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool sel) override;
            void selectedRowsChanged (int row) override;
            void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { w->apply (true); }
        } styleModel;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StylesWindow)
    };
}
