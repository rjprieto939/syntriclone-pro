#include "seq/PolyMemorySynth.h"
#include "PMPanel.h"
#include "ui/xtraker/XtrakerStudio.h"
#include "ui/StylesWindow.h"
#include "ui/TunerWindow.h"
#include "ui/MixAssistantWindow.h"
#include "seq/GenreStyles.h"
#include "core/ProjectsFolder.h"
#include "core/XtrakerEngine.h"
#include "seq/SampleChannel.h"
#include "seq/LoopCloner.h"
#include "ui/PadSettings.h"
#include "ui/ProgramBrowser.h"
#include "ui/SampleRecorder.h"
#include "seq/Synth.h"
#include "seq/NativeSynths2.h"
#include "ui/MpcMixer.h"
#include "ui/ChannelSettings.h"
#include "ui/ToolWindow.h"
#include "ui/InAppWindow.h"
#include "ui/MixerConsole.h"
// Vista multipista: comandos, grabacion multipista, mezcla final y proyectos (Hito 4)
#include "app/MainComponent.h"
#include "fx/NativeInserts.h"
#include "dsp/StemSeparator.h"
#include "app/CommandIDs.h"
#include "dsp/BasicOps.h"

namespace syntri
{
using namespace juce;

namespace
{
    const StringArray mixdownFormats { "WAV 16 bits", "WAV 24 bits", "WAV 32 bits (coma flotante)", "FLAC 16 bits",
                                       "FLAC 24 bits", "OGG Vorbis (320 kbps)", "MP3 320 kbps (requiere lame.exe)" };
    const char* mixdownExt[] = { "wav", "wav", "wav", "flac", "flac", "ogg", "mp3" };
}

void MainComponent::addMultiCommands (Array<CommandID>& c)
{
    c.addArray ({ cmd::mtNewSession, cmd::mtOpenSession, cmd::mtSaveSession, cmd::mtSaveSessionAs, cmd::mtAddTrack,
                  cmd::mtRemoveTrack, cmd::mtAddBus, cmd::mtBusMixer, cmd::mtInsertAudio, cmd::mtMixdown, cmd::mtSplitClip,
                  cmd::mtDuplicateClip, cmd::mtEditClipInWave, cmd::mtSeparateStems, cmd::fxStemsFromWave, cmd::mtExportTracks, cmd::pluginScan, cmd::pluginRack, cmd::pluginApplyToWave });
}

bool MainComponent::getMultiCommandInfo (CommandID id, ApplicationCommandInfo& info)
{
    const bool mt = multitrackMode;
    const bool clipSel = session.selectedClip >= 0;
    const auto ctrl = ModifierKeys::commandModifier;
    switch (id)
    {
        case cmd::mtNewSession:    info.setInfo ("Nueva sesion multipista", "Nueva sesion", "Multipista", 0); return true;
        case cmd::mtOpenSession:   info.setInfo ("Abrir sesion...", "Abrir sesion", "Multipista", 0); return true;
        case cmd::mtSaveSession:   info.setInfo ("Guardar sesion", "Guardar sesion", "Multipista", 0); info.setActive (mt); return true;
        case cmd::mtSaveSessionAs: info.setInfo ("Guardar sesion como...", "Guardar sesion como", "Multipista", 0); info.setActive (mt); return true;
        case cmd::mtAddTrack:      info.setInfo ("Agregar pista", "Agregar pista", "Multipista", 0); info.setActive (mt && (int) session.getState().tracks.size() < Session::maxTracks); return true;
        case cmd::mtRemoveTrack:   info.setInfo ("Eliminar pista seleccionada", "Eliminar pista", "Multipista", 0); info.setActive (mt && session.getState().tracks.size() > 1); return true;
        case cmd::mtAddBus:        info.setInfo ("Agregar bus auxiliar", "Agregar bus", "Multipista", 0); info.setActive (mt && session.getState().buses.size() < 16); return true;
        case cmd::mtBusMixer:      info.setInfo ("Consola de mezcla...", "Consola de mezcla estilo analogico (pistas, buses, maestro, inserts)", "Multipista", 0); info.addDefaultKeypress (KeyPress::F6Key, 0); return true;
        case cmd::mtInsertAudio:   info.setInfo ("Insertar archivo de audio...", "Insertar audio", "Multipista", 0); info.addDefaultKeypress ('i', ctrl); info.setActive (mt); return true;
        case cmd::mtMixdown:       info.setInfo ("Mezcla final (Mixdown)...", "Mixdown", "Multipista", 0); info.addDefaultKeypress ('m', ctrl | ModifierKeys::shiftModifier); info.setActive (mt && session.getLengthSeconds() > 0); return true;
        case cmd::mtSplitClip:     info.setInfo ("Dividir clip en el cursor", "Dividir", "Multipista", 0); info.addDefaultKeypress ('k', ctrl); info.setActive (mt && clipSel); return true;
        case cmd::mtDuplicateClip: info.setInfo ("Duplicar clip", "Duplicar", "Multipista", 0); info.addDefaultKeypress ('d', ctrl); info.setActive (mt && clipSel); return true;
        case cmd::mtExportTracks:  info.setInfo ("Exportar pistas por separado (stems)...", "Exporta cada pista a su propio archivo", "Multipista", 0); info.setActive (mt && session.getLengthSeconds() > 0); return true;
        case cmd::mtSeparateStems: info.setInfo ("Separar stems del clip (voz, bateria, bajo, resto)...", "Separar stems", "Multipista", 0); info.setActive (mt && clipSel); return true;
        case cmd::fxStemsFromWave: info.setInfo ("Separar stems a la multipista...", "Separar stems", "Efectos", 0); info.setActive (! mt && ! doc.isEmpty()); return true;
        case cmd::mtEditClipInWave:info.setInfo ("Editar copia del clip en la vista de onda", "Editar clip", "Multipista", 0); info.setActive (mt && clipSel); return true;
        case cmd::pluginScan:        info.setInfo ("Gestor de plugins VST...", "Escanear plugins", "Opciones", 0); info.addDefaultKeypress (KeyPress::F10Key, 0); return true;
        case cmd::pluginRack:        info.setInfo ("Rack VST de la vista de onda...", "Rack VST", "Efectos", 0); info.addDefaultKeypress ('r', ctrl | ModifierKeys::shiftModifier); info.setActive (! mt); return true;
        case cmd::pluginApplyToWave: info.setInfo ("Aplicar rack VST a la seleccion", "Aplicar rack", "Efectos", 0);
                                     info.setActive (! mt && ! doc.isEmpty() && waveRack != nullptr && ! waveRack->isEmpty()); return true;
        case cmd::editDelete:
            if (! mt) return false;
            info.setInfo ("Eliminar clip", "Eliminar", "Edicion", 0);
            info.addDefaultKeypress (KeyPress::deleteKey, 0);
            info.setActive (clipSel);
            return true;
        default: return false;
    }
}

bool MainComponent::performMulti (CommandID id)
{
    switch (id)
    {
        case cmd::mtNewSession:   newSession(); return true;
        case cmd::mtOpenSession:  openSession(); return true;
        case cmd::mtSaveSession:  saveSession (false); return true;
        case cmd::mtSaveSessionAs:saveSession (true); return true;
        case cmd::mtAddTrack:     session.selectedTrack = session.addTrack(); return true;
        case cmd::mtRemoveTrack:
        {
            const int t = session.selectedTrack;
            syncRackStates();
            session.modify ("Eliminar pista", [t] (SessionState& s) {
                if (isPositiveAndBelow (t, (int) s.tracks.size()) && s.tracks.size() > 1)
                    s.tracks.erase (s.tracks.begin() + t);
            });
            session.selectedTrack = jmax (0, t - 1);
            return true;
        }
        case cmd::mtAddBus:       session.addBus(); return true;
        case cmd::mtBusMixer:     showBusMixer(); return true;
        case cmd::mtInsertAudio:  doInsertAudio(); return true;
        case cmd::mtMixdown:      showMixdown(); return true;
        case cmd::mtExportTracks: showExportStems(); return true;
        case cmd::mtSplitClip:    multiView->splitSelectedClip(); return true;
        case cmd::mtDuplicateClip:multiView->duplicateSelectedClip(); return true;
        case cmd::mtSeparateStems:
            for (auto& tr : session.getState().tracks)
                for (auto& c : tr.clips)
                    if (c.id == session.selectedClip && c.audio != nullptr)
                    {
                        const double sr = session.getSampleRate();
                        const int s0 = (int) (c.offset * sr), n = jmin (c.audio->buffer.getNumSamples() - s0, (int) (c.length * sr));
                        AudioBuffer<float> b (c.audio->buffer.getNumChannels(), jmax (1, n));
                        for (int ch = 0; ch < b.getNumChannels(); ++ch) b.copyFrom (ch, 0, c.audio->buffer, ch, s0, b.getNumSamples());
                        separateStemsToTracks (std::move (b), sr, c.audio->name, c.start);
                        return true;
                    }
            return true;
        case cmd::fxStemsFromWave:
        {
            const auto range = doc.getWorkRange();
            separateStemsToTracks (doc.copyRange (range.getStart(), range.getLength()), doc.getSampleRate(),
                                   doc.getFile().existsAsFile() ? doc.getFile().getFileNameWithoutExtension() : String ("Audio"), 0.0);
            return true;
        }
        case cmd::mtEditClipInWave:
            for (auto& tr : session.getState().tracks)
                for (auto& c : tr.clips)
                    if (c.id == session.selectedClip && multiView->onEditClipInWave)
                    {
                        multiView->onEditClipInWave (c);
                        return true;
                    }
            return true;
        case cmd::editDelete:
            if (! multitrackMode) return false;
            multiView->deleteSelectedClip();
            return true;
        case cmd::pluginScan:        pluginHost->showScanner (this); return true;
        case cmd::pluginRack:        openWaveRack(); return true;
        case cmd::pluginApplyToWave: applyWaveRack(); return true;
        default: return false;
    }
}

PopupMenu MainComponent::getMultiMenu()
{
    PopupMenu m;
    auto add = [&] (int id) { m.addCommandItem (&commands, id); };
    add (cmd::mtNewSession); add (cmd::mtOpenSession); add (cmd::mtSaveSession); add (cmd::mtSaveSessionAs);
    m.addSeparator();
    add (cmd::mtInsertAudio); add (cmd::mtAddTrack); add (cmd::mtRemoveTrack); add (cmd::mtAddBus); add (cmd::mtBusMixer);
    m.addSeparator();
    add (cmd::mtSplitClip); add (cmd::mtDuplicateClip); add (cmd::mtEditClipInWave); add (cmd::mtSeparateStems);
    m.addSeparator();
    add (cmd::mtMixdown); add (cmd::mtExportTracks);
    return m;
}

// ============================================================================
void MainComponent::separateStemsToTracks (AudioBuffer<float>&& data, double rate, const String& name, double start)
{
    engine.stop();
    auto result = std::make_shared<dsp::Stems>();
    // la sesion trabaja a su frecuencia: se remuestrea si hace falta
    if (std::abs (rate - session.getSampleRate()) > 0.5)
        data = resampleBuffer (data, rate, session.getSampleRate());
    const double sr = session.getSampleRate();
    BackgroundTask::run ("Separando stems (voz, bateria, bajo, resto)", std::move (data),
        [result, sr] (AudioBuffer<float>& b, const ProgressFn& progress) { *result = dsp::separateStems (b, sr, {}, progress); },
        [this, result, name, start, sr] (AudioBuffer<float>&) {
            if (result->vocals.getNumSamples() == 0) return;
            if (! multitrackMode) setMultitrackMode (true);
            AudioBuffer<float>* parts[4] = { &result->vocals, &result->drums, &result->bass, &result->other };
            const auto names = dsp::stemNames();
            for (int i = 0; i < 4; ++i)
            {
                const int t = session.addTrack();
                if (t < 0) break;
                const String nm = name.substring (0, 16) + " - " + names[i];
                session.modify ("Separar stems", [t, nm] (SessionState& s) { s.tracks[(size_t) t].name = nm; });
                auto audio = session.makeAudio (std::move (*parts[i]), sr, nm);
                multiView->insertAudio (audio, t, start, "Separar stems");
            }
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Separar stems",
                "Listo: se crearon 4 pistas (voz, bateria, bajo y resto). La suma de las cuatro es identica a la mezcla original.\n"
                "Nota: es una separacion por DSP ligera (sin IA); funciona mejor con voz centrada y bateria marcada.", {}, this);
        },
        this);
}

void MainComponent::newSession()
{
    auto doIt = [this] {
        engine.stop();
        auto* dev = engine.getDeviceManager().getCurrentAudioDevice();
        session.reset (dev != nullptr ? dev->getCurrentSampleRate() : 44100.0, 8);
        ToolWindow::closeAll();
        trackRacks.clear();
        if (! multitrackMode)
            setMultitrackMode (true);
        multiView->zoomFull();
        updateTitle();
    };
    if (! session.hasChanged())
    {
        doIt();
        return;
    }
    AlertWindow::showAsync (MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon).withTitle ("Nueva sesion")
                                .withMessage ("La sesion actual tiene cambios sin guardar. Descartarlos?")
                                .withButton ("Descartar").withButton ("Cancelar").withAssociatedComponent (this),
                            [doIt] (int r) { if (r == 1) doIt(); });
}

void MainComponent::openSession()
{
    chooser = std::make_unique<FileChooser> ("Abrir sesion multipista", projects::dir ("Multipista"), "*.sclp");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
        const auto f = fc.getResult();
        if (f == File())
            return;
        engine.stop();
        String err;
        MouseCursor::showWaitCursor();
        const bool ok = session.loadProject (f, formatManager, err);
        MouseCursor::hideWaitCursor();
        if (! ok || err.isNotEmpty())
            AlertWindow::showMessageBoxAsync (ok ? MessageBoxIconType::InfoIcon : MessageBoxIconType::WarningIcon, "Abrir sesion", err, {}, this);
        if (ok)
        {
            ToolWindow::closeAll();
        trackRacks.clear();
            reconcileRacks();
            engine.requestSampleRate (session.getSampleRate());
            if (! multitrackMode)
                setMultitrackMode (true);
            multiView->zoomFull();
            updateTitle();
        }
    });
}

void MainComponent::openAny (const File& f)
{
    if (! f.hasFileExtension ("sclp"))
    {
        openFile (f);
        return;
    }
    engine.stop();
    String err;
    const bool ok = session.loadProject (f, formatManager, err);
    if (! ok || err.isNotEmpty())
        AlertWindow::showMessageBoxAsync (ok ? MessageBoxIconType::InfoIcon : MessageBoxIconType::WarningIcon, "Abrir sesion", err, {}, this);
    if (ok)
    {
        ToolWindow::closeAll();
        trackRacks.clear();
        reconcileRacks();
        engine.requestSampleRate (session.getSampleRate());
        if (! multitrackMode)
            setMultitrackMode (true);
        multiView->zoomFull();
        updateTitle();
    }
}

bool MainComponent::isInterestedInFileDrag (const StringArray& files)
{
    if (multitrackMode)
        return false;
    for (auto& f : files)
        if (File (f).hasFileExtension ("sclp") || formatManager.findFormatForFileExtension (File (f).getFileExtension()) != nullptr)
            return true;
    return false;
}

void MainComponent::filesDropped (const StringArray& files, int, int)
{
    const File f (files[0]);
    confirmDiscard ([this, f] { openAny (f); });
}

void MainComponent::saveSession (bool saveAs)
{
    auto doSave = [this] (const File& f) {
        syncRackStates();
        String err;
        f.getParentDirectory().createDirectory();
        if (! session.saveProject (f, err))
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Guardar sesion", err, {}, this);
        updateTitle();
    };
    if (! saveAs && session.getProjectFile() != File())
    {
        doSave (session.getProjectFile());
        return;
    }
    // cada sesion en su carpeta dentro de Proyectos\Multipista (el audio de la sesion queda junto a ella)
    const auto sdir = projects::freshName (projects::dir ("Multipista"), "Sesion", "");
    chooser = std::make_unique<FileChooser> ("Guardar sesion", sdir.getChildFile (sdir.getFileName() + ".sclp"), "*.sclp");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [doSave] (const FileChooser& fc) {
        auto f = fc.getResult();
        if (f != File())
            doSave (f.withFileExtension ("sclp"));
    });
}

void MainComponent::doInsertAudio()
{
    chooser = std::make_unique<FileChooser> ("Insertar audio en la pista", File (props->getUserSettings()->getValue ("lastDir")),
                                             "*.wav;*.wave;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.mid;*.midi");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [this] (const FileChooser& fc) {
                              StringArray paths;
                              for (auto& f : fc.getResults())
                                  paths.add (f.getFullPathName());
                              if (paths.isEmpty())
                                  return;
                              props->getUserSettings()->setValue ("lastDir", File (paths[0]).getParentDirectory().getFullPathName());
                              MouseCursor::showWaitCursor();
                              multiView->insertFiles (paths, session.selectedTrack, session.cursor);
                              MouseCursor::hideWaitCursor();
                          });
}

void MainComponent::showBusMixer()
{
    if (mixerWindow != nullptr)
    {
        mixerWindow->toFront (true);
        return;
    }
    if (! multitrackMode && ! createMode)
        setMultitrackMode (true);
    auto* console = new MixerConsole (session, *pluginHost);
    console->rackFor = [this] (int key, const String& name, bool create) { return rackForKey (key, name, create); };
    console->openRack = [this] (int key, const String& name) { openRackKey (key, name); };
    console->isPlaying = [this] { return engine.isPlaying() && multitrackMode; };
    console->playTime = [this] { return (double) engine.getPosition() / session.getSampleRate(); };

    console->onPlay = [this] { if (! multitrackMode) setMultitrackMode (true); doPlay (false); };
    console->onStop = [this] { doStop(); };

    auto* w = new InAppWindow ("Consola de mezcla", console, true, this, true);
    w->setResizeLimits (720, 560);
    if (auto* par = w->getParentComponent())
        w->setBounds (par->getLocalBounds().reduced (30).withHeight (jmin (par->getHeight() - 60, 720)));
    mixerWindow = w;
}

// ============================================================================
// Transporte multipista
// ============================================================================
void MainComponent::doPlayMulti (bool toEnd)
{
    const double sr = session.getSampleRate();
    const double len = session.getLengthSeconds();
    double from, to;
    if (pausedAt >= 0)
    {
        from = (double) pausedAt / sr;
        to = session.hasTimeSelection() && ! toEnd ? session.selEnd : len;
    }
    else if (session.hasTimeSelection() && ! toEnd)
    {
        from = session.selStart;
        to = session.selEnd;
    }
    else
    {
        from = session.cursor;
        to = len;
    }
    pausedAt = -1;
    if (to <= from)
    {
        if (len <= 0.0)
            return;
        from = 0.0;
        to = len;
    }
    engine.setLooping (loopMode);
    engine.play ((int64) (from * sr), (int64) (to * sr), loopMode && ! toEnd);
}

void MainComponent::doRecordMulti()
{
    engine.stop();
    pausedAt = -1;
    recordingTracks.clear();
    std::vector<std::vector<int>> map;
    const auto& tracks = session.getState().tracks;
    bool anyMidi = false;
    for (int i = 0; i < (int) tracks.size(); ++i)
        if (tracks[(size_t) i].armed)
        {
            if (tracks[(size_t) i].midi) { anyMidi = true; continue; }   // las pistas MIDI graban notas
            recordingTracks.push_back (i);
            const int code = tracks[(size_t) i].inputPair;
            if (code < 0)
                map.push_back ({ -code - 1 });
            else
                map.push_back ({ code * 2, code * 2 + 1 });
        }
    if (map.empty() && ! anyMidi)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Grabacion multipista",
                                          "Arma al menos una pista con el boton R (de audio con su entrada, o una pista MIDI para grabar lo que toques en el controlador).", {}, this);
        return;
    }
    // Si la tarjeta (p. ej. Model 12 a 48 kHz) no esta a la frecuencia de la sesion, se graba igual a la de la
    // tarjeta y la toma se convierte al terminar; la reproduccion de las demas pistas se convierte en tiempo real.
    String err;
    if (! map.empty() && ! engine.startRecording (map, err))
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Grabacion", err, {}, this);
        return;
    }
    recordStartSec = session.hasTimeSelection() ? session.selStart : session.cursor;
    // reproduce el resto de pistas mientras graba (sobregrabacion)
    engine.play ((int64) (recordStartSec * session.getSampleRate()), session.getSourceLength(), false);
    if (anyMidi)
        startMidiRecording();
}

void MainComponent::finishMultiRecording (const Array<File>& files)
{
    for (int i = 0; i < files.size() && i < (int) recordingTracks.size(); ++i)
    {
        std::unique_ptr<AudioFormatReader> reader (formatManager.createReaderFor (files[i]));
        if (reader != nullptr && reader->lengthInSamples > 0)
        {
            // compensacion de latencia: se descarta el retraso de entrada+salida del driver
            const int comp = jlimit (0, (int) jmax ((int64) 0, reader->lengthInSamples - 1), recordCompensationSamples());
            AudioBuffer<float> take ((int) reader->numChannels, (int) reader->lengthInSamples - comp);
            reader->read (&take, 0, take.getNumSamples(), comp, true, true);
            auto audio = session.makeAudio (std::move (take), reader->sampleRate,
                                            session.getState().tracks[(size_t) recordingTracks[(size_t) i]].name + " - toma");
            multiView->insertAudio (audio, recordingTracks[(size_t) i], recordStartSec, "Grabar en pista");
        }
        reader.reset();
        files[i].deleteFile();
    }
    recordingTracks.clear();
}

// ============================================================================
// Mezcla final
// ============================================================================
File MainComponent::findLame()
{
    const auto exeDir = File::getSpecialLocation (File::currentExecutableFile).getParentDirectory();
    for (auto f : { exeDir.getChildFile ("lame.exe"), exeDir.getChildFile ("lame").getChildFile ("lame.exe"), exeDir.getChildFile ("lame"),
                    File (props->getUserSettings()->getValue ("lamePath")) })
        if (f.existsAsFile())
            return f;
    return {};
}

bool MainComponent::writeAudioFile (const File& f, const AudioBuffer<float>& data, double sr, int fmt, String& error)
{
    std::unique_ptr<AudioFormat> format;
    int bits = 16, quality = 0;
    switch (fmt)
    {
        case 0: format = std::make_unique<WavAudioFormat>(); bits = 16; break;
        case 1: format = std::make_unique<WavAudioFormat>(); bits = 24; break;
        case 2: format = std::make_unique<WavAudioFormat>(); bits = 32; break;
        case 3: format = std::make_unique<FlacAudioFormat>(); bits = 16; break;
        case 4: format = std::make_unique<FlacAudioFormat>(); bits = 24; break;
        case 5: format = std::make_unique<OggVorbisAudioFormat>(); bits = 16; quality = 9; break;
        default:
        {
            const auto lame = findLame();
            if (! lame.existsAsFile())
            {
                error = "Para exportar MP3 se necesita el codificador LAME (lame.exe). Copialo junto a XStudio Suite.exe "
                        "o indica su ubicacion la proxima vez que exportes.";
                return false;
            }
            format = std::make_unique<LAMEEncoderAudioFormat> (lame);
            bits = 16;
            quality = LAMEEncoderAudioFormat (lame).getQualityOptions().size() - 1; // 320 kbps CBR
            break;
        }
    }

    f.deleteFile();
    std::unique_ptr<OutputStream> out = std::make_unique<FileOutputStream> (f);
    auto writer = format->createWriterFor (out, AudioFormatWriterOptions{}
                                                    .withSampleRate (sr)
                                                    .withNumChannels (data.getNumChannels())
                                                    .withBitsPerSample (bits)
                                                    .withQualityOptionIndex (quality)
                                                    .withSampleFormat (bits == 32 ? AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                                                  : AudioFormatWriterOptions::SampleFormat::integral));
    if (writer == nullptr)
    {
        error = "El formato " + format->getFormatName() + " no admite esta configuracion (" + String ((int) sr) + " Hz).";
        return false;
    }
    if (! writer->writeFromAudioSampleBuffer (data, 0, data.getNumSamples()))
    {
        error = "Error al escribir " + f.getFullPathName();
        return false;
    }
    return true;
}

void MainComponent::showMixdown()
{
    std::vector<ParamSpec> specs {
        ParamSpec::choice ("dest", "Destino", { "Archivo de audio", "Nueva forma de onda (Vista de onda)" }, 0),
        ParamSpec::choice ("format", "Formato", mixdownFormats, 1),
        ParamSpec::choice ("range", "Rango", { "Toda la sesion", "Seleccion de tiempo" }, session.hasTimeSelection() ? 1 : 0),
        ParamSpec::check ("normalize", "Normalizar a -0.3 dB", false),
        ParamSpec::slider ("tail", "Cola adicional (reverb/eco)", 0.0, 30.0, 0.0, "s", 0.0, 1) };

    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        saveParams ("mixdown", v);
        engine.stop();
        const bool toWave = v.at ("dest") > 0.5;
        const int fmt = (int) v.at ("format");
        const bool sel = v.at ("range") > 0.5 && session.hasTimeSelection();
        const double start = sel ? session.selStart : 0.0;
        const double end = (sel ? session.selEnd : session.getLengthSeconds()) + v.at ("tail");
        const bool norm = v.at ("normalize") > 0.5;
        const double sr = session.getSampleRate();

        auto render = [this, start, end, norm] (AudioBuffer<float>& b, const ProgressFn& progress) {
            b = session.renderOffline (start, end, progress);
            if (norm)
                ops::normalize (b, -0.3f, false, false);
        };

        if (toWave)
        {
            BackgroundTask::run ("Mezcla final", AudioBuffer<float> (2, 0), render, [this, sr] (AudioBuffer<float>& b) {
                confirmDiscard ([this, sr, buf = b] () mutable {
                    doc.setContent (AudioBuffer<float> (2, 0), sr, {});
                    doc.replaceRange (0, 0, buf, "Mezcla final");
                    setMultitrackMode (false);
                    waveView.zoomFull();
                });
            }, this);
            return;
        }

        auto launchSave = [this, fmt, render, sr] {
            const auto base = session.getProjectFile() != File() ? session.getProjectFile().getFileNameWithoutExtension() : String ("Mezcla");
            chooser = std::make_unique<FileChooser> ("Guardar mezcla final",
                                                     projects::dir ("Exportaciones").getChildFile (base + "." + mixdownExt[fmt]),
                                                     String ("*.") + mixdownExt[fmt]);
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting,
                                  [this, fmt, render, sr] (const FileChooser& fc) {
                                      auto f = fc.getResult();
                                      if (f == File())
                                          return;
                                      f = f.withFileExtension (mixdownExt[fmt]);
                                      BackgroundTask::run ("Mezcla final", AudioBuffer<float> (2, 0), render, [this, f, fmt, sr] (AudioBuffer<float>& b) {
                                          String err;
                                          if (! writeAudioFile (f, b, sr, fmt, err))
                                              AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Mezcla final", err, {}, this);
                                          else
                                              AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Mezcla final",
                                                                                "Mezcla guardada en:\n" + f.getFullPathName(), {}, this);
                                      }, this);
                                  });
        };

        if (fmt == 6 && ! findLame().existsAsFile())
        {
            chooser = std::make_unique<FileChooser> ("Localiza lame.exe (codificador MP3)", File(), "lame.exe;lame");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, launchSave] (const FileChooser& fc) {
                if (fc.getResult().existsAsFile())
                {
                    props->getUserSettings()->setValue ("lamePath", fc.getResult().getFullPathName());
                    launchSave();
                }
            });
            return;
        }
        launchSave();
    };
    ParamDialog::launch (this, "Mezcla final (Mixdown)", std::make_unique<ParamDialog> (specs, loadParams ("mixdown"), cb, nullptr, 0, false));
}

// ============================================================================
// Exportar cada pista a su propio archivo (stems), con inserts, automatizacion y cadena maestra
// ============================================================================
void MainComponent::showExportStems()
{
    std::vector<ParamSpec> specs {
        ParamSpec::choice ("format", "Formato", { "WAV 16 bits", "WAV 24 bits", "WAV 32 bits (coma flotante)", "FLAC 16 bits", "FLAC 24 bits" }, 1),
        ParamSpec::choice ("range", "Rango", { "Toda la sesion", "Seleccion de tiempo" }, session.hasTimeSelection() ? 1 : 0),
        ParamSpec::check ("mix", "Exportar tambien la mezcla completa", true),
        ParamSpec::check ("muted", "Incluir pistas silenciadas (mute)", false),
        ParamSpec::slider ("tail", "Cola adicional (reverb/eco)", 0.0, 30.0, 0.0, "s", 0.0, 1) };

    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        saveParams ("exportTracks", v);
        engine.stop();
        const int fmt = (int) v.at ("format");
        const bool sel = v.at ("range") > 0.5 && session.hasTimeSelection();
        const double start = sel ? session.selStart : 0.0;
        const double end = (sel ? session.selEnd : session.getLengthSeconds()) + v.at ("tail");
        const bool withMix = v.at ("mix") > 0.5, withMuted = v.at ("muted") > 0.5;
        chooser = std::make_unique<FileChooser> ("Carpeta donde guardar las pistas", projects::dir ("Exportaciones"));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                              [this, fmt, start, end, withMix, withMuted] (const FileChooser& fc) {
            const auto dir = fc.getResult();
            if (dir == File() || ! (dir.isDirectory() || dir.createDirectory()))
                return;
            const auto& st = session.getState();
            struct Job { int track; String name; };
            std::vector<Job> jobs;
            for (int t = 0; t < (int) st.tracks.size(); ++t)
            {
                const auto& tr = st.tracks[(size_t) t];
                if (tr.clips.empty() || (tr.mute && ! withMuted)) continue;
                jobs.push_back ({ t, String (t + 1).paddedLeft ('0', 2) + " " + (tr.name.isNotEmpty() ? tr.name : "Pista " + String (t + 1)) });
            }
            if (withMix) jobs.push_back ({ -1, "00 Mezcla" });
            if (jobs.empty()) return;
            const auto base = session.getProjectFile() != File() ? session.getProjectFile().getFileNameWithoutExtension() : String ("Sesion");
            const double sr = session.getSampleRate();
            auto report = std::make_shared<String>();
            // Buffer simbolico grande para que siempre se muestre la ventana de progreso
            BackgroundTask::run ("Exportar pistas", AudioBuffer<float> (1, 1600000),
                [this, jobs, start, end, fmt, sr, dir, base, report] (AudioBuffer<float>&, const ProgressFn& progress) {
                    for (size_t j = 0; j < jobs.size(); ++j)
                    {
                        auto sub = [&] (double p) { return progress (((double) j + p) / (double) jobs.size()); };
                        auto buf = jobs[j].track < 0 ? session.renderOffline (start, end, sub)
                                                     : session.renderTrackOffline (jobs[j].track, start, end, sub);
                        if (buf.getNumSamples() == 0) return; // cancelado
                        const auto f = dir.getChildFile (File::createLegalFileName (base + " - " + jobs[j].name) + "." + mixdownExt[fmt]);
                        String err;
                        if (! writeAudioFile (f, buf, sr, fmt, err)) *report << err << "\n";
                        else *report << f.getFileName() << "\n";
                    }
                },
                [this, dir, report] (AudioBuffer<float>&) {
                    AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Exportar pistas",
                                                      "Archivos en " + dir.getFullPathName() + ":\n\n" + *report, {}, this);
                }, this);
        });
    };
    ParamDialog::launch (this, "Exportar pistas por separado (stems)", std::make_unique<ParamDialog> (specs, loadParams ("exportTracks"), cb, nullptr, 0, false));
}
void MainComponent::runUiSnapshots (const File& dir)
{
    dir.createDirectory();
    auto save = [&dir] (Component& c, const String& name) {
        auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        File f = dir.getChildFile (name + ".png");
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
    };
    if (SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}).isNotEmpty()) { Timer::callAfterDelay (300, [this] { if (SystemStats::getEnvironmentVariable ("XSTUDIO_STUDIO_TEST", {}).startsWith ("mpk")) mpkSelfTest(); else studioSelfTest(); }); return; }
    if (SystemStats::getEnvironmentVariable ("XSTUDIO_SNAP_TAPE", {}).isNotEmpty())      // B-16, consola, las dos juntas y la barra de grabar una maquina
    {
        const int last = SystemStats::getEnvironmentVariable ("XSTUDIO_SNAP_BIG", {}).isNotEmpty() ? 7 : 4;      // con BIG, tambien a toda la pantalla
        for (int i = 0; i <= last; ++i) Timer::callAfterDelay (200 + i * 2500, [this, i, last, dir] { if (i > 0) { const auto f = dir.getChildFile ("cinta" + String (i) + ".png"); f.deleteFile(); FileOutputStream os (f); PNGImageFormat().writeImageToStream (createComponentSnapshot (getLocalBounds()), os); } if (i == 0) showTape (false); if (i == 1) showTape (false, false); if (i == 2) showTape (true, false); if (i == 3) showMachine (3); if (i == last) { tapeSelfTest(); return; } if (i == 4) { showTape (false); setBig (true); } if (i == 5) { setBig (false); showMachine (0); setBig (true); setLoupe (true); loupe.test = { 1000, 400 }; } if (i == 6) { setLoupe (false); loupe.test = { -1, -1 }; setBig (false); showMachine (3); } });
        return;
    }
    if (SystemStats::getEnvironmentVariable ("XSTUDIO_SNAP_ROMS", {}).isNotEmpty())      // las pestanas de las maquinas clasicas, una por segundo y medio
    {
        for (int i = 0; i <= romwaves::kMachines; ++i) Timer::callAfterDelay (200 + i * 1500, [this, i, dir] { if (i > 0) { FileOutputStream os (dir.getChildFile ("maquina" + String (i) + ".png")); PNGImageFormat().writeImageToStream (createComponentSnapshot (getLocalBounds()), os); } if (i < romwaves::kMachines) showRom (i); else JUCEApplication::getInstance()->systemRequestedQuit(); });
        return;
    }
    if (createView == nullptr) return;
    {
        auto old = createView->getBounds();
        if (createView->getWidth() < 1200) createView->setSize (1600, 940);
        save (*createView, "crear");
        createView->setBounds (old);
        for (int ch : { 0, 1 })   // piano roll de la bateria (pads nombrados) y de un canal de sinte
        {
            auto img = createView->pianoRollSnapshot (ch, 1500, 520);
            FileOutputStream os (dir.getChildFile ("pianoroll_canal" + String (ch) + ".png"));
            PNGImageFormat().writeImageToStream (img, os);
        }
        // ventanas internas: ajustes de un canal y una alerta, dentro de la ventana principal
        const auto mine = getBounds();
        if (getWidth() < 1200) setSize (1600, 960);
        if (! createMode) setCreateMode (true);
        createView->openChannelEditor (1);
        auto* aw = new InAppAlert ("Guardar preset", "Nombre del preset:", MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", "Mi preset");
        aw->addButton ("Guardar", 1);
        aw->addButton ("Cancelar", 0);
        aw->setVisible (true);
        save (*this, "ventanas_internas");
        delete aw;
        ToolWindow::closeAll();
        createView->showKitBuilder();
        save (*this, "crear_kit");
        ToolWindow::closeAll();
        {
            // ESTILOS: la ventana y un estilo aplicado (rack, efectos y cancion en la Playlist)
            createView->showStyles();
            save (*this, "estilos");
            String rep;
            for (auto* w : InAppWindow::all())
                if (auto* sw = dynamic_cast<StylesWindow*> (w->getContentComponent()))
                {
                    const auto& all = seq::genreStyles();
                    int pick = 0;
                    for (size_t i = 0; i < all.size(); ++i) if (all[i].family.containsIgnoreCase ("salsa")) { pick = (int) i; break; }
                    sw->selectStyle (pick);
                    const int made = sw->apply (false);
                    rep << "estilo: " << all[(size_t) pick].name << "  canales creados: " << made << "  tempo: " << sequencer.getTempo() << "\n";
                    for (int c = 0; c <= 64; ++c)
                        if (auto* r = channelFxRack (c, false))
                            for (int s = 0; s < r->size(); ++s) rep << "  fx canal " << c << ": " << r->getSlotName (s) << "\n";
                }
            dir.getChildFile ("estilos.txt").replaceWithText (rep);
            ToolWindow::closeAll();
            {
                auto* tc = new TunerComponent ({ "Entrada 1", "Entrada 2" });
                ToolWindow::show ("AFINADOR", tc, this);
                std::vector<float> x (4096);
                for (int i = 0; i < 4096; ++i) x[(size_t) i] = 0.3f * (float) std::sin (MathConstants<double>::twoPi * 110.0 * std::pow (2.0, 8.0 / 1200.0) * i / 44100.0);
                for (int k = 0; k < 5; ++k) tc->analyse (x.data(), 4096, 44100.0);
                save (*this, "afinador");
            }
            ToolWindow::closeAll();
            showMixAssistant();
            save (*this, "asistente_mezcla");
            String mixRep;
            for (auto* w : InAppWindow::all())
                if (auto* mc = dynamic_cast<MixAssistantComponent*> (w->getContentComponent()))
                    for (auto& s : mc->getSuggestions())
                        mixRep << s.channel << " " << s.name << " [" << s.role << "] " << String (s.a.rmsDb, 1) << " dB -> " << s.notes.joinIntoString (" | ") << "\n";
            dir.getChildFile ("asistente.txt").replaceWithText (mixRep);
            // frontales de los efectos nativos
            for (auto& d : fx::nativeInsertDescriptions())
                if (auto inst = fx::createNativeInsert (d))
                {
                    inst->prepareToPlay (44100.0, 512);
                    if (auto* ed = inst->createEditorIfNeeded())
                    {
                        auto img = ed->createComponentSnapshot (ed->getLocalBounds());
                        PNGImageFormat png;
                        if (auto os = std::unique_ptr<OutputStream> (dir.getChildFile ("fx_" + d.fileOrIdentifier.fromFirstOccurrenceOf (":", false, false) + ".png").createOutputStream()))
                            png.writeImageToStream (img, *os);
                        inst->editorBeingDeleted (ed);
                        delete ed;
                    }
                }
            {
                // frontal de PolyMemory (el mismo panel del VST3 y del Channel Rack)
                struct SnapHost : pm::Host
                {
                    seq::PolyMemorySynth syn;
                    float getReal (int i) const override { return syn.get (i); }
                    void setReal (int i, float v) override { syn.set (i, v); }
                    pm::ProgramBank& bank() override { return syn.bank(); }
                    void keyboardNote (int, bool) override {}
                    void wheels (float, float) override {}
                    int activeVoices() const override { return 0; }
                    float voiceLevel (int i) const override { return i < 3 ? 0.8f : 0.0f; }
                } host;
                host.loadProgram (0);
                pm::Panel panel (host);
                auto img = panel.createComponentSnapshot (panel.getLocalBounds());
                PNGImageFormat png;
                if (auto os = std::unique_ptr<OutputStream> (dir.getChildFile ("polymemory.png").createOutputStream()))
                    png.writeImageToStream (img, *os);
            }
            {
                String rep;
                const auto f = exportForDawTo (dir, true, rep);
                dir.getChildFile ("daw.txt").replaceWithText (f.getFullPathName() + "\n" + rep);
            }
            ToolWindow::closeAll();
            save (*this, "estilos_rack");
        }
        {
            // integracion: seleccion de la onda -> rack y multipista; clip copiado -> rack
            String rep;
            AudioBuffer<float> tone (2, 44100);
            for (int i = 0; i < tone.getNumSamples(); ++i) { const float v = 0.5f * std::sin (i * 0.05f); tone.setSample (0, i, v); tone.setSample (1, i, v); }
            doc.setContent (std::move (tone), 44100.0, File());
            doc.setSelection (11025, 33075);
            bool sel = false;
            auto part = waveSelectionOrAll (sel);
            rep << "seleccion " << (sel ? "si" : "no") << " " << part.getNumSamples() << " muestras\n";
            const int ch0 = sequencer.getNumInstruments();
            sendAudioToRack (AudioBuffer<float> (part), 44100.0, "prueba sel");
            rep << "rack: canales " << ch0 << " -> " << sequencer.getNumInstruments() << "\n";
            int clips0 = 0, clips1 = 0;
            for (auto& t : session.getState().tracks) clips0 += (int) t.clips.size();
            sendAudioToMultitrack (std::move (part), 44100.0, "prueba sel");
            for (auto& t : session.getState().tracks) clips1 += (int) t.clips.size();
            rep << "multipista: clips " << clips0 << " -> " << clips1 << "\n";
            dir.getChildFile ("integracion.txt").replaceWithText (rep);
            setCreateMode (true);
        }
        setBounds (mine);
    }
    auto& eng = sequencer;
    StringArray ids { "bass303", "fm4", "pluck" };
    ids.addArray (seq::extraSynthIds());
    for (auto& id : ids)
    {
        std::unique_ptr<seq::Instrument> inst;
        if (auto p = seq::createNativeSynth (id)) inst = std::move (p);
        else if (auto q = seq::createExtraSynth (id)) inst = std::move (q);
        if (inst == nullptr) continue;
        const int ch = eng.addInstrument (std::move (inst));
        eng.ensureTracks();
        eng.commit();
        std::unique_ptr<ChannelSettings> cs (new ChannelSettings (eng, *createView, ch));
        cs->setVisible (true);
        save (*cs, "canal_" + id);
    }
    {
        const int ch = eng.addInstrument (std::make_unique<seq::SubSynth>());
        eng.ensureTracks();
        eng.commit();
        std::unique_ptr<ChannelSettings> cs (new ChannelSettings (eng, *createView, ch));
        save (*cs, "canal_analog");
    }
    {
        std::unique_ptr<PadSettings> ps (new PadSettings (eng, *createView, 0));
        save (*ps, "pad_ventana");
        std::unique_ptr<ProgramBrowser> pb (new ProgramBrowser (eng, *createView, formatManager));
        Thread::sleep (300);
        save (*pb, "programas");
        std::unique_ptr<SampleRecorder> sr (new SampleRecorder (eng, *createView));
        save (*sr, "samplear");
    }
    {
        PluginDescription dd;
        dd.fileOrIdentifier = "native:dubunit";
        if (auto du = fx::createNativeInsert (dd))
        {
            du->prepareToPlay (44100.0, 512);
            std::unique_ptr<AudioProcessorEditor> ed (du->createEditorIfNeeded());
            save (*ed, "dubunit");
        }
    }
    {
        std::unique_ptr<MpcMixer> mx (new MpcMixer (eng, *createView));
        mx->setSize (1300, 640);
        save (*mx, "mixer_mpc");
    }
    {
        session.addTrack();
        session.addTrack();
        std::unique_ptr<MixerConsole> mc (new MixerConsole (session, *pluginHost));
        mc->setSize (1300, 700);
        save (*mc, "mixer_consola");
    }
    // las cuatro salas del estudio con la barra de navegacion (ventana completa)
    {
        const auto oldBounds = getBounds();
        setSize (1600, 940);
        const char* names[5] = { "sala_crear", "sala_multipista", "sala_onda", "sala_xtraker", "sala_xs10" };
        for (int s : { 0, 1, 2, 3, 4 })
        {
            setSection (s);
            resized();
            if (s == 4) Thread::sleep (3500);   // deja arrancar la placa (si hay EPROM guardadas)
            save (*this, names[s]);
        }
        setBounds (oldBounds);
    }
    JUCEApplication::quit();
}
}

namespace syntri
{
void MainComponent::runXtrakerTest (const File& loop, const File& outDir)
{
    using namespace juce;
    outDir.createDirectory();
    if (! createMode) setCreateMode (true);
    const int chBefore = sequencer.getNumInstruments();
    showXtraker (loop, true);
    auto* studio = dynamic_cast<XtrakerStudio*> (xtrakerOwner.get());
    if (studio == nullptr) { outDir.getChildFile ("xtraker_test.txt").replaceWithText ("FALLO: no se abrio XTRAKER\n"); JUCEApplication::quit(); return; }
    auto started = std::make_shared<int64> (Time::currentTimeMillis());
    // medidor de bloqueos de la interfaz: un temporizador de 20 ms anota cuanto tarda en volver a ejecutarse
    struct StallMeter : Timer
    {
        double last = Time::getMillisecondCounterHiRes(), maxGap = 0; int over200 = 0, over1000 = 0;
        void timerCallback() override
        {
            const double now = Time::getMillisecondCounterHiRes(), gap = now - last; last = now;
            maxGap = jmax (maxGap, gap); if (gap > 200) ++over200; if (gap > 1000) ++over1000;
        }
    };
    auto stall = std::make_shared<StallMeter>();
    stall->startTimer (20);
    auto poll = std::make_shared<std::function<void()>>();
    *poll = [this, studio, outDir, chBefore, started, poll, loop, stall] {
        const bool timeout = Time::currentTimeMillis() - *started > 40 * 60 * 1000;
        const auto status = studio->getStatus();
        if (! timeout && (studio->isBusy() || ! (status.startsWith ("Clon exacto") || status.startsWith ("ERROR"))))
        {
            Timer::callAfterDelay (1000, *poll);
            return;
        }
        String rep;
        rep << "estado: " << status << "\n";
        stall->stopTimer();
        rep << "interfaz: bloqueo maximo " << String (stall->maxGap, 0) << " ms, pausas >200 ms: " << stall->over200 << ", >1 s: " << stall->over1000
            << "  (tiempo total " << String ((Time::currentTimeMillis() - *started) / 1000.0, 1) << " s)\n";
        // suma de los canales de audio nuevos (no silenciados) contra el loop original desde el primer tiempo
        AudioBuffer<float> sum;
        double rate = 44100.0;
        int audioCh = 0, midiCh = 0, notes = 0;
        auto& sq = sequencer.currentSequence();
        for (int c = chBefore; c < sequencer.getNumInstruments(); ++c)
        {
            auto* sc = dynamic_cast<seq::SampleChannel*> (sequencer.getInstrument (c));
            const bool muted = sequencer.channelMute[(size_t) c].load();
            if (isPositiveAndBelow (c, (int) sq.tracks.size())) notes += (int) sq.tracks[(size_t) c].notes.size();
            rep << "canal " << c << ": " << sequencer.getInstrument (c)->getTypeName() << (sc != nullptr ? " '" + sc->sampleName + "'" : String())
                << (muted ? " (silenciado)" : "") << "  notas " << (isPositiveAndBelow (c, (int) sq.tracks.size()) ? (int) sq.tracks[(size_t) c].notes.size() : 0) << "\n";
            if (muted) { ++midiCh; continue; }
            if (sc == nullptr || sc->getSample() == nullptr) continue;
            const auto& b = *sc->getSample();
            rate = sc->getSampleRate();
            if (sum.getNumSamples() == 0) { sum.setSize (2, b.getNumSamples()); sum.clear(); }
            for (int ch = 0; ch < 2; ++ch) sum.addFrom (ch, 0, b, jmin (ch, b.getNumChannels() - 1), 0, jmin (sum.getNumSamples(), b.getNumSamples()));
            ++audioCh;
        }
        rep << "canales de audio: " << audioCh << "  canales MIDI: " << midiCh << "  notas: " << notes << "  BPM proyecto: " << String (sequencer.getTempo(), 2)
            << "  compases: " << sq.bars << "\n";
        // referencia: el mix separado (44.1 kHz) recortado igual
        AudioBuffer<float> mix; double mr = 44100.0;
        const auto mixFile = studio->getSession().mix;
        if (xtk::readAudio (mixFile, mix, mr) && sum.getNumSamples() > 0)
        {
            const auto lt = seq::analyseLoopTempo (mix, mr);
            double err = 0, ref = 0;
            const int n = jmin (sum.getNumSamples(), mix.getNumSamples() - lt.startSample);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < n; ++i)
                {
                    const float m = mix.getSample (jmin (ch, mix.getNumChannels() - 1), lt.startSample + i);
                    const float d = sum.getSample (ch, i) - m;
                    err += (double) d * d; ref += (double) m * m;
                }
            const double snr = 10.0 * std::log10 ((ref + 1e-12) / (err + 1e-12));
            rep << "fidelidad del clon (suma de canales vs original): " << String (snr, 1) << " dB SNR (" << (snr > 40 ? "EXACTO" : "DIFERENTE") << ")\n";
            WavAudioFormat wav;
            if (auto os = std::unique_ptr<OutputStream> (outDir.getChildFile ("clon_suma.wav").createOutputStream()))
                if (auto wr = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (os.get(), rate, 2, 24, {}, 0))) { os.release(); wr->writeFromAudioSampleBuffer (sum, 0, sum.getNumSamples()); }
        }
        outDir.getChildFile ("xtraker_test.txt").replaceWithText (rep);
        // capturas
        if (auto* w2 = dynamic_cast<XtrakerStudio*> (xtrakerOwner.get()))
        {
            // la sala completa con la barra del estudio
            auto img = createComponentSnapshot (getLocalBounds());
            PNGImageFormat png;
            if (auto os = std::unique_ptr<OutputStream> (outDir.getChildFile ("xtraker.png").createOutputStream())) png.writeImageToStream (img, *os);
            // la consola RETRACKER: pestana completa y la mesa entera (desplazable) a tamano real
            studio->showConsoleTab (true);
            w2->setSize (1800, 1060);
            auto img2 = w2->createComponentSnapshot (w2->getLocalBounds());
            if (auto os = std::unique_ptr<OutputStream> (outDir.getChildFile ("consola.png").createOutputStream())) png.writeImageToStream (img2, *os);
            std::function<Component* (Component*)> findId = [&findId] (Component* c) -> Component* {
                if (c->getComponentID() == "rtconsole") return c;
                for (auto* k : c->getChildren()) if (auto* f = findId (k)) return f;
                return nullptr;
            };
            if (auto* vp = findId (studio))
                if (auto* v = dynamic_cast<Viewport*> (vp))
                    if (auto* board = v->getViewedComponent())
                    {
                        auto img3 = board->createComponentSnapshot (board->getLocalBounds(), true, 1.0f);
                        if (auto os = std::unique_ptr<OutputStream> (outDir.getChildFile ("consola_completa.png").createOutputStream())) png.writeImageToStream (img3, *os);
                        // la mesa digital RT-16D (mismo estado) y vuelta a la analogica
                        if (auto* cv = dynamic_cast<rtui::ConsoleView*> (v->getParentComponent()))
                        {
                            cv->showDesk ("digital");
                            if (auto* dd = v->getViewedComponent())
                            {
                                auto img4 = dd->createComponentSnapshot (dd->getLocalBounds(), true, 1.0f);
                                if (auto os = std::unique_ptr<OutputStream> (outDir.getChildFile ("consola_digital.png").createOutputStream())) png.writeImageToStream (img4, *os);
                            }
                            cv->showDesk ("analog");
                        }
                    }
            resized();
        }
        if (createView != nullptr)
        {
            createView->setSize (jmax (1600, createView->getWidth()), jmax (940, createView->getHeight()));
            auto img = createView->createComponentSnapshot (createView->getLocalBounds());
            PNGImageFormat png;
            if (auto os = std::unique_ptr<OutputStream> (outDir.getChildFile ("crear_clon.png").createOutputStream())) png.writeImageToStream (img, *os);
        }
        JUCEApplication::quit();
    };
    Timer::callAfterDelay (1000, *poll);
}
}
