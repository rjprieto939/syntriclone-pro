// Pistas MIDI de la multipista: instrumento (VST3 o sinte nativo), clips de notas, piano roll y grabacion
// desde el controlador USB (cuantizada al momento con el Timing Correct del motor, como la MPC).
#include "app/MainComponent.h"
#include "fx/NativeInstrumentPlugin.h"
#include "ui/MidiClipEditor.h"
#include "ui/SynthEditor.h"
#include "ui/ToolWindow.h"

namespace syntri
{
using namespace juce;

namespace
{
    /** Panel de equipo real del sinte nativo dentro de un rack. */
    class NativeInstrumentEditor : public AudioProcessorEditor
    {
    public:
        explicit NativeInstrumentEditor (fx::NativeInstrumentPlugin& p) : AudioProcessorEditor (p)
        {
            panel.reset (SynthEditor::forInstrument (p.getInstrument(), [plug = &p] (int note, int vel) { plug->playNote (note, vel); }));
            addAndMakeVisible (*panel);
            setSize (panel->getWidth(), panel->getHeight());
        }
        void resized() override { panel->setBounds (getLocalBounds()); }

    private:
        std::unique_ptr<SynthEditor> panel;
    };

    const bool editorRegistered = [] {
        fx::NativeInstrumentPlugin::editorFactory() = [] (fx::NativeInstrumentPlugin& p) -> AudioProcessorEditor* { return new NativeInstrumentEditor (p); };
        return true;
    }();

    const Colour midiTrackColour (0xffb48cff);
}

// ============================================================================
void MainComponent::showAddMidiTrackMenu()
{
    if (pluginHost == nullptr)
        return;
    PopupMenu root, natives, vst;
    for (auto& d : fx::nativeInstrumentDescriptions())
        natives.addItem (d.name, [this, d] { addMidiTrack (&d); });
    std::map<String, PopupMenu> byMaker;
    auto types = pluginHost->known.getTypes();
    std::sort (types.begin(), types.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    for (auto& t : types)
        if (t.isInstrument)
            byMaker[t.manufacturerName.isNotEmpty() ? t.manufacturerName : String ("(desconocido)")]
                .addItem (t.name + "  (" + t.pluginFormatName + ")", [this, t] { addMidiTrack (&t); });
    for (auto& [maker, m] : byMaker) vst.addSubMenu (maker, m);
    root.addSectionHeader ("Nueva pista MIDI con instrumento");
    root.addSubMenu ("Instrumentos de XStudio (sintes, pianos, cajas de ritmo)", natives);
    root.addSubMenu ("Maquinas de estudio (VST3)", pluginHost->machineMenu ([this] (const PluginDescription& d) { addMidiTrack (&d); }));
    root.addSubMenu ("Instrumentos VST3", vst, ! byMaker.empty());
    if (byMaker.empty())
        root.addItem ("(Escanea tus VSTi en Opciones > Gestor de plugins)", false, false, nullptr);
    root.addSeparator();
    root.addItem ("Pista MIDI vacia (el instrumento se elige despues en INST)", [this] { addMidiTrack (nullptr); });
    root.showMenuAsync ({});
}

void MainComponent::addMidiTrack (const PluginDescription* instrument)
{
    const int idx = session.addTrack();
    if (idx < 0)
        return;
    const String nm = instrument != nullptr ? instrument->name.upToFirstOccurrenceOf (" (", false, false) : String ("MIDI " + String (idx + 1));
    const auto col = midiTrackColour.getARGB();
    session.modify ("Pista MIDI", [idx, nm, col] (SessionState& s) {
        auto& t = s.tracks[(size_t) idx];
        t.midi = true;
        t.name = nm;
        t.colour = col;
    });
    session.selectedTrack = idx;
    if (instrument != nullptr)
    {
        const int uid = session.getState().tracks[(size_t) idx].uid;
        if (auto* rack = rackForKey (uid, nm, true))
        {
            String err;
            MouseCursor::showWaitCursor();
            const bool ok = rack->add (*instrument, err);
            MouseCursor::hideWaitCursor();
            if (! ok)
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Pista MIDI", "No se pudo cargar " + instrument->name + ":\n" + err, {}, this);
            else if (! SystemStats::getEnvironmentVariable ("XSTUDIO_MIDI_TEST", {}).isNotEmpty())
                rack->showEditor (rack->size() - 1);
            syncRackStates();
        }
    }
    updateMidiTarget();
    if (multiView != nullptr) multiView->scrollToTrack (idx);
}

int MainComponent::armedMidiTrack() const
{
    const auto& tracks = session.getState().tracks;
    for (int i = 0; i < (int) tracks.size(); ++i)
        if (tracks[(size_t) i].midi && tracks[(size_t) i].armed)
            return i;
    return -1;
}

void MainComponent::openMidiClipEditor (int clipId)
{
    int trackIndex = -1;
    for (int t = 0; t < (int) session.getState().tracks.size(); ++t)
        for (auto& c : session.getState().tracks[(size_t) t].clips)
            if (c.id == clipId) trackIndex = t;
    if (trackIndex < 0)
        return;
    const auto& tr = session.getState().tracks[(size_t) trackIndex];
    auto* ed = new MidiClipEditor (session, clipId);
    ed->getTimingCorrect = [this] { return sequencer.timingCorrect; };
    ed->isPlaying = [this] { return engine.isPlaying(); };
    ed->getPlayPosition = [this] { return engine.getPosition(); };
    const int uid = tr.uid;
    ed->previewNote = [this, uid] (int note, int vel) {
        if (pluginHost == nullptr) return;
        auto* rack = rackForKey (uid, {}, false);
        if (rack == nullptr) return;
        pluginHost->midiTarget = rack;
        auto m = vel > 0 ? MidiMessage::noteOn (1, note, (uint8) vel) : MidiMessage::noteOff (1, note);
        m.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);
        pluginHost->midi.addMessageToQueue (m);
    };
    launchWindow (ed, "Piano roll - " + tr.name);
}

// ============================================================================
bool MainComponent::startMidiRecording()
{
    midiRecordingTracks.clear();
    for (auto& t : session.getState().tracks)
        if (t.midi && t.armed) midiRecordingTracks.push_back (t.uid);
    if (midiRecordingTracks.empty())
        return false;
    double latency = 0.0;
    if (auto* d = engine.getDeviceManager().getCurrentAudioDevice())
        if (d->getCurrentSampleRate() > 0) latency = d->getOutputLatencyInSamples() / d->getCurrentSampleRate();
    midiRecordAnchorMs = Time::getMillisecondCounterHiRes();
    midiRecorder.start (midiRecordAnchorMs, recordStartSec, latency);
    midiRecording = true;
    updateMidiTarget();   // se oye el instrumento de la pista armada
    return true;
}

void MainComponent::finishMidiRecording()
{
    midiRecording = false;
    const double endSec = recordStartSec + (Time::getMillisecondCounterHiRes() - midiRecordAnchorMs) * 0.001;
    auto take = midiRecorder.stop (recordStartSec, endSec);
    if (take == nullptr || take->notes.empty())
        return;
    // FULL LEVEL / sensibilidad (el mismo selector VEL de Crear)
    const int vmode = sequencer.velocityMode.load();
    for (auto& n : take->notes)
        n.velocity = seq::SequencerEngine::shapeVelocity (n.velocity, vmode);
    // cuantizada al momento con el Timing Correct del motor elegido (como la MPC)
    const auto tc = sequencer.timingCorrect;
    if (tc.division != seq::Division::off || tc.shiftTicks != 0)
        take = midiclip::quantize (*take, recordStartSec, session.getState().bpm, tc);
    take->name = "Toma MIDI";
    for (int uid : midiRecordingTracks)
        for (int i = 0; i < (int) session.getState().tracks.size(); ++i)
            if (session.getState().tracks[(size_t) i].uid == uid)
                multiView->insertMidi (std::make_shared<MidiClipData> (*take), i, recordStartSec, "Grabar MIDI en pista");
    midiRecordingTracks.clear();
}

// ============================================================================
void MainComponent::runMidiTrackTest (const File& outDir)
{
    outDir.createDirectory();
    StringArray report;
    bool allOk = true;
    auto check = [&] (bool ok, const String& what) { report.add ((ok ? "OK    " : "FALLO ") + what); allOk = allOk && ok; };

    setSection (StudioNav::multipista);
    const int before = (int) session.getState().tracks.size();
    PluginDescription fm;
    for (auto& d : fx::nativeInstrumentDescriptions())
        if (d.fileOrIdentifier.endsWith (":fm4")) fm = d;
    addMidiTrack (&fm);
    const int ti = (int) session.getState().tracks.size() - 1;
    check ((int) session.getState().tracks.size() == before + 1 && session.getState().tracks[(size_t) ti].midi, "pista MIDI creada");
    const int uid = session.getState().tracks[(size_t) ti].uid;
    auto* rack = rackForKey (uid, {}, false);
    check (rack != nullptr && rack->hasInstrument(), "sinte nativo FM cargado como instrumento del rack");

    // clip dibujado: arpegio de do mayor
    const int clipId = multiView->createMidiClip (ti, 0.0, 2.0);
    {
        MidiClipEditor ed (session, clipId);
        int k = 0;
        for (int note : { 60, 64, 67, 72 })
            ed.addNoteAt (0.25 * k++, note, 0.22, 110);
        ed.setSize (1120, 620);
        auto img = ed.createComponentSnapshot (ed.getLocalBounds());
        FileOutputStream os (outDir.getChildFile ("midi_pianoroll.png"));
        os.setPosition (0); os.truncate();
        PNGImageFormat().writeImageToStream (img, os);
    }
    const Clip* c = nullptr;
    for (auto& cc : session.getState().tracks[(size_t) ti].clips) if (cc.id == clipId) c = &cc;
    check (c != nullptr && c->midi != nullptr && c->midi->notes.size() == 4, "4 notas dibujadas en el piano roll");

    // render: el instrumento suena con las notas del clip
    auto render = [this] (double a, double b) { return session.renderOffline (a, b, [] (double) { return true; }); };
    auto mix = render (0.0, 1.5);
    const float rms = mix.getNumSamples() > 0 ? mix.getRMSLevel (0, 0, mix.getNumSamples()) : 0.0f;
    check (rms > 0.005f, "render de la pista MIDI (RMS " + String (rms, 4) + ")");
    auto silent = render (1.6, 2.0);
    const float tail = silent.getNumSamples() > 0 ? silent.getRMSLevel (0, 0, silent.getNumSamples()) : 1.0f;
    check (tail < rms * 0.5f, "sin notas colgadas al acabar el clip (RMS cola " + String (tail, 4) + ")");

    // toma grabada desde el "controlador": nota tocada 10 ms tarde -> cuantizada a la rejilla 1/16
    session.modify ("Armar", [ti] (SessionState& s) { s.tracks[(size_t) ti].armed = true; });
    recordStartSec = 4.0;
    midiRecordingTracks = { uid };
    midiRecordAnchorMs = Time::getMillisecondCounterHiRes() - 3000.0;
    midiRecorder.start (midiRecordAnchorMs, recordStartSec, 0.0);
    midiRecording = true;
    midiRecorder.add (MidiMessage::noteOn (1, 48, (uint8) 40), midiRecordAnchorMs + 510.0);
    midiRecorder.add (MidiMessage::noteOff (1, 48), midiRecordAnchorMs + 900.0);
    midiRecorder.add (MidiMessage::noteOn (1, 55, (uint8) 90), midiRecordAnchorMs + 1240.0);
    midiRecorder.add (MidiMessage::noteOff (1, 55), midiRecordAnchorMs + 1500.0);
    const int oldVel = sequencer.velocityMode.load();
    sequencer.velocityMode = 3;   // FULL LEVEL
    finishMidiRecording();
    sequencer.velocityMode = oldVel;
    const Clip* takeClip = nullptr;
    for (auto& cc : session.getState().tracks[(size_t) ti].clips) if (cc.midi != nullptr && cc.id != clipId) takeClip = &cc;
    check (takeClip != nullptr && takeClip->midi->notes.size() == 2, "toma MIDI grabada en la pista armada");
    if (takeClip != nullptr && takeClip->midi->notes.size() == 2)
    {
        const auto& n0 = takeClip->midi->notes[0];
        const auto& n1 = takeClip->midi->notes[1];
        // 120 BPM: 1/16 = 0.125 s. 0.51 -> 0.5 ; 1.24 -> 1.25
        check (std::abs (n0.start - 0.5) < 0.002 && std::abs (n1.start - 1.25) < 0.002,
               "cuantizada al momento (1/16): " + String (n0.start, 3) + " s y " + String (n1.start, 3) + " s");
        check (n0.velocity == 127 && n1.velocity == 127, "FULL LEVEL: velocidades " + String (n0.velocity) + " / " + String (n1.velocity));
    }

    // guardar y abrir: las notas y el instrumento (con su sonido) vuelven
    syncRackStates();
    const auto proj = outDir.getChildFile ("midi_test.xsp");
    String err;
    const bool saved = session.saveProject (proj, err);
    check (saved, "proyecto guardado " + err);
    ToolWindow::closeAll();
    trackRacks.clear();
    session.clearInsertProcessors();
    const bool loaded = session.loadProject (proj, formatManager, err);
    reconcileRacks();
    int midiClips = 0, notes = 0;
    for (auto& t : session.getState().tracks)
        for (auto& cc : t.clips)
            if (cc.midi != nullptr) { ++midiClips; notes += (int) cc.midi->notes.size(); }
    check (loaded && midiClips == 2 && notes == 6, "proyecto reabierto: " + String (midiClips) + " clips MIDI, " + String (notes) + " notas");
    auto mix2 = render (0.0, 1.5);
    const float rms2 = mix2.getNumSamples() > 0 ? mix2.getRMSLevel (0, 0, mix2.getNumSamples()) : 0.0f;
    check (std::abs (rms2 - rms) < rms * 0.25f + 0.002f, "el instrumento suena igual tras reabrir (RMS " + String (rms2, 4) + ")");

    // panel del sinte dentro del rack
    if (auto* r2 = rackForKey (session.getState().tracks.back().uid, {}, false))
        if (auto* pl = r2->getPlugin (0))
        {
            std::unique_ptr<AudioProcessorEditor> e (pl->createEditorIfNeeded());
            check (dynamic_cast<GenericAudioProcessorEditor*> (e.get()) == nullptr, "panel de equipo real del sinte en el rack");
            if (e != nullptr)
            {
                auto img = e->createComponentSnapshot (e->getLocalBounds());
                FileOutputStream os (outDir.getChildFile ("midi_synthpanel.png"));
                os.setPosition (0); os.truncate();
                PNGImageFormat().writeImageToStream (img, os);
            }
        }

    session.selectedTrack = (int) session.getState().tracks.size() - 1;
    multiView->zoomFull();
    multiView->scrollToTrack (session.selectedTrack);
    Timer::callAfterDelay (800, [this, outDir, report, allOk] {
        auto img = createComponentSnapshot (getLocalBounds());
        FileOutputStream os (outDir.getChildFile ("midi_multipista.png"));
        os.setPosition (0); os.truncate();
        PNGImageFormat().writeImageToStream (img, os);
        outDir.getChildFile ("midi_test.txt").replaceWithText (report.joinIntoString ("\n") + "\n" + (allOk ? "MIDI MULTIPISTA: TODO OK" : "MIDI MULTIPISTA: HAY FALLOS") + "\n");
        JUCEApplication::quit();
    });
}
}
