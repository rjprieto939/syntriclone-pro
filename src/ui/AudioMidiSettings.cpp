#include "ui/AudioMidiSettings.h"

namespace syntri
{
using namespace juce;

void AudioMidiOptions::load (PropertiesFile& p)
{
    monitorMode = p.getIntValue ("monitorMode", 1);
    monitorGainDb = (float) p.getDoubleValue ("monitorGainDb", 0.0);
    recCompMode = p.getIntValue ("recCompMode", 0);
    recCompMs = (float) p.getDoubleValue ("recCompMs", 0.0);
    recCalibMs = (float) p.getDoubleValue ("recCalibMs", 0.0);
    mainOutPair = p.getIntValue ("mainOutPair", 0);
    mirrorOutputs = p.getBoolValue ("mirrorOutputs", false);
    surfaceIn = p.getValue ("surfaceIn");
    surfaceOut = p.getValue ("surfaceOut");
    clockOut = p.getValue ("clockOut");
    sendClock = p.getBoolValue ("sendClock", false);
    followClock = p.getBoolValue ("followClock", false);
    surfaceProtocol = p.getIntValue ("surfaceProtocol", 0);
}

void AudioMidiOptions::save (PropertiesFile& p) const
{
    p.setValue ("monitorMode", monitorMode);
    p.setValue ("monitorGainDb", (double) monitorGainDb);
    p.setValue ("recCompMode", recCompMode);
    p.setValue ("recCompMs", (double) recCompMs);
    p.setValue ("recCalibMs", (double) recCalibMs);
    p.setValue ("mainOutPair", mainOutPair);
    p.setValue ("mirrorOutputs", mirrorOutputs);
    p.setValue ("surfaceIn", surfaceIn);
    p.setValue ("surfaceOut", surfaceOut);
    p.setValue ("clockOut", clockOut);
    p.setValue ("sendClock", sendClock);
    p.setValue ("followClock", followClock);
    p.setValue ("surfaceProtocol", surfaceProtocol);
}

// ============================================================================
struct AudioMidiSettings::LatencyPage : public Component
{
    LatencyPage (AudioEngine& e, AudioMidiOptions& o, std::function<void()>& ch) : engine (e), opts (o), changed (ch)
    {
        for (Component* c : { (Component*) &info, (Component*) &outLbl, (Component*) &outBox, (Component*) &mirror,
                              (Component*) &monLbl, (Component*) &monBox, (Component*) &monGainLbl, (Component*) &monGain,
                              (Component*) &compLbl, (Component*) &compBox, (Component*) &compMs, (Component*) &tip })
            addAndMakeVisible (c);
        info.setFont (theme::monoFont (13.0f, true));
        info.setColour (Label::textColourId, Colour (0xff7dff9a));
        info.setJustificationType (Justification::topLeft);
        tip.setFont (theme::uiFont (12.0f));
        tip.setJustificationType (Justification::topLeft);
        tip.setColour (Label::textColourId, theme::textDim);
        tip.setText ("TASCAM Model 12: elige el driver ASIO \"TASCAM Model 12\" (o el de TASCAM), activa las 12 entradas y las 10 salidas, "
                     "frecuencia 44100 o 48000 Hz (la Model 12 no admite otras) y buffer de 128-256 muestras. Las entradas 1-10 son los "
                     "canales del mixer y 11-12 la mezcla MAIN. Para usar sus faders y transporte, pon DAW CONTROL en modo MCU y elige "
                     "\"Model 12\" en la pestana MIDI.", dontSendNotification);

        mirror.setToggleState (opts.mirrorOutputs, dontSendNotification);
        mirror.onClick = [this] { opts.mirrorOutputs = mirror.getToggleState(); changed(); };
        outBox.onChange = [this] { opts.mainOutPair = jmax (0, outBox.getSelectedItemIndex()); changed(); };
        monBox.addItemList ({ "Apagado (monitoreo por la tarjeta / mezclador)", "Al grabar (pistas armadas)", "Siempre en pistas armadas" }, 1);
        monBox.setSelectedItemIndex (opts.monitorMode, dontSendNotification);
        monBox.onChange = [this] { opts.monitorMode = monBox.getSelectedItemIndex(); changed(); };
        monGain.setRange (-40.0, 12.0, 0.5);
        monGain.setTextValueSuffix (" dB");
        monGain.setValue (opts.monitorGainDb, dontSendNotification);
        monGain.onValueChange = [this] { opts.monitorGainDb = (float) monGain.getValue(); changed(); };
        compBox.addItemList ({ "Automatica (latencia del driver)", "Manual", "Sin compensar" }, 1);
        compBox.setSelectedItemIndex (opts.recCompMode, dontSendNotification);
        compBox.onChange = [this] { opts.recCompMode = compBox.getSelectedItemIndex(); compMs.setEnabled (opts.recCompMode == 1); changed(); };
        compMs.setRange (0.0, 200.0, 0.1);
        compMs.setTextValueSuffix (" ms");
        compMs.setValue (opts.recCompMs, dontSendNotification);
        compMs.setEnabled (opts.recCompMode == 1);
        compMs.onValueChange = [this] { opts.recCompMs = (float) compMs.getValue(); changed(); };
        addAndMakeVisible (lowLatBtn);
        lowLatBtn.setColour (TextButton::buttonColourId, Colour (0xff2c5a3a));
        lowLatBtn.setTooltip ("Elige ASIO (o Windows Audio de baja latencia) y el buffer mas pequeno estable para tocar pads y teclado sin retraso");
        lowLatBtn.onClick = [this] {
            const auto r = engine.optimiseLatency (true);
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Baja latencia", r + "\n\nSi oyes chasquidos, sube el buffer a 256 en la pestana de la tarjeta.", {}, this);
            refresh();
        };
        refresh();
    }

    void refresh()
    {
        const auto li = engine.getLatencyInfo();
        const double sr = jmax (1.0, li.sampleRate);
        auto ms = [sr] (int s) { return String (s * 1000.0 / sr, 1) + " ms"; };
        const auto ins = engine.getActiveInputNames(), outs = engine.getActiveOutputNames();
        String t;
        t << "Driver: " << (li.driver.isEmpty() ? String ("-") : li.driver) << "     Dispositivo: " << (li.device.isEmpty() ? String ("(ninguno)") : li.device) << "\n"
          << "Frecuencia: " << (int) sr << " Hz     Buffer: " << li.bufferSamples << " muestras (" << ms (li.bufferSamples) << ")\n"
          << "Latencia de entrada: " << li.inputSamples << " (" << ms (li.inputSamples) << ")     de salida: " << li.outputSamples << " (" << ms (li.outputSamples) << ")\n"
          << "Ida y vuelta: " << ms (li.inputSamples + li.outputSamples) << "     Entradas activas: " << ins.size() << "     Salidas activas: " << outs.size()
          << "   (modo full duplex " << (ins.size() > 0 && outs.size() > 0 ? "ACTIVO" : "inactivo: activa entradas y salidas") << ")";
        info.setText (t, dontSendNotification);
        if (outs.size() != lastOuts)
        {
            lastOuts = outs.size();
            outBox.clear (dontSendNotification);
            for (int i = 0; i + 1 < outs.size(); i += 2)
                outBox.addItem (outs[i] + " + " + outs[i + 1], i / 2 + 1);
            if (outs.size() == 1) outBox.addItem (outs[0], 1);
            outBox.setSelectedItemIndex (jmin (opts.mainOutPair, outBox.getNumItems() - 1), dontSendNotification);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        info.setBounds (r.removeFromTop (84));
        lowLatBtn.setBounds (r.removeFromTop (30).removeFromLeft (420));
        r.removeFromTop (8);
        auto row = [&r] (Label& l, Component& c, int w) { auto rr = r.removeFromTop (28); l.setBounds (rr.removeFromLeft (230)); c.setBounds (rr.removeFromLeft (w)); r.removeFromTop (6); return rr; };
        auto rest = row (outLbl, outBox, 320);
        mirror.setBounds (rest.withTrimmedLeft (10));
        row (monLbl, monBox, 380);
        row (monGainLbl, monGain, 320);
        rest = row (compLbl, compBox, 280);
        compMs.setBounds (rest.withTrimmedLeft (10).removeFromLeft (220));
        r.removeFromTop (10);
        tip.setBounds (r);
    }

    AudioEngine& engine;
    AudioMidiOptions& opts;
    std::function<void()>& changed;
    int lastOuts = -1;
    Label info, tip;
    Label outLbl { {}, "Salida principal (mezcla):" }, monLbl { {}, "Monitoreo de entrada:" }, monGainLbl { {}, "Volumen del monitoreo:" },
          compLbl { {}, "Compensar latencia al grabar:" };
    ComboBox outBox, monBox, compBox;
    ToggleButton mirror { "Copiar tambien a las demas salidas" };
    TextButton lowLatBtn { "Optimizar para tocar en vivo (baja latencia)" };
    Slider monGain { Slider::LinearHorizontal, Slider::TextBoxRight }, compMs { Slider::LinearHorizontal, Slider::TextBoxRight };
};

// ============================================================================
struct AudioMidiSettings::MidiPage : public Component
{
    MidiPage (AudioEngine& e, ControlSurface& s, AudioMidiOptions& o, std::function<void()>& ch) : engine (e), surface (s), opts (o), changed (ch)
    {
        for (Component* c : { (Component*) &title1, (Component*) &inLbl, (Component*) &inBox, (Component*) &outLbl, (Component*) &outBox,
                              (Component*) &detectBtn, (Component*) &activity, (Component*) &title2, (Component*) &clockLbl,
                              (Component*) &clockBox, (Component*) &clockOn, (Component*) &help, (Component*) &protoLbl, (Component*) &protoBox,
                              (Component*) &followOn })
            addAndMakeVisible (c);
        title1.setFont (theme::uiFont (14.0f, true));
        title2.setFont (theme::uiFont (14.0f, true));
        activity.setFont (theme::monoFont (12.0f, true));
        activity.setColour (Label::textColourId, Colour (0xff7dff9a));
        help.setFont (theme::uiFont (12.0f));
        help.setColour (Label::textColourId, theme::textDim);
        help.setJustificationType (Justification::topLeft);
        help.setText ("Las entradas MIDI para tocar (teclados, MPK mini, pads) se activan en la pestana Audio (lista \"Entradas MIDI activas\").\n"
                      "Superficie Mackie Control: faders 1-8 = pistas del banco, fader 9 = maestro, V-Pots = paneo, REC/SOLO/MUTE/SELECT, "
                      "BANK/CHANNEL < > = bancos de 8 pistas y transporte (REW, FF, STOP, PLAY, REC). Los LED de REC/SOLO/MUTE se actualizan.\n"
                      "Protocolo HUI: faders, V-Pots, SELECT/MUTE/SOLO/REC, bancos y transporte (con ping cada segundo).\n"
                      "MIDI Clock: envia 24 pulsos por negra con Start/Stop y Song Position Pointer mientras suena la seccion Crear.\n"
                      "Seguir MIDI Clock externo: la seccion Crear toma el tempo, Start/Continue/Stop y la posicion (SPP) de cualquier "
                      "entrada MIDI activa (Model 12, MPC, caja de ritmos...).",
                      dontSendNotification);
        fill();
        inBox.onChange = [this] { opts.surfaceIn = idAt (inDevs, inBox.getSelectedItemIndex()); changed(); };
        outBox.onChange = [this] { opts.surfaceOut = idAt (outDevs, outBox.getSelectedItemIndex()); changed(); };
        clockBox.onChange = [this] { opts.clockOut = idAt (outDevs, clockBox.getSelectedItemIndex()); changed(); };
        clockOn.setToggleState (opts.sendClock, dontSendNotification);
        clockOn.onClick = [this] { opts.sendClock = clockOn.getToggleState(); changed(); };
        followOn.setToggleState (opts.followClock, dontSendNotification);
        followOn.onClick = [this] { opts.followClock = followOn.getToggleState(); changed(); };
        protoBox.addItem ("Mackie Control (MCU)", 1);
        protoBox.addItem ("HUI (Pro Tools)", 2);
        protoBox.setSelectedId (opts.surfaceProtocol + 1, dontSendNotification);
        protoBox.onChange = [this] { opts.surfaceProtocol = protoBox.getSelectedId() - 1; changed(); };
        detectBtn.onClick = [this] {
            // Busca la TASCAM Model 12 (o cualquier puerto con "Model 12" / "TASCAM" / "MCU" en el nombre)
            auto pick = [] (const Array<MidiDeviceInfo>& devs) {
                for (const char* key : { "Model 12", "MODEL 12", "TASCAM", "MCU", "Mackie" })
                    for (int i = 0; i < devs.size(); ++i)
                        if (devs[i].name.containsIgnoreCase (key)) return i;
                return -1;
            };
            const int a = pick (inDevs), b = pick (outDevs);
            if (a >= 0) inBox.setSelectedItemIndex (a + 1);
            if (b >= 0) outBox.setSelectedItemIndex (b + 1);
            activity.setText (a >= 0 ? "Encontrada: " + inDevs[a].name : String ("No se encontro la Model 12: conectala por USB y pon DAW CONTROL en MCU o HUI"),
                              dontSendNotification);
        };
    }

    void fill()
    {
        inDevs = MidiInput::getAvailableDevices();
        outDevs = MidiOutput::getAvailableDevices();
        auto fillBox = [] (ComboBox& b, const Array<MidiDeviceInfo>& devs, const String& sel) {
            b.clear (dontSendNotification);
            b.addItem ("(ninguno)", 1);
            int s = 0;
            for (int i = 0; i < devs.size(); ++i)
            {
                b.addItem (devs[i].name, i + 2);
                if (devs[i].identifier == sel) s = i + 1;
            }
            b.setSelectedItemIndex (s, dontSendNotification);
        };
        fillBox (inBox, inDevs, opts.surfaceIn);
        fillBox (outBox, outDevs, opts.surfaceOut);
        fillBox (clockBox, outDevs, opts.clockOut);
    }

    static String idAt (const Array<MidiDeviceInfo>& devs, int comboIndex)
    {
        return comboIndex >= 1 && comboIndex - 1 < devs.size() ? devs[comboIndex - 1].identifier : String();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        title1.setBounds (r.removeFromTop (24));
        auto row = [&r] (Label& l, Component& c) { auto rr = r.removeFromTop (28); l.setBounds (rr.removeFromLeft (200)); c.setBounds (rr.removeFromLeft (360)); r.removeFromTop (6); return rr; };
        auto rr = row (inLbl, inBox);
        detectBtn.setBounds (rr.withTrimmedLeft (10).removeFromLeft (230));
        row (outLbl, outBox);
        row (protoLbl, protoBox);
        activity.setBounds (r.removeFromTop (22));
        r.removeFromTop (12);
        title2.setBounds (r.removeFromTop (24));
        rr = row (clockLbl, clockBox);
        clockOn.setBounds (rr.withTrimmedLeft (10));
        followOn.setBounds (r.removeFromTop (26).withTrimmedLeft (200));
        r.removeFromTop (10);
        help.setBounds (r);
    }

    AudioEngine& engine;
    ControlSurface& surface;
    AudioMidiOptions& opts;
    std::function<void()>& changed;
    Array<MidiDeviceInfo> inDevs, outDevs;
    Label title1 { {}, "Superficie de control (Mackie Control o HUI / TASCAM Model 12)" }, inLbl { {}, "Entrada MIDI de la superficie:" },
          outLbl { {}, "Salida MIDI (LED):" }, activity, title2 { {}, "Sincronizacion" }, clockLbl { {}, "Salida de MIDI Clock:" }, help,
          protoLbl { {}, "Protocolo:" };
    ComboBox inBox, outBox, clockBox, protoBox;
    ToggleButton followOn { "Seguir MIDI Clock externo (tempo, Start/Stop, SPP)" };
    TextButton detectBtn { "Detectar TASCAM Model 12" };
    ToggleButton clockOn { "Enviar MIDI Clock + Start/Stop + SPP" };
};

// ============================================================================
AudioMidiSettings::AudioMidiSettings (AudioEngine& e, ControlSurface& s, AudioMidiOptions& o, std::function<void()> onChanged)
    : engine (e), surface (s), opts (o), changed (std::move (onChanged))
{
    selector = std::make_unique<AudioDeviceSelectorComponent> (engine.getDeviceManager(), 0, 64, 0, 64, true, true, false, false);
    latencyPage = new LatencyPage (engine, opts, changed);
    midiPage = new MidiPage (engine, surface, opts, changed);
    const auto bg = theme::background;
    tabs.addTab ("Tarjeta, canales y MIDI", bg, selector.get(), false);
    tabs.addTab ("Latencia, salidas y monitoreo", bg, latencyPage, true);
    tabs.addTab ("MIDI: superficie de control y clock", bg, midiPage, true);
    addAndMakeVisible (tabs);
    addAndMakeVisible (status);
    status.setFont (theme::monoFont (12.0f, true));
    status.setColour (Label::textColourId, Colour (0xff7dff9a));
    setSize (900, 640);
    startTimerHz (4);
}

AudioMidiSettings::~AudioMidiSettings() { tabs.clearTabs(); if (changed) changed(); }   // al cerrar se guarda la configuracion de la tarjeta

void AudioMidiSettings::paint (Graphics& g) { g.fillAll (theme::background); }

void AudioMidiSettings::resized()
{
    auto r = getLocalBounds();
    status.setBounds (r.removeFromBottom (24).reduced (8, 2));
    tabs.setBounds (r);
}

void AudioMidiSettings::timerCallback()
{
    latencyPage->refresh();
    const auto li = engine.getLatencyInfo();
    const double sr = jmax (1.0, li.sampleRate);
    String t = li.device.isEmpty() ? String ("Sin dispositivo de audio") :
               li.driver + " - " + li.device + "  |  " + String ((int) sr) + " Hz  |  " + String (li.bufferSamples) + " muestras  |  latencia "
                   + String ((li.inputSamples + li.outputSamples) * 1000.0 / sr, 1) + " ms ida y vuelta";
    if (surface.getLastActivity().isNotEmpty())
        t << "  |  MCU: " << surface.getLastActivity();
    status.setText (t, dontSendNotification);
    midiPage->activity.setText (surface.getLastActivity().isNotEmpty() ? "Actividad: " + surface.getLastActivity() : midiPage->activity.getText(), dontSendNotification);
}
}
