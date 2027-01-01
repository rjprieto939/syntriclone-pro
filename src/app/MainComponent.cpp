#include "ui/ColourPanel.h"
#include "app/MainComponent.h"
#include "ui/HelpManual.h"
#include "../../plugins/common/MachineFiles.h"
#include "app/MachineTabs.h"
#include "seq/DawExport.h"
#include "ui/MixAssistantWindow.h"
#include "ui/TunerWindow.h"
#include "core/ProjectsFolder.h"
#include "fx/NativeInserts.h"
#include "seq/SampleChannel.h"
#include <set>
#include "ui/ToolWindow.h"
#include "ui/xtraker/XtrakerStudio.h"
#include "ui/UiPrefs.h"
#include "ui/xtraker/LinkDownloader.h"
#include "core/XtrakerEngine.h"
#include "ui/MidiTools.h"
#include "ui/ProcessMonitor.h"
#include "app/CommandIDs.h"
#include "dsp/NoiseReduction.h"
#include "seq/PluginInstrument.h"
#include "seq/BeatProject.h"
#include "seq/NativeSynths.h"

namespace syntri
{
using namespace juce;

namespace
{
    const char* audioWildcard = "*.wav;*.wave;*.aif;*.aiff;*.flac;*.ogg;*.mp3";

    String samplesToTime (int64 s, double sr) { return WaveformView::formatTime ((double) s / jmax (1.0, sr)); }
}

// ============================================================================
void StatusBar::paint (Graphics& g)
{
    auto r = getLocalBounds();
    g.fillAll (theme::panel);
    g.setFont (theme::uiFont (12.0f));
    const int n = jmax (1, texts.size());
    const int w = r.getWidth() / n;
    for (int i = 0; i < texts.size(); ++i)
    {
        auto cell = Rectangle<int> (i * w, 0, i == n - 1 ? r.getWidth() - i * w : w, r.getHeight()).reduced (1);
        if (i > 0) { g.setColour (theme::bevelLight.withAlpha (0.5f)); g.fillRect (cell.getX(), 5, 1, r.getHeight() - 10); }
        g.setColour (theme::textDim);
        g.drawText (texts[i], cell.reduced (6, 0), i == 0 ? Justification::centredLeft : Justification::centred);
    }
}

// ============================================================================
MainComponent::MainComponent (ApplicationCommandManager& cm)
    : commands (cm), menuBar (this), waveView (doc), transport (cm, engine), meter (engine)
{
    InAppWindow::setHost (this);   // todas las ventanas de herramientas viven DENTRO de la aplicacion
    formatManager.registerBasicFormats();

    PropertiesFile::Options opts;
    opts.applicationName = "SyntriClonePro";
    opts.filenameSuffix = ".settings";
    opts.folderName = "SyntriClonePro";
    opts.osxLibrarySubFolder = "Application Support";
    props = std::make_unique<ApplicationProperties>();
    props->setStorageParameters (opts);

    // Dispositivo de audio (WASAPI / DirectSound / ASIO) con estado guardado
    auto saved = props->getUserSettings()->getXmlValue ("audioDevice");
    // full duplex: por defecto se abren todas las entradas y salidas del dispositivo (p. ej. 12 x 10 en la TASCAM Model 12)
    auto err = engine.getDeviceManager().initialise (64, 64, saved.get(), true);
    firstAudioRun = saved == nullptr;
    if (saved != nullptr)
    {
        savedAudioXml = std::make_unique<XmlElement> (*saved);
        // si la tarjeta guardada (p. ej. USB o ASIO) aun no estaba lista al arrancar, se reintenta y no se pierde la configuracion
        auto wanted = saved->getStringAttribute ("audioOutputDeviceName");
        auto* cur = engine.getDeviceManager().getCurrentAudioDevice();
        if (wanted.isNotEmpty() && (cur == nullptr || cur->getName() != wanted))
            Timer::callAfterDelay (3000, [this] {
                if (savedAudioXml == nullptr || audioChangedByUser) return;
                auto* c = engine.getDeviceManager().getCurrentAudioDevice();
                if (c != nullptr && c->getName() == savedAudioXml->getStringAttribute ("audioOutputDeviceName")) return;
                engine.getDeviceManager().initialise (64, 64, savedAudioXml.get(), true);
            });
    }
    audioOpts.load (*props->getUserSettings());
    if (err.isNotEmpty())
        Logger::writeToLog ("Audio: " + err);
    // Una vez: pasar a un modo de baja latencia (Windows Audio de baja latencia y buffer pequeno) para tocar en vivo
    if (! props->getUserSettings()->getBoolValue ("latencyTuned2", false))
    {
        Logger::writeToLog ("Latencia: " + engine.optimiseLatency (false, 128));
        props->getUserSettings()->setValue ("latencyTuned2", true);
    }
    engine.setSource (&doc);
    engine.addChangeListener (this);
    initPlugins();
    doc.addChangeListener (this);

    addAndMakeVisible (menuBar);
    addAndMakeVisible (nav);
    nav.onSection = [this] (int s) { setSection (s); };
    nav.onBack = [this] { goBackSection(); };
    nav.lampState = [this] {
        if (engine.isRecording() || sequencer.isRecording() || midiRecording || take.active()) return 2;
        auto* xs = dynamic_cast<XtrakerStudio*> (xtrakerOwner.get());
        if (engine.isPlaying() || sequencer.isPlaying() || (xs != nullptr && xs->isPlayingAudio())) return 1;
        return 0;
    };
    for (auto* b : { &waveModeBtn, &multiModeBtn, &createModeBtn, &spectralBtn })
    {
        addChildComponent (b);   // las salas se eligen en la barra del estudio; el boton Espectral sigue visible
        b->setClickingTogglesState (false);
    }
    spectralBtn.setVisible (true);
    addAndMakeVisible (deskBtn);
    deskBtn.setTooltip ("Mesa de mezcla de esta sala: simple, RETRACKER analogica o RT-16D digital (cada sala la suya)");
    deskBtn.onClick = [this] { showDeskMenu(); };
    waveModeBtn.setTooltip ("Vista de onda (F12 alterna)");
    multiModeBtn.setTooltip ("Vista multipista (F12 alterna)");
    spectralBtn.setTooltip ("Vista espectral de frecuencias (Alt+S)");
    waveModeBtn.onClick = [this] { setMultitrackMode (false); };
    multiModeBtn.onClick = [this] { setMultitrackMode (true); };
    createModeBtn.onClick = [this] { setCreateMode (true); };
    createModeBtn.setTooltip ("Crear: secuenciador por pasos, pads, piano roll (F7)");
    spectralBtn.onClick = [this] { commands.invokeDirectly (cmd::viewSpectral, true); };
    for (auto* b : { &undoBtn, &redoBtn, &coloursBtn })
        addAndMakeVisible (b);
    coloursBtn.setColour (TextButton::buttonColourId, Colour (0xff0e7a9a));
    coloursBtn.setTooltip ("Tema y colores de toda la aplicacion, de los pasos y de cada canal");
    coloursBtn.onClick = [this] { ColourPanel::show (sequencer, createView->channelName (sequencer.selectedChannel.load()), coloursBtn); };
    for (auto* b : { &waveViewBtn, &specViewBtn }) addChildComponent (b);
    waveViewBtn.onClick = [this] { if (waveView.getDisplayMode() == WaveformView::DisplayMode::spectral) commands.invokeDirectly (cmd::viewSpectral, true); };
    specViewBtn.onClick = [this] { if (waveView.getDisplayMode() != WaveformView::DisplayMode::spectral) commands.invokeDirectly (cmd::viewSpectral, true); };
    undoBtn.setTooltip ("Deshacer (Ctrl+Z) - en la vista activa: onda, multipista o Crear");
    redoBtn.setTooltip ("Rehacer (Ctrl+Y)");
    undoBtn.onClick = [this] { commands.invokeDirectly (cmd::editUndo, true); };
    redoBtn.onClick = [this] { commands.invokeDirectly (cmd::editRedo, true); };

    {
        auto* dev = engine.getDeviceManager().getCurrentAudioDevice();
        session.reset (dev != nullptr ? dev->getCurrentSampleRate() : 44100.0, 8);
    }
    multiView = std::make_unique<MultitrackView> (session, formatManager, commands);
    multiView->isPlaying = [this] { return engine.isPlaying() && multitrackMode; };
    multiView->getPlayPosition = [this] { return engine.getPosition(); };
    multiView->getFxTargets = [this] (int track) {
        std::vector<std::pair<String, String>> out;
        const auto& tracks = session.getState().tracks;
        if (! isPositiveAndBelow (track, (int) tracks.size())) return out;
        auto* rack = rackForKey (tracks[(size_t) track].uid, tracks[(size_t) track].name, false);
        if (rack == nullptr) return out;
        for (int sl = 0; sl < rack->size(); ++sl)
            for (int p = 0; p < jmin (128, rack->getNumParameters (sl)); ++p)
                out.push_back ({ "fx:" + String (sl) + ":" + String (p), rack->getSlotName (sl) + " - " + rack->getParameterName (sl, p) });
        return out;
    };
    multiView->getNumInputs = [this] {
        auto* d = engine.getDeviceManager().getCurrentAudioDevice();
        return d != nullptr ? d->getActiveInputChannels().countNumberOfSetBits() : 2;
    };
    multiView->getInputNames = [this] { return engine.getActiveInputNames(); };
    multiView->onOpenRack = [this] (int t) { openTrackRack (t); };
    multiView->onAddMidiTrack = [this] { showAddMidiTrackMenu(); };
    multiView->onEditMidiClip = [this] (int id) { openMidiClipEditor (id); };
    multiView->getTimingCorrect = [this] { return sequencer.timingCorrect; };
    multiView->onError = [this] (const String& e) { AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "XStudio Suite", e, {}, this); };
    multiView->onEditClipInWave = [this] (const Clip& c) {
        if (c.audio == nullptr) return;
        confirmDiscard ([this, c] {
            const auto s0 = (int) (c.offset * session.getSampleRate());
            const auto n = (int) (c.length * session.getSampleRate());
            AudioBuffer<float> part (c.audio->buffer.getNumChannels(), jmax (0, jmin (n, c.audio->buffer.getNumSamples() - s0)));
            for (int ch = 0; ch < part.getNumChannels(); ++ch)
                part.copyFrom (ch, 0, c.audio->buffer, ch, s0, part.getNumSamples());
            doc.setContent (std::move (part), session.getSampleRate(), {});
            setMultitrackMode (false);
            waveView.zoomFull();
        });
    };
    session.addChangeListener (this);

    if (sequencer.getNumInstruments() <= 1)
        sequencer.addDefaultInstruments(); // Bajo 303, FM DX100 y Pluck listos en el rack
    createView = std::make_unique<CreateView> (sequencer);
    rackConsole = std::make_unique<rtui::RackConsoleManager> (sequencer, [this] (int i) { return createView != nullptr ? createView->channelName (i) : "Canal " + String (i + 1); });
    {
        rtui::ConsoleTarget t;
        t.title = "CONSOLA RETRACKER  -  Multipista"; t.prefKey = "mtConsole"; t.what = "el Multipista";
        t.attach = [this] (rtc::Console* c) { session.setConsole (c); };
        t.lock = [this]() -> SpinLock& { return session.getConsoleLock(); };
        t.rate = [this] { return session.getSampleRate(); };
        t.tempo = [this] { return sequencer.getTempo(); };
        t.count = [this] { return (int) session.getState().tracks.size(); };
        t.name = [this] (int i) { const auto& tr = session.getState().tracks; return isPositiveAndBelow (i, (int) tr.size()) && tr[(size_t) i].name.isNotEmpty() ? tr[(size_t) i].name : "Pista " + String (i + 1); };
        t.colour = [this] (int i) { const auto& tr = session.getState().tracks; return isPositiveAndBelow (i, (int) tr.size()) ? Colour (tr[(size_t) i].colour) : Colours::grey; };
        t.playing = [this] { return engine.isPlaying() && multitrackMode; };
        t.position = [this] { return (double) engine.getPosition() / jmax (1.0, session.getSampleRate()); };
        mtConsole = std::make_unique<rtui::RackConsoleManager> (std::move (t));
    }
    {
        // la Onda tambien puede sonar por la consola (un canal estereo)
        rtui::ConsoleTarget t;
        t.title = "CONSOLA  -  Onda"; t.prefKey = "waveConsole"; t.what = "la Onda";
        t.attach = [this] (rtc::Console* c) { { const SpinLock::ScopedLockType sl (waveOut.lock); waveOut.console = c; } updateWaveOutput(); };
        t.lock = [this]() -> SpinLock& { return waveOut.lock; };
        t.rate = [this] { return jmax (8000.0, engine.getDeviceSampleRate()); };
        t.tempo = [this] { return sequencer.getTempo(); };
        t.count = [] { return 1; };
        t.name = [this] (int) { return doc.isEmpty() ? String ("Onda") : doc.getTitle(); };
        t.colour = [] (int) { return Colour (0xff3ec8ff); };
        t.playing = [this] { return engine.isPlaying() && ! multitrackMode && ! createMode; };
        t.position = [this] { return (double) engine.getPosition() / jmax (1.0, doc.getSampleRate()); };
        waveConsole = std::make_unique<rtui::RackConsoleManager> (std::move (t));
    }
    createView->onPlayStart = [this] { engine.stop(); doPlay (false); };
    createView->onPlay = [this] { if (! engine.isPlaying()) doPlay (false); };
    createView->onStop = [this] { doStop(); };
    createView->onAddChannelInsert = [this] (int ch, const String& nativeId) {
        for (auto& d : fx::nativeInsertDescriptions())
            if (d.fileOrIdentifier == "native:" + nativeId)
                if (auto* r = channelFxRack (ch, true))
                {
                    String err;
                    r->add (d, err);
                }
    };
    createView->onApplyStyleFx = [this] (const std::vector<std::pair<int, String>>& list) {
        for (auto& [ch, spec] : list) applyFxSpec (ch, spec);
    };
    createView->onCalibrated = [this] (float ms) {
        // el desfase medido se suma al ajuste automatico de la compensacion de grabacion
        audioOpts.recCalibMs = jlimit (-200.0f, 300.0f, audioOpts.recCalibMs + ms);
        if (audioOpts.recCompMode == 2) audioOpts.recCompMode = 0;
        audioOpts.save (*props->getUserSettings());
        props->saveIfNeeded();
    if (InAppWindow::host() == this) InAppWindow::setHost (nullptr);
        updateLiveRecordCompensation();
    };
    createView->onRecord = [this] { if (! sequencer.isRecording()) doRecord(); else doStop(); };
    createView->onAddVsti = [this] { addVstiChannel(); };
    createView->machineMenu = [this] (int ch) { return pluginHost != nullptr ? pluginHost->machineMenu ([this, ch] (const PluginDescription& d) { placeVsti (d, ch); }) : PopupMenu(); };
    createView->onReplaceWithVsti = [this] (int ch) { addVstiChannel (ch); };
    createView->onExportChannelsToMultitrack = [this] (bool splitPads) { exportChannelsToMultitrack (splitPads); };
    createView->onExportPlaylistTracks = [this] { exportPlaylistTracksToMultitrack(); };
    createView->onEditPadInWave = [this] (int pad) { editPadInWave (pad); };
    createView->onEditChannelInWave = [this] (int ch) { editChannelInWave (ch); };
    createView->onXtraker = [this] (const File& f, bool clone) { showXtraker (f, clone); };
    createView->onOpenChannelFx = [this] (int idx) { openChannelFx (idx); };
    createView->fxRackFor = [this] (int idx) { return channelFxRack (idx, false); };
    padReturnBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    padReturnBtn.onClick = [this] { returnPadFromWave (true); };
    padCancelBtn.onClick = [this] { returnPadFromWave (false); };
    addChildComponent (padReturnBtn);
    addChildComponent (padCancelBtn);
    createView->onControllerMapChanged = [this] (const String& m) { props->getUserSettings()->setValue ("controllerMap", m); };
    createView->onExportMidi = [this] {
        chooser = std::make_unique<FileChooser> ("Exportar MIDI", File (props->getUserSettings()->getValue ("lastDir")).getChildFile ("Secuencia.mid"), "*.mid");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc) {
            if (fc.getResult() == File()) return;
            String err;
            if (! sequencer.exportMidi (fc.getResult().withFileExtension ("mid"), err))
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Exportar MIDI", err, {}, this);
        });
    };
    createView->onRenderToWave = [this] {
        auto buf = renderSequence (1);
        const double sr = sequencer.getSourceSampleRate();
        confirmDiscard ([this, buf, sr] () mutable {
            doc.setContent (AudioBuffer<float> (2, 0), sr, {});
            doc.replaceRange (0, 0, buf, "Renderizar secuencia");
            setMultitrackMode (false);
            waveView.zoomFull();
        });
    };
    createView->onRenderToMultitrack = [this] {
        auto buf = renderSequence (1);
        auto audio = session.makeAudio (std::move (buf), sequencer.getSourceSampleRate(), sequencer.currentSequence().name);
        int t = session.addTrack();
        if (t < 0) t = session.selectedTrack;
        setMultitrackMode (true);
        multiView->insertAudio (audio, t, session.cursor, "Insertar secuencia");
    };
    createView->onExportStems = [this] { exportCreateStems(); };
    createView->onLoadPadSample = [this] (int pad) {
        chooser = std::make_unique<FileChooser> ("Cargar muestra en el pad", File (props->getUserSettings()->getValue ("lastDir")), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, pad] (const FileChooser& fc) {
            String err;
            if (fc.getResult().existsAsFile() && ! seq::BeatProject::loadPadSample (sequencer, pad, fc.getResult(), formatManager, err))
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Pad", err, {}, this);
            createView->refreshAll();
        });
    };
    createView->onPadFileDropped = [this] (int pad, const File& f) {
        String err;
        if (! seq::BeatProject::loadPadSample (sequencer, pad, f, formatManager, err))
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Pad", err, {}, this);
        createView->refreshAll();
    };
    auto saveBeat = [this] (bool as) {
        auto doSave = [this] (const File& f) {
            String err;
            syncFxTextFromRacks();
            if (! seq::BeatProject::save (sequencer, f, err) || ! f.existsAsFile())
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Guardar proyecto",
                                                  "No se pudo guardar en " + f.getFullPathName() + "\n" + err, {}, this);
            else
            {
                props->getUserSettings()->setValue ("beatFile", f.getFullPathName());
                props->getUserSettings()->setValue ("lastDir", f.getParentDirectory().getFullPathName());
                props->saveIfNeeded();
                createView->notify ("GUARDADO: " + f.getFileName());
                updateTitle();
            }
        };
        const File cur (props->getUserSettings()->getValue ("beatFile"));
        if (! as && cur.existsAsFile()) { doSave (cur); return; }
        // todos los proyectos van a la carpeta de proyectos de XStudio (Proyectos\Crear)
        const auto startDir = projects::dir ("Crear");
        chooser = std::make_unique<FileChooser> ("Guardar proyecto de Crear", cur.existsAsFile() && ! cur.isAChildOf (projects::dir ("Autoguardado")) ? cur
                                                 : projects::freshName (startDir, "Beat", ".scbeat"), "*.scbeat");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [doSave] (const FileChooser& fc) {
            if (fc.getResult() != File()) doSave (fc.getResult().withFileExtension ("scbeat"));
        });
    };
    createView->onSaveProject = [saveBeat] { saveBeat (false); };
    createView->onSaveProjectAs = [saveBeat] { saveBeat (true); };
    createView->onOpenProject = [this] {
        chooser = std::make_unique<FileChooser> ("Abrir proyecto de Crear", projects::dir ("Crear"), "*.scbeat");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
            if (! fc.getResult().existsAsFile()) return;
            engine.stop();
            String err;
            const bool ok = seq::BeatProject::load (sequencer, fc.getResult(), formatManager,
                [this] (const PluginDescription& d, String& e) { return pluginHost->create (d, jmax (8000.0, preparedRate), jmax (256, preparedBlock), e); }, err);
            if (ok) { props->getUserSettings()->setValue ("beatFile", fc.getResult().getFullPathName()); updateTitle(); rebuildFxRacksFromText(); }
            if (! ok || err.isNotEmpty())
                AlertWindow::showMessageBoxAsync (ok ? MessageBoxIconType::InfoIcon : MessageBoxIconType::WarningIcon, "Abrir proyecto", err, {}, this);
            createView->refreshAll();
            createView->clearHistory();
        });
    };
    createView->onHistoryChanged = [this] { ++beatEdits; commands.commandStatusChanged(); };
    {
        // autoguardado: cada 2 minutos, si hubo cambios, una copia del beat en Proyectos\Autoguardado
        struct AutoTimer : Timer { std::function<void()> fn; void timerCallback() override { fn(); } };
        auto t = std::make_unique<AutoTimer>();
        t->fn = [this] { autosaveBeat(); };
        t->startTimer (120000);
        autosaveTimer = std::move (t);
    }
    createView->formats = &formatManager;
    createView->audioEngine = &engine;
    createView->clearHistory();
    createView->onNewProject = [this] {
        sequencer.engineColour = 1.0f;
        engine.stop();
        for (auto& t : sequencer.fxText) t = {};
        rebuildFxRacksFromText();
        sequencer.stop();
        sequencer.resetInstruments();
        auto& v = sequencer.edit();
        v.clear();
        v.push_back (seq::Sequence());
        sequencer.editSong() = seq::Song();
        sequencer.grooves = seq::factoryGrooves();
        sequencer.channelGroove.fill (seq::GrooveSetting());
        sequencer.songMode = false;
        sequencer.setCurrentSequence (0);
        sequencer.padChannel = 0;
        sequencer.selectedChannel = 0;
        for (auto& v2 : sequencer.channelVolume) v2 = 1.0f;
        for (auto& p2 : sequencer.channelPan) p2 = 0.0f;
        sequencer.setTempo (90.0);
        sequencer.addDefaultInstruments();
        props->getUserSettings()->setValue ("beatFile", String());
        createView->refreshAll();
        createView->clearHistory();
    };
    addChildComponent (*createView);

    addAndMakeVisible (waveView);
    addChildComponent (*multiView);
    addAndMakeVisible (transport);
    addAndMakeVisible (meter);
    addAndMakeVisible (status);

    waveView.isPlaying = [this] { return engine.isPlaying() && ! multitrackMode; };
    waveView.getPlayPosition = [this] { return previewActive ? livePreview.mapToDoc (engine.getPosition()) : engine.getPosition(); };
    waveView.onViewChanged = [this] { updateStatus(); };
    waveView.onContextMenu = [this] (const MouseEvent&) {
        PopupMenu m;
        m.addCommandItem (&commands, cmd::editCut);
        m.addCommandItem (&commands, cmd::editCopy);
        m.addCommandItem (&commands, cmd::editPaste);
        m.addCommandItem (&commands, cmd::editMixPaste);
        m.addSeparator();
        const bool sel = doc.hasSelection();
        m.addItem (sel ? "Guardar la seleccion como..." : "Guardar como archivo...", ! doc.isEmpty(), false, [this] { saveWaveSelectionAs(); });
        m.addItem (String (sel ? "Seleccion" : "Onda") + " al multipista (pista seleccionada, en el cursor)", ! doc.isEmpty(), false, [this] {
            bool s = false; auto b = waveSelectionOrAll (s);
            sendAudioToMultitrack (std::move (b), doc.getSampleRate(), doc.getTitle().upToLastOccurrenceOf (".", false, false) + (s ? " (sel)" : ""));
        });
        m.addItem (String (sel ? "Seleccion" : "Onda") + " al Channel Rack (canal Sampler nuevo)", ! doc.isEmpty(), false, [this] {
            bool s = false; auto b = waveSelectionOrAll (s);
            sendAudioToRack (std::move (b), doc.getSampleRate(), doc.getTitle().upToLastOccurrenceOf (".", false, false) + (s ? " (sel)" : ""));
        });
        m.addItem (String (sel ? "Seleccion" : "Onda") + " a un pad de la MPC...", ! doc.isEmpty(), false, [this] { sendWaveToPad(); });
        m.addSeparator();
        m.addCommandItem (&commands, cmd::editSelectAll);
        m.addCommandItem (&commands, cmd::editAddMarker);
        m.addSeparator();
        m.addCommandItem (&commands, cmd::viewZoomSelection);
        m.showMenuAsync ({});
    };
    transport.onTick = [this] { onTick(); };

    installNoiseProfileHook();
    commands.registerAllCommandsForTarget (this);
    setWantsKeyboardFocus (true);
    setMultitrackMode (false);
    setSize (1280, 800);
    updateTitle();
    nav.setSection (currentSection());
    // firma sonora de bienvenida (solo al abrir; se puede quitar en Opciones)
    if (props->getUserSettings()->getBoolValue ("welcomeSound", true)
        && SystemStats::getEnvironmentVariable ("XSTUDIO_SNAPSHOTS", {}).isEmpty() && SystemStats::getEnvironmentVariable ("XSTUDIO_XTRAKER_TEST", {}).isEmpty()
        && SystemStats::getEnvironmentVariable ("XSTUDIO_MIDI_TEST", {}).isEmpty())
    {
        SafePointer<MainComponent> sp (this);
        Timer::callAfterDelay (900, [sp] {
            if (sp == nullptr) return;
            const double sr = sp->engine.getDeviceSampleRate() > 0 ? sp->engine.getDeviceSampleRate() : 44100.0;
            sp->engine.playSystemSound (std::make_shared<AudioBuffer<float>> (WelcomeChime::render (sr)));
        });
    }
}

MainComponent::~MainComponent()
{
    ToolWindow::closeAll(); // las ventanas (monitor, simulador...) usan el motor y la superficie
    if (mixerWindow != nullptr) delete mixerWindow.getComponent();
    if (tape != nullptr) tape->feed (nullptr, -1);
    closeStudio();
    if (engine.getAuxSource() == &asrAux) engine.setAuxSource (auxBeforeAsr);
    if (engine.getAuxSource() == &xs12Aux) engine.setAuxSource (auxBeforeAsr);
    asrAux.host = nullptr;
    asrMidi.host = nullptr;
    asrMidi.xs12 = nullptr;
    xs12Aux.proc = nullptr;
    xs12.reset();
    if (engine.getAuxSource() == &mpcAux) engine.setAuxSource (auxBeforeAsr);
    mpcAux.proc = nullptr;
    if (engine.getAuxSource() == &xs81Aux) engine.setAuxSource (auxBeforeAsr);
    xs81Aux.proc = nullptr;
    xs81.reset();
    if (engine.getAuxSource() == &xs50Aux) engine.setAuxSource (auxBeforeAsr);
    xs50Aux.proc = nullptr;
    xs50.reset();
    if (engine.getAuxSource() == &xs01Aux) engine.setAuxSource (auxBeforeAsr);
    xs01Aux.proc = nullptr;
    xs01.reset();
    if (engine.getAuxSource() == &kingAux) engine.setAuxSource (auxBeforeAsr);
    kingAux.proc = nullptr;
    king.reset();
    closeRoms();
    closeTape();
    if (mpc != nullptr) { mpc->editor.reset(); mpc->plugin.reset(); }
    mpc.reset();
    xtrakerOwner.reset();
    asrRoom.reset();
    asrHost.reset();
    autosaveTimer.reset();
    asrMidiTimer.reset();
    rackConsole.reset();   // la consola deja de mezclar antes de cerrar el audio
    mtConsole.reset();
    waveConsole.reset();
    xtk::Engine::get().stop();   // el motor de Xtraker se cierra con la app (antes de los estaticos)
    engine.stop();
    engine.setSource (nullptr);
    shutdownPlugins();
    saveAudioDeviceState();
    audioOpts.save (*props->getUserSettings());
    sequencer.clockOutput = nullptr;
    if (surface != nullptr) surface->close (engine.getDeviceManager());
    surface.reset();
    clockOut.reset();
    props->saveIfNeeded();
    engine.removeChangeListener (this);
    doc.removeChangeListener (this);
    session.removeChangeListener (this);
    captureNoiseProfileFromSelection = nullptr;
    DiskAudioStore::cleanup();
}

// ============================================================================
void MainComponent::paint (Graphics& g)
{
    g.fillAll (theme::background);
    if (waveViewBtn.isVisible())
    {
        const auto h = waveView.getBounds().withY (waveView.getY() - 30).withHeight (30);
        theme::drawPanelTop (g, h);
        g.setColour (theme::text); g.setFont (theme::uiFont (13.0f, true).withExtraKerningFactor (0.06f));
        g.drawText ("ONDA", h.reduced (12, 0), Justification::centredLeft);
        g.setColour (theme::textDim); g.setFont (theme::uiFont (13.0f));
        g.drawText (doc.getFile() == File() ? String (doc.isEmpty() ? "Archivo vacio" : "Sin guardar") : doc.getFile().getFileName(), h.reduced (12, 0).withTrimmedLeft (60).withTrimmedRight (180), Justification::centredLeft, true);
    }
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    if (big && visibleMachine() < 0) setBig (false);
    if (bigExit.getParentComponent() == nullptr) { bigExit.setAlpha (0.55f); bigExit.setWantsKeyboardFocus (false); bigExit.onClick = [this] { setBig (false); }; addChildComponent (bigExit); }
    bigExit.setVisible (big);
    if (big) { layoutBig(); return; }
    menuBar.setBounds (r.removeFromTop (24));
    nav.setBounds (r.removeFromTop (46));
    auto toolbar = nav.getFreeArea().translated (nav.getX(), nav.getY()).reduced (0, 6);
    spectralBtn.setBounds (toolbar.removeFromLeft (90));
    toolbar.removeFromLeft (6);
    deskBtn.setBounds (toolbar.removeFromLeft (190));
    toolbar.removeFromLeft (12);
    undoBtn.setBounds (toolbar.removeFromLeft (100));
    toolbar.removeFromLeft (2);
    redoBtn.setBounds (toolbar.removeFromLeft (92));
    toolbar.removeFromLeft (12);
    coloursBtn.setBounds (toolbar.removeFromLeft (jmin (96, jmax (0, toolbar.getWidth()))));

    status.setBounds (r.removeFromBottom (22));
    // en XTRAKER y en CREAR el transporte es el suyo: la barra de transporte y el medidor de la Onda / Multipista se ocultan
    const bool xt = (xtrakerOwner != nullptr && xtrakerOwner->isVisible()) || createMode || visibleMachine() >= 0;
    meter.setVisible (! xt);
    transport.setVisible (! xt);
    if (! xt)
    {
        meter.setBounds (r.removeFromBottom (34).reduced (4, 2));
        transport.setBounds (r.removeFromBottom (96));
    }
    auto main = r.reduced (4, 2);
    const bool waveHdr = ! xt && ! multitrackMode;
    waveViewBtn.setVisible (waveHdr); specViewBtn.setVisible (waveHdr);
    waveView.setBounds (waveHdr ? main.withTrimmedTop (30) : main);
    if (waveHdr) { auto h = main.withHeight (30).reduced (8, 4); specViewBtn.setBounds (h.removeFromRight (84)); h.removeFromRight (5); waveViewBtn.setBounds (h.removeFromRight (64)); }
    multiView->setBounds (main);
    createView->setBounds (main);
    if (xtrakerOwner != nullptr) xtrakerOwner->setBounds (main);
    {
        // MAQUINAS DE ESTUDIO: pestanas arriba y la maquina elegida debajo
        auto m = main;
        if (machineTabs != nullptr)
        {
            machineTabs->setVisible (visibleMachine() >= 0);
            machineTabs->setBounds (m.removeFromTop (74));
        }
        layoutTape (m);
        if (tapeBar != nullptr && visibleMachine() >= 0 && ! tapeVisible()) m.removeFromTop (34 + stripH());
        if (asrRoom != nullptr) asrRoom->setBounds (m);
        if (xs12 != nullptr) layoutXs12 (m);
        if (mpc != nullptr) layoutMpc (m);
        if (xs81 != nullptr) layoutXs81 (m);
        if (xs50 != nullptr) layoutXs50 (m);
        if (xs01 != nullptr) layoutXs01 (m);
        if (king != nullptr) layoutKing (m);
        layoutRoms (m);
    }
    {
        auto b = main.withHeight (28).withTrimmedLeft (main.getWidth() - 460).translated (-8, 4);
        padCancelBtn.setBounds (b.removeFromRight (90));
        b.removeFromRight (6);
        padReturnBtn.setBounds (b);
    }
}

void MainComponent::setCreateMode (bool on)
{
    if (! on)
    {
        setMultitrackMode (multitrackMode);
        return;
    }
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideXtrakerSection();
    createMode = true;
    multitrackMode = false;
    noteSectionChange (prev);
    waveView.setVisible (false);
    multiView->setVisible (false);
    createView->setVisible (true);
    resized();
    createView->refreshAll();
    updateTitle();
    waveModeBtn.setToggleState (false, dontSendNotification);
    multiModeBtn.setToggleState (false, dontSendNotification);
    createModeBtn.setToggleState (true, dontSendNotification);
    spectralBtn.setEnabled (false);
    engine.setSource (&sequencer);
    engine.outputInsert = nullptr;
    if (pluginHost != nullptr) pluginHost->midiTarget = nullptr;
    createView->grabKeyboardFocus();
    commands.commandStatusChanged();
    updateStatus();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Crear] " + sequencer.currentSequence().name);
}

void MainComponent::exportCreateStems()
{
    std::vector<ParamSpec> specs {
        ParamSpec::choice ("format", "Formato", { "WAV 16 bits", "WAV 24 bits", "WAV 32 bits (coma flotante)", "FLAC 16 bits", "FLAC 24 bits" }, 1),
        ParamSpec::check ("pads", "Separar cada pad de la bateria (estilo MPC)", true),
        ParamSpec::check ("mix", "Exportar tambien la mezcla completa", true),
        ParamSpec::slider ("loops", "Repeticiones del patron", 1.0, 16.0, 1.0, "", 0.0, 0, 1.0) };
    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        saveParams ("createStems", v);
        const int fmt = (int) v.at ("format");
        const bool splitPads = v.at ("pads") > 0.5, withMix = v.at ("mix") > 0.5;
        const int loops = jmax (1, (int) v.at ("loops"));
        chooser = std::make_unique<FileChooser> ("Carpeta donde guardar los canales", projects::dir ("Exportaciones"));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                              [this, fmt, splitPads, withMix, loops] (const FileChooser& fc) {
            const auto dir = fc.getResult();
            if (dir == File() || ! (dir.isDirectory() || dir.createDirectory()))
                return;
            // Canales (y pads) que tienen notas en alguna secuencia
            std::set<int> chans, pads;
            for (auto& sq : sequencer.getSequences())
                for (auto& t : sq.tracks)
                    if (! t.notes.empty())
                    {
                        chans.insert (t.program);
                        if (t.program == 0)
                            for (auto& n : t.notes)
                                if (n.note >= seq::PadSampler::baseNote && n.note < seq::PadSampler::baseNote + seq::PadSampler::numPads)
                                    pads.insert (n.note - seq::PadSampler::baseNote);
                    }
            struct Job { int channel, note; String name; };
            std::vector<Job> jobs;
            const String padBanks = "ABCD";
            for (int c : chans)
            {
                if (c == 0 && splitPads)
                {
                    for (int p : pads)
                    {
                        const auto& pd = sequencer.getDrumSampler().getPad (p);
                        jobs.push_back ({ 0, seq::PadSampler::baseNote + p,
                                          "Pad " + String::charToString (padBanks[p / 16]) + String (p % 16 + 1).paddedLeft ('0', 2)
                                              + (pd.name.isNotEmpty() ? " " + pd.name : String()) });
                    }
                    continue;
                }
                auto* inst = sequencer.getInstrument (c);
                String nm = inst != nullptr ? inst->getTypeName() : String ("Canal");
                if (auto* ps = dynamic_cast<seq::ParamInstrument*> (inst)) nm << " " << ps->presetName;
                jobs.push_back ({ c, -1, "Canal " + String (c).paddedLeft ('0', 2) + " " + nm });
            }
            if (withMix) jobs.push_back ({ -1, -1, "Mezcla" });
            const auto base = sequencer.currentSequence().name.isNotEmpty() ? sequencer.currentSequence().name : String ("Secuencia");
            const double sr = sequencer.getSourceSampleRate();
            String report;
            MouseCursor::showWaitCursor();
            for (auto& j : jobs)
            {
                sequencer.renderOnlyChannel = j.channel;
                sequencer.renderOnlyNote = j.note;
                auto buf = renderSequence (loops);
                const auto f = dir.getChildFile (File::createLegalFileName (base + " - " + j.name) + "." + (fmt >= 3 ? "flac" : "wav"));
                String err;
                report << (writeAudioFile (f, buf, sr, fmt, err) ? f.getFileName() : err) << "\n";
            }
            sequencer.renderOnlyChannel = -1;
            sequencer.renderOnlyNote = -1;
            MouseCursor::hideWaitCursor();
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Exportar canales",
                                              jobs.empty() ? String ("La secuencia no tiene notas.") : "Archivos en " + dir.getFullPathName() + ":\n\n" + report, {}, this);
        });
    };
    ParamDialog::launch (this, "Exportar canales y pads (stems)", std::make_unique<ParamDialog> (specs, loadParams ("createStems"), cb, nullptr, 0, false));
}

PluginRack* MainComponent::channelFxRack (int index, bool create)
{
    if (! isPositiveAndBelow (index, 65) || pluginHost == nullptr) return nullptr;
    auto& r = channelFxRacks[(size_t) index];
    if (r == nullptr && create)
    {
        r = std::make_unique<PluginRack> (*pluginHost, index == 64 ? String ("FX maestro") : "FX canal " + String (index));
        r->prepare (preparedRate > 0 ? preparedRate : 44100.0, jmax (256, preparedBlock));
        if (index == 64) sequencer.masterFx = r.get();
        else sequencer.channelFx[(size_t) index] = r.get();
    }
    return r.get();
}

void MainComponent::openChannelFx (int index)
{
    auto* rack = channelFxRack (index, true);
    if (rack == nullptr) return;
    auto* comp = new PluginRackComponent (*rack, *pluginHost);
    const String title = index == 64 ? String ("Efectos de la salida maestra (Crear)")
                                     : "Efectos del canal " + String (index) + " - " + createView->channelName (index);
    ToolWindow::show (title, comp, this);
}

void MainComponent::syncFxTextFromRacks()
{
    for (int i = 0; i < 65; ++i)
        sequencer.fxText[(size_t) i] = channelFxRacks[(size_t) i] != nullptr && ! channelFxRacks[(size_t) i]->isEmpty()
                                           ? channelFxRacks[(size_t) i]->toString() : String();
}

void MainComponent::rebuildFxRacksFromText()
{
    // se sueltan los punteros del motor antes de destruir los racks viejos
    for (auto& p : sequencer.channelFx) p = nullptr;
    sequencer.masterFx = nullptr;
    auto old = std::make_shared<std::array<std::unique_ptr<PluginRack>, 65>> (std::move (channelFxRacks));
    for (auto& r : *old) if (r != nullptr) r->closeEditors();
    Timer::callAfterDelay (300, [old] {});   // se destruyen fuera del bloque de audio en curso
    channelFxRacks = {};
    StringArray errors;
    for (int i = 0; i < 65; ++i)
        if (sequencer.fxText[(size_t) i].isNotEmpty())
            if (auto* r = channelFxRack (i, true))
            {
                r->fromString (sequencer.fxText[(size_t) i], errors);
                r->prepare (preparedRate > 0 ? preparedRate : 44100.0, jmax (256, preparedBlock));
            }
    if (! errors.isEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Efectos de los canales", errors.joinIntoString ("\n"), {}, this);
}

void MainComponent::editPadInWave (int pad)
{
    const auto p = sequencer.getDrumSampler().getPad (pad);
    if (p.original == nullptr) return;
    confirmDiscard ([this, pad, p] {
        AudioBuffer<float> copy (*p.original);
        doc.setContent (std::move (copy), p.originalRate, File());
        padInWave = pad;
        setCreateMode (false);
        setMultitrackMode (false);
        padReturnBtn.setButtonText ("Devolver al pad " + padLabel (pad) + " (" + p.name + ") y volver a Crear");
        padReturnBtn.setVisible (true);
        padCancelBtn.setVisible (true);
        padReturnBtn.toFront (false);
        padCancelBtn.toFront (false);
        waveView.zoomFull();
    });
}

void MainComponent::editChannelInWave (int ch)
{
    auto* sc = dynamic_cast<seq::SampleChannel*> (sequencer.getInstrument (ch));
    if (sc == nullptr || sc->getSample() == nullptr) return;
    confirmDiscard ([this, ch, sc] {
        AudioBuffer<float> copy (*sc->getSample());
        doc.setContent (std::move (copy), sc->getSampleRate(), File());
        padInWave = -1;
        channelInWave = ch;
        setCreateMode (false);
        setMultitrackMode (false);
        padReturnBtn.setButtonText ("Devolver al canal " + String (ch) + " (" + sc->sampleName + ") y volver a Crear");
        for (auto* b : { &padReturnBtn, &padCancelBtn }) { b->setVisible (true); b->toFront (false); }
        waveView.zoomFull();
    });
}

void MainComponent::returnPadFromWave (bool apply)
{
    const int pad = padInWave, ch = channelInWave;
    padInWave = -1;
    channelInWave = -1;
    padReturnBtn.setVisible (false);
    padCancelBtn.setVisible (false);
    if (apply && ch > 0 && ! doc.isEmpty())
        if (auto* sc = dynamic_cast<seq::SampleChannel*> (sequencer.getInstrument (ch)))
        {
            AudioBuffer<float> data;
            {
                const ScopedLock sl (doc.getLock());
                data.makeCopyOf (doc.getBuffer());
            }
            sc->setSample (std::move (data), doc.getSampleRate(), sc->sampleName, {}); // editada: se guarda con el proyecto
            doc.setChangedFlag (false);
            setCreateMode (true);
            createView->notify ("CANAL " + String (ch) + " ACTUALIZADO");
            return;
        }
    if (apply && pad >= 0 && ! doc.isEmpty())
    {
        AudioBuffer<float> data;
        {
            const ScopedLock sl (doc.getLock());
            data.makeCopyOf (doc.getBuffer());
        }
        auto& smp = sequencer.getDrumSampler();
        const auto old = smp.getPad (pad);
        smp.setPadSample (pad, std::move (data), doc.getSampleRate(), old.name);
        auto np = smp.getPad (pad);
        np.sourcePath = {}; // editada: se guarda dentro del proyecto como muestra propia
        smp.setPad (pad, np);
        doc.setChangedFlag (false);
    }
    setCreateMode (true);
    if (apply && pad >= 0) createView->notify ("PAD " + padLabel (pad) + " ACTUALIZADO");
}

void MainComponent::sendWaveToPad()
{
    if (doc.isEmpty()) return;
    PopupMenu m;
    for (int b = 0; b < 4; ++b)
    {
        PopupMenu bank;
        for (int i = 0; i < 16; ++i)
        {
            const int pad = b * 16 + i;
            bank.addItem (padLabel (pad) + "  " + sequencer.getDrumSampler().getPad (pad).name, [this, pad] {
                AudioBuffer<float> data;
                {
                    const ScopedLock sl (doc.getLock());
                    const auto s0 = doc.getSelectionStart(), s1 = doc.getSelectionEnd();
                    const bool sel = s1 > s0;
                    const int start = sel ? (int) s0 : 0, len = sel ? (int) (s1 - s0) : doc.getBuffer().getNumSamples();
                    data.setSize (doc.getNumChannels(), len);
                    for (int c = 0; c < doc.getNumChannels(); ++c) data.copyFrom (c, 0, doc.getBuffer(), c, start, len);
                }
                sequencer.getDrumSampler().setPadSample (pad, std::move (data), doc.getSampleRate(), doc.getTitle().upToLastOccurrenceOf (".", false, false));
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Enviar a pad", "Muestra enviada al pad " + padLabel (pad) + ".", {}, this);
            });
        }
        m.addSubMenu ("Banco " + String::charToString ((juce_wchar) ('A' + b)), bank);
    }
    m.showMenuAsync ({});
}

AudioBuffer<float> MainComponent::waveSelectionOrAll (bool& wasSelection)
{
    const ScopedLock sl (doc.getLock());
    const auto s0 = doc.getSelectionStart(), s1 = doc.getSelectionEnd();
    wasSelection = s1 > s0;
    const int start = wasSelection ? (int) s0 : 0, len = wasSelection ? (int) (s1 - s0) : doc.getBuffer().getNumSamples();
    AudioBuffer<float> data (doc.getNumChannels(), jmax (0, len));
    for (int c = 0; c < doc.getNumChannels(); ++c) if (len > 0) data.copyFrom (c, 0, doc.getBuffer(), c, start, len);
    return data;
}

void MainComponent::saveWaveSelectionAs()
{
    bool sel = false;
    auto data = std::make_shared<AudioBuffer<float>> (waveSelectionOrAll (sel));
    if (data->getNumSamples() == 0) return;
    const double rate = doc.getSampleRate();
    const auto base = doc.getTitle().upToLastOccurrenceOf (".", false, false);
    chooser = std::make_unique<FileChooser> ("Guardar " + String (sel ? "la seleccion" : "la onda"),
                                             File::getSpecialLocation (File::userMusicDirectory).getChildFile (base + (sel ? " - seleccion" : "") + ".wav"), "*.wav;*.aiff;*.flac");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, data, rate] (const FileChooser& fc) {
        auto f = fc.getResult();
        if (f == File()) return;
        if (f.getFileExtension().isEmpty()) f = f.withFileExtension ("wav");
        std::unique_ptr<AudioFormat> fmt;
        const auto ext = f.getFileExtension().toLowerCase();
        if (ext == ".aif" || ext == ".aiff") fmt = std::make_unique<AiffAudioFormat>();
        else if (ext == ".flac") fmt = std::make_unique<FlacAudioFormat>();
        else fmt = std::make_unique<WavAudioFormat>();
        f.deleteFile();
        std::unique_ptr<OutputStream> os (f.createOutputStream());
        if (os == nullptr) { AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Guardar", "No se pudo escribir " + f.getFullPathName(), {}, this); return; }
        const int bits = 24;
        std::unique_ptr<AudioFormatWriter> w (fmt->createWriterFor (os.get(), rate, (unsigned int) data->getNumChannels(), bits, {}, 0));
        if (w == nullptr) { AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Guardar", "Formato no soportado.", {}, this); return; }
        os.release();
        w->writeFromAudioSampleBuffer (*data, 0, data->getNumSamples());
        w.reset();
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Guardar", "Guardado: " + f.getFullPathName(), {}, this);
    });
}

void MainComponent::sendAudioToMultitrack (AudioBuffer<float> data, double rate, const String& name)
{
    if (data.getNumSamples() == 0) return;
    const bool wasCreate = createMode;
    setMultitrackMode (true);
    juce::ignoreUnused (wasCreate);
    if (session.getState().tracks.empty()) session.addTrack();
    const int tr = jlimit (0, (int) session.getState().tracks.size() - 1, session.selectedTrack);
    auto audio = session.makeAudio (std::move (data), rate, name);
    multiView->insertAudio (audio, tr, session.cursor, "Pegar audio en el multipista");
}

void MainComponent::sendAudioToRack (AudioBuffer<float> data, double rate, const String& name)
{
    if (data.getNumSamples() == 0 || createView == nullptr) return;
    if (! createMode) setCreateMode (true);
    createView->newSamplerChannel (std::move (data), rate, name);
}

void MainComponent::showSendSelectionMenu()
{
    PopupMenu m;
    m.addItem ("Al multipista (pista seleccionada, en el cursor)", [this] {
        bool s = false; auto b = waveSelectionOrAll (s);
        sendAudioToMultitrack (std::move (b), doc.getSampleRate(), doc.getTitle().upToLastOccurrenceOf (".", false, false) + (s ? " (sel)" : ""));
    });
    m.addItem ("Al Channel Rack (canal Sampler nuevo)", [this] {
        bool s = false; auto b = waveSelectionOrAll (s);
        sendAudioToRack (std::move (b), doc.getSampleRate(), doc.getTitle().upToLastOccurrenceOf (".", false, false) + (s ? " (sel)" : ""));
    });
    m.addItem ("A un pad de la MPC...", [this] { sendWaveToPad(); });
    m.addItem ("A un archivo (guardar la seleccion)...", [this] { saveWaveSelectionAs(); });
    m.showMenuAsync ({});
}

void MainComponent::exportPlaylistTracksToMultitrack()
{
    auto& song = sequencer.editSong();
    if (song.lengthTicks() <= 0)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Playlist al multipista", "La Playlist esta vacia.", {}, this);
        return;
    }
    std::vector<int> used;
    for (int t = 0; t < song.numTracks; ++t)
    {
        const bool muted = ! song.audible (t);
        bool has = false;
        for (auto& c : song.clips) has = has || c.track == t;
        if (has && ! muted) used.push_back (t);
    }
    const auto savedMutes = song.trackMute;
    const auto savedSolos = song.trackSolo;   // cada pista se renderiza sola: el solo se aparta mientras tanto
    std::fill (song.trackSolo.begin(), song.trackSolo.end(), false);
    const bool savedMode = sequencer.songMode.load();
    sequencer.songMode = true;
    MouseCursor::showWaitCursor();
    std::vector<std::pair<std::shared_ptr<ClipAudio>, String>> rendered;
    for (int t : used)
    {
        for (int k = 0; k < (int) song.trackMute.size(); ++k) song.trackMute[(size_t) k] = (k != t) || savedMutes[(size_t) k];
        sequencer.commit();
        const String name = isPositiveAndBelow (t, (int) song.trackNames.size()) && song.trackNames[(size_t) t].isNotEmpty()
                                ? song.trackNames[(size_t) t] : "Pista " + String (t + 1);
        auto buf = renderSequence (1);
        rendered.push_back ({ session.makeAudio (std::move (buf), sequencer.getSourceSampleRate(), name), name });
    }
    song.trackMute = savedMutes;
    song.trackSolo = savedSolos;
    sequencer.songMode = savedMode;
    sequencer.commit();
    setMultitrackMode (true);
    const double at = 0.0; // la cancion empieza en el inicio de la sesion, como en la Playlist
    int placed = 0;
    for (auto& [audio, name] : rendered)
    {
        const int tr = session.addTrack();
        if (tr < 0) break;
        session.modify ("Nombre de pista", [tr, name] (SessionState& s) { s.tracks[(size_t) tr].name = name; });
        multiView->insertAudio (audio, tr, at, "Playlist al multipista: " + name);
        ++placed;
    }
    MouseCursor::hideWaitCursor();
    AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Playlist al multipista",
                                      String (placed) + " pistas de la Playlist colocadas en el multipista (cada una con su nombre, desde el inicio).", {}, this);
}

void MainComponent::exportChannelsToMultitrack (bool splitPads)
{
    // Canales (y pads) que suenan en la cancion (modo SONG) o en el patron actual (modo PAT)
    std::set<std::pair<int, int>> parts; // (canal, nota o -1)
    auto collect = [&] (const seq::Sequence& sq, int onlyChannel, int onlyNote) {
        for (auto& t : sq.tracks)
        {
            if (t.notes.empty() || (onlyChannel >= 0 && t.program != onlyChannel)) continue;
            for (auto& n : t.notes)
            {
                if (onlyNote >= 0 && n.note != onlyNote) continue;
                parts.insert ({ t.program, (t.program == 0 && splitPads) ? n.note : -1 });
            }
        }
    };
    const auto& seqs = sequencer.getSequences();
    if (sequencer.songMode.load() && sequencer.getSong().lengthTicks() > 0)
    {
        for (auto& c : sequencer.getSong().clips)
            if (isPositiveAndBelow (c.sequence, (int) seqs.size())
                && sequencer.getSong().audible (c.track))
                collect (seqs[(size_t) c.sequence], c.channel, c.note);
    }
    else
        collect (sequencer.currentSequence(), -1, -1);
    if (parts.empty())
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Canales al multipista", "No hay notas que renderizar.", {}, this);
        return;
    }
    MouseCursor::showWaitCursor();
    const double at = session.cursor;
    std::vector<std::pair<std::shared_ptr<ClipAudio>, String>> rendered;
    for (auto& [ch, note] : parts)
    {
        sequencer.renderOnlyChannel = ch;
        sequencer.renderOnlyNote = note;
        String name = ch == 0 ? String ("Bateria") : createView->channelName (ch);
        if (note >= 0)
            name = "Pad " + padLabel (note - seq::PadSampler::baseNote) + " " + sequencer.getDrumSampler().getPad (note - seq::PadSampler::baseNote).name;
        auto buf = renderSequence (1);
        rendered.push_back ({ session.makeAudio (std::move (buf), sequencer.getSourceSampleRate(), name), name });
    }
    sequencer.renderOnlyChannel = -1;
    sequencer.renderOnlyNote = -1;
    setMultitrackMode (true);
    int placed = 0;
    for (size_t k = 0; k < rendered.size(); ++k)
    {
        auto& [audio, name] = rendered[k];
        // pista de la mezcladora asignada al canal (Channel Settings); 0 = una pista nueva
        const int ch = std::next (parts.begin(), (long) k)->first;
        const int want = isPositiveAndBelow (ch, seq::SequencerEngine::maxChannels) ? sequencer.channelMixTrack[(size_t) ch].load() : 0;
        int t = -1;
        if (want > 0)
        {
            while ((int) session.getState().tracks.size() < want && session.addTrack() >= 0) {}
            if ((int) session.getState().tracks.size() >= want) t = want - 1;
        }
        if (t < 0)
        {
            t = session.addTrack();
            if (t < 0) break;
            session.modify ("Nombre de pista", [t, name = name] (SessionState& s) { s.tracks[(size_t) t].name = name; });
        }
        multiView->insertAudio (audio, t, at, "Canal al multipista: " + name);
        ++placed;
    }
    MouseCursor::hideWaitCursor();
    if (placed < (int) rendered.size())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Canales al multipista",
                                          "Solo se colocaron " + String (placed) + " de " + String ((int) rendered.size()) + " canales: no hay mas pistas libres.", {}, this);
}

juce::AudioBuffer<float> MainComponent::renderSequence (int loops)
{
    engine.stop();
    sequencer.stop();
    auto* prev = engine.getSource();
    engine.setSource (nullptr);
    const double sr = sequencer.getSourceSampleRate();
    const auto& sq = sequencer.currentSequence();
    const double spt = sr * 60.0 / (sequencer.getTempo() * seq::PPQ);
    const int64 playLen = sequencer.getPlayLength();
    const int total = (int) (playLen * loops * spt + sr * 2.0); // + 2 s de cola
    AudioBuffer<float> out (2, total), block (2, 512);
    const int countIn = sequencer.countInBars.load();
    const bool metro = sequencer.metronome.load();
    sequencer.countInBars = 0;
    sequencer.metronome = false; // el clic no se graba en el render
    sequencer.renderPasses = jmax (1, loops); // la cancion o el patron enteros, sin la zona de bucle
    sequencer.start (0, false);
    for (int pos = 0; pos < total; pos += 512)
    {
        const int n = jmin (512, total - pos);
        sequencer.renderBlock (block, n, pos);
        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, block, ch, 0, n);
        if (pos > (int) (playLen * loops * spt) && sequencer.isPlaying())
            sequencer.stop(); // deja sonar las colas
    }
    sequencer.stop();
    sequencer.renderPasses = 0;
    sequencer.countInBars = countIn;
    sequencer.metronome = metro;
    engine.setSource (prev);
    return out;
}

void MainComponent::addVstiChannel (int replaceChannel)
{
    pluginHost->showPluginMenu ([this, replaceChannel] (const PluginDescription& d) { placeVsti (d, replaceChannel); });
}

void MainComponent::placeVsti (const PluginDescription& d, int replaceChannel)
{
    String err;
    auto inst = pluginHost->create (d, jmax (8000.0, preparedRate), jmax (256, preparedBlock), err);
    if (inst == nullptr)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "VSTi", "No se pudo cargar " + d.name + ":\n" + err, {}, this);
        return;
    }
    auto* raw = new seq::PluginInstrument (std::move (inst));
    int c = replaceChannel;
    if (c >= 1 && c < sequencer.getNumInstruments())
        sequencer.replaceInstrument (c, std::unique_ptr<seq::Instrument> (raw));
    else
    {
        c = sequencer.addInstrument (std::unique_ptr<seq::Instrument> (raw));
        sequencer.ensureTracks();
        sequencer.commit();
    }
    createView->selectChannel (c);
    createView->refreshAll();
    raw->showEditor();
}

void MainComponent::setMultitrackMode (bool m)
{
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideXtrakerSection();
    createMode = false;
    createView->setVisible (false);
    createModeBtn.setToggleState (false, dontSendNotification);
    multitrackMode = m;
    waveView.setVisible (! m);
    multiView->setVisible (m);
    resized();
    waveModeBtn.setToggleState (! m, dontSendNotification);
    multiModeBtn.setToggleState (m, dontSendNotification);
    spectralBtn.setEnabled (! m);
    engine.setSource (m ? static_cast<PlaybackSource*> (&session) : static_cast<PlaybackSource*> (&doc));
    updateWaveOutput();
    updateMidiTarget();
    if (m)
        engine.requestSampleRate (session.getSampleRate());
    noteSectionChange (prev);
    commands.commandStatusChanged();
    updateStatus();
    updateTitle();
}

// ============================================================================ salas del estudio
int MainComponent::currentSection() const
{
    if (visibleMachine() >= 0) return StudioNav::maquinas;
    if (xtrakerOwner != nullptr && xtrakerOwner->isVisible()) return StudioNav::xtraker;
    if (createMode) return StudioNav::crear;
    return multitrackMode ? StudioNav::multipista : StudioNav::onda;
}

void MainComponent::noteSectionChange (int previous)
{
    const int now = currentSection();
    keepTake();
    nav.setSection (now);
    refreshDeskButton();
    if (previous != now && ! navigatingBack)
    {
        navHistory.push_back (previous);
        if (navHistory.size() > 32) navHistory.erase (navHistory.begin());
    }
    nav.setCanGoBack (! navHistory.empty());
}

void MainComponent::setSection (int s)
{
    switch (s)
    {
        case StudioNav::crear:      setCreateMode (true); break;
        case StudioNav::multipista: setMultitrackMode (true); break;
        case StudioNav::onda:       setMultitrackMode (false); break;
        case StudioNav::xtraker:    showXtraker(); break;
        case StudioNav::maquinas:   showMachine (lastMachine); break;
        default: break;
    }
}

void MainComponent::goBackSection()
{
    while (! navHistory.empty() && navHistory.back() == currentSection()) navHistory.pop_back();
    if (navHistory.empty()) { nav.setCanGoBack (false); return; }
    const int to = navHistory.back();
    navHistory.pop_back();
    navigatingBack = true;
    setSection (to);
    navigatingBack = false;
    nav.setCanGoBack (! navHistory.empty());
}

// ---- mesa de mezcla de cada sala
void MainComponent::updateWaveOutput()
{
    waveOut.rack = waveMonitor ? waveRack.get() : nullptr;
    const bool waveRoom = ! multitrackMode && ! createMode && ! asrVisible() && ! (xtrakerOwner != nullptr && xtrakerOwner->isVisible());
    engine.outputInsert = waveRoom && (waveMonitor || waveOut.console.load() != nullptr) ? &waveOut : nullptr;
}

int MainComponent::deskModeFor (int section) const
{
    auto modeOf = [] (const rtui::RackConsoleManager* m) { return m == nullptr || ! m->isEnabled() ? 0 : (m->getDesk() == "digital" ? 2 : 1); };
    switch (section)
    {
        case StudioNav::crear: return modeOf (rackConsole.get());
        case StudioNav::multipista: return modeOf (mtConsole.get());
        case StudioNav::onda: return modeOf (waveConsole.get());
        case StudioNav::xtraker:
            if (auto* xs = dynamic_cast<XtrakerStudio*> (xtrakerOwner.get())) return xs->getConsoleMode();
            return jlimit (0, 2, UiPrefs::get().getIntValue ("xtrakerDesk", 1));
        default: return 0;
    }
}

void MainComponent::setDeskMode (int section, int mode)
{
    auto apply = [mode] (rtui::RackConsoleManager* m) {
        if (m == nullptr) return;
        if (mode == 0) { m->setEnabled (false); return; }
        m->setDesk (mode == 2 ? "digital" : "analog");
        m->setEnabled (true);
    };
    switch (section)
    {
        case StudioNav::crear: apply (rackConsole.get()); break;
        case StudioNav::multipista: apply (mtConsole.get()); break;
        case StudioNav::onda: apply (waveConsole.get()); updateWaveOutput(); break;
        case StudioNav::xtraker:
            if (auto* xs = dynamic_cast<XtrakerStudio*> (xtrakerOwner.get())) xs->setConsoleMode (mode);
            else UiPrefs::set ("xtrakerDesk", mode);
            break;
        default: break;
    }
    refreshDeskButton();
}

void MainComponent::refreshDeskButton()
{
    static const char* names[3] = { "MESA: simple", "MESA: RETRACKER", "MESA: RT-16D digital" };
    deskBtn.setButtonText (String (names[jlimit (0, 2, deskModeFor (currentSection()))]) + String (CharPointer_UTF8 (" \xe2\x96\xbe")));
}

void MainComponent::showDeskMenu()
{
    const int sec = currentSection();
    const int cur = deskModeFor (sec);
    PopupMenu m;
    m.addSectionHeader ("Mesa de mezcla de " + StudioNav::sectionName (sec) + " (cada sala elige la suya)");
    m.addItem (1, sec == StudioNav::crear ? "Simple (mezclador MPC del Channel Rack)" : sec == StudioNav::multipista ? "Simple (mezclador del Multipista)"
                  : sec == StudioNav::onda ? "Simple (sin consola)" : "Simple (sin consola)", true, cur == 0);
    m.addItem (2, "RETRACKER  -  consola analogica 16x4", true, cur == 1);
    m.addItem (3, "RT-16D  -  mesa digital", true, cur == 2);
    m.addSeparator();
    m.addItem (10, "Abrir la mesa de esta sala...");
    // otras salas, para cambiarlas desde aqui
    PopupMenu others;
    for (int s = 0; s < StudioNav::numSections; ++s)
    {
        if (s == sec || s == StudioNav::maquinas) continue;   // el XS-10 aun no pasa por mesa (llega con su audio)
        PopupMenu sub;
        const int c = deskModeFor (s);
        sub.addItem (100 + s * 10, "Simple", true, c == 0);
        sub.addItem (101 + s * 10, "RETRACKER analogica", true, c == 1);
        sub.addItem (102 + s * 10, "RT-16D digital", true, c == 2);
        others.addSubMenu (StudioNav::sectionName (s), sub);
    }
    m.addSubMenu ("Mesa de las otras salas", others);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (deskBtn), [this, sec] (int r) {
        if (r >= 1 && r <= 3) setDeskMode (sec, r - 1);
        else if (r == 10) openDeskWindow();
        else if (r >= 100) setDeskMode ((r - 100) / 10, (r - 100) % 10);
    });
}

void MainComponent::openDeskWindow()
{
    const int sec = currentSection();
    const int mode = deskModeFor (sec);
    switch (sec)
    {
        case StudioNav::crear: if (mode == 0) createView->showMpcMixer(); else if (rackConsole) rackConsole->openWindow (this); break;
        case StudioNav::multipista: if (mode == 0) commands.invokeDirectly (cmd::mtBusMixer, true); else if (mtConsole) mtConsole->openWindow (this); break;
        case StudioNav::onda: if (mode == 0) openWaveRack(); else if (waveConsole) waveConsole->openWindow (this); break;
        case StudioNav::xtraker: if (auto* xs = dynamic_cast<XtrakerStudio*> (xtrakerOwner.get())) xs->showConsoleTab (true); break;
        default: break;
    }
}

void MainComponent::hideXtrakerSection()
{
    hideXs12();
    hideMpc();
    hideXs81();
    hideXs50();
    hideXs01();
    hideKing();
    hideRoms();
    if (xtrakerOwner != nullptr && xtrakerOwner->isVisible()) { xtrakerOwner->setVisible (false); resized(); }
    if (asrVisible())
    {
        asrRoom->setVisible (false);
        asrMidi.host = nullptr;
        if (engine.getAuxSource() == &asrAux) engine.setAuxSource (auxBeforeAsr);
        resized();
    }
}

void MainComponent::enableAllMidiInputs()
{
    // con la sala XS-10 abierta se toca con el controlador (MPK mini...): si una entrada MIDI esta
    // desactivada en Configuracion, o se enchufo despues de la primera ejecucion, se activa aqui
    auto& dm = engine.getDeviceManager();
    for (auto& d : MidiInput::getAvailableDevices())
    {
        // solo controladores reales: los puertos de red o virtuales (Akai Network - DAW Control, loopMIDI...)
        // traen datos de otros programas que atascan el MIDI IN del XS-10
        const auto n = d.name.toLowerCase();
        bool virt = false;
        for (auto* v : { "network", "daw control", "loopmidi", "virtual", "microsoft gs", "midiin2", "rtpmidi", "session", "loopbe", "iac" })
            virt = virt || n.contains (v);
        if (virt) continue;
        if (! dm.isMidiInputDeviceEnabled (d.identifier))
            dm.setMidiInputDeviceEnabled (d.identifier, true);
    }
}

bool MainComponent::asrVisible() const { return asrRoom != nullptr && asrRoom->isVisible(); }

// ============================================================================ sala XS-12 Turbo
// El mismo Sp12Processor y Sp12Editor que el VST3/Standalone; el audio entra por la fuente auxiliar del motor.

void MainComponent::Xs12Aux::render (juce::MidiBuffer& m, const juce::AudioBuffer<float>* input, int n, double deviceRate)
{
    if (deviceRate != preparedRate) { preparedRate = deviceRate; proc->prepareToPlay (deviceRate, n); }
    juce::AudioBuffer<float> view (tmp.getArrayOfWritePointers(), tmp.getNumChannels(), n);
    view.clear();      // por aqui entra tambien su entrada de sampleo: en silencio si nadie manda nada
    if (input != nullptr)
    {
        const int ins = proc->getTotalNumInputChannels(); for (int c = 0; c < juce::jmin (2, ins); ++c) view.copyFrom (c, 0, *input, c, 0, n);
        if (ins == 0) if (auto* p = dynamic_cast<Mpc60Processor*> (proc)) p->external.write (input->getReadPointer (0), input->getReadPointer (1), n);
    }
    proc->processBlock (view, m);
}
bool MainComponent::studioTakes (int index, juce::AudioBuffer<float>& out, int n, double rate) { auto* s = studioLink.load(); return s != nullptr && index >= 0 && s->process (index, out, n, rate); }
bool MainComponent::studioInput (int index, const float* const* in, int channels) { auto* s = studioLink.load(); return s != nullptr && s->takeInput (index, in, channels); }
void MainComponent::studioLive (const juce::MidiMessage& m) { if (auto* s = studioLink.load()) s->live (m); }

void MainComponent::Xs12Aux::addTo (juce::AudioBuffer<float>& out, int numSamples, double deviceRate)
{
    if (studioTakes (index, out, numSamples, deviceRate)) return;
    if (proc == nullptr || out.getNumChannels() < 1 || numSamples > tmp.getNumSamples()) return;
    if (deviceRate != preparedRate && midiIn != nullptr) midiIn->reset (deviceRate);
    midi.clear();
    if (midiIn != nullptr) midiIn->removeNextBlockOfMessages (midi, numSamples);
    render (midi, nullptr, numSamples, deviceRate);
    juce::AudioBuffer<float> view (tmp.getArrayOfWritePointers(), tmp.getNumChannels(), numSamples);
    if (auto* k = takeLink.load()) k->push (view, proc, numSamples);
    if (auto* t = tapeLink.load(); t != nullptr && t->pass (view, proc, out, numSamples, deviceRate)) return;
    out.addFrom (0, 0, view, 0, 0, numSamples);
    out.addFrom (out.getNumChannels() > 1 ? 1 : 0, 0, view, 1, 0, numSamples);
}

bool MainComponent::xs12Visible() const { return xs12 != nullptr && xs12->backdrop->isVisible(); }

void MainComponent::hideXs12()
{
    if (! xs12Visible()) return;
    xs12->backdrop->setVisible (false);
    asrMidi.xs12 = nullptr;
    if (engine.getAuxSource() == &xs12Aux) engine.setAuxSource (auxBeforeAsr);
    resized();
}

void MainComponent::layoutXs12 (juce::Rectangle<int> main)
{
    xs12->backdrop->setBounds (main);
    // barra Studio Bridge arriba y el panel debajo con las proporciones de la maquina
    xs12->editor->setBounds (0, 0, main.getWidth(), main.getHeight());
}

void MainComponent::showXs12()
{
    if (xs12 == nullptr)
    {
        xs12 = std::make_unique<Xs12Room>();
        struct Backdrop : Component { void paint (Graphics& g) override { g.fillAll (Colour (0xff1b1d22)); } };
        xs12->backdrop = std::make_unique<Backdrop>();
        xs12->editor.reset (xs12->proc.createEditor());
        if (auto* ed = dynamic_cast<AudioProcessorEditor*> (xs12->editor.get())) ed->setResizable (false, false);
        xs12->backdrop->addAndMakeVisible (*xs12->editor);
        addChildComponent (*xs12->backdrop);
        xs12->midi.reset (44100.0);
    }
    if (xs12Visible()) return;
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideAsrRoom();
    hideMpc();
    hideXs81();
    hideXs50();
    hideXs01();
    hideKing();
    hideRoms();
    lastMachine = 1;
    if (xtrakerOwner != nullptr) xtrakerOwner->setVisible (false);
    waveView.setVisible (false);
    multiView->setVisible (false);
    createView->setVisible (false);
    createMode = false;
    xs12->backdrop->setVisible (true);
    xs12->backdrop->toFront (false);
    ensureMachineTabs();
    openOutputs (xs12->proc);
    xs12Aux.tmp.setSize (jmax (2, xs12->proc.getTotalNumOutputChannels(), xs12->proc.getTotalNumInputChannels()), 16384);
    xs12Aux.midiIn = &xs12->midi;
    xs12Aux.proc = &xs12->proc;
    asrMidi.xs12 = &xs12->midi;
    if (engine.getAuxSource() != &xs12Aux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&xs12Aux); }
    resized();
    spectralBtn.setEnabled (false);
    noteSectionChange (prev);
    commands.commandStatusChanged();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Maquinas de estudio: XS-12 Turbo]");
    enableAllMidiInputs();
    xs12->editor->grabKeyboardFocus();
}

// ============================================================================ pestana XS-81
bool MainComponent::xs81Visible() const { return xs81 != nullptr && xs81->backdrop->isVisible(); }

void MainComponent::hideXs81()
{
    if (! xs81Visible()) return;
    xs81->backdrop->setVisible (false);
    asrMidi.xs12 = nullptr;
    if (engine.getAuxSource() == &xs81Aux) engine.setAuxSource (auxBeforeAsr);
    resized();
}

void MainComponent::layoutXs81 (juce::Rectangle<int> main)
{
    xs81->backdrop->setBounds (main);
    xs81->editor->setBounds (0, 0, main.getWidth(), main.getHeight());
}

void MainComponent::showXs81()
{
    if (xs81 == nullptr)
    {
        xs81 = std::make_unique<Xs81Room>();
        struct Backdrop : Component { void paint (Graphics& g) override { g.fillAll (Colour (0xff1b1d22)); } };
        xs81->backdrop = std::make_unique<Backdrop>();
        xs81->editor.reset (xs81->proc.createEditor());
        if (auto* ed = dynamic_cast<AudioProcessorEditor*> (xs81->editor.get())) ed->setResizable (false, false);
        xs81->backdrop->addAndMakeVisible (*xs81->editor);
        addChildComponent (*xs81->backdrop);
        xs81->midi.reset (44100.0);
    }
    if (xs81Visible()) return;
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideAsrRoom();
    hideXs12();
    hideMpc();
    hideXs50();
    hideXs01();
    hideKing();
    hideRoms();
    lastMachine = 3;
    if (xtrakerOwner != nullptr) xtrakerOwner->setVisible (false);
    waveView.setVisible (false);
    multiView->setVisible (false);
    createView->setVisible (false);
    createMode = false;
    xs81->backdrop->setVisible (true);
    xs81->backdrop->toFront (false);
    ensureMachineTabs();
    openOutputs (xs81->proc);
    xs81Aux.tmp.setSize (jmax (2, xs81->proc.getTotalNumOutputChannels(), xs81->proc.getTotalNumInputChannels()), 16384);
    xs81Aux.midiIn = &xs81->midi;
    xs81Aux.proc = &xs81->proc;
    asrMidi.xs12 = &xs81->midi;
    if (engine.getAuxSource() != &xs81Aux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&xs81Aux); }
    resized();
    spectralBtn.setEnabled (false);
    noteSectionChange (prev);
    commands.commandStatusChanged();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Maquinas de estudio: XS-81]");
    enableAllMidiInputs();
    xs81->editor->grabKeyboardFocus();
}

// ============================================================================ pestana XS-50
bool MainComponent::xs50Visible() const { return xs50 != nullptr && xs50->backdrop->isVisible(); }

void MainComponent::hideXs50()
{
    if (! xs50Visible()) return;
    xs50->backdrop->setVisible (false);
    asrMidi.xs12 = nullptr;
    if (engine.getAuxSource() == &xs50Aux) engine.setAuxSource (auxBeforeAsr);
    resized();
}

void MainComponent::layoutXs50 (juce::Rectangle<int> main)
{
    xs50->backdrop->setBounds (main);
    xs50->editor->setBounds (0, 0, main.getWidth(), main.getHeight());
}

void MainComponent::showXs50()
{
    if (xs50 == nullptr)
    {
        xs50 = std::make_unique<Xs50Room>();
        struct Backdrop : Component { void paint (Graphics& g) override { g.fillAll (Colour (0xff1b1d22)); } };
        xs50->backdrop = std::make_unique<Backdrop>();
        xs50->editor.reset (xs50->proc.createEditor());
        if (auto* ed = dynamic_cast<AudioProcessorEditor*> (xs50->editor.get())) ed->setResizable (false, false);
        xs50->backdrop->addAndMakeVisible (*xs50->editor);
        addChildComponent (*xs50->backdrop);
        xs50->midi.reset (44100.0);
    }
    if (xs50Visible()) return;
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideAsrRoom();
    hideXs12();
    hideMpc();
    hideXs81();
    hideXs01();
    hideKing();
    hideRoms();
    lastMachine = 4;
    if (xtrakerOwner != nullptr) xtrakerOwner->setVisible (false);
    waveView.setVisible (false);
    multiView->setVisible (false);
    createView->setVisible (false);
    createMode = false;
    xs50->backdrop->setVisible (true);
    xs50->backdrop->toFront (false);
    ensureMachineTabs();
    xs50Aux.tmp.setSize (jmax (2, xs50->proc.getTotalNumOutputChannels(), xs50->proc.getTotalNumInputChannels()), 16384);
    xs50Aux.midiIn = &xs50->midi;
    xs50Aux.proc = &xs50->proc;
    asrMidi.xs12 = &xs50->midi;
    if (engine.getAuxSource() != &xs50Aux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&xs50Aux); }
    resized();
    spectralBtn.setEnabled (false);
    noteSectionChange (prev);
    commands.commandStatusChanged();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Maquinas de estudio: XS-50 sinte lineal]");
    enableAllMidiInputs();
    xs50->editor->grabKeyboardFocus();
}

// ============================================================================ pestana XS-01
bool MainComponent::xs01Visible() const { return xs01 != nullptr && xs01->backdrop->isVisible(); }

void MainComponent::hideXs01()
{
    if (! xs01Visible()) return;
    xs01->backdrop->setVisible (false);
    asrMidi.xs12 = nullptr;
    if (engine.getAuxSource() == &xs01Aux) engine.setAuxSource (auxBeforeAsr);
    resized();
}

void MainComponent::layoutXs01 (juce::Rectangle<int> main)
{
    xs01->backdrop->setBounds (main);
    xs01->editor->setBounds (0, 0, main.getWidth(), main.getHeight());
}

void MainComponent::showXs01()
{
    if (xs01 == nullptr)
    {
        xs01 = std::make_unique<Xs01Room>();
        struct Backdrop : Component { void paint (Graphics& g) override { g.fillAll (Colour (0xff1b1d22)); } };
        xs01->backdrop = std::make_unique<Backdrop>();
        xs01->editor.reset (xs01->proc.createEditor());
        if (auto* ed = dynamic_cast<AudioProcessorEditor*> (xs01->editor.get())) ed->setResizable (false, false);
        xs01->backdrop->addAndMakeVisible (*xs01->editor);
        addChildComponent (*xs01->backdrop);
        xs01->midi.reset (44100.0);
    }
    if (xs01Visible()) return;
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideAsrRoom();
    hideXs12();
    hideMpc();
    hideXs81();
    hideXs50();
    hideKing();
    hideRoms();
    lastMachine = 5;
    if (xtrakerOwner != nullptr) xtrakerOwner->setVisible (false);
    waveView.setVisible (false);
    multiView->setVisible (false);
    createView->setVisible (false);
    createMode = false;
    xs01->backdrop->setVisible (true);
    xs01->backdrop->toFront (false);
    ensureMachineTabs();
    xs01Aux.tmp.setSize (jmax (2, xs01->proc.getTotalNumOutputChannels(), xs01->proc.getTotalNumInputChannels()), 16384);
    xs01Aux.midiIn = &xs01->midi;
    xs01Aux.proc = &xs01->proc;
    asrMidi.xs12 = &xs01->midi;
    if (engine.getAuxSource() != &xs01Aux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&xs01Aux); }
    resized();
    spectralBtn.setEnabled (false);
    noteSectionChange (prev);
    commands.commandStatusChanged();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Maquinas de estudio: XS-01 sinte analogico]");
    enableAllMidiInputs();
    xs01->editor->grabKeyboardFocus();
}

// ============================================================================ pestana KINGSTON
bool MainComponent::kingVisible() const { return king != nullptr && king->backdrop->isVisible(); }

void MainComponent::hideKing()
{
    if (! kingVisible()) return;
    king->backdrop->setVisible (false);
    asrMidi.xs12 = nullptr;
    if (engine.getAuxSource() == &kingAux) engine.setAuxSource (auxBeforeAsr);
    resized();
}

void MainComponent::layoutKing (juce::Rectangle<int> main)
{
    king->backdrop->setBounds (main);
    king->editor->setBounds (0, 0, main.getWidth(), main.getHeight());
}

void MainComponent::showKing()
{
    if (king == nullptr)
    {
        king = std::make_unique<KingRoom>();
        struct Backdrop : Component { void paint (Graphics& g) override { g.fillAll (Colour (0xff1b1d22)); } };
        king->backdrop = std::make_unique<Backdrop>();
        king->editor.reset (king->proc.createEditor());
        if (auto* ed = dynamic_cast<AudioProcessorEditor*> (king->editor.get())) ed->setResizable (false, false);
        king->backdrop->addAndMakeVisible (*king->editor);
        addChildComponent (*king->backdrop);
        king->midi.reset (44100.0);
    }
    if (kingVisible()) return;
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideAsrRoom();
    hideXs12();
    hideMpc();
    hideXs81();
    hideXs50();
    hideXs01();
    hideRoms();
    lastMachine = 6;
    if (xtrakerOwner != nullptr) xtrakerOwner->setVisible (false);
    waveView.setVisible (false);
    multiView->setVisible (false);
    createView->setVisible (false);
    createMode = false;
    king->backdrop->setVisible (true);
    king->backdrop->toFront (false);
    ensureMachineTabs();
    openOutputs (king->proc);
    kingAux.tmp.setSize (jmax (2, king->proc.getTotalNumOutputChannels(), king->proc.getTotalNumInputChannels()), 16384);
    kingAux.midiIn = &king->midi;
    kingAux.proc = &king->proc;
    asrMidi.xs12 = &king->midi;
    if (engine.getAuxSource() != &kingAux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&kingAux); }
    resized();
    spectralBtn.setEnabled (false);
    noteSectionChange (prev);
    commands.commandStatusChanged();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Maquinas de estudio: KINGSTON 90s Workstation]");
    enableAllMidiInputs();
    king->editor->grabKeyboardFocus();
}

void MainComponent::showAsr()
{
    if (asrRoom == nullptr)
    {
        asrHost = std::make_unique<asr10::Asr10Host>();
        asrHost->pauseWithoutAudio = true;   // fuera de la sala no gasta un nucleo de la CPU
        asrRoom = std::make_unique<asr10::Asr10Studio> (*asrHost);
        addChildComponent (*asrRoom);
    }
    if (asrRoom->isVisible()) return;
    const int prev = currentSection();
    engine.stop();
    sequencer.stop();
    hideXs12();
    hideMpc();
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
    asrRoom->setVisible (true);
    asrRoom->toFront (false);
    lastMachine = 0;
    ensureMachineTabs();
    asrAux.host = asrHost.get();
    asrMidi.host = asrHost.get();
    asrAux.tmp.setSize (2, 16384);
    if (engine.getAuxSource() != &asrAux) { auxBeforeAsr = engine.getAuxSource(); engine.setAuxSource (&asrAux); }
    resized();
    spectralBtn.setEnabled (false);
    noteSectionChange (prev);
    commands.commandStatusChanged();
    if (onTitleChanged) onTitleChanged ("XStudio Suite - [Maquinas de estudio: XS-10]");
    enableAllMidiInputs();
    if (asrMidiTimer == nullptr)
    {
        struct MidiPoll : Timer { std::function<void()> fn; void timerCallback() override { fn(); } };
        auto t = std::make_unique<MidiPoll>();
        t->fn = [this] { if (visibleMachine() >= 0) enableAllMidiInputs(); };
        t->startTimer (2000);
        asrMidiTimer = std::move (t);
    }
    asrRoom->autoStart();
    if (! asrHost->roms().complete() && SystemStats::getEnvironmentVariable ("XSTUDIO_SNAPSHOTS", {}).isEmpty())
        asrRoom->chooseFolder();
}

void MainComponent::updateTitle()
{
    if (onTitleChanged && createMode)
    {
        const File bf (props->getUserSettings()->getValue ("beatFile"));
        onTitleChanged ("XStudio Suite - [Crear] " + (bf.existsAsFile() ? bf.getFileName() : String ("(proyecto sin titulo)")));
        return;
    }
    if (onTitleChanged)
        onTitleChanged ("XStudio Suite - " + (multitrackMode ? "[Multipista] " + (session.getProjectFile() == File() ? String ("(sesion sin titulo)") : session.getProjectFile().getFileName())
                                                                     + (session.hasChanged() ? " *" : "")
                                                               : doc.getTitle() + (doc.hasChanged() ? " *" : "")));
}

void MainComponent::updateStatus()
{
    updateLiveRecordCompensation();
    const double sr = doc.getSampleRate();
    StringArray t;
    if (engine.isRecording())
        t.add ("Grabando...");
    else if (engine.isPlaying())
        t.add ("Reproduciendo");
    else
        t.add (pausedAt >= 0 ? "En pausa" : "Detenido");

    if (multitrackMode)
    {
        const double ssr = session.getSampleRate();
        int clips = 0;
        for (auto& tr : session.getState().tracks) clips += (int) tr.clips.size();
        t.add ("Sesion: " + String ((int) ssr) + " Hz - 32-bit float");
        t.add (String ((int) session.getState().tracks.size()) + " pistas, " + String (clips) + " clips");
        t.add (WaveformView::formatTime (session.getLengthSeconds()));
        auto dev = engine.getDeviceManager().getCurrentAudioDevice();
        t.add (dev != nullptr ? dev->getTypeName() + " " + String ((int) dev->getCurrentSampleRate()) + " Hz / " + String (dev->getCurrentBufferSizeSamples())
                       + " (" + String ((dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples()) * 1000.0 / jmax (1.0, dev->getCurrentSampleRate()), 1)
                       + " ms) " + String (dev->getActiveInputChannels().countNumberOfSetBits()) + "x" + String (dev->getActiveOutputChannels().countNumberOfSetBits())
                     : String ("Sin dispositivo"));
        t.add ("CPU " + String (engine.getCpuUsage() * 100.0, 1) + "%");
        t.add (File::descriptionOfSizeInBytes (File::getSpecialLocation (File::tempDirectory).getBytesFreeOnVolume()) + " libres");
        status.setTexts (t);
        auto ft = [] (double v) { return WaveformView::formatTime (v); };
        transport.rangeDisplay.setValues (ft (session.hasTimeSelection() ? session.selStart : session.cursor),
                                          session.hasTimeSelection() ? ft (session.selEnd) : String(),
                                          ft (session.selEnd - session.selStart),
                                          ft (multiView->getViewStart()), ft (multiView->getViewEnd()),
                                          ft (multiView->getViewEnd() - multiView->getViewStart()));
        return;
    }
    t.add (String ((int) sr) + " Hz - " + String (doc.getSourceBitDepth()) + "-bit - "
           + (doc.getNumChannels() == 1 ? "Mono" : doc.getNumChannels() == 2 ? "Estereo" : String (doc.getNumChannels()) + " canales"));
    const double bytes = (double) doc.getLength() * doc.getNumChannels() * doc.getSourceBitDepth() / 8.0;
    t.add (File::descriptionOfSizeInBytes ((int64) bytes));
    t.add (samplesToTime (doc.getLength(), sr));
    auto dev = engine.getDeviceManager().getCurrentAudioDevice();
    t.add (dev != nullptr ? dev->getTypeName() + " " + String ((int) dev->getCurrentSampleRate()) + " Hz / " + String (dev->getCurrentBufferSizeSamples())
                       + " (" + String ((dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples()) * 1000.0 / jmax (1.0, dev->getCurrentSampleRate()), 1)
                       + " ms) " + String (dev->getActiveInputChannels().countNumberOfSetBits()) + "x" + String (dev->getActiveOutputChannels().countNumberOfSetBits())
                     : String ("Sin dispositivo"));
    t.add ("CPU " + String (engine.getCpuUsage() * 100.0, 1) + "%");
    t.add (File::descriptionOfSizeInBytes (File::getSpecialLocation (File::tempDirectory).getBytesFreeOnVolume()) + " libres");
    status.setTexts (t);

    transport.rangeDisplay.setValues (
        doc.hasSelection() ? samplesToTime (doc.getSelectionStart(), sr) : samplesToTime (doc.getCursor(), sr),
        doc.hasSelection() ? samplesToTime (doc.getSelectionEnd(), sr) : String(),
        doc.hasSelection() ? samplesToTime (doc.getSelectionLength(), sr) : String ("0:00.000"),
        samplesToTime (waveView.getViewStart(), sr), samplesToTime (waveView.getViewEnd(), sr),
        samplesToTime (waveView.getViewEnd() - waveView.getViewStart(), sr));
}

void MainComponent::onTick()
{
    if (createMode)
    {
        const auto& sq = sequencer.currentSequence();
        transport.setLoopState (createView->isLooping());
        transport.timeDisplay.setText (seq::formatBBT (sequencer.isPlaying() ? sequencer.getPosition() : 0, sq.beatsPerBar));
        transport.timeDisplay.setState (sequencer.isCountingIn() ? "CUENTA" : sequencer.isRecording() ? "REC" : sequencer.isPlaying() ? "PLAY" : "");
        return;
    }
    const double sr = multitrackMode ? session.getSampleRate() : doc.getSampleRate();
    if (engine.isRecording())
    {
        transport.timeDisplay.setText (WaveformView::formatTime ((double) engine.getRecordedSamples() / engine.getRecordingSampleRate()));
        transport.timeDisplay.setState ("REC");
    }
    else if (engine.isPlaying())
    {
        transport.timeDisplay.setText (samplesToTime (engine.getPosition(), sr));
        transport.timeDisplay.setState (loopMode ? "PLAY  LOOP" : "PLAY");
    }
    else
    {
        transport.timeDisplay.setText (multitrackMode ? WaveformView::formatTime (pausedAt >= 0 ? (double) pausedAt / sr : session.cursor)
                                                      : samplesToTime (pausedAt >= 0 ? pausedAt : doc.getCursor(), sr));
        transport.timeDisplay.setState (pausedAt >= 0 ? "PAUSA" : "");
    }
    pollControllerButtons();
    if (pluginHost != nullptr)
    {
        static int faultTick = 0;
        if (++faultTick % 15 == 0)
        {
            const auto faults = pluginHost->takeRuntimeFaults();
            if (! faults.isEmpty())
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Plugin con fallo",
                    "El plugin " + faults.joinIntoString (", ") + " fallo mientras sonaba. Se silencio para que la aplicacion siga funcionando.\n"
                    "Guarda tu proyecto; puedes quitarlo del canal o del rack y volver a cargarlo.", {}, this);
        }
    }
    static int n = 0;
    if (++n % 10 == 0)
        updateStatus();
}

void MainComponent::pollControllerButtons()
{
    // Botones del controlador (transporte del MPK mini Plus / MMC / PROG CH)
    for (int b = 0; b < 5; ++b)
    {
        const auto c = sequencer.transportPresses[(size_t) b].load();
        if (c == ctrlPressSeen[(size_t) b]) continue;
        ctrlPressSeen[(size_t) b] = c;
        if (createMode) createView->controllerTransport (b);
        else
        {
            static const int cmds[] = { cmd::transportRewind, cmd::transportForward, cmd::transportStop, cmd::transportPlay, cmd::transportRecord };
            int id = cmds[b];
            if (b == 3 && engine.isPlaying()) id = cmd::transportStop;
            commands.invokeDirectly (id, true);
        }
    }
    if (const auto pc = sequencer.programChanges.load(); pc != ctrlProgramSeen)
    {
        ctrlProgramSeen = pc;
        if (createMode) createView->controllerProgram (sequencer.lastProgram.load());
    }
}

void MainComponent::changeListenerCallback (ChangeBroadcaster* src)
{
    if (src == &doc || src == &session)
    {
        updateTitle();
        updateStatus();
        commands.commandStatusChanged();
    }
    else
    {
        if (src == &engine)
            devicePrepared();
        updateStatus();
    }
    if (src == &session)
    {
        reconcileRacks();
        updateMidiTarget();
        updateMonitors();
    }
    if (src == &engine)
        updateMonitors();
}

// ============================================================================
// Audio / MIDI avanzado
// ============================================================================
void MainComponent::applyAudioOptions()
{
    engine.mainOutPair = audioOpts.mainOutPair;
    engine.mirrorToAllOutputs = audioOpts.mirrorOutputs;
    engine.monitorGain = Decibels::decibelsToGain (audioOpts.monitorGainDb);
    engine.monitorOnlyWhileRecording = audioOpts.monitorMode != 2;
    updateMonitors();
    if (surface == nullptr)
    {
        surface = std::make_unique<ControlSurface> (session);
        surface->onPlay = [this] { commands.invokeDirectly (cmd::transportPlay, true); };
        surface->onStop = [this] { doStop(); };
        surface->onRecord = [this] { commands.invokeDirectly (cmd::transportRecord, true); };
        surface->onRewind = [this] { commands.invokeDirectly (cmd::transportRewind, true); };
        surface->onForward = [this] { commands.invokeDirectly (cmd::transportForward, true); };
        surface->onToStart = [this] { commands.invokeDirectly (cmd::transportGotoStart, true); };
        surface->onToEnd = [this] { commands.invokeDirectly (cmd::transportGotoEnd, true); };
        surface->onLoop = [this] { commands.invokeDirectly (cmd::transportLoop, true); };
    }
    surface->setProtocol (audioOpts.surfaceProtocol);
    sequencer.extSync = audioOpts.followClock;
    if (! sequencer.onExternalTransport)
        sequencer.onExternalTransport = [this] (bool start, int64 from) {
            if (! createMode) return; // el reloj externo gobierna la seccion Crear
            if (start)
            {
                sequencer.start (from, false);
                engine.play (0, sequencer.getSourceLength(), false);
            }
            else
            {
                engine.stop();
                sequencer.stop();
            }
        };
    if (surface->getInputId() != audioOpts.surfaceIn || surface->getOutputId() != audioOpts.surfaceOut)
        surface->setPorts (engine.getDeviceManager(), audioOpts.surfaceIn, audioOpts.surfaceOut);
    const String wantClock = audioOpts.sendClock ? audioOpts.clockOut : String();
    if (wantClock != openClockId)
    {
        sequencer.clockOutput = nullptr;
        clockOut.reset();
        openClockId = wantClock;
        if (wantClock.isNotEmpty())
        {
            clockOut = MidiOutput::openDevice (wantClock);
            if (clockOut != nullptr) clockOut->startBackgroundThread();
        }
        sequencer.clockOutput = clockOut.get();
    }
    const auto li = engine.getLatencyInfo();
    sequencer.clockLatencyMs = li.outputSamples * 1000.0 / jmax (1.0, li.sampleRate);
    audioOpts.save (*props->getUserSettings());
    saveAudioDeviceState();
}

void MainComponent::saveAudioDeviceState()
{
    // Se guarda la configuracion actual, salvo que la tarjeta guardada no apareciera y el usuario no haya cambiado nada
    // (asi una tarjeta USB apagada al arrancar no borra la configuracion elegida)
    auto* cur = engine.getDeviceManager().getCurrentAudioDevice();
    const bool keepSaved = savedAudioXml != nullptr && ! audioChangedByUser
                           && (cur == nullptr || cur->getName() != savedAudioXml->getStringAttribute ("audioOutputDeviceName"));
    if (keepSaved) return;
    if (auto xml = engine.getDeviceManager().createStateXml())
    {
        props->getUserSettings()->setValue ("audioDevice", xml.get());
        savedAudioXml = std::make_unique<XmlElement> (*xml);
    }
    props->saveIfNeeded();
}

void MainComponent::updateMonitors()
{
    engine.clearMonitors();
    if (audioOpts.monitorMode == 0)
        return;
    int m = 0;
    for (auto& t : session.getState().tracks)
    {
        if (! t.armed) continue;
        if (t.inputPair < 0)
        {
            if (m < AudioEngine::maxMonitors) { engine.monitorPan[(size_t) m] = t.pan; engine.monitorInputs[(size_t) m++] = -t.inputPair - 1; }
        }
        else
            for (int k = 0; k < 2 && m < AudioEngine::maxMonitors; ++k)
            {
                engine.monitorPan[(size_t) m] = k == 0 ? -1.0f : 1.0f;
                engine.monitorInputs[(size_t) m++] = t.inputPair * 2 + k;
            }
    }
}

void MainComponent::updateLiveRecordCompensation()
{
    // Grabacion MIDI en vivo: la nota se coloca donde el musico la oyo (salida + bloque de render + llegada del MIDI)
    const auto li = engine.getLatencyInfo();
    int comp = 0;
    if (audioOpts.recCompMode == 1) comp = (int) (audioOpts.recCompMs * 0.001 * li.sampleRate);
    else if (audioOpts.recCompMode == 0)
        comp = li.outputSamples + li.bufferSamples;   // el momento real de llegada del MIDI ya se tiene en cuenta en el secuenciador
    if (audioOpts.recCompMode == 0) comp += (int) (audioOpts.recCalibMs * 0.001 * li.sampleRate);   // ajuste medido con "Calibrar"
    sequencer.liveRecordCompSamples = jmax (0, comp);
}

int MainComponent::recordCompensationSamples() const
{
    const auto li = engine.getLatencyInfo();
    if (audioOpts.recCompMode == 2) return 0;
    if (audioOpts.recCompMode == 1) return (int) (audioOpts.recCompMs * 0.001 * li.sampleRate);
    return li.inputSamples + li.outputSamples;
}

// ============================================================================
// Comandos
// ============================================================================
void MainComponent::getAllCommands (Array<CommandID>& c)
{
    c.addArray ({ cmd::fileNew, cmd::fileOpen, cmd::fileSave, cmd::fileSaveAs, cmd::fileRevert, cmd::fileExit,
                  cmd::transportPlay, cmd::transportStop, cmd::transportPause, cmd::transportRecord, cmd::transportLoop,
                  cmd::transportGotoStart, cmd::transportGotoEnd, cmd::transportRewind, cmd::transportForward,
                  cmd::transportPlayToEnd,
                  cmd::viewToggleMode, cmd::viewCreate, cmd::viewXtraker, cmd::viewAsr, cmd::viewXs12, cmd::viewMpc, cmd::viewXs81, cmd::viewXs50, cmd::viewXs01, cmd::viewKing, cmd::viewRom0, cmd::viewRom1, cmd::viewRom2, cmd::viewRom3, cmd::viewRom4, cmd::viewRom5, cmd::viewRom6, cmd::viewRom7, cmd::viewRom8, cmd::viewRom9, cmd::viewRom10, cmd::viewRom11, cmd::viewTape, cmd::viewConsole, cmd::viewBack, cmd::viewWaveform, cmd::viewMultitrack, cmd::viewSpectral, cmd::viewZoomIn,
                  cmd::viewZoomOut, cmd::viewZoomFull, cmd::viewZoomSelection, cmd::viewZoomVIn, cmd::viewZoomVOut,
                  cmd::viewZoomVReset,
                  cmd::editUndo, cmd::editRedo, cmd::editCut, cmd::editCopy, cmd::editPaste, cmd::editMixPaste,
                  cmd::editSelectAll, cmd::editSelectNone, cmd::editAddMarker,
                  cmd::optAudioSettings, cmd::optAbout, cmd::optManual, cmd::optShortcuts, cmd::optMidiMonitor, cmd::optSurfaceSim, cmd::optProcMonitor, cmd::optTuner, cmd::optMixAssistant });
    addEditCommands (c);
    addMultiCommands (c);
}

void MainComponent::getCommandInfo (CommandID id, ApplicationCommandInfo& info)
{
    const bool wave = ! multitrackMode;
    const bool hasData = ! doc.isEmpty();
    const bool sel = doc.hasSelection();
    const auto ctrl = ModifierKeys::commandModifier;
    const auto shift = ModifierKeys::shiftModifier;

    switch (id)
    {
        case cmd::fileNew:      info.setInfo (createMode ? "Nuevo proyecto (Crear)" : multitrackMode ? "Nueva sesion multipista" : "Nuevo",
                                              "Nuevo archivo, sesion o proyecto segun la vista", "Archivo", 0); info.addDefaultKeypress ('n', ctrl); break;
        case cmd::fileOpen:     info.setInfo ("Abrir...", "Abrir archivo de audio", "Archivo", 0); info.addDefaultKeypress ('o', ctrl); break;
        case cmd::fileSave:     info.setInfo (createMode ? "Guardar proyecto (Crear)" : ! wave ? "Guardar sesion multipista" : "Guardar", "Guardar", "Archivo", 0);
                                info.addDefaultKeypress ('s', ctrl); info.setActive (createMode || ! wave || hasData); break;
        case cmd::fileSaveAs:   info.setInfo (createMode ? "Guardar proyecto como..." : ! wave ? "Guardar sesion como..." : "Guardar como...", "Guardar como", "Archivo", 0);
                                info.addDefaultKeypress ('s', ctrl | shift); info.setActive (createMode || ! wave || hasData); break;
        case cmd::fileRevert:   info.setInfo ("Revertir a guardado", "Recargar desde disco", "Archivo", 0); info.setActive (wave && doc.getFile().existsAsFile()); break;
        case cmd::fileExit:     info.setInfo ("Salir", "Salir de XStudio Suite", "Archivo", 0); info.addDefaultKeypress (KeyPress::F4Key, ModifierKeys::altModifier); break;

        case cmd::transportPlay:      info.setInfo ("Reproducir / Detener", "Reproducir", "Transporte", 0); info.addDefaultKeypress (KeyPress::spaceKey, 0); break;
        case cmd::transportStop:      info.setInfo ("Detener", "Detener", "Transporte", 0); break;
        case cmd::transportPause:     info.setInfo ("Pausa", "Pausa", "Transporte", 0); info.addDefaultKeypress ('p', ctrl); break;
        case cmd::transportRecord:    info.setInfo ("Grabar", "Grabar", "Transporte", 0); info.addDefaultKeypress (KeyPress::spaceKey, ctrl); break;
        case cmd::transportLoop:      info.setInfo ("Bucle", "Reproduccion en bucle", "Transporte", 0); info.addDefaultKeypress ('l', 0); info.setTicked (loopMode); break;
        case cmd::transportGotoStart: info.setInfo ("Ir al inicio", "Ir al inicio", "Transporte", 0); info.addDefaultKeypress (KeyPress::homeKey, 0); break;
        case cmd::transportGotoEnd:   info.setInfo ("Ir al final", "Ir al final", "Transporte", 0); info.addDefaultKeypress (KeyPress::endKey, 0); break;
        case cmd::transportRewind:    info.setInfo ("Retroceder", "Retroceder", "Transporte", 0); info.addDefaultKeypress (KeyPress::leftKey, ctrl); break;
        case cmd::transportForward:   info.setInfo ("Avanzar", "Avanzar", "Transporte", 0); info.addDefaultKeypress (KeyPress::rightKey, ctrl); break;
        case cmd::transportPlayToEnd: info.setInfo ("Reproducir hasta el final", "Reproducir hasta el final", "Transporte", 0); info.addDefaultKeypress (KeyPress::spaceKey, shift); break;

        case cmd::viewToggleMode:     info.setInfo ("Alternar Onda / Multipista", "Alternar vista", "Vista", 0); info.addDefaultKeypress (KeyPress::F12Key, 0); break;
        case cmd::viewWaveform:       info.setInfo ("Onda (edicion)", "Vista de onda", "Vista", 0); info.addDefaultKeypress ('3', ModifierKeys::commandModifier); info.setTicked (currentSection() == StudioNav::onda); break;
        case cmd::viewCreate:         info.setInfo ("Crear (produccion: secuenciador, pads, piano roll)", "Crear", "Vista", 0); info.addDefaultKeypress (KeyPress::F7Key, 0); info.addDefaultKeypress ('1', ModifierKeys::commandModifier); info.setTicked (createMode); break;
        case cmd::viewMultitrack:     info.setInfo ("Multipista (grabacion)", "Vista multipista", "Vista", 0); info.addDefaultKeypress ('2', ModifierKeys::commandModifier); info.setTicked (currentSection() == StudioNav::multipista); break;
        case cmd::viewAsr:            info.setInfo ("Maquinas de estudio: XS-10 (ASR-10)", "Maquinas: XS-10", "Vista", 0); info.addDefaultKeypress ('5', ModifierKeys::commandModifier); info.setTicked (visibleMachine() == 0); break;
        case cmd::viewXs12:           info.setInfo ("Maquinas de estudio: XS-12 Turbo (SP-12)", "Maquinas: XS-12 Turbo", "Vista", 0); info.addDefaultKeypress ('6', ModifierKeys::commandModifier); info.setTicked (visibleMachine() == 1); break;
        case cmd::viewXs81:           info.setInfo ("Maquinas de estudio: XS-81 (caja de ritmos de 1981)", "Maquinas: XS-81", "Vista", 0); info.addDefaultKeypress ('8', ModifierKeys::commandModifier); info.setTicked (visibleMachine() == 3); break;
        case cmd::viewXs50:           info.setInfo ("Maquinas de estudio: XS-50 (sintetizador lineal de 1987)", "Maquinas: XS-50", "Vista", 0); info.addDefaultKeypress ('9', ModifierKeys::commandModifier); info.setTicked (visibleMachine() == 4); break;
        case cmd::viewXs01:           info.setInfo ("Maquinas de estudio: XS-01 (sintetizador analogico de 1982)", "Maquinas: XS-01", "Vista", 0); info.addDefaultKeypress ('0', ModifierKeys::commandModifier); info.setTicked (visibleMachine() == 5); break;
        case cmd::viewRom0: case cmd::viewRom1: case cmd::viewRom2: case cmd::viewRom3: case cmd::viewRom4: case cmd::viewRom5: case cmd::viewRom6: case cmd::viewRom7: case cmd::viewRom8: case cmd::viewRom9: case cmd::viewRom10: case cmd::viewRom11:
                                      info.setInfo ("Maquinas de estudio: " + String (romwaves::kIds[id - cmd::viewRom0]), "Maquinas: " + String (romwaves::kIds[id - cmd::viewRom0]), "Vista", 0); info.setTicked (romVisible() == id - cmd::viewRom0); break;
        case cmd::viewTape:           info.setInfo ("Maquinas de estudio: B-16 (grabadora de cinta de 16 pistas)", "Maquinas: B-16", "Vista", 0); info.setTicked (visibleMachine() == kTape); break;
        case cmd::viewConsole:        info.setInfo ("Maquinas de estudio: CONSOLA 1604", "Maquinas: CONSOLA 1604", "Vista", 0); info.setTicked (visibleMachine() == kDesk); break;
        case cmd::viewKing:           info.setInfo ("Maquinas de estudio: KINGSTON 90s (estacion de trabajo reggae y dancehall)", "Maquinas: KINGSTON", "Vista", 0); info.addDefaultKeypress ('0', ModifierKeys::commandModifier | ModifierKeys::shiftModifier); info.setTicked (visibleMachine() == 6); break;
        case cmd::viewMpc:            info.setInfo ("Maquinas de estudio: MPC3000", "Maquinas: MPC3000", "Vista", 0); info.addDefaultKeypress ('7', ModifierKeys::commandModifier); info.setTicked (visibleMachine() == 2); break;
        case cmd::viewXtraker:        info.setInfo ("Xtraker (stems con IA)", "Xtraker", "Vista", 0); info.addDefaultKeypress ('4', ModifierKeys::commandModifier); info.setTicked (currentSection() == StudioNav::xtraker); break;
        case cmd::viewBack:           info.setInfo ("Volver a la sala anterior", "Volver", "Vista", 0); info.addDefaultKeypress (KeyPress::leftKey, ModifierKeys::altModifier); info.setActive (! navHistory.empty()); break;
        case cmd::viewSpectral:       info.setInfo ("Vista espectral", "Vista espectral de frecuencias", "Vista", 0);
                                      info.addDefaultKeypress ('s', ModifierKeys::altModifier); info.setActive (wave);
                                      info.setTicked (waveView.getDisplayMode() == WaveformView::DisplayMode::spectral); break;
        case cmd::viewZoomIn:         info.setInfo ("Zoom +", "Ampliar", "Vista", 0); info.addDefaultKeypress ('=', 0); info.addDefaultKeypress (KeyPress::upKey, ctrl); break;
        case cmd::viewZoomOut:        info.setInfo ("Zoom -", "Reducir", "Vista", 0); info.addDefaultKeypress ('-', 0); info.addDefaultKeypress (KeyPress::downKey, ctrl); break;
        case cmd::viewZoomFull:       info.setInfo ("Ver todo", "Ver todo el archivo", "Vista", 0); info.addDefaultKeypress (KeyPress::homeKey, ctrl); break;
        case cmd::viewZoomSelection:  info.setInfo ("Zoom a la seleccion", "Zoom a la seleccion", "Vista", 0); info.addDefaultKeypress ('e', ctrl); info.setActive (wave ? sel : session.hasTimeSelection()); break;
        case cmd::viewZoomVIn:        info.setInfo ("Zoom vertical +", "Zoom vertical +", "Vista", 0); info.addDefaultKeypress (KeyPress::upKey, ModifierKeys::altModifier); break;
        case cmd::viewZoomVOut:       info.setInfo ("Zoom vertical -", "Zoom vertical -", "Vista", 0); info.addDefaultKeypress (KeyPress::downKey, ModifierKeys::altModifier); break;
        case cmd::viewZoomVReset:     info.setInfo ("Zoom vertical normal", "Restablecer zoom vertical", "Vista", 0); break;

        case cmd::editUndo:
            if (createMode)
            {
                info.setInfo ("Deshacer (Crear)", "Deshacer", "Edicion", 0);
                info.addDefaultKeypress ('z', ctrl); info.setActive (createView->canUndo()); break;
            }
        {
            auto& um = wave ? doc.getUndoManager() : session.getUndoManager();
            info.setInfo ("Deshacer " + um.getUndoDescription(), "Deshacer", "Edicion", 0);
            info.addDefaultKeypress ('z', ctrl); info.setActive (um.canUndo()); break;
        }
        case cmd::editRedo:
            if (createMode)
            {
                info.setInfo ("Rehacer (Crear)", "Rehacer", "Edicion", 0);
                info.addDefaultKeypress ('y', ctrl); info.addDefaultKeypress ('z', ctrl | shift);
                info.setActive (createView->canRedo()); break;
            }
        {
            auto& um = wave ? doc.getUndoManager() : session.getUndoManager();
            info.setInfo ("Rehacer " + um.getRedoDescription(), "Rehacer", "Edicion", 0);
            info.addDefaultKeypress ('y', ctrl); info.addDefaultKeypress ('z', ctrl | shift);
            info.setActive (um.canRedo()); break;
        }
        case cmd::editCut:       info.setInfo ("Cortar", "Cortar", "Edicion", 0); info.addDefaultKeypress ('x', ctrl); info.setActive (wave ? sel : session.selectedClip >= 0); break;
        case cmd::editCopy:      info.setInfo ("Copiar", "Copiar", "Edicion", 0); info.addDefaultKeypress ('c', ctrl); info.setActive (wave ? sel : session.selectedClip >= 0); break;
        case cmd::editPaste:     info.setInfo ("Pegar", "Pegar", "Edicion", 0); info.addDefaultKeypress ('v', ctrl); info.setActive (clipboard.getNumSamples() > 0 || clipClipboard.has_value()); break;
        case cmd::editMixPaste:  info.setInfo ("Mezclar al pegar (Mix Paste)...", "Mix Paste", "Edicion", 0); info.addDefaultKeypress ('v', ctrl | shift); info.setActive (wave && clipboard.getNumSamples() > 0); break;
        case cmd::editSelectAll: info.setInfo ("Seleccionar todo", "Seleccionar todo", "Edicion", 0); info.addDefaultKeypress ('a', ctrl); info.setActive (wave ? hasData : session.getLengthSeconds() > 0); break;
        case cmd::editSelectNone:info.setInfo ("Quitar seleccion", "Quitar seleccion", "Edicion", 0); info.addDefaultKeypress (KeyPress::escapeKey, 0); break;
        case cmd::editAddMarker: info.setInfo ("Agregar marcador", "Agregar marcador", "Edicion", 0); info.addDefaultKeypress (KeyPress::F8Key, 0); info.setActive (wave && hasData); break;

        case cmd::optAudioSettings: info.setInfo ("Configuracion de audio y MIDI...", "Tarjeta, canales, latencia, monitoreo, MIDI, superficie de control", "Opciones", 0); info.addDefaultKeypress (KeyPress::F9Key, 0); break;
        case cmd::optManual:        info.setInfo ("Manual de XStudio y de las maquinas", "Manual integrado", "Ayuda", 0); info.addDefaultKeypress (KeyPress::F1Key, 0); break;
        case cmd::optShortcuts:     info.setInfo ("Atajos de teclado...", "Lista de atajos", "Ayuda", 0); break;
        case cmd::optMidiMonitor:   info.setInfo ("Monitor MIDI...", "Muestra cada mensaje MIDI que llega", "Opciones", 0); break;
        case cmd::optProcMonitor:   info.setInfo ("Monitor de procesamiento (CPU / memoria)...", "Carga del audio, cortes, latencia, memoria y CPU por canal", "Opciones", 0);
                                    info.addDefaultKeypress ('p', ModifierKeys::ctrlModifier | ModifierKeys::shiftModifier); break;
        case cmd::optMixAssistant:  info.setInfo ("ASISTENTE DE MEZCLA (Crear)...", "Escucha cada canal y propone volumen, paneo, EQ y compresion", "Opciones", 0); break;
        case cmd::optTuner:         info.setInfo ("AFINADOR...", "Afina guitarra, bajo, cuatro, voz... por la entrada de la tarjeta", "Opciones", 0);
                                    info.addDefaultKeypress ('t', ModifierKeys::ctrlModifier | ModifierKeys::shiftModifier); break;
        case cmd::optSurfaceSim:    info.setInfo ("Simulador de superficie y MIDI Clock...", "Prueba MCU/HUI y el reloj externo sin el aparato", "Opciones", 0); break;
        case cmd::optAbout:         info.setInfo ("Acerca de XStudio Suite...", "Acerca de", "Ayuda", 0); break;
        default: if (! getMultiCommandInfo (id, info)) getEditCommandInfo (id, info); break;
    }
}

bool MainComponent::perform (const InvocationInfo& info)
{
    const double sr = doc.getSampleRate();
    switch (info.commandID)
    {
        case cmd::fileNew:
            if (createMode)
            {
                // Crear: proyecto nuevo desde cero (patrones, cancion, canales, pads y grooves)
                AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon).withTitle ("Nuevo proyecto")
                                            .withMessage ("Borrar el proyecto actual de la seccion Crear y empezar uno nuevo desde cero?")
                                            .withButton ("Nuevo").withButton ("Cancelar").withAssociatedComponent (this),
                                        [this] (int r) { if (r == 1 && createView->onNewProject) createView->onNewProject(); });
            }
            else if (multitrackMode)
                newSession();
            else
                confirmDiscard ([this] { showNewDialog(); });
            return true;
        case cmd::fileOpen:   confirmDiscard ([this] { doOpen(); }); return true;
        case cmd::fileSave:
            if (createMode) { if (createView->onSaveProject) createView->onSaveProject(); return true; }
            if (multitrackMode) { saveSession (false); return true; }
            if (doc.getFile() == File() || ! formatManager.findFormatForFileExtension (doc.getFile().getFileExtension()))
                doSaveAs();
            else
                saveTo (doc.getFile(), doc.getSourceBitDepth());
            return true;
        case cmd::fileSaveAs:
            if (createMode) { if (createView->onSaveProjectAs) createView->onSaveProjectAs(); return true; }
            if (multitrackMode) { saveSession (true); return true; }
            doSaveAs();
            return true;
        case cmd::fileRevert: { auto f = doc.getFile(); engine.stop(); openFile (f); return true; }
        case cmd::fileExit:   JUCEApplication::getInstance()->systemRequestedQuit(); return true;

        case cmd::transportPlay:
            if (createMode && ! (engine.isPlaying() || sequencer.isPlaying())) createView->syncModeToView();
            if (engine.isPlaying() || engine.isRecording() || (createMode && sequencer.isPlaying())) doStop(); else doPlay (false);
            return true;
        case cmd::transportPlayToEnd: doPlay (true); return true;
        case cmd::transportStop:  doStop(); return true;
        case cmd::transportPause:
            if (engine.isPlaying()) { pausedAt = engine.getPosition(); engine.stop(); }
            else if (pausedAt >= 0) doPlay (false);
            return true;
        case cmd::transportRecord: if (engine.isRecording() || sequencer.isRecording()) doStop(); else doRecord(); return true;
        case cmd::transportLoop:
            if (createMode) { createView->toggleLoop(); transport.setLoopState (createView->isLooping()); break; }
            loopMode = ! loopMode;
            engine.setLooping (loopMode);
            transport.setLoopState (loopMode);
            commands.commandStatusChanged();
            return true;
        case cmd::transportGotoStart:
            pausedAt = -1;
            if (multitrackMode) { session.cursor = 0.0; session.sendChangeMessage(); }
            else { doc.setCursor (0); waveView.scrollToSample (0); }
            return true;
        case cmd::transportGotoEnd:
            pausedAt = -1;
            if (multitrackMode) { session.cursor = session.getLengthSeconds(); session.sendChangeMessage(); }
            else { doc.setCursor (doc.getLength()); waveView.scrollToSample (doc.getLength()); }
            return true;
        case cmd::transportRewind:
        case cmd::transportForward:
        {
            if (multitrackMode)
            {
                const double step = jmax (0.5, (multiView->getViewEnd() - multiView->getViewStart()) / 10.0);
                const double base = engine.isPlaying() ? (double) engine.getPosition() / session.getSampleRate() : session.cursor;
                session.cursor = jmax (0.0, base + (info.commandID == cmd::transportForward ? step : -step));
                if (engine.isPlaying()) { engine.stop(); doPlay (false); }
                session.sendChangeMessage();
                return true;
            }
            const auto step = (int64) jmax (sr * 0.5, (double) (waveView.getViewEnd() - waveView.getViewStart()) / 10.0);
            const auto base = engine.isPlaying() ? engine.getPosition() : doc.getCursor();
            const auto np = jlimit<int64> (0, doc.getLength(), base + (info.commandID == cmd::transportForward ? step : -step));
            if (engine.isPlaying()) { engine.stop(); doc.setCursor (np); doPlay (false); }
            else doc.setCursor (np);
            waveView.scrollToSample (np);
            return true;
        }

        case cmd::viewToggleMode:  setMultitrackMode (! multitrackMode); return true;
        case cmd::viewCreate:      setCreateMode (true); return true;
        case cmd::viewXtraker:     showXtraker(); return true;
        case cmd::viewAsr:         showAsr(); return true;
        case cmd::viewXs12:        showXs12(); return true;
        case cmd::viewMpc:         showMpc(); return true;
        case cmd::viewXs81:        showXs81(); return true;
        case cmd::viewXs50:        showXs50(); return true;
        case cmd::viewXs01:        showXs01(); return true;
        case cmd::viewKing:        showKing(); return true;
        case cmd::viewRom0: case cmd::viewRom1: case cmd::viewRom2: case cmd::viewRom3: case cmd::viewRom4: case cmd::viewRom5: case cmd::viewRom6: case cmd::viewRom7: case cmd::viewRom8: case cmd::viewRom9: case cmd::viewRom10: case cmd::viewRom11: showRom (info.commandID - cmd::viewRom0); return true;
        case cmd::viewTape: showTape (false); return true;
        case cmd::viewConsole: showTape (true); return true;
        case cmd::viewBack:        goBackSection(); return true;
        case cmd::viewWaveform:    setMultitrackMode (false); return true;
        case cmd::viewMultitrack:  setMultitrackMode (true); return true;
        case cmd::viewSpectral:
            waveView.setDisplayMode (waveView.getDisplayMode() == WaveformView::DisplayMode::spectral
                                         ? WaveformView::DisplayMode::waveform : WaveformView::DisplayMode::spectral);
            spectralBtn.setToggleState (waveView.getDisplayMode() == WaveformView::DisplayMode::spectral, dontSendNotification);
            specViewBtn.setToggleState (spectralBtn.getToggleState(), dontSendNotification); waveViewBtn.setToggleState (! spectralBtn.getToggleState(), dontSendNotification);
            commands.commandStatusChanged();
            return true;
        case cmd::viewZoomIn:        if (multitrackMode) multiView->zoomIn(); else waveView.zoomIn(); return true;
        case cmd::viewZoomOut:       if (multitrackMode) multiView->zoomOut(); else waveView.zoomOut(); return true;
        case cmd::viewZoomFull:      if (multitrackMode) multiView->zoomFull(); else waveView.zoomFull(); return true;
        case cmd::viewZoomSelection: if (multitrackMode) multiView->zoomToSelection(); else waveView.zoomToSelection(); return true;
        case cmd::viewZoomVIn:       waveView.zoomVerticalIn(); return true;
        case cmd::viewZoomVOut:      waveView.zoomVerticalOut(); return true;
        case cmd::viewZoomVReset:    waveView.zoomVerticalReset(); return true;

        case cmd::editUndo: if (createMode) createView->undo(); else if (multitrackMode) session.getUndoManager().undo(); else { engine.stop(); doc.getUndoManager().undo(); } return true;
        case cmd::editRedo: if (createMode) createView->redo(); else if (multitrackMode) session.getUndoManager().redo(); else { engine.stop(); doc.getUndoManager().redo(); } return true;
        case cmd::editCopy:
            if (multitrackMode)
            {
                for (auto& tr : session.getState().tracks)
                    for (auto& c : tr.clips)
                        if (c.id == session.selectedClip)
                        {
                            clipClipboard = c;
                            // tambien como audio, para pegarlo en la onda, el rack o un pad
                            if (c.audio != nullptr)
                            {
                                const double rate = session.getSampleRate();
                                const auto& src = c.audio->buffer;
                                const int s0 = jlimit (0, src.getNumSamples(), (int) std::round (c.offset * rate));
                                const int n = jlimit (0, src.getNumSamples() - s0, (int) std::round (c.length * rate));
                                clipboard.setSize (src.getNumChannels(), n);
                                for (int ch = 0; ch < src.getNumChannels(); ++ch) clipboard.copyFrom (ch, 0, src, ch, s0, n);
                                clipboard.applyGain (Decibels::decibelsToGain (c.gainDb));
                                clipboardRate = rate;
                                clipboardName = c.audio->name.isNotEmpty() ? c.audio->name : String ("Clip");
                            }
                        }
                clipboardIsClip = clipClipboard.has_value();
                commands.commandStatusChanged();
                return true;
            }
            if (createMode) return true;
            clipboard = doc.copyRange (doc.getSelectionStart(), doc.getSelectionLength());
            clipboardRate = sr;
            clipboardIsClip = false;
            clipboardName = doc.getTitle().upToLastOccurrenceOf (".", false, false) + (doc.hasSelection() ? " (seleccion)" : "");
            commands.commandStatusChanged();
            return true;
        case cmd::editCut:
            if (multitrackMode)
            {
                commands.invokeDirectly (cmd::editCopy, false);
                multiView->deleteSelectedClip();
                return true;
            }
            engine.stop();
            clipboard = doc.copyRange (doc.getSelectionStart(), doc.getSelectionLength());
            clipboardRate = sr;
            doc.replaceRange (doc.getSelectionStart(), doc.getSelectionLength(), AudioBuffer<float> (doc.getNumChannels(), 0), "Cortar");
            doc.setCursor (doc.getSelectionStart());
            return true;
        case cmd::editPaste:
        {
            if (createMode)
            {
                // audio copiado (de la onda o del multipista) -> canal Sampler nuevo en el rack
                if (clipboard.getNumSamples() > 0) sendAudioToRack (AudioBuffer<float> (clipboard), clipboardRate, clipboardName);
                return true;
            }
            if (multitrackMode)
            {
                if (! clipboardIsClip && clipboard.getNumSamples() > 0)
                {
                    // audio copiado en el editor de onda -> clip nuevo en la pista seleccionada, en el cursor
                    sendAudioToMultitrack (AudioBuffer<float> (clipboard), clipboardRate, clipboardName);
                    return true;
                }
                if (! clipClipboard) return true;
                auto c = *clipClipboard;
                const int track = jlimit (0, (int) session.getState().tracks.size() - 1, session.selectedTrack);
                const int id = session.nextClipId();
                const double at = session.cursor;
                session.modify ("Pegar clip", [c, track, id, at] (SessionState& st) { auto cc = c; cc.id = id; cc.start = at; st.tracks[(size_t) track].clips.push_back (cc); });
                session.selectedClip = id;
                return true;
            }
            engine.stop();
            const auto start = doc.hasSelection() ? doc.getSelectionStart() : doc.getCursor();
            if (doc.isEmpty())
                doc.setContent (AudioBuffer<float> (clipboard.getNumChannels(), 0), clipboardRate, {});
            doc.replaceRange (start, doc.getSelectionLength(), clipboard, "Pegar");
            return true;
        }
        case cmd::editMixPaste: showMixPaste(); return true;
        case cmd::editSelectAll:
            if (multitrackMode) { session.selStart = 0.0; session.selEnd = session.getLengthSeconds(); session.sendChangeMessage(); }
            else doc.selectAll();
            return true;
        case cmd::editSelectNone:
            if (multitrackMode) { session.selStart = session.selEnd = 0.0; session.selectedClip = -1; session.sendChangeMessage(); }
            else doc.setCursor (doc.getCursor());
            return true;
        case cmd::editAddMarker:
            doc.addMarker (engine.isPlaying() ? engine.getPosition() : doc.getCursor());
            return true;

        case cmd::optAudioSettings: showAudioSettings(); return true;
        case cmd::optAbout:         showAbout(); return true;
        case cmd::optManual:        showManual(); return true;
        case cmd::optShortcuts:     showShortcuts(); return true;
        case cmd::optProcMonitor:
            ToolWindow::show ("Monitor de procesamiento", new ProcessMonitor (engine, sequencer, [this] (int c) { return createView->channelName (c); }), this);
            return true;
        case cmd::optMidiMonitor:   ToolWindow::show ("Monitor MIDI", new MidiMonitor (engine.getDeviceManager()), this); return true;
        case cmd::optMixAssistant:
            showMixAssistant();
            return true;
        case cmd::optTuner:
            ToolWindow::show ("AFINADOR", new TunerComponent (engine.getActiveInputNames()), this);
            return true;
        case cmd::optSurfaceSim:
        {
            applyAudioOptions(); // garantiza que la superficie exista
            SurfaceSimulator::Hooks h;
            h.surface = [this] { return surface.get(); };
            h.getProtocol = [this] { return audioOpts.surfaceProtocol; };
            h.setProtocol = [this] (int p) { audioOpts.surfaceProtocol = p; applyAudioOptions(); };
            h.getFollowClock = [this] { return audioOpts.followClock; };
            h.setFollowClock = [this] (bool b) { audioOpts.followClock = b; applyAudioOptions(); };
            ToolWindow::show ("Simulador de superficie de control y MIDI Clock", new SurfaceSimulator (sequencer, std::move (h)), this);
            return true;
        }
        default: return performMulti (info.commandID) || performEdit (info.commandID);
    }
}

// ============================================================================
// Menus
// ============================================================================
StringArray MainComponent::getMenuBarNames()
{
    return { "Archivo", "Edicion", "Vista", "Multipista", "Efectos", "Generar", "Opciones", "Ayuda" };
}

PopupMenu MainComponent::getMenuForIndex (int index, const String&)
{
    PopupMenu m;
    auto add = [&] (int id) { m.addCommandItem (&commands, id); };
    switch (index)
    {
        case 0:
        {
            add (cmd::fileNew); add (cmd::fileOpen); add (cmd::fileRevert); m.addSeparator();
            m.addItem ("Descargar audio de un enlace (AudioConverter)...", [this] { showLinkDownloader(); });
            m.addItem ("XTRAKER: separar stems con IA / clon exacto...", [this] { showXtraker(); });
            m.addItem ("CONSOLA RETRACKER (mezclador analogico del Channel Rack)...", [this] { if (rackConsole) rackConsole->openWindow (this); });
            m.addItem ("CONSOLA RETRACKER (mezclador analogico del Multipista)...", [this] { if (mtConsole) mtConsole->openWindow (this); });
            m.addSeparator();
            add (cmd::fileSave); add (cmd::fileSaveAs);
            m.addItem ("Abrir la carpeta de PROYECTOS (" + projects::root().getFullPathName() + ")", [] { projects::root().startAsProcess(); });
            m.addItem ("Exportar para OTRO DAW (Ableton, FL, Cubase, Studio One, Bitwig, Reaper, Pro Tools)...", [this] { exportForDaw(); });
            addMachineSaveMenu (m);
            m.addSeparator();
            PopupMenu recent;
            RecentlyOpenedFilesList rl;
            rl.restoreFromString (props->getUserSettings()->getValue ("recentFiles"));
            for (int i = 0; i < rl.getNumFiles(); ++i)
            {
                auto f = rl.getFile (i);
                recent.addItem (f.getFileName(), [this, f] { confirmDiscard ([this, f] { openFile (f); }); });
            }
            m.addSubMenu ("Archivos recientes", recent, rl.getNumFiles() > 0);
            m.addSeparator();
            add (cmd::fileExit);
            break;
        }
        case 1:
            add (cmd::editUndo); add (cmd::editRedo); m.addSeparator();
            add (cmd::editCut); add (cmd::editCopy); add (cmd::editPaste); add (cmd::editMixPaste); m.addSeparator();
            add (cmd::editSelectAll); add (cmd::editSelectNone); m.addSeparator();
            add (cmd::editAddMarker);
            m.addSeparator();
            m.addItem ("Enviar onda / seleccion a un pad de la MPC...", ! doc.isEmpty(), false, [this] { sendWaveToPad(); });
            m.addItem ("Enviar onda / seleccion a... (multipista, rack, archivo)", ! doc.isEmpty(), false, [this] { showSendSelectionMenu(); });
            m.addItem ("Guardar la seleccion como...", ! doc.isEmpty(), false, [this] { saveWaveSelectionAs(); });
            addEditMenuItems (1, m);
            break;
        case 2:
            add (cmd::viewCreate); add (cmd::viewMultitrack); add (cmd::viewWaveform); add (cmd::viewXtraker); add (cmd::viewAsr); add (cmd::viewXs12); add (cmd::viewMpc); add (cmd::viewXs81); add (cmd::viewXs50); add (cmd::viewXs01); add (cmd::viewKing); for (int i = 0; i < romwaves::kMachines; ++i) add (cmd::viewRom0 + i); add (cmd::viewBack); add (cmd::viewToggleMode); m.addSeparator();
            add (cmd::viewSpectral); m.addSeparator();
            add (cmd::viewZoomIn); add (cmd::viewZoomOut); add (cmd::viewZoomFull); add (cmd::viewZoomSelection);
            add (cmd::viewZoomVIn); add (cmd::viewZoomVOut); add (cmd::viewZoomVReset);
            addEditMenuItems (2, m);
            break;
        case 3:
            return getMultiMenu();
        case 4:
        case 5:
            addEditMenuItems (index - 1, m);
            break;
        case 6:
            add (cmd::optAudioSettings);
            add (cmd::optMidiMonitor);
            add (cmd::optProcMonitor);
            add (cmd::optTuner);
            add (cmd::optMixAssistant);
            m.addItem ("Sonido de bienvenida al abrir XStudio", true, props->getUserSettings()->getBoolValue ("welcomeSound", true), [this] {
                const bool on = ! props->getUserSettings()->getBoolValue ("welcomeSound", true);
                props->getUserSettings()->setValue ("welcomeSound", on);
                if (on) engine.playSystemSound (std::make_shared<AudioBuffer<float>> (WelcomeChime::render (jmax (8000.0, engine.getDeviceSampleRate()))));
            });
            add (cmd::optSurfaceSim);
            add (cmd::pluginScan);
            add (cmd::transportLoop);
            break;
        case 7:
            add (cmd::optManual); add (cmd::optShortcuts); add (cmd::optAbout);
            break;
        default: break;
    }
    return m;
}

// ============================================================================
// Archivo
// ============================================================================
void MainComponent::confirmDiscard (std::function<void()> then)
{
    if (! doc.hasChanged())
    {
        then();
        return;
    }
    auto opts = MessageBoxOptions()
                    .withIconType (MessageBoxIconType::QuestionIcon)
                    .withTitle ("XStudio Suite")
                    .withMessage ("El archivo \"" + doc.getTitle() + "\" tiene cambios sin guardar.\nDescartar los cambios?")
                    .withButton ("Descartar")
                    .withButton ("Cancelar")
                    .withAssociatedComponent (this);
    AlertWindow::showAsync (opts, [then] (int result) {
        if (result == 1)
            then();
    });
}

void MainComponent::doOpen()
{
    chooser = std::make_unique<FileChooser> ("Abrir archivo de audio",
                                             File (props->getUserSettings()->getValue ("lastDir")), audioWildcard);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this] (const FileChooser& fc) {
                              if (fc.getResult() != File())
                                  openFile (fc.getResult());
                          });
}

void MainComponent::showXtraker (const File& file, bool clone)
{
    auto* studio = dynamic_cast<XtrakerStudio*> (xtrakerOwner.get());
    if (studio == nullptr)
    {
        studio = new XtrakerStudio (sequencer, *createView, &engine, formatManager);
        xtrakerOwner.reset (studio);
        xtrakerWindow = studio;
        studio->onToMultitrack = [this] (const Array<File>& files, const StringArray& names, double bpm) {
            setMultitrackMode (true);
            if (bpm > 0) sequencer.setTempo (bpm);
            for (int i = 0; i < files.size(); ++i)
            {
                AudioBuffer<float> b; double r = 44100.0;
                if (! xtk::readAudio (files[i], b, r)) continue;
                const int tr = session.addTrack();
                if (tr < 0) break;
                session.modify ("Nombre de pista", [tr, n = names[i]] (SessionState& stt) { if (isPositiveAndBelow (tr, (int) stt.tracks.size())) stt.tracks[(size_t) tr].name = n; });
                multiView->insertAudio (session.makeAudio (std::move (b), r, names[i]), tr, 0.0, "Xtraker: " + names[i]);
            }
        };
        studio->onEditInWave = [this] (const File& f) { setMultitrackMode (false); if (createMode) setCreateMode (false); openFile (f); };
        // efectos VST y nativos por stem (cada stem su rack; se guarda en la carpeta de la sesion)
        studio->insertFor = [this] (const File& dir, const String& id, const String& name, bool create) -> TrackInsertProcessor* {
            if (pluginHost == nullptr) return nullptr;
            const String key = dir.getFullPathName() + "|" + id;
            if (auto it = stemRacks.find (key); it != stemRacks.end()) return it->second.get();
            const auto file = dir.getChildFile ("inserts_" + File::createLegalFileName (id) + ".txt");
            if (! create && ! file.existsAsFile()) return nullptr;
            auto rack = std::make_shared<PluginRack> (*pluginHost, name);
            rack->prepare (jmax (8000.0, engine.getDeviceSampleRate()), 2048);
            if (file.existsAsFile()) { StringArray errs; rack->fromString (file.loadFileAsString(), errs); }
            stemRacks[key] = rack;
            return rack.get();
        };
        studio->openInserts = [this] (const File& dir, const String& id, const String& name) {
            const String key = dir.getFullPathName() + "|" + id;
            auto it = stemRacks.find (key);
            if (it == stemRacks.end() || pluginHost == nullptr) return;
            auto rack = it->second;
            auto* comp = new PluginRackComponent (*rack, *pluginHost);
            const auto file = dir.getChildFile ("inserts_" + File::createLegalFileName (id) + ".txt");
            comp->onRackChanged = [rack, file] { file.replaceWithText (rack->toString()); };
            launchWindow (comp, "Inserts del stem - " + name + " (XTRAKER)");
        };
        addChildComponent (studio);
        resized();
    }
    // XTRAKER como sala: las demas se ocultan y sus transportes se paran
    if (! studio->isVisible())
    {
        const int prev = currentSection();
        engine.stop();
        sequencer.stop();
        hideXs12();
        hideMpc();
        hideXs81();
        hideXs50();
        hideXs01();
        hideKing();
        hideRoms();
        if (asrVisible())
        {
            asrRoom->setVisible (false);
            asrMidi.host = nullptr;
            if (engine.getAuxSource() == &asrAux) engine.setAuxSource (auxBeforeAsr);
        }
        waveView.setVisible (false);
        multiView->setVisible (false);
        createView->setVisible (false);
        createMode = false;
        studio->setVisible (true);
        studio->toFront (false);
        resized();
        spectralBtn.setEnabled (false);
        noteSectionChange (prev);
        commands.commandStatusChanged();
        if (onTitleChanged) onTitleChanged ("XStudio Suite - [Xtraker] stems con IA");
    }
    if (file.existsAsFile())
    {
        if (clone) studio->cloneFile (file);
        else studio->startSeparation (file);
    }
}

void MainComponent::showLinkDownloader()
{
    for (auto* w : InAppWindow::all())
        if (dynamic_cast<LinkDownloader*> (w->getContentComponent()) != nullptr) { w->setVisible (true); w->toFront (true); return; }
    auto* dl = new LinkDownloader();
    dl->onOpenInWave = [this] (const File& f) {
        if (createMode) setCreateMode (false);
        if (multitrackMode) setMultitrackMode (false);
        openFile (f);
    };
    dl->onOpenInXtraker = [this] (const File& f) { showXtraker (f, false); };
    new InAppWindow ("Descargar audio de un enlace", dl, true, this, false);
}

void MainComponent::openFile (const File& f)
{
    engine.stop();
    pausedAt = -1;
    String err;
    MouseCursor::showWaitCursor();
    const bool ok = doc.loadFromFile (f, formatManager, err);
    MouseCursor::hideWaitCursor();
    if (! ok)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Error al abrir", err, {}, this);
        return;
    }
    props->getUserSettings()->setValue ("lastDir", f.getParentDirectory().getFullPathName());
    addRecentFile (f);
    engine.requestSampleRate (doc.getSampleRate());
    if (multitrackMode)
        setMultitrackMode (false);
    waveView.zoomFull();
    updateTitle();
}

void MainComponent::addRecentFile (const File& f)
{
    RecentlyOpenedFilesList rl;
    rl.setMaxNumberOfItems (10);
    rl.restoreFromString (props->getUserSettings()->getValue ("recentFiles"));
    rl.addFile (f);
    props->getUserSettings()->setValue ("recentFiles", rl.toString());
}

void MainComponent::doSaveAs()
{
    auto start = doc.getFile() != File() ? doc.getFile().withFileExtension ("wav")
                                         : File (props->getUserSettings()->getValue ("lastDir")).getChildFile ("Sin titulo.wav");
    chooser = std::make_unique<FileChooser> ("Guardar como", start, "*.wav;*.flac;*.ogg;*.aiff");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc) {
                              auto f = fc.getResult();
                              if (f == File())
                                  return;
                              if (f.getFileExtension().isEmpty())
                                  f = f.withFileExtension ("wav");

                              auto* aw = new InAppAlert ("Formato de muestra", "Resolucion del archivo " + f.getFileName(),
                                                          MessageBoxIconType::NoIcon, this);
                              aw->addComboBox ("depth", { "16 bits (entero)", "24 bits (entero)", "32 bits (coma flotante)" }, "Resolucion");
                              const int current = doc.getSourceBitDepth() >= 32 ? 2 : doc.getSourceBitDepth() >= 24 ? 1 : 0;
                              aw->getComboBoxComponent ("depth")->setSelectedItemIndex (current);
                              aw->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
                              aw->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
                              aw->enterModalState (true, ModalCallbackFunction::create ([this, f, aw] (int r) {
                                  if (r == 1)
                                  {
                                      const int idx = aw->getComboBoxComponent ("depth")->getSelectedItemIndex();
                                      saveTo (f, idx == 0 ? 16 : idx == 1 ? 24 : 32);
                                  }
                              }), true);
                          });
}

void MainComponent::saveTo (const File& f, int bitDepth)
{
    String err;
    if (! doc.saveToFile (f, formatManager, bitDepth, err))
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Error al guardar", err, {}, this);
    else
    {
        props->getUserSettings()->setValue ("lastDir", f.getParentDirectory().getFullPathName());
        addRecentFile (f);
    }
    updateTitle();
}

// ============================================================================
// Transporte
// ============================================================================
void MainComponent::doPlay (bool toEnd)
{
    if (createMode)
    {
        sequencer.start (sequencer.playStart(), false);
        engine.play (0, sequencer.getSourceLength(), false);
        return;
    }
    if (engine.isRecording())
        return;
    if (multitrackMode)
    {
        doPlayMulti (toEnd);
        return;
    }
    engine.setLooping (loopMode);
    int64 from, to;
    if (pausedAt >= 0)
    {
        from = pausedAt;
        to = doc.hasSelection() && ! toEnd ? doc.getSelectionEnd() : doc.getLength();
        if (from >= to)
            from = doc.getWorkRange().getStart();
    }
    else if (doc.hasSelection() && ! toEnd)
    {
        from = doc.getSelectionStart();
        to = doc.getSelectionEnd();
    }
    else
    {
        from = doc.hasSelection() ? doc.getSelectionStart() : doc.getCursor();
        to = doc.getLength();
        if (from >= to)
            from = 0;
    }
    pausedAt = -1;
    engine.play (from, to, loopMode && ! toEnd);
}

void MainComponent::doStop()
{
    pausedAt = -1;
    if (take.active() && visibleMachine() < 0) finishTake();
    if (midiRecording)
        finishMidiRecording();
    if (createMode)
    {
        engine.stop();
        sequencer.stop();
        return;
    }
    if (engine.isRecording())
    {
        engine.stop();
        if (multitrackMode)
            finishMultiRecording (engine.stopRecording());
        else
            finishRecording (engine.stopRecording());
        return;
    }
    engine.stop();
}

void MainComponent::doRecord()
{
    if (createMode)
    {
        sequencer.start (0, true);
        engine.play (0, sequencer.getSourceLength(), false);
        return;
    }
    if (multitrackMode)
    {
        doRecordMulti();
        return;
    }
    engine.stop();
    pausedAt = -1;
    auto* dev = engine.getDeviceManager().getCurrentAudioDevice();
    const int numIns = dev != nullptr ? dev->getActiveInputChannels().countNumberOfSetBits() : 0;
    if (numIns == 0)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Grabacion",
                                          "La tarjeta no tiene entradas activas. Elige la entrada (p. ej. TASCAM Model 12) en Opciones > Configuracion de audio y MIDI.", {}, this);
        return;
    }
    auto startWith = [this, numIns] (int first, bool stereo) {
        props->getUserSettings()->setValue ("waveRecInput", first);
        props->getUserSettings()->setValue ("waveRecStereo", stereo);
        std::vector<int> chans { jlimit (0, numIns - 1, first) };
        if (stereo) chans.push_back (jlimit (0, numIns - 1, first + 1));
        String err;
        if (! engine.startRecording ({ chans }, err))
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Grabacion", err, {}, this);
    };
    if (numIns <= 2)
    {
        startWith (0, numIns == 2 && (doc.isEmpty() || doc.getNumChannels() > 1));
        return;
    }
    // Tarjetas multicanal (Model 12...): se elige la entrada; la ultima queda marcada
    const auto names = engine.getActiveInputNames();
    const int lastIn = props->getUserSettings()->getIntValue ("waveRecInput", 0);
    const bool lastSt = props->getUserSettings()->getBoolValue ("waveRecStereo", true);
    PopupMenu m;
    m.addSectionHeader ("Grabar desde...");
    for (int i = 0; i + 1 < numIns; i += 2)
        m.addItem ("Estereo " + String (i + 1) + "-" + String (i + 2) + "  (" + names[i] + " / " + names[i + 1] + ")", true, lastSt && lastIn == i,
                   [startWith, i] { startWith (i, true); });
    m.addSeparator();
    for (int i = 0; i < numIns; ++i)
        m.addItem ("Mono " + String (i + 1) + "  (" + names[i] + ")", true, ! lastSt && lastIn == i, [startWith, i] { startWith (i, false); });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&transport));
}

void MainComponent::finishRecording (const Array<File>& files)
{
    if (files.isEmpty())
        return;
    std::unique_ptr<AudioFormatReader> reader (formatManager.createReaderFor (files[0]));
    if (reader == nullptr || reader->lengthInSamples == 0)
        return;
    AudioBuffer<float> take ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&take, 0, take.getNumSamples(), 0, true, true);
    const double rate = reader->sampleRate;
    reader.reset();
    for (auto& f : files)
        f.deleteFile();

    if (doc.isEmpty() || std::abs (rate - doc.getSampleRate()) > 0.5)
    {
        doc.setContent (AudioBuffer<float> (take.getNumChannels(), 0), rate, {});
        doc.replaceRange (0, 0, take, "Grabar");
    }
    else
    {
        const auto start = doc.hasSelection() ? doc.getSelectionStart() : doc.getCursor();
        doc.replaceRange (start, doc.getSelectionLength(), take, "Grabar");
    }
    waveView.zoomFull();
}

// ============================================================================
void MainComponent::showAudioSettings()
{
    applyAudioOptions();
    audioChangedByUser = true;   // el usuario abre la configuracion: lo que elija se guarda
    ToolWindow::show ("Configuracion de audio y MIDI", new AudioMidiSettings (engine, *surface, audioOpts, [this] { applyAudioOptions(); }), this);
}

void MainComponent::showAbout()
{
    AlertWindow::showMessageBoxAsync (
        MessageBoxIconType::InfoIcon, "Acerca de XStudio Suite",
        "XStudio Suite " + JUCEApplication::getInstance()->getApplicationVersion()
            + "\n\nEditor de audio y DAW multipista gratuito, offline y ligero para Windows,"
              "\ninspirado en el flujo de trabajo clasico de Cool Edit Pro 2.1."
              "\n\nMotor de 32 bits en coma flotante - WASAPI / DirectSound / ASIO - VST3"
              "\nConstruido con JUCE.",
        {}, this);
}

void MainComponent::showManual()
{
    String keys;
    for (auto& cat : commands.getCommandCategories())
        for (auto id : commands.getCommandsInCategory (cat))
            if (const auto k = commands.getKeyMappings()->getKeyPressesAssignedToCommand (id); ! k.isEmpty()) { StringArray t; for (auto& x : k) t.add (x.getTextDescription()); keys << commands.getNameOfCommand (id).upToFirstOccurrenceOf ("...", false, false) << "|" << t.joinIntoString (", ") << "\n"; }
    HelpManual::Data d; d.shortcuts = keys; d.knobs = [] (int n) { return knobNames (n); };
    d.picture = [] (int n) -> Image { static const char* const id[] = { "asr10", "sp12", "mpc3000", "dmx", "d50", "cs01", "", "m1", "tr707", "hr16", "mpc60", "proteus", "u110", "dx100", "phatt", "triton", "emulator3", "emulator2", "hybrid", "b16", "1604" }; return isPositiveAndBelow (n, 21) && *id[n] != 0 ? xstudio::MachineFiles::picture (id[n]) : Image(); };
    auto* m = new HelpManual (d); if (const int f = visibleMachine(); f >= 0) m->openMachine (f); else { const int c = currentSection(); m->open (c == StudioNav::multipista ? "MULTIPISTA" : c == StudioNav::xtraker ? "XTRAKER" : c == StudioNav::onda && doc.getLength() > 0 ? "ONDA" : c == StudioNav::crear ? "CREAR" : "Empezar"); };
    if (auto* h = InAppWindow::host()) m->setSize (jmin (1120, h->getWidth() - 60), jmin (760, h->getHeight() - 90));
    new InAppWindow ("Manual de XStudio Suite", m, true, this, true);
}

void MainComponent::showShortcuts()
{
    String text;
    for (auto& cat : commands.getCommandCategories())
    {
        text << "== " << cat << " ==\n";
        for (auto id : commands.getCommandsInCategory (cat))
        {
            auto keys = commands.getKeyMappings()->getKeyPressesAssignedToCommand (id);
            if (keys.isEmpty())
                continue;
            StringArray ks;
            for (auto& k : keys)
                ks.add (k.getTextDescriptionWithIcons());
            text << commands.getNameOfCommand (id).paddedRight (' ', 34) << ks.joinIntoString (", ") << "\n";
        }
        text << "\n";
    }
    auto* ed = new TextEditor();
    ed->setMultiLine (true);
    ed->setReadOnly (true);
    ed->setFont (theme::monoFont (13.0f));
    ed->setText (text);
    ed->setSize (620, 520);
    new InAppWindow ("Atajos de teclado", ed, true, this, true);
}
void MainComponent::autosaveBeat()
{
    if (beatEdits == beatEditsSaved || createView == nullptr || sequencer.isRecording()) return;
    const File cur (props->getUserSettings()->getValue ("beatFile"));
    const String base = cur.existsAsFile() ? cur.getFileNameWithoutExtension() : String ("Beat sin guardar");
    const auto f = projects::dir ("Autoguardado").getChildFile (base + " (autoguardado).scbeat");
    String err;
    syncFxTextFromRacks();
    if (seq::BeatProject::save (sequencer, f, err))
    {
        beatEditsSaved = beatEdits;
        createView->notify ("AUTOGUARDADO en Proyectos\\Autoguardado");
    }
}
/** Efectos de un estilo en un canal: "id:param=valor,...;id2:...". Si el canal ya tiene ese efecto se
    ajusta el que hay (no se apilan copias al aplicar estilos varias veces). */
void MainComponent::applyFxSpec (int ch, const String& spec)
{
    auto* rack = channelFxRack (ch, true);
    if (rack == nullptr) return;
    for (auto item : StringArray::fromTokens (spec, ";", ""))
    {
        item = item.trim();
        if (item.isEmpty()) continue;
        const String id = item.upToFirstOccurrenceOf (":", false, false).trim();
        const String kv = item.fromFirstOccurrenceOf (":", false, false);
        int slot = -1;
        for (int i = 0; i < rack->size(); ++i)
            if (rack->getSlotIdentifier (i) == "native:" + id) { slot = i; break; }
        if (slot < 0)
        {
            for (auto& d : fx::nativeInsertDescriptions())
                if (d.fileOrIdentifier == "native:" + id)
                {
                    String err;
                    if (rack->add (d, err)) slot = rack->size() - 1;
                    break;
                }
        }
        auto* plug = slot >= 0 ? rack->getPlugin (slot) : nullptr;
        if (plug == nullptr) continue;
        rack->setBypassed (slot, false);
        for (auto pair : StringArray::fromTokens (kv, ",", ""))
        {
            const String key = pair.upToFirstOccurrenceOf ("=", false, false).trim();
            const float val = pair.fromFirstOccurrenceOf ("=", false, false).trim().getFloatValue();
            for (auto* p : plug->getParameters())
                if (auto* hp = dynamic_cast<AudioPluginInstance::HostedParameter*> (p))
                    if (hp->getParameterID() == key)
                    {
                        // en las listas (modelo, tipo...) el valor es el numero de opcion
                        const int steps = hp->getNumSteps();
                        hp->setValueNotifyingHost (hp->isDiscrete() && steps > 1 ? jlimit (0.0f, 1.0f, val / (float) (steps - 1))
                                                                                  : hp->getValueForText (String (val)));
                        break;
                    }
        }
    }
}
// ============================================================================
// ASISTENTE DE MEZCLA (Channel Rack)
// ============================================================================
std::vector<seq::MixSuggestion> MainComponent::analyseRackMix()
{
    std::set<int> chans;
    const auto& seqs = sequencer.getSequences();
    auto collect = [&chans] (const seq::Sequence& sq) { for (auto& t : sq.tracks) if (! t.notes.empty()) chans.insert (t.program); };
    if (sequencer.songMode.load() && sequencer.getSong().lengthTicks() > 0)
    {
        for (auto& c : sequencer.getSong().clips)
            if (isPositiveAndBelow (c.sequence, (int) seqs.size())) collect (seqs[(size_t) c.sequence]);
    }
    else collect (sequencer.currentSequence());
    std::vector<seq::MixSuggestion> out;
    const double sr = sequencer.getSourceSampleRate();
    for (int ch : chans)
    {
        if (! isPositiveAndBelow (ch, sequencer.getNumInstruments())) continue;
        sequencer.renderOnlyChannel = ch;
        sequencer.renderOnlyNote = -1;
        auto buf = renderSequence (1);
        seq::MixSuggestion s;
        s.channel = ch;
        s.name = ch == 0 ? String ("Bateria (MPC)") : createView->channelName (ch);
        s.a = seq::analyseStem (buf, sr);
        s.volFrom = sequencer.channelVolume[(size_t) ch].load();
        s.panFrom = sequencer.channelPan[(size_t) ch].load();
        out.push_back (s);
    }
    sequencer.renderOnlyChannel = -1;
    seq::suggestMix (out);
    return out;
}

void MainComponent::showMixAssistant()
{
    MixAssistantComponent::Hooks h;
    h.analyse = [this] { return analyseRackMix(); };
    h.apply = [this] (const std::vector<seq::MixSuggestion>& sugs, bool volPan, bool eq, bool comp, bool master) {
        mixUndo.clear();
        auto remember = [this] (int ch) {
            for (auto& u : mixUndo) if (u.channel == ch) return;
            MixUndo u; u.channel = ch;
            if (ch < 64) { u.vol = sequencer.channelVolume[(size_t) ch].load(); u.pan = sequencer.channelPan[(size_t) ch].load(); }
            if (auto* r = channelFxRack (ch, false)) { u.hadRack = true; u.rack = r->toString(); }
            mixUndo.push_back (u);
        };
        for (auto& s : sugs)
        {
            if (s.a.silent || ! isPositiveAndBelow (s.channel, 64)) continue;
            remember (s.channel);
            if (volPan)
            {
                sequencer.channelVolume[(size_t) s.channel] = s.volTo;
                sequencer.channelPan[(size_t) s.channel] = s.panTo;
            }
            if (eq && s.eqSpec.isNotEmpty()) applyFxSpec (s.channel, s.eqSpec);
            if (comp && s.compSpec.isNotEmpty()) applyFxSpec (s.channel, s.compSpec);
        }
        if (master)
        {
            remember (64);
            applyFxSpec (64, "comp:thresh=-12,ratio=2,attack=30,release=150,makeup=1;limiter:input=2,ceiling=-0.8");
        }
        createView->repaint();
    };
    h.undo = [this] {
        if (mixUndo.empty()) return false;
        for (auto& u : mixUndo)
        {
            if (u.channel < 64) { sequencer.channelVolume[(size_t) u.channel] = u.vol; sequencer.channelPan[(size_t) u.channel] = u.pan; }
            if (auto* r = channelFxRack (u.channel, false))
            {
                if (u.hadRack) { StringArray errs; r->fromString (u.rack, errs); }
                else while (r->size() > 0) r->remove (r->size() - 1);
            }
        }
        mixUndo.clear();
        createView->repaint();
        return true;
    };
    auto* comp = new MixAssistantComponent (std::move (h));
    ToolWindow::show ("ASISTENTE DE MEZCLA (Channel Rack)", comp, this);
    comp->runAnalysis();
}
// ============================================================================
// EXPORTAR PARA OTRO DAW
// ============================================================================
File MainComponent::exportForDawTo (const File& parent, bool splitPads, String& report)
{
    const bool song = sequencer.songMode.load() && sequencer.getSong().lengthTicks() > 0;
    const String title = File (props->getUserSettings()->getValue ("beatFile")).existsAsFile() ? File (props->getUserSettings()->getValue ("beatFile")).getFileNameWithoutExtension()
                       : (sequencer.currentSequence().name.isNotEmpty() ? sequencer.currentSequence().name : String ("Beat"));
    auto folder = parent.getNonexistentChildFile (File::createLegalFileName (title + " - para DAW"), {}, true);
    folder.createDirectory();
    folder.getChildFile ("Audio").createDirectory();
    folder.getChildFile ("MIDI").createDirectory();

    seq::DawProjectInfo info;
    info.title = title;
    info.bpm = sequencer.getTempo();
    info.sampleRate = sequencer.getSourceSampleRate();
    info.beatsPerBar = sequencer.currentSequence().beatsPerBar;
    info.lengthBeats = (double) sequencer.getPlayLength() / seq::PPQ;
    info.notes = seq::flattenArrangement (sequencer, song);
    for (auto& [ch, v] : info.notes) info.channelNames[ch] = ch == 0 ? String ("Bateria") : createView->channelName (ch);

    // pistas de audio: cada canal (y cada pad si se pide), alineadas desde 0
    struct Job { int ch, note; String name; };
    std::vector<Job> jobs;
    const String banks = "ABCD";
    for (auto& [ch, v] : info.notes)
    {
        if (ch == 0 && splitPads)
        {
            std::set<int> pads;
            for (auto& n : v) if (n.note >= seq::PadSampler::baseNote && n.note < seq::PadSampler::baseNote + seq::PadSampler::numPads) pads.insert (n.note - seq::PadSampler::baseNote);
            for (int p : pads)
            {
                const auto& pd = sequencer.getDrumSampler().getPad (p);
                jobs.push_back ({ 0, seq::PadSampler::baseNote + p, "Pad " + String::charToString (banks[p / 16]) + String (p % 16 + 1).paddedLeft ('0', 2) + (pd.name.isNotEmpty() ? " " + pd.name : String()) });
            }
            continue;
        }
        jobs.push_back ({ ch, -1, info.channelNames[ch] });
    }
    const Colour palette[] = { Colour (0xffe06666), Colour (0xfff6b26b), Colour (0xffffd966), Colour (0xff93c47d), Colour (0xff76a5af), Colour (0xff6fa8dc), Colour (0xff8e7cc3), Colour (0xffc27ba0) };
    int k = 0;
    for (auto& j : jobs)
    {
        sequencer.renderOnlyChannel = j.ch;
        sequencer.renderOnlyNote = j.note;
        auto buf = renderSequence (1);
        seq::DawStem st;
        st.name = j.name;
        st.audioFile = "Audio/" + File::createLegalFileName (String (k + 1).paddedLeft ('0', 2) + " " + j.name) + ".wav";
        st.seconds = buf.getNumSamples() / info.sampleRate;
        st.channel = j.ch;
        st.colour = palette[k % 8];
        String err;
        if (writeAudioFile (folder.getChildFile (st.audioFile), buf, info.sampleRate, 1, err)) info.stems.push_back (st);
        else report << err << "\n";
        ++k;
    }
    sequencer.renderOnlyChannel = -1;
    sequencer.renderOnlyNote = -1;
    String err;
    if (! seq::writeArrangementMidi (folder.getChildFile ("MIDI").getChildFile (File::createLegalFileName (title) + ".mid"), info, err)) report << err << "\n";
    folder.getChildFile (File::createLegalFileName (title) + ".rpp").replaceWithText (seq::makeReaperProject (info));
    if (! seq::writeDawProject (folder.getChildFile (File::createLegalFileName (title) + ".dawproject"), folder, info, err)) report << err << "\n";
    folder.getChildFile ("LEEME - como abrirlo en tu DAW.txt").replaceWithText (seq::makeReadme (info, folder.getFileName()));
    report = String ((int) info.stems.size()) + " pistas de audio, MIDI con " + String ((int) info.notes.size()) + " pistas, proyecto .dawproject y .rpp\n" + report;
    return folder;
}

void MainComponent::exportForDaw()
{
    std::vector<ParamSpec> specs { ParamSpec::check ("pads", "Separar cada pad de la bateria en su pista", true) };
    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        saveParams ("dawExport", v);
        const bool split = v.at ("pads") > 0.5;
        chooser = std::make_unique<FileChooser> ("Donde crear la carpeta para el otro DAW", projects::dir ("Exportaciones"));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this, split] (const FileChooser& fc) {
            const auto dir = fc.getResult();
            if (dir == File() || ! (dir.isDirectory() || dir.createDirectory())) return;
            MouseCursor::showWaitCursor();
            String rep;
            const auto folder = exportForDawTo (dir, split, rep);
            MouseCursor::hideWaitCursor();
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Exportar para otro DAW",
                                              "Listo en " + folder.getFullPathName() + "\n\n" + rep + "\nLee el archivo LEEME para abrirlo en tu programa.", {}, this);
            folder.startAsProcess();
        });
    };
    ParamDialog::launch (this, "Exportar para otro DAW (lo de Crear: cancion o patron)", std::make_unique<ParamDialog> (specs, loadParams ("dawExport"), cb, nullptr, 0, false));
}
}
