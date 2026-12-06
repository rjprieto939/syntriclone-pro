#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Navegador de samples (como el de FL Studio): carpetas propias, busqueda por nombre en todas las
        subcarpetas, escucha al hacer clic y arrastrar el sonido al Channel Rack (canal nuevo o canal
        Sampler) o a un pad. Tambien botones para enviarlo sin arrastrar. */
    class SampleBrowser : public juce::Component, public juce::DragAndDropContainer, private juce::ListBoxModel, private juce::Timer
    {
    public:
        SampleBrowser (seq::SequencerEngine&, CreateView&);
        ~SampleBrowser() override;
        void paint (juce::Graphics&) override;
        void resized() override;

        /** Prefijo de la descripcion de arrastre ("sample:" + ruta). */
        static juce::String dragPrefix() { return "sample:"; }
        static juce::File foldersFile();
        static juce::StringArray loadFolders();
        static void saveFolders (const juce::StringArray&);
        static bool isAudioFile (const juce::File&);

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::StringArray folders;
        std::vector<juce::File> all, shown;
        juce::CriticalSection listLock;
        std::unique_ptr<juce::Thread> scanner;
        std::atomic<bool> scanDone { true };

        juce::ListBox folderList { "carpetas" }, fileList { "samples", this };
        juce::TextEditor search;
        juce::TextButton addBtn { "+ Carpeta..." }, removeBtn { "Quitar" }, rescanBtn { "Actualizar" }, toRackBtn { "Al rack (canal nuevo)" },
                         toPadBtn { "Al pad seleccionado" }, toSamplerBtn { "Al canal seleccionado" };
        juce::ToggleButton autoPlay { "Escuchar al seleccionar" };
        juce::Label status;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::String filterRoot;   // vacio = todas

    public:
        /** Lista de la izquierda: Todas, EXPANSIONES MPC (las que encuentra el escaneo; se quedan
            guardadas) y MIS CARPETAS. kind: 0 todas, 1 titulo, 2 expansion, 3 carpeta propia. */
        struct Entry { juce::String label, path; int kind = 0; int count = 0; };
        /** Expansiones de MPC instaladas (carpetas con Expansion.xml o con programas .xpm) dentro de las
            carpetas de expansiones conocidas (las fijas y las que el escaneo profundo recuerda). */
        static std::vector<Entry> findExpansions();
    private:
        std::vector<Entry> entries, expansions;
        juce::Time expFileTime;
        void rebuildEntries();

        struct FolderModel : public juce::ListBoxModel
        {
            SampleBrowser* b = nullptr;
            int getNumRows() override { return (int) b->entries.size(); }
            void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool sel) override;
            void selectedRowsChanged (int row) override;
        } folderModel;

        int getNumRows() override { return (int) shown.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;
        void timerCallback() override;

        void rescan();
        void applyFilter();
        void preview (const juce::File&);
        juce::File selectedFile() const;
    };
}
