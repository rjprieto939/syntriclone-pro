// Onda -> maquinas: guarda el sonido abierto (o la seleccion) listo para el XS-10 (ASR), la MPC3000 y el XS-12.
#include "MainComponent.h"
#include "core/ProjectsFolder.h"
#include "app/MachineTabs.h"

using namespace juce;

namespace syntri
{
namespace
{
    // nombre corto y seguro para las maquinas (la MPC acepta 16 caracteres A-Z 0-9 _ - ! # &)
    String machineName (const String& title)
    {
        String out;
        for (auto c : File::createLegalFileName (title).upToLastOccurrenceOf (".", false, false).toUpperCase())
        {
            if (out.length() >= 16) break;
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') out += String::charToString (c);
            else if (c == ' ' || c == '.' || c == '(' || c == ')') out += "_";
        }
        return out.isEmpty() ? String ("SONIDO") : out;
    }

    std::vector<float> resampleMono (const AudioBuffer<float>& b, int64 start, int64 len, double fromRate, double toRate)
    {
        std::vector<float> mono ((size_t) len + 64, 0.0f);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int64 i = 0; i < len; ++i) mono[(size_t) i] += b.getSample (ch, (int) (start + i)) / (float) b.getNumChannels();
        if (std::abs (fromRate - toRate) < 0.5) { mono.resize ((size_t) len); return mono; }
        const double ratio = fromRate / toRate;
        std::vector<float> out ((size_t) std::max<int64> (1, (int64) std::floor ((double) len / ratio)), 0.0f);
        WindowedSincInterpolator interp;
        interp.process (ratio, mono.data(), out.data(), (int) out.size());
        return out;
    }

    bool writeWav (const File& f, const std::vector<float>& x, double rate, String& err)
    {
        f.deleteFile();
        std::unique_ptr<FileOutputStream> os (f.createOutputStream());
        if (os == nullptr) { err = "No se pudo escribir " + f.getFullPathName(); return false; }
        WavAudioFormat wav;
        std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 1, 16, {}, 0));
        if (w == nullptr) { err = "No se pudo crear el WAV"; return false; }
        os.release();
        const float* ch[1] = { x.data() };
        return w->writeFromFloatArrays (ch, 1, (int) x.size());
    }

    void put16 (uint8_t* p, int v) { p[0] = uint8_t (v); p[1] = uint8_t (v >> 8); }
    void put32 (uint8_t* p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = uint8_t (v >> (8 * i)); }

    // .SND de la MPC3000: cabecera de 38 bytes + PCM 16 bits mono 44,1 kHz (el mismo formato que escribe MPC3000 Studio)
    MemoryBlock makeMpcSnd (const String& name, const std::vector<float>& x)
    {
        const auto n = (uint32_t) x.size();
        MemoryBlock mb (38 + (size_t) n * 2, true);
        auto* h = static_cast<uint8_t*> (mb.getData());
        h[0] = 1; h[1] = 2;
        for (int i = 0; i < 16; ++i) h[2 + i] = (uint8_t) (i < name.length() ? (char) name[i] : ' ');
        h[0x13] = 100;
        put32 (h + 0x16, 0);
        put32 (h + 0x1a, n > 0 ? n - 1 : 0);
        put32 (h + 0x1e, n);
        put16 (h + 0x22, 0x07d0);
        put16 (h + 0x24, 1);
        for (uint32_t i = 0; i < n; ++i)
            put16 (h + 38 + i * 2, (int) std::lround (jlimit (-1.0f, 1.0f, x[i]) * 32767.0f));
        return mb;
    }
}

File MainComponent::machineSoundsFolder (const String& machine)
{
    auto d = projects::root().getParentDirectory().getChildFile ("Sonidos").getChildFile (machine);
    d.createDirectory();
    return d;
}

void MainComponent::saveSoundForMachine (int machine, int pad)
{
    const auto& b = doc.getBuffer();
    if (b.getNumSamples() == 0)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Guardar para las maquinas", "Abre o graba un sonido en la Onda primero.", {}, this);
        return;
    }
    const bool sel = doc.hasSelection();
    const int64 start = sel ? doc.getSelectionStart() : 0;
    const int64 len = sel ? doc.getSelectionLength() : b.getNumSamples();
    const String name = machineName (doc.getTitle());
    String err, msg;

    if (machine == 1)   // MPC3000
    {
        auto x = resampleMono (b, start, len, doc.getSampleRate(), 44100.0);
        float pk = 0; for (auto v : x) pk = jmax (pk, std::abs (v));
        if (pk > 1.0f) for (auto& v : x) v /= pk;
        const auto dir = machineSoundsFolder ("MPC3000");
        const auto snd = dir.getChildFile (name + ".SND");
        const auto mb = makeMpcSnd (name, x);
        if (! snd.replaceWithData (mb.getData(), mb.getSize()) || ! writeWav (dir.getChildFile (name + ".wav"), x, 44100.0, err))
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "MPC3000", err.isNotEmpty() ? err : "No se pudo guardar.", {}, this);
            return;
        }
        msg << "Guardado para la MPC3000 (44,1 kHz mono, " << String ((double) x.size() / 44100.0, 2) << " s):\n"
            << snd.getFullPathName() << "\n\nEl .SND es el formato de la propia MPC (copialo a un disco). El .wav sirve para "
            << "'Crear programa con WAV/MP3' de MPC3000 Studio, que lo pone en su disco SCSI.";
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "MPC3000", msg, {}, this);
        dir.startAsProcess();
        return;
    }

    if (machine == 2)   // XS-12 Turbo (27,5 kHz, 12 bits)
    {
        auto x = resampleMono (b, start, len, doc.getSampleRate(), 27500.0);
        float pk = 0; for (auto v : x) pk = jmax (pk, std::abs (v));
        for (auto& v : x) v = std::round ((pk > 1.0e-6f ? v / pk * 0.97f : v) * 2047.0f) / 2048.0f;
        const auto f = machineSoundsFolder ("XS-12").getChildFile (name + ".wav");
        if (! writeWav (f, x, 27500.0, err)) { AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "XS-12 Turbo", err, {}, this); return; }
        if (pad >= 0)
        {
            showXs12();
            const auto r = xs12->proc.dropSample (pad, f);
            xs12->editor->repaint();
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "XS-12 Turbo", r + "\n\nArchivo: " + f.getFullPathName(), {}, this);
        }
        else
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "XS-12 Turbo",
                                              "Guardado a 27,5 kHz / 12 bits (como lo sampleria la SP-12):\n" + f.getFullPathName()
                                              + "\n\nArrastralo a un pad del XS-12 Turbo.", {}, this);
            f.getParentDirectory().startAsProcess();
        }
        return;
    }

    // XS-10 (ASR-10): se guarda el WAV y la propia maquina lo samplea y lo graba en un disquete con SAVE INSTRUMENT
    auto x = resampleMono (b, start, len, doc.getSampleRate(), doc.getSampleRate());
    const auto dir = machineSoundsFolder ("XS-10");
    const auto wavFile = dir.getChildFile (name + ".wav");
    if (! writeWav (wavFile, x, doc.getSampleRate(), err)) { AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "XS-10", err, {}, this); return; }
    if (asrHost == nullptr)
    {
        asrHost = std::make_unique<asr10::Asr10Host>();
        asrHost->pauseWithoutAudio = true;
    }
    const auto img = dir.getChildFile (name + " (disco XS-10).img");
    if (asrHost->roms().complete() && asrHost->startDiskBuild ({ wavFile }, img, err))
        msg << "Creando un disquete del XS-10 con '" << name << "':\n" << img.getFullPathName()
            << "\n\nLa propia maquina samplea el sonido y lo guarda con SAVE INSTRUMENT. Cuando termine, el disco entra en la "
            << "disquetera del XS-10 (abre la sala XS-10 y cargalo con LOAD).";
    else
        msg << "Guardado el WAV para el XS-10:\n" << wavFile.getFullPathName() << "\n\n"
            << (err.isNotEmpty() ? err + "\n\n" : String())
            << "Para hacer el disquete hacen falta tus EPROM y el disco del sistema: abre la sala XS-10, elige la carpeta y "
            << "vuelve a guardar (o usa 'Crear disco con WAV/MP3' en la sala).";
    AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "XS-10 (ASR-10)", msg, {}, this);
}

void MainComponent::addMachineSaveMenu (PopupMenu& m)
{
    PopupMenu sub;
    const bool any = doc.getBuffer().getNumSamples() > 0;
    const String what = doc.hasSelection() ? " (la seleccion)" : "";
    sub.addItem ("XS-10 (ASR-10): disquete con el sonido" + what, any, false, [this] { saveSoundForMachine (0, -1); });
    sub.addItem ("MPC3000: .SND (y .wav para MPC3000 Studio)" + what, any, false, [this] { saveSoundForMachine (1, -1); });
    PopupMenu pads;
    for (int p = 0; p < 8; ++p) pads.addItem ("Pad " + String (p + 1), any, false, [this, p] { saveSoundForMachine (2, p); });
    pads.addSeparator();
    pads.addItem ("Solo guardar el WAV de 27,5 kHz", any, false, [this] { saveSoundForMachine (2, -1); });
    sub.addSubMenu ("XS-12 Turbo (SP-12)" + what, pads, any);
    sub.addSeparator();
    sub.addItem ("Abrir la carpeta de sonidos", [this] { machineSoundsFolder ({}).startAsProcess(); });
    m.addSubMenu ("Guardar sonido para XS-10 / MPC3000 / XS-12", sub);
}
}

// ============================================================================ MAQUINAS DE ESTUDIO
namespace syntri
{
void MainComponent::ensureMachineTabs()
{
    if (machineTabs == nullptr)
    {
        machineTabs = std::make_unique<MachineTabs>();
        machineTabs->onPick = [this] (int m) { showMachine (m); };
        machineTabs->midi.onClick = [this] { showStudio(); }; machineTabs->riddims.onClick = [this] { riddimMenu(); };
        machineTabs->full.onClick = [this] { setBig (true); }; machineTabs->lens.onClick = [this] { setLoupe (! loupe.on()); };
        addChildComponent (*machineTabs);
    }
    machineTabs->active = lastMachine; machineTabs->showRiddims (lastMachine >= 0 && lastMachine < 3);
    machineTabs->setVisible (true);
    machineTabs->toFront (false); studioConnect();
    machineTabs->repaint();
    if (tapeBar == nullptr) layoutTape ({});
}

int MainComponent::visibleMachine() const
{
    if (asrVisible()) return 0;
    if (xs12Visible()) return 1;
    if (mpcVisible()) return 2;
    if (xs81Visible()) return 3;
    if (xs50Visible()) return 4;
    if (xs01Visible()) return 5;
    if (kingVisible()) return 6;
    if (const int r = romVisible(); r >= 0) return 7 + r;
    if (tapeVisible()) return lastMachine == kDesk ? kDesk : kTape;
    return -1;
}

void MainComponent::showMachine (int m)
{
    if (m == 1) showXs12();
    else if (m == 2) showMpc();
    else if (m == 3) showXs81();
    else if (m == 4) showXs50();
    else if (m == 5) showXs01();
    else if (m == 6) showKing();
    else if (m >= 7 && m < 7 + romwaves::kMachines) showRom (m - 7);
    else if (m == kTape || m == kDesk) showTape (m == kDesk);
    else showAsr();
}

void MainComponent::hideAsrRoom()
{
    if (! asrVisible()) return;
    asrRoom->setVisible (false);
    asrMidi.host = nullptr;
    if (engine.getAuxSource() == &asrAux) engine.setAuxSource (auxBeforeAsr);
}

bool MainComponent::mpcVisible() const { return mpc != nullptr && mpc->backdrop->isVisible(); }

void MainComponent::hideMpc()
{
    if (! mpcVisible()) return;
    mpc->backdrop->setVisible (false);
    asrMidi.xs12 = nullptr;
    if (engine.getAuxSource() == &mpcAux) engine.setAuxSource (auxBeforeAsr);
    resized();
}

File MainComponent::findMpcVst3()
{
    const auto exeDir = File::getSpecialLocation (File::currentExecutableFile).getParentDirectory();
    const Array<File> cands {
        exeDir.getChildFile ("Plugins").getChildFile ("MPC3000 Studio").getChildFile ("MPC3000 Studio.vst3"),
        exeDir.getChildFile ("Plugins").getChildFile ("MPC3000 Studio.vst3"),
        exeDir.getChildFile ("MPC3000 Studio").getChildFile ("MPC3000 Studio.vst3"),
        File::getSpecialLocation (File::globalApplicationsDirectory).getChildFile ("Common Files").getChildFile ("VST3").getChildFile ("MPC3000 Studio.vst3"),
        File ("C:\\Program Files\\Common Files\\VST3\\MPC3000 Studio.vst3"),
        File::getSpecialLocation (File::userHomeDirectory).getChildFile (".vst3").getChildFile ("MPC3000 Studio.vst3") };
    for (auto& f : cands) if (f.exists()) return f.isSymbolicLink() ? f.getLinkedTarget() : f;
    return {};
}

void MainComponent::loadMpcPlugin (const File& vst3)
{
    mpc->error.clear();
    { std::unique_ptr<juce::SpinLock::ScopedLockType> l; if (studio_ != nullptr) l = std::make_unique<juce::SpinLock::ScopedLockType> (studio_->lock); mpcAux.proc = nullptr; }
    if (engine.getAuxSource() == &mpcAux) engine.setAuxSource (auxBeforeAsr);
    mpc->editor.reset();
    mpc->plugin.reset();
    if (! riddimLoading) restoreMpcDisk();
    if (! vst3.exists() || pluginHost == nullptr)
    {
        mpc->error = "No encuentro MPC3000 Studio. Viene en la carpeta Plugins\\MPC3000 Studio del paquete de XStudio; "
                     "tambien sirve la instalada en la carpeta VST3.";
        return;
    }
    VST3PluginFormat fmt;
    OwnedArray<PluginDescription> found;
    fmt.findAllTypesForFile (found, vst3.getFullPathName());
    if (found.isEmpty()) { mpc->error = "No pude leer " + vst3.getFullPathName(); return; }
    const auto info = engine.getLatencyInfo();
    const double sr = info.sampleRate > 0 ? info.sampleRate : 44100.0;
    const int block = jmax (64, engine.getBlockSize());
    String err;
    mpc->plugin = pluginHost->create (*found[0], sr, block, err);
    if (mpc->plugin == nullptr) { mpc->error = "MPC3000 Studio no se pudo cargar: " + err; return; }
    mpc->plugin->enableAllBuses();
    mpc->plugin->prepareToPlay (sr, block);
    mpcAux.preparedRate = sr;
    mpc->midi.reset (sr);
    mpc->editor.reset (mpc->plugin->createEditorIfNeeded());
    if (mpc->editor != nullptr) mpc->backdrop->addAndMakeVisible (*mpc->editor);
    props->getUserSettings()->setValue ("mpc3000Vst3", vst3.getFullPathName());
}

void MainComponent::layoutMpc (Rectangle<int> area)
{
    mpc->backdrop->setBounds (area);
    if (auto* ed = mpc->editor.get())
    {
        // el panel del plugin es una ventana nativa: se le cambia el tamano (si lo admite) manteniendo sus proporciones
        if (mpcAspect <= 0.0f) mpcAspect = (float) jmax (1, ed->getWidth()) / (float) jmax (1, ed->getHeight());
        int w = ed->getWidth(), h = ed->getHeight();
        if (ed->isResizable())
        {
            w = area.getWidth(); h = (int) (w / mpcAspect);
            if (h > area.getHeight()) { h = area.getHeight(); w = (int) (h * mpcAspect); }
            if (auto* c = ed->getConstrainer()) { w = jlimit (c->getMinimumWidth(), c->getMaximumWidth(), w); h = jlimit (c->getMinimumHeight(), c->getMaximumHeight(), h); }
            ed->setSize (w, h);
        }
        ed->setTopLeftPosition (jmax (0, (area.getWidth() - ed->getWidth()) / 2), jmax (0, (area.getHeight() - ed->getHeight()) / 2));
    }
}

void MainComponent::showMpc()
{
    if (mpc == nullptr)
    {
        mpc = std::make_unique<MpcRoom>();
        struct Backdrop : Component
        {
            MainComponent& owner;
            TextButton choose { "Elegir MPC3000 Studio.vst3..." };
            explicit Backdrop (MainComponent& o) : owner (o)
            {
                addChildComponent (choose);
                choose.onClick = [this]
                {
                    owner.chooser = std::make_unique<FileChooser> ("MPC3000 Studio.vst3", File ("C:\\Program Files\\Common Files\\VST3"), "*.vst3");
                    owner.chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectDirectories,
                                                    [this] (const FileChooser& fc)
                    {
                        if (fc.getResult() == File()) return;
                        owner.loadMpcPlugin (fc.getResult());
                        owner.hideMpc();
                        owner.showMpc();
                    });
                };
            }
            void paint (Graphics& g) override
            {
                g.fillAll (Colour (0xff1b1d22));
                if (owner.mpc != nullptr && owner.mpc->editor == nullptr)
                {
                    g.setColour (Colour (0xffe04a3a));
                    g.setFont (FontOptions (22.0f, Font::bold));
                    g.drawText ("MPC3000", getLocalBounds().withHeight (getHeight() / 2 - 20), Justification::centredBottom);
                    g.setColour (Colour (0xffc8ccd4));
                    g.setFont (FontOptions (14.0f));
                    g.drawFittedText (owner.mpc->error, getLocalBounds().reduced (60, 0).withTop (getHeight() / 2 - 10).withHeight (60), Justification::centred, 3);
                }
            }
            void resized() override { choose.setBounds (getLocalBounds().withSizeKeepingCentre (260, 32).translated (0, 70)); }
        };
        auto bd = std::make_unique<Backdrop> (*this);
        auto* raw = bd.get();
        mpc->backdrop = std::move (bd);
        addChildComponent (*mpc->backdrop);
        romwaves::exportMpc60Kit();      // los sonidos de la MPC60, para que la MPC3000 arranque con los mismos
        File f (props->getUserSettings()->getValue ("mpc3000Vst3"));
        if (! f.exists()) f = findMpcVst3();
        loadMpcPlugin (f);
        raw->choose.setVisible (mpc->editor == nullptr);
    }
    if (mpcVisible()) return;
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideAsrRoom();
    hideXs12();
    hideXs81();
    hideXs50();
    hideXs01();
    hideKing();
    hideRoms();
    if (xtrakerOwner != nullptr) xtrakerOwner->setVisible (false);
    waveView.setVisible (false);
    multiView->setVisible (false);
    createView->setVisible (false);
    createMode = false;
    lastMachine = 2;
    if (auto* bd = mpc->backdrop.get())
        for (auto* c : bd->getChildren())
            if (auto* b = dynamic_cast<TextButton*> (c)) b->setVisible (mpc->editor == nullptr);
    mpc->backdrop->setVisible (true);
    mpc->backdrop->toFront (false);
    ensureMachineTabs();
    if (mpc->plugin != nullptr)
    {
        mpcAux.tmp.setSize (jmax (2, mpc->plugin->getTotalNumOutputChannels(), mpc->plugin->getTotalNumInputChannels()), 16384);
        mpcAux.midiIn = &mpc->midi;
        mpcAux.proc = mpc->plugin.get();
        asrMidi.xs12 = &mpc->midi;
        if (engine.getAuxSource() != &mpcAux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&mpcAux); }
    }
    resized();
    spectralBtn.setEnabled (false);
    noteSectionChange (prev);
    commands.commandStatusChanged();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Maquinas de estudio: MPC3000]");
    enableAllMidiInputs();
    if (mpc->editor != nullptr) mpc->editor->grabKeyboardFocus();
}

// ---------------------------------------------------------------------------- M1, TR-707, HR-16, MPC60, PROTEUS, U-110 y DX100
int MainComponent::romVisible() const
{
    for (int i = 0; i < romwaves::kMachines; ++i) if (roms[(size_t) i] != nullptr && roms[(size_t) i]->backdrop->isVisible()) return i;
    return -1;
}

void MainComponent::hideRoms()
{
    hideTape();
    const int i = romVisible();
    if (i < 0) return;
    auto& r = *roms[(size_t) i];
    r.backdrop->setVisible (false);
    asrMidi.xs12 = nullptr;
    if (engine.getAuxSource() == &r.aux) engine.setAuxSource (auxBeforeAsr);
    resized();
}

void MainComponent::layoutRoms (juce::Rectangle<int> main)
{
    for (auto& r : roms) if (r != nullptr) { r->backdrop->setBounds (main); r->editor->setBounds (0, 0, main.getWidth(), main.getHeight()); }
}

void MainComponent::closeRoms()
{
    for (auto& r : roms)
    {
        if (r == nullptr) continue;
        if (engine.getAuxSource() == &r->aux) engine.setAuxSource (auxBeforeAsr);
        r->aux.proc = nullptr;
        r->editor.reset();
        r.reset();
    }
}

void MainComponent::showRom (int m)
{
    if (! isPositiveAndBelow (m, (int) romwaves::kMachines)) return;
    auto& r = roms[(size_t) m];
    if (r == nullptr)
    {
        r = std::make_unique<RomRoom>();
        struct Backdrop : Component { void paint (Graphics& g) override { g.fillAll (Colour (0xff1b1d22)); } };
        r->backdrop = std::make_unique<Backdrop>();
        r->proc = romwaves::make (m);
        r->editor.reset (r->proc->createEditorIfNeeded());
        r->editor->setResizable (false, false);
        r->backdrop->addAndMakeVisible (*r->editor);
        addChildComponent (*r->backdrop);
        r->midi.reset (44100.0); r->aux.index = 7 + m;
    }
    if (romVisible() == m) return;
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideAsrRoom();
    hideXs12();
    hideMpc();
    hideXs81();
    hideXs50();
    hideXs01();
    hideKing();
    hideRoms();
    lastMachine = 7 + m;
    if (xtrakerOwner != nullptr) xtrakerOwner->setVisible (false);
    waveView.setVisible (false);
    multiView->setVisible (false);
    createView->setVisible (false);
    createMode = false;
    r->backdrop->setVisible (true);
    r->backdrop->toFront (false);
    ensureMachineTabs();
    r->aux.tmp.setSize (jmax (2, r->proc->getTotalNumOutputChannels(), r->proc->getTotalNumInputChannels()), 16384);
    r->aux.midiIn = &r->midi;
    r->aux.proc = r->proc.get();
    asrMidi.xs12 = &r->midi;
    if (engine.getAuxSource() != &r->aux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&r->aux); }
    resized();
    spectralBtn.setEnabled (false);
    noteSectionChange (prev);
    commands.commandStatusChanged();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Maquinas de estudio: " + String (romwaves::kIds[m]) + "]");
    enableAllMidiInputs();
    r->editor->grabKeyboardFocus();
}

// ============================================================================ la maquina a toda la pantalla
void MainComponent::setBig (bool b)
{
    if (b == big || (b && visibleMachine() < 0)) return; big = b;
    if (JUCEApplicationBase::isStandaloneApp()) Desktop::getInstance().setKioskModeComponent (b ? getTopLevelComponent() : nullptr, false);
    resized(); repaint();
}
// el fondo de la maquina que se ve: lo que ocupa la pantalla y lo que mira la lupa
Component* MainComponent::machineRoom() const
{
    switch (visibleMachine())
    {
        case 0: return asrRoom.get(); case 1: return xs12->backdrop.get(); case 2: return mpc->backdrop.get(); case 3: return xs81->backdrop.get(); case 4: return xs50->backdrop.get(); case 5: return xs01->backdrop.get(); case 6: return king->backdrop.get(); case kTape: case kDesk: return tape->backdrop.get();
        default: if (const int r = romVisible(); r >= 0) return roms[(size_t) r]->backdrop.get(); return nullptr;
    }
}
Component* MainComponent::roomOf (int i) const
{
    auto of = [] (const auto& r) -> Component* { return r != nullptr ? r->backdrop.get() : nullptr; };
    switch (i) { case 0: return asrRoom.get(); case 1: return of (xs12); case 2: return of (mpc); case 3: return of (xs81); case 4: return of (xs50); case 5: return of (xs01); case 6: return of (king); default: return isPositiveAndBelow (i - 7, (int) roms.size()) ? of (roms[(size_t) (i - 7)]) : nullptr; }
}
void MainComponent::setLoupe (bool b)
{
    if (loupe.getParentComponent() == nullptr) { addChildComponent (loupe); loupe.target = [this]() -> Component* { return visibleMachine() == 2 ? nullptr : machineRoom(); }; }      // la MPC3000 es un plugin con su propia lupa en su barra
    loupe.set (b); if (machineTabs != nullptr) machineTabs->lens.setColour (TextButton::buttonColourId, Colour (b ? 0xff2f7fb8 : 0xff2a2d33));
}
// la sala de la maquina tapa menus, pestanas y barras: ocupa la ventana entera
void MainComponent::layoutBig()
{
    const auto m = getLocalBounds(); if (machineTabs != nullptr) machineTabs->setVisible (false); if (tapeBar != nullptr) tapeBar->setVisible (false); 
    switch (visibleMachine())
    {
        case 0: asrRoom->setBounds (m); break; case 1: layoutXs12 (m); break; case 2: layoutMpc (m); break; case 3: layoutXs81 (m); break; case 4: layoutXs50 (m); break; case 5: layoutXs01 (m); break; case 6: layoutKing (m); break; case kTape: case kDesk: layoutTape (m); break; default: layoutRoms (m); break;
    }
    auto* room = machineRoom();
    if (room != nullptr) room->toFront (false); bigExit.setBounds (getWidth() - 112, getHeight() - 30, 104, 22); bigExit.toFront (false);
}
bool MainComponent::keyPressed (const KeyPress& k)
{
    if (k.getKeyCode() == KeyPress::F8Key && visibleMachine() >= 0) { setLoupe (! loupe.on()); return true; }
    if (k.getKeyCode() == KeyPress::F11Key && visibleMachine() >= 0) { setBig (! big); return true; }
    if (k.getKeyCode() == KeyPress::escapeKey && big) { setBig (false); return true; } return false;
}
}
