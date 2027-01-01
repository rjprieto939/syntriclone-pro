#include "ui/SampleBrowser.h"
#include "ui/CreateView.h"
#include "seq/KitImport.h"
#include "seq/BeatProject.h"

namespace syntri
{
using namespace juce;

namespace
{
    class ScanThread : public Thread
    {
    public:
        using Done = std::function<void (std::vector<File>, std::vector<SampleBrowser::Entry>)>;
        ScanThread (StringArray roots, Done done)
            : Thread ("XStudio Sample Scan"), folders (std::move (roots)), onDone (std::move (done)) {}
        void run() override
        {
            std::vector<File> found;
            auto exps = SampleBrowser::findExpansions();
            StringArray all (folders);
            for (auto& e : exps)
            {
                bool inside = false;
                for (auto& f : folders) if (File (e.path) == File (f) || File (e.path).isAChildOf (File (f))) inside = true;
                if (! inside) all.addIfNotAlreadyThere (e.path);
            }
            if (const auto lib = seq::BeatProject::kitLibraryDir().getChildFile ("Sonidos"); lib.isDirectory())
            {
                bool inside = false;
                for (auto& f : folders) if (lib == File (f) || lib.isAChildOf (File (f))) inside = true;
                if (! inside) all.addIfNotAlreadyThere (lib.getFullPathName());
            }
            for (auto& f : all)
            {
                if (threadShouldExit()) return;
                for (const auto& entry : RangedDirectoryIterator (File (f), true, "*", File::findFiles))
                {
                    if (threadShouldExit()) return;
                    if (SampleBrowser::isAudioFile (entry.getFile())) found.push_back (entry.getFile());
                    if (found.size() > 50000) break;
                }
            }
            std::sort (found.begin(), found.end(), [] (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
            for (auto& e : exps)
            {
                const File d (e.path);
                for (auto& f : found) if (f.isAChildOf (d)) ++e.count;
            }
            if (! threadShouldExit()) onDone (std::move (found), std::move (exps));
        }

    private:
        StringArray folders;
        Done onDone;
    };
}

std::vector<SampleBrowser::Entry> SampleBrowser::findExpansions()
{
    std::vector<Entry> out;
    auto isExp = [] (const File& d) {
        for (auto* nm : { "Expansion.xml", "expansion.xml", "EXPANSION.XML" }) if (d.getChildFile (nm).existsAsFile()) return true;
        return false;
    };
    auto hasXpm = [] (const File& d) {
        for (const auto& e : RangedDirectoryIterator (d, false, "*.xpm", File::findFiles)) { ignoreUnused (e); return true; }
        return false;
    };
    auto add = [&out] (const File& d) {
        for (auto& e : out) if (File (e.path) == d || d.isAChildOf (File (e.path))) return;
        Entry e; e.kind = 2; e.path = d.getFullPathName();
        e.label = seq::expansionNameFor (d);
        if (e.label.isEmpty()) e.label = d.getFileName();
        out.push_back (e);
    };
    for (auto& root : seq::expansionFolders())
    {
        if (isExp (root)) { add (root); continue; }
        // las expansiones suelen estar 1 o 2 niveles por debajo de la carpeta raiz
        bool any = false;
        for (const auto& e1 : RangedDirectoryIterator (root, false, "*", File::findDirectories))
        {
            const auto d1 = e1.getFile();
            if (isExp (d1) || hasXpm (d1)) { add (d1); any = true; continue; }
            for (const auto& e2 : RangedDirectoryIterator (d1, false, "*", File::findDirectories))
                if (isExp (e2.getFile())) { add (e2.getFile()); any = true; }
        }
        if (! any && hasXpm (root)) add (root);
    }
    std::sort (out.begin(), out.end(), [] (const Entry& a, const Entry& b) { return a.label.compareNatural (b.label) < 0; });
    return out;
}

void SampleBrowser::rebuildEntries()
{
    const auto keep = filterRoot;
    entries.clear();
    entries.push_back ({ "Todas las carpetas", {}, 0 });
    // los sonidos de los kits XStudio, una carpeta por categoria
    if (const auto lib = seq::BeatProject::kitLibraryDir().getChildFile ("Sonidos"); lib.isDirectory())
    {
        auto cats = lib.findChildFiles (File::findDirectories, false);
        std::sort (cats.begin(), cats.end(), [] (const File& a, const File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
        entries.push_back ({ "KITS XSTUDIO", {}, 1, cats.size() });
        entries.push_back ({ "Todos los de los kits", lib.getFullPathName(), 3 });
        for (auto& c : cats) entries.push_back ({ c.getFileName(), c.getFullPathName(), 3 });
    }
    entries.push_back ({ "EXPANSIONES MPC", {}, 1, (int) expansions.size() });
    for (auto& e : expansions) entries.push_back (e);
    if (expansions.empty()) entries.push_back ({ "(ninguna: Programas > Buscar en todos los discos)", {}, 1, -1 });
    entries.push_back ({ "MIS CARPETAS", {}, 1, folders.size() });
    for (auto& f : folders) entries.push_back ({ File (f).getFileName(), f, 3 });
    folderList.updateContent();
    int sel = 0;
    for (size_t i = 0; i < entries.size(); ++i) if (keep.isNotEmpty() && entries[i].path == keep) sel = (int) i;
    folderList.selectRow (sel, true, true);
    folderList.repaint();
}

void SampleBrowser::FolderModel::selectedRowsChanged (int row)
{
    if (! isPositiveAndBelow (row, (int) b->entries.size())) return;
    const auto& e = b->entries[(size_t) row];
    if (e.kind == 1) return;   // titulo: no filtra
    b->filterRoot = e.path;
    b->applyFilter();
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
            rebuildEntries();
            rescan();
        });
    };
    removeBtn.onClick = [this] {
        const int r = folderList.getSelectedRow();
        if (! isPositiveAndBelow (r, (int) entries.size()) || entries[(size_t) r].kind != 3) return;   // las expansiones no se quitan
        folders.removeString (entries[(size_t) r].path);
        saveFolders (folders);
        filterRoot = {};
        rebuildEntries();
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
    expFileTime = seq::expansionFoldersFile().getLastModificationTime();
    rebuildEntries();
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
    status.setText ("Buscando samples en " + String (folders.size()) + " carpetas y en las expansiones MPC...", dontSendNotification);
    SafePointer<SampleBrowser> safe (this);
    scanner = std::make_unique<ScanThread> (folders, [safe] (std::vector<File> found, std::vector<Entry> exps) {
        MessageManager::callAsync ([safe, found = std::move (found), exps = std::move (exps)]() mutable {
            if (safe == nullptr) return;
            {
                const ScopedLock sl (safe->listLock);
                safe->all = std::move (found);
            }
            safe->expansions = std::move (exps);
            safe->scanDone = true;
            safe->rebuildEntries();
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
    const String root = filterRoot;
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
    status.setText (folders.isEmpty() && all.empty() ? String ("Anade una carpeta con tus samples (+ Carpeta...)")
                                      : String ((int) shown.size()) + " de " + String ((int) all.size()) + " samples"
                                            + (scanDone.load() ? String() : String ("  (buscando...)"))
                                            + "   -   clic: escuchar   -   arrastrar: al rack o a un pad",
                    dontSendNotification);
}

void SampleBrowser::timerCallback()
{
    if (! scanDone.load()) { status.setText ("Buscando samples...", dontSendNotification); return; }
    // el escaneo de expansiones (Programas > Buscar en todos los discos) guarda carpetas nuevas: se muestran solas
    const auto t = seq::expansionFoldersFile().getLastModificationTime();
    if (t != expFileTime) { expFileTime = t; rescan(); }
}

void SampleBrowser::FolderModel::paintListBoxItem (int row, Graphics& g, int w, int h, bool sel)
{
    if (! isPositiveAndBelow (row, (int) b->entries.size())) return;
    const auto& e = b->entries[(size_t) row];
    if (e.kind == 1)
    {
        // titulo de seccion
        g.fillAll (theme::panel);
        g.setColour (e.count < 0 ? theme::textDim : theme::amber);
        g.setFont (e.count < 0 ? theme::uiFont (10.5f) : theme::uiFont (11.0f, true));
        g.drawText (e.label + (e.count > 0 ? "  (" + String (e.count) + ")" : String()), 6, 0, w - 8, h, Justification::centredLeft, true);
        return;
    }
    if (sel) g.fillAll (theme::waveBg.interpolatedWith (theme::wave, 0.22f));
    if (e.kind == 2)
    {
        // expansion de MPC: icono naranja y numero de sonidos
        g.setColour (theme::amber);
        g.fillRoundedRectangle (10.0f, h * 0.5f - 4.0f, 8.0f, 8.0f, 2.0f);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (12.0f));
        g.drawText (e.label, 24, 0, w - 70, h, Justification::centredLeft, true);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (10.0f));
        g.drawText (String (e.count), w - 46, 0, 40, h, Justification::centredRight);
        return;
    }
    g.setColour (sel || row == 0 ? theme::wave : theme::text);
    g.setFont (theme::uiFont (12.0f, row == 0));
    g.drawText (e.label, e.kind == 3 ? 14 : 8, 0, w - 16, h, Justification::centredLeft, true);
}

void SampleBrowser::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& f = shown[(size_t) row];
    if (selected) g.fillAll (theme::waveBg.interpolatedWith (theme::wave, 0.22f));
    g.setColour (selected ? theme::wave.brighter (0.4f) : theme::text);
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
