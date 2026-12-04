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
        int folderFilter = -1;   // -1 = todas

        struct FolderModel : public juce::ListBoxModel
        {
            SampleBrowser* b = nullptr;
            int getNumRows() override { return b->folders.size() + 1; }
            void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool sel) override;
            void selectedRowsChanged (int row) override { b->folderFilter = row - 1; b->applyFilter(); }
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
