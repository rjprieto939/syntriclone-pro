#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Navegador de programas de la MPC con escaner (como el gestor de plugins): busca en segundo plano
        programas .xpm (expansiones Akai), programas propios .xsprog y carpetas de kits (NI y otros) en
        las carpetas elegidas, guarda la lista y deja buscar, filtrar por tipo, escuchar y cargar en un banco.
        Tambien lista los kits nativos (808/909/707, clasicos y latinos). */
    class ProgramBrowser : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        ProgramBrowser (seq::SequencerEngine&, CreateView&, juce::AudioFormatManager&);
        ~ProgramBrowser() override;
        void paint (juce::Graphics&) override;
        void resized() override;

        struct Entry { int kind = 0; juce::String name, folder, path; int index = -1; };   // kind: 0 xpm, 1 xsprog, 2 carpeta de kit, 3 nativo, 4 paquete .xpn
        /** Escaneo (tambien lo usan las pruebas): programas en las carpetas dadas. */
        static std::vector<Entry> scanFolders (const juce::Array<juce::File>&, std::atomic<bool>* cancel = nullptr, std::atomic<int>* progress = nullptr);
        static juce::File cacheFile();
        static juce::File foldersFile();

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::AudioFormatManager& formats;
        std::vector<Entry> all, shown;
        juce::ListBox list;
        juce::TextEditor search;
        juce::ComboBox typeBox, bankBox;
        juce::TextButton scanBtn { "ESCANEAR" }, deepBtn { "BUSCAR EN TODOS LOS DISCOS" }, addFolderBtn { "Agregar carpeta..." }, foldersBtn { "Carpetas..." },
                         loadBtn { "CARGAR EN EL BANCO" }, listenBtn { "Escuchar" };
        juce::Label status;
        std::unique_ptr<juce::FileChooser> chooser;
        class ScanThread;
        std::unique_ptr<ScanThread> scanner;
        std::atomic<int> scanProgress { 0 };

        void loadCache();
        void saveCache() const;
        void addNative();
        void filter();
        void loadSelected();
        void listenSelected();
        void startScan (bool deep = false);
        void timerCallback() override;
        int getNumRows() override { return (int) shown.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { list.selectRow (row); loadSelected(); }
        void selectedRowsChanged (int) override { repaint(); }
    };
}
