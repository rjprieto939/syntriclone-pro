#include "ui/SampleBrowser.h"
#include "ui/CreateView.h"

namespace syntri
{
using namespace juce;

namespace
{
    class ScanThread : public Thread
    {
    public:
        ScanThread (StringArray roots, std::function<void (std::vector<File>)> done)
            : Thread ("XStudio Sample Scan"), folders (std::move (roots)), onDone (std::move (done)) {}
        void run() override
        {
            std::vector<File> found;
            for (auto& f : folders)
            {
                for (const auto& entry : RangedDirectoryIterator (File (f), true, "*", File::findFiles))
                {
                    if (threadShouldExit()) return;
                    if (SampleBrowser::isAudioFile (entry.getFile())) found.push_back (entry.getFile());
                    if (found.size() > 50000) break;
                }
            }
            std::sort (found.begin(), found.end(), [] (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
            if (! threadShouldExit()) onDone (std::move (found));
        }

    private:
        StringArray folders;
        std::function<void (std::vector<File>)> onDone;
    };
}

bool SampleBrowser::isAudioFile (const File& f)
{
    return f.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;wv");
}

File SampleBrowser::foldersFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("CarpetasDeSamples.txt");
}

StringArray SampleBrowser::loadFolders()
{
    StringArray s;
    s.addLines (foldersFile().loadFileAsString());
    s.removeEmptyStrings();
    s.trim();
    return s;
}

void SampleBrowser::saveFolders (const StringArray& s)
{
    foldersFile().getParentDirectory().createDirectory();
    foldersFile().replaceWithText (s.joinIntoString ("\n"));
}

SampleBrowser::SampleBrowser (seq::SequencerEngine& e, CreateView& o) : engine (e), owner (o)
{
    folderModel.b = this;
    folderList.setModel (&folderModel);
    for (auto* lb : { &folderList, &fileList })
    {
        lb->setColour (ListBox::backgroundColourId, theme::waveBg);
        lb->setRowHeight (22);
        addAndMakeVisible (lb);
    }
    fileList.setMultipleSelectionEnabled (false);
    search.setTextToShowWhenEmpty ("Buscar sonido (p. ej. kick, snare 808, vox)...", theme::textDim);
    search.onTextChange = [this] { applyFilter(); };
    search.onReturnKey = [this] { if (! shown.empty()) { fileList.selectRow (0); fileList.grabKeyboardFocus(); } };
    autoPlay.setToggleState (true, dontSendNotification);
    status.setFont (theme::uiFont (11.0f));
    status.setColour (Label::textColourId, theme::textDim);
    for (Component* c : { (Component*) &search, (Component*) &addBtn, (Component*) &removeBtn, (Component*) &rescanBtn, (Component*) &toRackBtn,
                          (Component*) &toPadBtn, (Component*) &toSamplerBtn, (Component*) &autoPlay, (Component*) &status })
        addAndMakeVisible (c);
    addBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Carpeta de samples", File::getSpecialLocation (File::userMusicDirectory));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c) {
            const auto d = c.getResult();
            if (! d.isDirectory() || folders.contains (d.getFullPathName())) return;
            folders.add (d.getFullPathName());
            saveFolders (folders);
            folderList.updateContent();
            rescan();
        });
    };
    removeBtn.onClick = [this] {
        const int r = folderList.getSelectedRow() - 1;
        if (! isPositiveAndBelow (r, folders.size())) return;
        folders.remove (r);
        saveFolders (folders);
        folderFilter = -1;
        folderList.updateContent();
        folderList.selectRow (0);
        rescan();
    };
    rescanBtn.onClick = [this] { rescan(); };
    toRackBtn.onClick = [this] { if (auto f = selectedFile(); f.existsAsFile()) owner.newSamplerChannel (f); };
    toPadBtn.onClick = [this] {
        if (auto f = selectedFile(); f.existsAsFile() && owner.onPadFileDropped) { owner.onPadFileDropped (engine.sixteenLevelsPad.load(), f); owner.refreshAll(); }
    };
    toSamplerBtn.onClick = [this] { if (auto f = selectedFile(); f.existsAsFile()) owner.setChannelSample (engine.selectedChannel.load(), f); };
    toRackBtn.setTooltip ("Crea un canal Sampler nuevo en el Channel Rack con este sonido (tambien puedes arrastrarlo)");
    toPadBtn.setTooltip ("Carga el sonido en el pad seleccionado de la MPC (tambien puedes arrastrarlo a un pad)");
    toSamplerBtn.setTooltip ("Reemplaza la muestra del canal Sampler seleccionado");
    folders = loadFolders();
    folderList.updateContent();
    folderList.selectRow (0);
    rescan();
    setSize (760, 560);
    startTimerHz (4);
}

SampleBrowser::~SampleBrowser()
{
    if (scanner != nullptr) scanner->stopThread (3000);
    fileList.setModel (nullptr);
    folderList.setModel (nullptr);
}

void SampleBrowser::rescan()
{
    if (scanner != nullptr) scanner->stopThread (3000);
    scanDone = false;
    status.setText ("Buscando samples en " + String (folders.size()) + " carpetas...", dontSendNotification);
    SafePointer<SampleBrowser> safe (this);
    scanner = std::make_unique<ScanThread> (folders, [safe] (std::vector<File> found) {
        MessageManager::callAsync ([safe, found = std::move (found)]() mutable {
            if (safe == nullptr) return;
            {
                const ScopedLock sl (safe->listLock);
                safe->all = std::move (found);
            }
            safe->scanDone = true;
            safe->applyFilter();
        });
    });
    scanner->startThread (Thread::Priority::low);
}

void SampleBrowser::applyFilter()
{
    StringArray words;
    words.addTokens (search.getText().toLowerCase(), " ", "\"");
    words.removeEmptyStrings();
    shown.clear();
    const String root = isPositiveAndBelow (folderFilter, folders.size()) ? folders[folderFilter] : String();
    {
        const ScopedLock sl (listLock);
        for (auto& f : all)
        {
            if (root.isNotEmpty() && ! f.isAChildOf (File (root))) continue;
            const auto name = f.getRelativePathFrom (File (root.isNotEmpty() ? root : f.getParentDirectory().getFullPathName())).toLowerCase()
                              + " " + f.getParentDirectory().getFileName().toLowerCase();
            bool ok = true;
            for (auto& w : words) if (! name.contains (w)) { ok = false; break; }
            if (ok) shown.push_back (f);
            if (shown.size() >= 5000) break;
        }
    }
    fileList.updateContent();
    fileList.repaint();
    status.setText (folders.isEmpty() ? String ("Anade una carpeta con tus samples (+ Carpeta...)")
                                      : String ((int) shown.size()) + " de " + String ((int) all.size()) + " samples"
                                            + (scanDone.load() ? String() : String ("  (buscando...)"))
                                            + "   -   clic: escuchar   -   arrastrar: al rack o a un pad",
                    dontSendNotification);
}

void SampleBrowser::timerCallback()
{
    if (! scanDone.load()) status.setText ("Buscando samples...", dontSendNotification);
}

void SampleBrowser::FolderModel::paintListBoxItem (int row, Graphics& g, int w, int h, bool sel)
{
    if (sel) g.fillAll (Colour (0xff1d3a26));
    g.setColour (row == 0 ? theme::cursor : theme::wave);
    g.setFont (theme::uiFont (12.0f, row == 0));
    g.drawText (row == 0 ? String ("Todas las carpetas") : File (b->folders[row - 1]).getFileName(), 8, 0, w - 10, h, Justification::centredLeft, true);
}

void SampleBrowser::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& f = shown[(size_t) row];
    if (selected) g.fillAll (Colour (0xff1d3a26));
    g.setColour (theme::wave);
    g.setFont (theme::uiFont (12.5f));
    g.drawText (f.getFileNameWithoutExtension(), 8, 0, w * 3 / 5, h, Justification::centredLeft, true);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (10.5f));
    g.drawText (f.getParentDirectory().getFileName() + "  ." + f.getFileExtension().substring (1).toUpperCase(), w * 3 / 5, 0, w * 2 / 5 - 6, h, Justification::centredRight, true);
}

File SampleBrowser::selectedFile() const
{
    const int r = fileList.getSelectedRow();
    return isPositiveAndBelow (r, (int) shown.size()) ? shown[(size_t) r] : File();
}

void SampleBrowser::preview (const File& f)
{
    if (owner.formats == nullptr) return;
    std::unique_ptr<AudioFormatReader> r (owner.formats->createReaderFor (f));
    if (r == nullptr) return;
    const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 30.0)); // escucha: hasta 30 s
    auto b = std::make_shared<AudioBuffer<float>> ((int) jlimit (1u, 2u, r->numChannels), len);
    r->read (b.get(), 0, len, 0, true, true);
    engine.previewAudio (b, r->sampleRate);
}

void SampleBrowser::selectedRowsChanged (int row)
{
    if (autoPlay.getToggleState() && isPositiveAndBelow (row, (int) shown.size()))
        preview (shown[(size_t) row]);
}

void SampleBrowser::listBoxItemDoubleClicked (int row, const MouseEvent&)
{
    if (isPositiveAndBelow (row, (int) shown.size())) preview (shown[(size_t) row]);
}

var SampleBrowser::getDragSourceDescription (const SparseSet<int>& rows)
{
    if (rows.isEmpty() || ! isPositiveAndBelow (rows[0], (int) shown.size())) return {};
    return dragPrefix() + shown[(size_t) rows[0]].getFullPathName();
}

void SampleBrowser::paint (Graphics& g)
{
    g.fillAll (theme::background);
}

void SampleBrowser::resized()
{
    if (getWidth() < 520)
    {
        // modo acoplado (columna estrecha a la izquierda de CREAR)
        auto r = getLocalBounds().reduced (4);
        search.setBounds (r.removeFromTop (24));
        r.removeFromTop (4);
        auto fl = r.removeFromTop (jmin (150, r.getHeight() / 4));
        auto lb = r.removeFromTop (24);
        addBtn.setBounds (lb.removeFromLeft (lb.getWidth() * 2 / 5).reduced (1, 1));
        removeBtn.setBounds (lb.removeFromLeft (lb.getWidth() / 2).reduced (1, 1));
        rescanBtn.setBounds (lb.reduced (1, 1));
        folderList.setBounds (fl);
        r.removeFromTop (4);
        auto bottom = r.removeFromBottom (24 * 3 + 22 + 6);
        status.setBounds (bottom.removeFromTop (20));
        autoPlay.setBounds (bottom.removeFromTop (24));
        auto b2 = bottom.removeFromTop (26);
        toRackBtn.setBounds (b2.removeFromLeft (b2.getWidth() / 2).reduced (1, 1));
        toPadBtn.setBounds (b2.reduced (1, 1));
        toSamplerBtn.setBounds (bottom.removeFromTop (26).reduced (1, 1));
        fileList.setBounds (r);
        return;
    }
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (28);
    search.setBounds (top);
    r.removeFromTop (6);
    auto bottom = r.removeFromBottom (58);
    status.setBounds (bottom.removeFromTop (22));
    bottom.removeFromTop (4);
    autoPlay.setBounds (bottom.removeFromLeft (170));
    toSamplerBtn.setBounds (bottom.removeFromRight (170).reduced (2, 0));
    toPadBtn.setBounds (bottom.removeFromRight (150).reduced (2, 0));
    toRackBtn.setBounds (bottom.removeFromRight (170).reduced (2, 0));
    auto left = r.removeFromLeft (200);
    auto lb = left.removeFromBottom (28);
    addBtn.setBounds (lb.removeFromLeft (96).reduced (1, 0));
    removeBtn.setBounds (lb.removeFromLeft (52).reduced (1, 0));
    rescanBtn.setBounds (lb.reduced (1, 0));
    folderList.setBounds (left.withTrimmedBottom (4));
    r.removeFromLeft (6);
    fileList.setBounds (r);
}
}
