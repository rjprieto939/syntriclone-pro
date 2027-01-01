#include <set>
#include "ui/ProgramBrowser.h"
#include "ui/CreateView.h"
#include "seq/BeatProject.h"
#include "seq/KitImport.h"
#include "seq/LatinKits.h"
#include "seq/NativeSynths2.h"

namespace syntri
{
using namespace juce;
using namespace seq;

namespace
{
    const char* kindNames[] = { "Expansion MPC (.xpm)", "Programa propio", "Carpeta de kit", "Kit nativo", "Paquete .xpn (instalar)" };
    const Colour kindColours[] = { Colour (0xffff9a3c), theme::lcdText, Colour (0xff6ab8ff), Colour (0xffc78bff), Colour (0xffffe14d) };
    bool isAudio (const File& f) { return f.hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"); }
}

class ProgramBrowser::ScanThread : public Thread
{
public:
    ScanThread (ProgramBrowser& o, Array<File> d, bool deepSearch = false) : Thread ("Escaner de programas"), owner (o), dirs (std::move (d)), deep (deepSearch) {}
    void run() override
    {
        if (deep)
        {
            // busqueda profunda en todos los discos (como el gestor de plugins)
            phase = 1;
            roots = discoverExpansionRoots (&cancel, &owner.scanProgress);
            for (auto& r : roots) dirs.addIfNotAlreadyThere (r);
            phase = 2;
        }
        result = scanFolders (dirs, &cancel, &owner.scanProgress);
        done = true;
    }
    ProgramBrowser& owner;
    Array<File> dirs, roots;
    bool deep = false;
    std::atomic<int> phase { 2 };
    std::vector<Entry> result;
    std::atomic<bool> cancel { false }, done { false };
};

File ProgramBrowser::cacheFile() { return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("ProgramasMPC.xml"); }
File ProgramBrowser::foldersFile() { return expansionFoldersFile(); }

std::vector<ProgramBrowser::Entry> ProgramBrowser::scanFolders (const Array<File>& dirs, std::atomic<bool>* cancel, std::atomic<int>* progress)
{
    std::vector<Entry> out;
    std::set<String> seen;
    int count = 0;
    for (auto& d : dirs)
    {
        if (! d.isDirectory()) continue;
        for (const auto& it : RangedDirectoryIterator (d, true, "*", File::findFilesAndDirectories))
        {
            if (cancel != nullptr && cancel->load()) return out;
            if (progress != nullptr && (++count % 64) == 0) *progress = count;
            const auto f = it.getFile();
            if (it.isDirectory())
            {
                // carpeta de kit: 4..64 muestras de audio directamente dentro (kits de Native Instruments, librerias...)
                int audio = 0;
                for (const auto& c : RangedDirectoryIterator (f, false, "*", File::findFiles))
                    if (isAudio (c.getFile()) && ++audio > 64) break;
                if (audio >= 4 && audio <= 64 && seen.insert (f.getFullPathName()).second)
                    out.push_back ({ 2, f.getFileName(), f.getParentDirectory().getFileName(), f.getFullPathName(), -1 });
                continue;
            }
            if (f.hasFileExtension ("xpm") && seen.insert (f.getFullPathName()).second)
                out.push_back ({ 0, f.getFileNameWithoutExtension(), expansionNameFor (f), f.getFullPathName(), -1 });
            else if (f.hasFileExtension ("xpn") && seen.insert (f.getFullPathName()).second)
                out.push_back ({ 4, f.getFileNameWithoutExtension(), f.getParentDirectory().getFileName(), f.getFullPathName(), -1 });
            else if (f.hasFileExtension ("xsprog") && seen.insert (f.getFullPathName()).second)
                out.push_back ({ 1, f.getFileNameWithoutExtension(), f.getParentDirectory().getFileName(), f.getFullPathName(), -1 });
            if (out.size() > 20000) return out;
        }
    }
    std::sort (out.begin(), out.end(), [] (const Entry& a, const Entry& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    return out;
}

ProgramBrowser::ProgramBrowser (SequencerEngine& e, CreateView& o, AudioFormatManager& fm) : engine (e), owner (o), formats (fm)
{
    for (Component* c : { (Component*) &list, (Component*) &search, (Component*) &typeBox, (Component*) &bankBox, (Component*) &scanBtn,
                          (Component*) &addFolderBtn, (Component*) &foldersBtn, (Component*) &loadBtn, (Component*) &listenBtn, (Component*) &status })
        addAndMakeVisible (c);
    list.setModel (this);
    list.setRowHeight (24);
    list.setColour (ListBox::backgroundColourId, Colour (0xff12161a));
    search.setTextToShowWhenEmpty ("Buscar programa o kit...", Colours::grey);
    search.onTextChange = [this] { filter(); };
    typeBox.addItemList ({ "Todos los tipos", kindNames[0], kindNames[1], kindNames[2], kindNames[3], kindNames[4] }, 1);
    typeBox.setSelectedId (1, dontSendNotification);
    typeBox.onChange = [this] { filter(); };
    for (int b = 0; b < 4; ++b) bankBox.addItem ("Banco " + String::charToString ((juce_wchar) ('A' + b)), b + 1);
    bankBox.setSelectedId (engine.padBank.load() + 1, dontSendNotification);
    scanBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    scanBtn.setTooltip ("Busca programas y kits en las carpetas de expansiones (Akai, Native Instruments, las tuyas)");
    scanBtn.onClick = [this] { startScan(); };
    addAndMakeVisible (deepBtn);
    deepBtn.setColour (TextButton::buttonColourId, Colour (0xff5a4a1e));
    deepBtn.setTooltip ("Busca expansiones de MPC (carpetas Expansions, Expansion.xml, programas .xpm y paquetes .xpn) en TODOS los discos, como el gestor de plugins. Puede tardar unos minutos.");
    deepBtn.onClick = [this] { startScan (true); };
    addFolderBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Carpeta con programas o kits", File::getSpecialLocation (File::userDocumentsDirectory));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c) {
            if (! c.getResult().isDirectory()) return;
            StringArray lines;
            lines.addLines (foldersFile().loadFileAsString());
            lines.removeEmptyStrings();
            lines.addIfNotAlreadyThere (c.getResult().getFullPathName());
            foldersFile().getParentDirectory().createDirectory();
            foldersFile().replaceWithText (lines.joinIntoString ("\n"));
            startScan();
        });
    };
    foldersBtn.onClick = [this] {
        PopupMenu m;
        m.addSectionHeader ("Carpetas que se escanean");
        for (auto& d : expansionFolders()) m.addItem (d.getFullPathName(), false, false, [] {});
        m.addItem (BeatProject::programDir().getFullPathName() + "  (programas propios)", false, false, [] {});
        m.addSeparator();
        m.addItem ("Quitar las carpetas agregadas", [this] { foldersFile().deleteFile(); startScan(); });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (foldersBtn));
    };
    loadBtn.setColour (TextButton::buttonColourId, Colour (0xff2a4f7a));
    loadBtn.onClick = [this] { loadSelected(); };
    listenBtn.onClick = [this] { listenSelected(); };
    status.setFont (theme::monoFont (12.0f, true));
    status.setColour (Label::textColourId, theme::lcdText);
    loadCache();
    if (all.empty()) startScan();
    setSize (820, 600);
    startTimerHz (5);
}

ProgramBrowser::~ProgramBrowser()
{
    if (scanner != nullptr) { scanner->cancel = true; scanner->stopThread (4000); }
}

void ProgramBrowser::addNative()
{
    // kits nativos: siempre disponibles
    int idx = 0;
    for (auto& n : classicKitNames()) all.push_back ({ 3, n, "Kits clasicos", "classic", idx++ });
    idx = 0;
    for (auto& n : latinKitNames()) all.push_back ({ 3, n, "Kits latinos", "latin", idx++ });
    for (auto* id : { "dm808", "dm909", "dm707" })
    {
        auto inst = createNativeSynth (id);
        if (auto* dm = dynamic_cast<DrumMachine*> (inst.get()))
            for (auto& p : dm->getPresets())
                all.push_back ({ 3, String (id).substring (2) + " - " + p.name, "Caja de ritmos nativa", String ("drum:") + id + "|" + p.name, -1 });
    }
}

void ProgramBrowser::loadCache()
{
    all.clear();
    if (auto xml = XmlDocument::parse (cacheFile()))
        for (auto* x : xml->getChildIterator())
        {
            Entry en { x->getIntAttribute ("kind"), x->getStringAttribute ("name"), x->getStringAttribute ("folder"), x->getStringAttribute ("path"), -1 };
            if (en.kind == 2 ? File (en.path).isDirectory() : File (en.path).existsAsFile()) all.push_back (en);
        }
    // programas propios (siempre al dia)
    for (auto& f : BeatProject::programDir().findChildFiles (File::findFiles, true, "*.xsprog"))
        if (std::none_of (all.begin(), all.end(), [&f] (const Entry& x) { return x.path == f.getFullPathName(); }))
            all.push_back ({ 1, f.getFileNameWithoutExtension(), f.getParentDirectory().getFileName(), f.getFullPathName(), -1 });
    for (auto& f : BeatProject::kitLibraryPrograms())
        if (std::none_of (all.begin(), all.end(), [&f] (const Entry& x) { return x.path == f.getFullPathName(); }))
            all.push_back ({ 1, f.getFileNameWithoutExtension(), "Kits XStudio", f.getFullPathName(), -1 });
    addNative();
    filter();
}

void ProgramBrowser::saveCache() const
{
    XmlElement root ("PROGRAMS");
    for (auto& e : all)
    {
        if (e.kind == 3) continue;
        auto* x = root.createNewChildElement ("P");
        x->setAttribute ("kind", e.kind);
        x->setAttribute ("name", e.name);
        x->setAttribute ("folder", e.folder);
        x->setAttribute ("path", e.path);
    }
    cacheFile().getParentDirectory().createDirectory();
    root.writeTo (cacheFile());
}

void ProgramBrowser::startScan (bool deep)
{
    if (scanner != nullptr) { scanner->cancel = true; scanner->stopThread (4000); }
    auto dirs = expansionFolders();
    dirs.add (BeatProject::programDir());
    dirs.addIfNotAlreadyThere (BeatProject::kitLibraryDir().getChildFile ("Programas"));
    scanProgress = 0;
    scanner = std::make_unique<ScanThread> (*this, dirs, deep);
    scanner->startThread();
    status.setText ("Escaneando...", dontSendNotification);
}

void ProgramBrowser::timerCallback()
{
    if (scanner == nullptr) return;
    if (scanner->done.load())
    {
        auto res = std::move (scanner->result);
        if (! scanner->roots.isEmpty()) addExpansionFolders (scanner->roots);   // se recuerdan para los siguientes escaneos
        const int newRoots = scanner->roots.size();
        const bool wasDeep = scanner->deep;
        scanner->stopThread (1000);
        scanner.reset();
        all = std::move (res);
        saveCache();
        addNative();
        filter();
        if (wasDeep) status.setText (status.getText() + "  |  " + String (newRoots) + " carpetas de expansiones encontradas en los discos", dontSendNotification);
        return;
    }
    status.setText (scanner->phase.load() == 1 ? "Buscando expansiones en todos los discos... " + String (scanProgress.load()) + " carpetas revisadas"
                                               : "Escaneando... " + String (scanProgress.load()) + " archivos revisados", dontSendNotification);
}

void ProgramBrowser::filter()
{
    shown.clear();
    const auto q = search.getText().trim();
    const int kind = typeBox.getSelectedId() - 2;   // -1 = todos
    for (auto& e : all)
        if ((kind < 0 || e.kind == kind) && (q.isEmpty() || e.name.containsIgnoreCase (q) || e.folder.containsIgnoreCase (q)))
            shown.push_back (e);
    list.updateContent();
    list.repaint();
    int counts[5] {};
    for (auto& e : all) ++counts[jlimit (0, 4, e.kind)];
    if (scanner == nullptr)
        status.setText (String ((int) shown.size()) + " mostrados  |  " + String (counts[0]) + " expansiones, " + String (counts[1]) + " propios, "
                            + String (counts[2]) + " carpetas de kit, " + String (counts[3]) + " nativos" + (counts[4] > 0 ? ", " + String (counts[4]) + " paquetes .xpn" : String()), dontSendNotification);
}

void ProgramBrowser::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& e = shown[(size_t) row];
    g.fillAll (selected ? Colour (0xff2a4f7a) : (row % 2 ? Colour (0xff161b20) : Colour (0xff12161a)));
    g.setColour (kindColours[jlimit (0, 4, e.kind)]);
    g.fillRect (4, 5, 5, h - 10);
    g.setColour (Colours::white);
    g.setFont (theme::uiFont (13.0f, true));
    g.drawText (e.name, 16, 0, w / 2, h, Justification::centredLeft, true);
    g.setColour (Colours::white.withAlpha (0.55f));
    g.setFont (theme::uiFont (11.0f));
    g.drawText (e.folder + "   [" + kindNames[jlimit (0, 4, e.kind)] + "]", w / 2 + 16, 0, w / 2 - 20, h, Justification::centredLeft, true);
}

void ProgramBrowser::loadSelected()
{
    const int row = list.getSelectedRow();
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto e = shown[(size_t) row];
    const int bankPad = (bankBox.getSelectedId() - 1) * 16;
    MouseCursor::showWaitCursor();
    String msg;
    switch (e.kind)
    {
        case 0: { auto r = importMpcProgram (engine, File (e.path), formats, bankPad); msg = String (r.loaded) + " pads cargados" + (r.missing.isEmpty() ? String() : ", faltan " + String (r.missing.size())); break; }
        case 1: { String err; msg = BeatProject::loadProgram (engine, File (e.path), formats, err) ? String ("Programa cargado (64 pads)") : err; break; }
        case 2: { auto r = importFolderKit (engine, File (e.path), formats, bankPad); msg = String (r.loaded) + " pads cargados"; break; }
        case 4:
        {
            File to;
            String err;
            if (installXpn (File (e.path), to, err)) { addExpansionFolders ({ userExpansionsDir() }); msg = "Expansion instalada en " + to.getFullPathName(); MouseCursor::hideWaitCursor(); status.setText (msg, dontSendNotification); startScan(); return; }
            msg = err;
            break;
        }
        default:
            if (e.path == "classic") loadClassicKit (engine, e.index, bankPad);
            else if (e.path == "latin") loadLatinKit (engine, e.index, bankPad);
            else if (e.path.startsWith ("drum:"))
            {
                const auto spec = e.path.substring (5);
                BeatProject::loadDrumKitToPads (engine, spec.upToFirstOccurrenceOf ("|", false, false), spec.fromFirstOccurrenceOf ("|", false, false), bankPad);
            }
            msg = "Kit cargado";
            break;
    }
    MouseCursor::hideWaitCursor();
    engine.padBank = bankBox.getSelectedId() - 1;
    owner.refreshAll();
    owner.notify (e.name.toUpperCase());
    status.setText (e.name + ": " + msg, dontSendNotification);
}

void ProgramBrowser::listenSelected()
{
    // escucha el bombo y la caja del programa sin cargarlo: se carga en un sampler de prueba
    const int row = list.getSelectedRow();
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto e = shown[(size_t) row];
    File first;
    if (e.kind == 2)
    {
        for (const auto& c : RangedDirectoryIterator (File (e.path), false, "*", File::findFiles))
            if (isAudio (c.getFile()) && (first == File() || roleFromName (c.getFile().getFileName()) == 0)) first = c.getFile();
    }
    else if (e.kind == 0)
    {
        // el primer sample que se encuentre junto al programa
        for (const auto& c : RangedDirectoryIterator (File (e.path).getParentDirectory(), false, "*", File::findFiles))
            if (isAudio (c.getFile()) && c.getFile().getFileName().containsIgnoreCase (File (e.path).getFileNameWithoutExtension().substring (0, 6))) { first = c.getFile(); break; }
    }
    if (first.existsAsFile())
    {
        std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (first));
        if (r != nullptr)
        {
            const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 3));
            auto b = std::make_shared<AudioBuffer<float>> ((int) jlimit (1u, 2u, r->numChannels), len);
            r->read (b.get(), 0, len, 0, true, true);
            engine.previewAudio (b, r->sampleRate);
            status.setText ("Escuchando: " + first.getFileName(), dontSendNotification);
            return;
        }
    }
    status.setText ("Para escuchar un kit nativo, cargalo en un banco libre (p. ej. el D).", dontSendNotification);
}

void ProgramBrowser::paint (Graphics& g)
{
    g.fillAll (theme::background);
}

void ProgramBrowser::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (30);
    scanBtn.setBounds (top.removeFromLeft (110)); top.removeFromLeft (6);
    deepBtn.setBounds (top.removeFromLeft (190)); top.removeFromLeft (6);
    addFolderBtn.setBounds (top.removeFromLeft (140)); top.removeFromLeft (6);
    foldersBtn.setBounds (top.removeFromLeft (90)); top.removeFromLeft (10);
    typeBox.setBounds (top.removeFromRight (190)); top.removeFromRight (6);
    search.setBounds (top);
    r.removeFromTop (6);
    auto bottom = r.removeFromBottom (32);
    loadBtn.setBounds (bottom.removeFromRight (190));
    bottom.removeFromRight (6);
    bankBox.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (6);
    listenBtn.setBounds (bottom.removeFromRight (90));
    bottom.removeFromRight (6);
    status.setBounds (bottom);
    r.removeFromBottom (6);
    list.setBounds (r);
}
}
