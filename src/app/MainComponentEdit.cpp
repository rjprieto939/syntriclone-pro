// Edicion de onda, efectos, generadores y vista previa (Hitos 2 y 3)
#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "dsp/BasicOps.h"
#include "dsp/EffectsRegistry.h"
#include "ui/SpectralRenderer.h"
#include "dsp/NoiseReduction.h"

namespace syntri
{
using namespace juce;

namespace
{
    const Array<int> sampleRates { 8000, 11025, 16000, 22050, 32000, 44100, 48000, 88200, 96000, 176400, 192000 };

    StringArray sampleRateNames()
    {
        StringArray s;
        for (auto r : sampleRates)
            s.add (String (r) + " Hz");
        return s;
    }

    const int directCommands[] = { cmd::editDelete, cmd::editTrim, cmd::editSelectVisible, cmd::editClearMarkers,
                                   cmd::editNextMarker, cmd::editPrevMarker, cmd::editConvertSampleType,
                                   cmd::fxSilence, cmd::fxInvert, cmd::fxReverse, cmd::fxRepeatLast,
                                   cmd::genTone, cmd::genNoise, cmd::genSilence };
}

// ============================================================================
void MainComponent::addEditCommands (Array<CommandID>& c)
{
    for (auto id : directCommands)
        c.add (id);
    for (auto& [id, def] : getEffectRegistry())
        c.addIfNotAlreadyThere (id);
}

bool MainComponent::getEditCommandInfo (CommandID id, ApplicationCommandInfo& info)
{
    const bool wave = ! multitrackMode;
    const bool hasData = ! doc.isEmpty();
    const bool sel = doc.hasSelection();
    const auto ctrl = ModifierKeys::commandModifier;
    const auto alt = ModifierKeys::altModifier;

    switch (id)
    {
        case cmd::editDelete:        info.setInfo ("Eliminar seleccion", "Eliminar", "Edicion", 0); info.addDefaultKeypress (KeyPress::deleteKey, 0); info.setActive (wave && sel); return true;
        case cmd::editTrim:          info.setInfo ("Recortar (conservar seleccion)", "Recortar", "Edicion", 0); info.addDefaultKeypress ('t', ctrl); info.setActive (wave && sel); return true;
        case cmd::editSelectVisible: info.setInfo ("Seleccionar lo visible", "Seleccionar lo visible", "Edicion", 0); info.setActive (wave && hasData); return true;
        case cmd::editClearMarkers:  info.setInfo ("Borrar todos los marcadores", "Borrar marcadores", "Edicion", 0); info.setActive (wave && ! doc.getMarkers().empty()); return true;
        case cmd::editNextMarker:    info.setInfo ("Ir al marcador siguiente", "Marcador siguiente", "Edicion", 0); info.addDefaultKeypress (KeyPress::rightKey, alt); info.setActive (wave && ! doc.getMarkers().empty()); return true;
        case cmd::editPrevMarker:    info.setInfo ("Ir al marcador anterior", "Marcador anterior", "Edicion", 0); info.addDefaultKeypress (KeyPress::leftKey, alt); info.setActive (wave && ! doc.getMarkers().empty()); return true;
        case cmd::editConvertSampleType: info.setInfo ("Convertir tipo de muestra...", "Frecuencia / canales / resolucion", "Edicion", 0); info.addDefaultKeypress (KeyPress::F11Key, 0); info.setActive (wave && hasData); return true;
        case cmd::fxSilence:         info.setInfo ("Silenciar", "Silenciar", "Efectos", 0); info.setActive (wave && hasData); return true;
        case cmd::fxInvert:          info.setInfo ("Invertir", "Invertir polaridad", "Efectos", 0); info.setActive (wave && hasData); return true;
        case cmd::fxReverse:         info.setInfo ("Reversa", "Invertir en el tiempo", "Efectos", 0); info.setActive (wave && hasData); return true;
        case cmd::fxRepeatLast:
        {
            auto& reg = getEffectRegistry();
            const auto it = reg.find (lastEffectID);
            info.setInfo ("Repetir ultimo efecto" + (it != reg.end() ? " (" + it->second.name + ")" : String()), "Repetir", "Efectos", 0);
            info.addDefaultKeypress (KeyPress::F2Key, 0);
            info.setActive (wave && hasData && it != reg.end());
            return true;
        }
        case cmd::genTone:    info.setInfo ("Tonos...", "Generar tonos", "Generar", 0); info.setActive (wave); return true;
        case cmd::genNoise:   info.setInfo ("Ruido...", "Generar ruido", "Generar", 0); info.setActive (wave); return true;
        case cmd::genSilence: info.setInfo ("Silencio...", "Generar silencio", "Generar", 0); info.setActive (wave); return true;
        default: break;
    }

    auto& reg = getEffectRegistry();
    if (auto it = reg.find (id); it != reg.end())
    {
        const bool gen = (bool) it->second.generate;
        info.setInfo (it->second.name + "...", it->second.name, gen ? "Generar" : "Efectos", 0);
        info.setActive (wave && (hasData || gen));
        return true;
    }
    return false;
}

bool MainComponent::performEdit (CommandID id)
{
    switch (id)
    {
        case cmd::editDelete:
            engine.stop();
            doc.replaceRange (doc.getSelectionStart(), doc.getSelectionLength(), AudioBuffer<float> (doc.getNumChannels(), 0), "Eliminar");
            doc.setCursor (doc.getSelectionStart());
            return true;
        case cmd::editTrim:
        {
            engine.stop();
            auto keep = doc.copyRange (doc.getSelectionStart(), doc.getSelectionLength());
            doc.replaceRange (0, doc.getLength(), keep, "Recortar");
            waveView.zoomFull();
            return true;
        }
        case cmd::editSelectVisible: doc.setSelection (waveView.getViewStart(), waveView.getViewEnd()); return true;
        case cmd::editClearMarkers:  doc.clearMarkers(); return true;
        case cmd::editNextMarker:    jumpMarker (true); return true;
        case cmd::editPrevMarker:    jumpMarker (false); return true;
        case cmd::editConvertSampleType: showConvertSampleType(); return true;
        case cmd::fxSilence:  quickProcess ("Silenciar", [] (AudioBuffer<float>& b) { ops::silence (b); }); return true;
        case cmd::fxInvert:   quickProcess ("Invertir", [] (AudioBuffer<float>& b) { ops::invert (b); }); return true;
        case cmd::fxReverse:  quickProcess ("Reversa", [] (AudioBuffer<float>& b) { ops::reverse (b); }); return true;
        case cmd::fxRepeatLast:
        {
            auto& reg = getEffectRegistry();
            if (auto it = reg.find (lastEffectID); it != reg.end())
                applyEffect (it->second, loadParams (it->second.name));
            return true;
        }
        case cmd::genTone:
        case cmd::genNoise:
        case cmd::genSilence: showGenerator (id); return true;
        default: break;
    }

    if (getEffectRegistry().count (id) > 0)
    {
        showEffect (id);
        return true;
    }
    return false;
}

void MainComponent::addEditMenuItems (int menuIndex, PopupMenu& m)
{
    auto add = [&] (int id) { m.addCommandItem (&commands, id); };
    auto& reg = getEffectRegistry();
    auto addSub = [&] (const String& title, std::initializer_list<int> ids) {
        PopupMenu sub;
        int n = 0;
        for (int id : ids)
            if (reg.count (id) > 0)
            {
                sub.addCommandItem (&commands, id);
                ++n;
            }
        if (n > 0)
            m.addSubMenu (title, sub);
    };

    if (menuIndex == 1) // Edicion
    {
        add (cmd::editNextMarker); add (cmd::editPrevMarker); add (cmd::editClearMarkers);
        m.addSeparator();
        add (cmd::editDelete); add (cmd::editTrim); add (cmd::editSelectVisible);
        m.addSeparator();
        add (cmd::editConvertSampleType);
    }
    else if (menuIndex == 2) // Vista: opciones espectrales
    {
        PopupMenu spec;
        auto& sr = waveView.getSpectralRenderer();
        for (int order : { 9, 10, 11, 12, 13 })
            spec.addItem ("Resolucion FFT " + String (1 << order) + " bandas", [this, &sr, order] { sr.setFftOrder (order); waveView.repaint(); });
        spec.addSeparator();
        for (int db : { 60, 90, 110, 140 })
            spec.addItem ("Rango dinamico " + String (db) + " dB", [this, &sr, db] { sr.setDynamicRangeDb ((float) db); waveView.repaint(); });
        m.addSubMenu ("Opciones de vista espectral", spec);
    }
    else if (menuIndex == 3) // Efectos
    {
        add (cmd::fxInvert); add (cmd::fxReverse); add (cmd::fxSilence);
        m.addSeparator();
        addSub ("Amplitud", { cmd::fxAmplify, cmd::fxChannelMixer, cmd::fxDynamics, cmd::fxEnvelope, cmd::fxHardLimit,
                              cmd::fxNormalize, cmd::fxPanExpand, cmd::fxFadeIn, cmd::fxFadeOut });
        addSub ("Efectos de retardo", { cmd::fxChorus, cmd::fxFlanger, cmd::fxDelay, cmd::fxMultiTap, cmd::fxEcho, cmd::fxEchoChamber,
                                        cmd::fxFullReverb, cmd::fxReverb, cmd::fxPhaser });
        addSub ("Filtros", { cmd::fxDynamicEQ, cmd::fxFFTFilter, cmd::fxGraphicEQ, cmd::fxNotch, cmd::fxParametricEQ, cmd::fxScientific });
        addSub ("Reduccion de ruido / Restauracion", { cmd::fxClickPop, cmd::fxClipRestore, cmd::fxHiss, cmd::fxNoiseReduction });
        addSub ("Tiempo / Tono", { cmd::fxDoppler, cmd::fxPitchBend, cmd::fxTimePitch });
        addSub ("Especiales", { cmd::fxBrainwave, cmd::fxConvolution, cmd::fxDistortion, cmd::fxVocoder });
        add (cmd::fxStemsFromWave);
        m.addSeparator();
        add (cmd::fxRepeatLast);
        m.addSeparator();
        add (cmd::pluginRack);
        add (cmd::pluginApplyToWave);
    }
    else if (menuIndex == 4) // Generar
    {
        add (cmd::genTone); add (cmd::genNoise); add (cmd::genSilence); add (cmd::genDTMF); add (cmd::genMusic);
    }
}

// ============================================================================
ParamValues MainComponent::loadParams (const String& key)
{
    ParamValues v;
    StringArray items;
    items.addTokens (props->getUserSettings()->getValue ("fx." + key), ";", {});
    for (auto& it : items)
        if (it.contains ("="))
            v[it.upToFirstOccurrenceOf ("=", false, false)] = it.fromFirstOccurrenceOf ("=", false, false).getDoubleValue();
    return v;
}

void MainComponent::saveParams (const String& key, const ParamValues& v)
{
    StringArray items;
    for (auto& [k, val] : v)
        items.add (k + "=" + String (val, 6));
    props->getUserSettings()->setValue ("fx." + key, items.joinIntoString (";"));
}

void MainComponent::installNoiseProfileHook()
{
    captureNoiseProfileFromSelection = [this] (int order) -> String {
        if (! doc.hasSelection())
            return "Selecciona primero una zona que contenga solo ruido (sin voz ni musica).";
        const int minLen = 1 << order;
        if (doc.getSelectionLength() < minLen)
            return "La seleccion es demasiado corta: se necesitan al menos "
                   + String (1000.0 * minLen / doc.getSampleRate(), 0) + " ms para esta resolucion FFT.";
        auto sel = doc.copyRange (doc.getSelectionStart(), doc.getSelectionLength());
        getNoiseProfile() = computeNoiseProfile (sel, doc.getSampleRate(), order);
        return {};
    };
}

void MainComponent::quickProcess (const String& name, std::function<void (AudioBuffer<float>&)> fn)
{
    if (doc.isEmpty())
        return;
    engine.stop();
    doc.processRange (doc.getWorkRange(), name, fn);
}

void MainComponent::jumpMarker (bool next)
{
    const auto pos = doc.getCursor();
    const auto& ms = doc.getMarkers();
    if (next)
    {
        for (auto& m : ms)
            if (m.position > pos) { doc.setCursor (m.position); waveView.scrollToSample (m.position); return; }
    }
    else
    {
        for (auto it = ms.rbegin(); it != ms.rend(); ++it)
            if (it->position < pos) { doc.setCursor (it->position); waveView.scrollToSample (it->position); return; }
    }
}

// ============================================================================
// Vista previa en vivo
// ============================================================================
namespace
{
    using RenderFn = std::function<void (AudioBuffer<float>&, double, const ProgressFn&)>;
    LivePreview::Render wrapRender (RenderFn r)
    {
        return [r] (AudioBuffer<float>& b, double sr, const std::function<bool()>& cancelled) {
            r (b, sr, [cancelled] (double) { return ! cancelled(); });
        };
    }
}

void MainComponent::startPreview (PreviewRender render, bool fromSelection)
{
    engine.stop();
    const double sr = doc.getSampleRate();
    AudioBuffer<float> data (jmax (1, doc.getNumChannels()), 0);
    int64 offset = doc.getCursor();
    if (fromSelection)
    {
        // La seleccion (o desde el cursor si no hay), hasta 30 s
        const auto start = doc.hasSelection() ? doc.getSelectionStart() : (doc.getCursor() < doc.getLength() ? doc.getCursor() : 0);
        const auto end = doc.hasSelection() ? doc.getSelectionEnd() : doc.getLength();
        const auto len = std::min<int64> (end - start, (int64) (sr * 30.0));
        data = doc.copyRange (start, len);
        offset = start;
    }
    MouseCursor::showWaitCursor();
    livePreview.start (std::move (data), sr, offset, wrapRender (std::move (render)));
    MouseCursor::hideWaitCursor();
    livePreview.setBypass (false);
    engine.setSource (&livePreview);
    previewActive = true;
    engine.play (0, livePreview.getSourceLength(), false);
}

void MainComponent::updatePreview (PreviewRender render)
{
    if (previewActive)
        livePreview.update (wrapRender (std::move (render)));
}

void MainComponent::stopPreview()
{
    if (! previewActive)
        return;
    engine.stop();
    livePreview.stop();
    engine.setSource (multitrackMode ? static_cast<PlaybackSource*> (&session) : static_cast<PlaybackSource*> (&doc));
    previewActive = false;
    waveView.repaint();
}

void MainComponent::wirePreview (ParamDialog::Callbacks& cb, std::function<PreviewRender (const ParamValues&)> make,
                                 bool fromSelection, std::function<bool()> canStart)
{
    cb.onPreviewStart = [this, make, fromSelection, canStart] (const ParamValues& v) {
        if (canStart && ! canStart())
            return;
        startPreview (make (v), fromSelection);
    };
    cb.onPreviewUpdate = [this, make] (const ParamValues& v) { updatePreview (make (v)); };
    cb.onPreviewStop = [this] { stopPreview(); };
    cb.onBypass = [this] (bool b) { livePreview.setBypass (b); };
}

PresetStore MainComponent::makePresetStore (const String& key)
{
    PresetStore st;
    auto settingKey = "presets." + key;
    st.load = [this, settingKey] {
        std::vector<Preset> out;
        StringArray lines;
        lines.addLines (props->getUserSettings()->getValue (settingKey));
        for (auto& line : lines)
        {
            if (! line.contains ("|"))
                continue;
            Preset p;
            p.name = line.upToFirstOccurrenceOf ("|", false, false);
            StringArray items;
            items.addTokens (line.fromFirstOccurrenceOf ("|", false, false), ";", {});
            for (auto& it : items)
                if (it.contains ("="))
                    p.values[it.upToFirstOccurrenceOf ("=", false, false)] = it.fromFirstOccurrenceOf ("=", false, false).getDoubleValue();
            out.push_back (p);
        }
        return out;
    };
    st.save = [this, settingKey, load = st.load] (const Preset& p) {
        auto all = load();
        all.erase (std::remove_if (all.begin(), all.end(), [&] (auto& x) { return x.name == p.name; }), all.end());
        all.push_back (p);
        StringArray lines;
        for (auto& x : all)
        {
            StringArray items;
            for (auto& [k, val] : x.values)
                items.add (k + "=" + String (val, 6));
            lines.add (x.name.removeCharacters ("|\n") + "|" + items.joinIntoString (";"));
        }
        props->getUserSettings()->setValue (settingKey, lines.joinIntoString ("\n"));
    };
    st.remove = [this, settingKey, load = st.load] (const String& name) {
        auto all = load();
        StringArray lines;
        for (auto& x : all)
            if (x.name != name)
            {
                StringArray items;
                for (auto& [k, val] : x.values)
                    items.add (k + "=" + String (val, 6));
                lines.add (x.name + "|" + items.joinIntoString (";"));
            }
        props->getUserSettings()->setValue (settingKey, lines.joinIntoString ("\n"));
    };
    return st;
}

// ============================================================================
// Efectos con dialogo
// ============================================================================
void MainComponent::showEffect (int commandID)
{
    auto& reg = getEffectRegistry();
    auto it = reg.find (commandID);
    if (it == reg.end())
        return;
    const EffectDef& def = it->second;
    if (def.generate)
    {
        // Generador (DTMF, Musica): crea audio nuevo
        ParamDialog::Callbacks cb;
        cb.onApply = [this, &def] (const ParamValues& v) {
            saveParams (def.name, v);
            insertGenerated (def.generate (doc.getSampleRate(), jmax (1, doc.getNumChannels()), v), def.name);
        };
        wirePreview (cb, [this, &def] (const ParamValues& v) -> PreviewRender {
            const int chans = jmax (1, doc.getNumChannels());
            return [&def, v, chans] (AudioBuffer<float>& b, double sr, const ProgressFn&) { b = def.generate (sr, chans, v); };
        }, false);
        auto dlg = std::make_unique<ParamDialog> (def.params, loadParams (def.name), cb, nullptr, 0, true);
        if (def.makeExtra)
            dlg->setExtra (def.makeExtra (*dlg), def.extraHeight, def.extraLeft);
        dlg->setPresets (def.presets, makePresetStore (def.name));
        ParamDialog::launch (this, "Generar - " + def.name, std::move (dlg));
        return;
    }
    if (doc.isEmpty())
        return;

    ParamDialog::Callbacks cb;
    cb.onApply = [this, commandID, &def] (const ParamValues& v) {
        saveParams (def.name, v);
        lastEffectID = commandID;
        applyEffect (def, v);
        commands.commandStatusChanged();
    };
    wirePreview (cb, [&def] (const ParamValues& v) -> PreviewRender {
        return [&def, v] (AudioBuffer<float>& b, double sr, const ProgressFn& progress) { def.process (b, sr, v, progress); };
    }, true, [&def] { return ! (def.validate && def.validate().isNotEmpty()); });

    auto dlg = std::make_unique<ParamDialog> (def.params, loadParams (def.name), cb, nullptr, 0, def.preview);
    if (def.makeExtra)
        dlg->setExtra (def.makeExtra (*dlg), def.extraHeight, def.extraLeft);
    dlg->setPresets (def.presets, makePresetStore (def.name));
    ParamDialog::launch (this, def.name, std::move (dlg));
}

void MainComponent::applyEffect (const EffectDef& def, const ParamValues& v)
{
    if (doc.isEmpty())
        return;
    if (def.validate)
        if (const auto err = def.validate(); err.isNotEmpty())
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, def.name, err, {}, this);
            return;
        }
    stopPreview();
    engine.stop();
    const auto range = doc.getWorkRange();
    const double sr = doc.getSampleRate();
    auto data = doc.copyRange (range.getStart(), range.getLength());

    // Cola (reverb/eco) al procesar hasta el final del archivo
    if (def.tailSeconds && range.getEnd() == doc.getLength())
    {
        const int tail = (int) (def.tailSeconds (v) * sr);
        if (tail > 0)
        {
            data.setSize (data.getNumChannels(), data.getNumSamples() + tail, true, true);
        }
    }

    const auto name = def.name;
    auto process = def.process;
    BackgroundTask::run (
        name, std::move (data),
        [process, sr, v] (AudioBuffer<float>& b, const ProgressFn& progress) { process (b, sr, v, progress); },
        [this, range, name] (AudioBuffer<float>& b) {
            doc.replaceRange (range.getStart(), range.getLength(), b, name);
            if (! doc.hasSelection())
                doc.setCursor (range.getStart());
        },
        this);
}

// ============================================================================
// Nuevo archivo / convertir tipo de muestra
// ============================================================================
void MainComponent::showNewDialog()
{
    std::vector<ParamSpec> specs { ParamSpec::choice ("rate", "Frecuencia de muestreo", sampleRateNames(), 5),
                                   ParamSpec::choice ("chans", "Canales", { "Mono", "Estereo" }, 1),
                                   ParamSpec::choice ("bits", "Resolucion", { "16 bits", "24 bits", "32 bits (coma flotante)" }, 2) };
    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        saveParams ("new", v);
        engine.stop();
        pausedAt = -1;
        doc.newDocument (sampleRates[(int) v.at ("rate")], (int) v.at ("chans") + 1);
        const int b = (int) v.at ("bits");
        doc.setSourceBitDepth (b == 0 ? 16 : b == 1 ? 24 : 32);
        engine.requestSampleRate (doc.getSampleRate());
        waveView.zoomFull();
        if (multitrackMode)
            setMultitrackMode (false);
        updateTitle();
    };
    ParamDialog::launch (this, "Nueva forma de onda", std::make_unique<ParamDialog> (specs, loadParams ("new"), cb, nullptr, 0, false));
}

void MainComponent::showConvertSampleType()
{
    const int curRate = sampleRates.indexOf ((int) doc.getSampleRate());
    std::vector<ParamSpec> specs { ParamSpec::choice ("rate", "Frecuencia de muestreo", sampleRateNames(), curRate >= 0 ? curRate : 5),
                                   ParamSpec::choice ("chans", "Canales", { "Mono", "Estereo" }, doc.getNumChannels() >= 2 ? 1 : 0),
                                   ParamSpec::choice ("bits", "Resolucion", { "16 bits", "24 bits", "32 bits (coma flotante)" },
                                                      doc.getSourceBitDepth() >= 32 ? 2 : doc.getSourceBitDepth() >= 24 ? 1 : 0) };
    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        engine.stop();
        const double newRate = sampleRates[(int) v.at ("rate")];
        const int chans = (int) v.at ("chans") + 1;
        const int b = (int) v.at ("bits");
        const int bits = b == 0 ? 16 : b == 1 ? 24 : 32;
        const double oldRate = doc.getSampleRate();
        BackgroundTask::run ("Convertir tipo de muestra", doc.copyRange (0, doc.getLength()),
                             [oldRate, newRate, chans] (AudioBuffer<float>& data, const ProgressFn&) {
                                 data = adaptChannels (resampleBuffer (data, oldRate, newRate), chans);
                             },
                             [this, newRate, bits] (AudioBuffer<float>& data) {
                                 doc.convertFormat (std::move (data), newRate, bits);
                                 engine.requestSampleRate (newRate);
                                 waveView.zoomFull();
                             },
                             this);
    };
    ParamDialog::launch (this, "Convertir tipo de muestra (no se puede deshacer)",
                         std::make_unique<ParamDialog> (specs, ParamValues(), cb, nullptr, 0, false));
}

// ============================================================================
// Mix Paste (Mezclar al pegar)
// ============================================================================
void MainComponent::showMixPaste()
{
    if (clipboard.getNumSamples() == 0)
        return;
    std::vector<ParamSpec> specs {
        ParamSpec::choice ("mode", "Modo", { "Insertar", "Superponer (mezclar)", "Reemplazar", "Modular" }, 1),
        ParamSpec::slider ("volL", "Volumen izquierdo", -60.0, 12.0, 0.0, "dB", 0.0, 1),
        ParamSpec::slider ("volR", "Volumen derecho", -60.0, 12.0, 0.0, "dB", 0.0, 1),
        ParamSpec::check ("invert", "Invertir el audio pegado", false),
        ParamSpec::slider ("xfade", "Fundido cruzado", 0.0, 1000.0, 0.0, "ms", 100.0, 0),
        ParamSpec::slider ("loops", "Repetir pegado", 1.0, 100.0, 1.0, "veces", 0.0, 0, 1.0) };

    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        saveParams ("mixpaste", v);
        engine.stop();
        const int chans = doc.isEmpty() ? clipboard.getNumChannels() : doc.getNumChannels();
        auto src = adaptChannels (resampleBuffer (clipboard, clipboardRate, doc.getSampleRate()), chans);

        // Repeticiones
        const int loops = jmax (1, (int) v.at ("loops"));
        AudioBuffer<float> clip (chans, src.getNumSamples() * loops);
        for (int l = 0; l < loops; ++l)
            for (int ch = 0; ch < chans; ++ch)
                clip.copyFrom (ch, l * src.getNumSamples(), src, ch, 0, src.getNumSamples());

        // Volumen e inversion
        for (int ch = 0; ch < chans; ++ch)
        {
            float g = Decibels::decibelsToGain ((float) v.at (ch == 0 ? "volL" : "volR"), -60.0f);
            if (v.at ("invert") > 0.5)
                g = -g;
            clip.applyGain (ch, 0, clip.getNumSamples(), g);
        }

        const int mode = (int) v.at ("mode");
        const int xf = jmin (clip.getNumSamples() / 2, (int) (v.at ("xfade") * 0.001 * doc.getSampleRate()));
        const auto start = doc.hasSelection() ? doc.getSelectionStart() : doc.getCursor();
        const int n = clip.getNumSamples();

        if (mode == 0 || doc.isEmpty()) // Insertar
        {
            if (xf > 0)
            {
                clip.applyGainRamp (0, xf, 0.0f, 1.0f);
                clip.applyGainRamp (n - xf, xf, 1.0f, 0.0f);
            }
            if (doc.isEmpty())
                doc.setContent (AudioBuffer<float> (chans, 0), doc.getSampleRate(), {});
            doc.replaceRange (start, 0, clip, "Mezclar al pegar (insertar)");
            return;
        }

        const auto avail = std::min<int64> (n, doc.getLength() - start);
        auto region = doc.copyRange (start, avail);
        AudioBuffer<float> result (chans, n);
        result.clear();
        for (int ch = 0; ch < chans; ++ch)
            result.copyFrom (ch, 0, region, ch, 0, (int) avail);

        for (int ch = 0; ch < chans; ++ch)
        {
            auto* r = result.getWritePointer (ch);
            const auto* c = clip.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
            {
                float w = 1.0f; // peso del clip en los bordes (fundido cruzado)
                if (xf > 0)
                {
                    if (i < xf) w = (float) i / xf;
                    else if (i >= n - xf) w = (float) (n - 1 - i) / xf;
                }
                if (mode == 1)      r[i] = r[i] + c[i] * w;                         // superponer
                else if (mode == 2) r[i] = r[i] * (1.0f - w) + c[i] * w;            // reemplazar
                else                r[i] = r[i] * (1.0f - w) + r[i] * c[i] * w;     // modular
            }
        }
        static const char* names[] = { "", "superponer", "reemplazar", "modular" };
        doc.replaceRange (start, avail, result, String ("Mezclar al pegar (") + names[mode] + ")");
    };
    ParamDialog::launch (this, "Mezclar al pegar (Mix Paste)",
                         std::make_unique<ParamDialog> (specs, loadParams ("mixpaste"), cb, nullptr, 0, false));
}

// ============================================================================
// Generadores
// ============================================================================
void MainComponent::insertGenerated (AudioBuffer<float>&& data, const String& name)
{
    engine.stop();
    const bool wasEmpty = doc.isEmpty();
    const auto at = doc.hasSelection() ? doc.getSelectionStart() : doc.getCursor();
    doc.replaceRange (at, doc.getSelectionLength(), data, name);
    if (wasEmpty)
        waveView.zoomFull();
}

void MainComponent::showGenerator (int id)
{
    std::vector<ParamSpec> specs;
    String key, title;
    if (id == cmd::genTone)
    {
        key = "gen.tone"; title = "Generar tonos";
        specs = { ParamSpec::choice ("flavor", "Forma de onda", { "Seno", "Triangulo", "Cuadrada", "Diente de sierra", "Seno al cubo" }, 0),
                  ParamSpec::slider ("freq", "Frecuencia base", 1.0, 22000.0, 440.0, "Hz", 1000.0, 1),
                  ParamSpec::check ("sweep", "Barrido de frecuencia", false),
                  ParamSpec::slider ("freqEnd", "Frecuencia final", 1.0, 22000.0, 4000.0, "Hz", 1000.0, 1),
                  ParamSpec::check ("logSweep", "Barrido logaritmico", true),
                  ParamSpec::slider ("amp", "Volumen", -96.0, 0.0, -6.0, "dB", 0.0, 1),
                  ParamSpec::slider ("phase", "Fase inicial", 0.0, 360.0, 0.0, "grados", 0.0, 0),
                  ParamSpec::slider ("stereo", "Desfase estereo (D)", 0.0, 360.0, 0.0, "grados", 0.0, 0),
                  ParamSpec::slider ("dur", "Duracion", 0.01, 600.0, 5.0, "s", 10.0, 2) };
    }
    else if (id == cmd::genNoise)
    {
        key = "gen.noise"; title = "Generar ruido";
        specs = { ParamSpec::choice ("colour", "Color", { "Blanco", "Rosa", "Marron (browniano)" }, 0),
                  ParamSpec::slider ("amp", "Volumen", -96.0, 0.0, -12.0, "dB", 0.0, 1),
                  ParamSpec::check ("indep", "Canales independientes (estereo descorrelado)", true),
                  ParamSpec::slider ("dur", "Duracion", 0.01, 600.0, 5.0, "s", 10.0, 2) };
    }
    else
    {
        key = "gen.silence"; title = "Generar silencio";
        specs = { ParamSpec::slider ("dur", "Duracion", 0.001, 600.0, 1.0, "s", 10.0, 3) };
    }

    auto generate = [this, id] (const ParamValues& v, double maxSeconds) {
        const double sr = doc.getSampleRate();
        const int len = (int) (jmin (v.at ("dur"), maxSeconds) * sr);
        AudioBuffer<float> b (jmax (1, doc.getNumChannels()), jmax (1, len));
        b.clear();
        if (id == cmd::genTone)
        {
            const double f0 = v.at ("freq");
            const double f1 = v.at ("sweep") > 0.5 ? v.at ("freqEnd") : f0;
            ops::generateTone (b, sr, f0, f1, (int) v.at ("flavor"), (float) v.at ("amp"), v.at ("phase"),
                               v.at ("logSweep") > 0.5, (float) v.at ("stereo"));
        }
        else if (id == cmd::genNoise)
            ops::generateNoise (b, (int) v.at ("colour"), (float) v.at ("amp"), v.at ("indep") > 0.5);
        return b;
    };

    ParamDialog::Callbacks cb;
    cb.onApply = [this, key, title, generate] (const ParamValues& v) {
        saveParams (key, v);
        insertGenerated (generate (v, 1.0e9), title);
    };
    if (id != cmd::genSilence)
        wirePreview (cb, [generate] (const ParamValues& v) -> PreviewRender {
            return [generate, v] (AudioBuffer<float>& b, double, const ProgressFn&) { b = generate (v, 4.0); };
        }, false);
    auto dlg = std::make_unique<ParamDialog> (specs, loadParams (key), cb, nullptr, 0, id != cmd::genSilence);
    std::vector<Preset> presets;
    if (id == cmd::genTone)
        presets = { { "La 440 Hz (afinacion)", { { "freq", 440.0 }, { "amp", -6.0 }, { "dur", 5.0 } } },
                    { "Tono de prueba 1 kHz -20 dB", { { "freq", 1000.0 }, { "amp", -20.0 }, { "dur", 10.0 } } },
                    { "Barrido 20 Hz - 20 kHz", { { "freq", 20.0 }, { "sweep", 1.0 }, { "freqEnd", 20000.0 }, { "logSweep", 1.0 }, { "amp", -12.0 }, { "dur", 20.0 } } },
                    { "Zumbido de red 60 Hz", { { "freq", 60.0 }, { "amp", -18.0 }, { "dur", 5.0 } } },
                    { "Pitido de censura", { { "freq", 1000.0 }, { "amp", -10.0 }, { "dur", 1.0 } } },
                    { "Diente de sierra 110 Hz", { { "flavor", 3.0 }, { "freq", 110.0 }, { "amp", -12.0 }, { "dur", 4.0 } } },
                    { "Prueba de fase estereo", { { "freq", 500.0 }, { "stereo", 180.0 }, { "amp", -12.0 }, { "dur", 5.0 } } } };
    else if (id == cmd::genNoise)
        presets = { { "Ruido blanco -12 dB", { { "colour", 0.0 }, { "amp", -12.0 } } },
                    { "Ruido rosa de medicion -20 dB", { { "colour", 1.0 }, { "amp", -20.0 }, { "dur", 30.0 } } },
                    { "Lluvia / viento (marron)", { { "colour", 2.0 }, { "amp", -10.0 }, { "dur", 30.0 } } } };
    dlg->setPresets (presets, makePresetStore (key));
    ParamDialog::launch (this, title, std::move (dlg));
}
}
