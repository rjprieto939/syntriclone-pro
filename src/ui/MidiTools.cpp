#include "ui/MidiTools.h"

namespace syntri
{
using namespace juce;

// ============================================================================
// Registro global
// ============================================================================
namespace
{
    CriticalSection& logLock() { static CriticalSection c; return c; }
    std::deque<MidiLog::Entry>& logEntries() { static std::deque<MidiLog::Entry> d; return d; }
    uint64 logSeq = 0;
    const double logStart = Time::getMillisecondCounterHiRes();
}

void MidiLog::push (const String& source, const MidiMessage& m)
{
    const ScopedLock sl (logLock());
    auto& d = logEntries();
    d.push_back ({ ++logSeq, Time::getMillisecondCounterHiRes() - logStart, source, m });
    while (d.size() > 2000) d.pop_front();
}

void MidiLog::readSince (uint64 after, std::vector<Entry>& out)
{
    const ScopedLock sl (logLock());
    for (auto& e : logEntries())
        if (e.seq > after) out.push_back (e);
}

// ============================================================================
// Monitor
// ============================================================================
MidiMonitor::MidiMonitor (AudioDeviceManager& d) : dm (d)
{
    dm.addMidiInputDeviceCallback ({}, this); // todas las entradas activas
    addAndMakeVisible (list);
    list.setColour (ListBox::backgroundColourId, Colours::black);
    list.setRowHeight (18);
    for (Component* c : { (Component*) &hideClock, (Component*) &pause, (Component*) &clearBtn, (Component*) &inputs })
        addAndMakeVisible (c);
    hideClock.setToggleState (true, dontSendNotification);
    clearBtn.onClick = [this] { rows.clear(); list.updateContent(); list.repaint(); };
    inputs.setFont (theme::uiFont (12.0f));
    inputs.setColour (Label::textColourId, theme::textDim);
    std::vector<MidiLog::Entry> old;
    MidiLog::readSince (0, old);
    if (! old.empty()) lastSeq = old.back().seq; // solo lo nuevo
    refreshInputs();
    startTimerHz (20);
    setSize (760, 520);
}

MidiMonitor::~MidiMonitor()
{
    stopTimer();
    dm.removeMidiInputDeviceCallback ({}, this);
}

void MidiMonitor::handleIncomingMidiMessage (MidiInput* src, const MidiMessage& m)
{
    MidiLog::push (src != nullptr ? src->getName() : String ("MIDI"), m);
}

void MidiMonitor::refreshInputs()
{
    StringArray names;
    for (auto& d : MidiInput::getAvailableDevices())
        if (dm.isMidiInputDeviceEnabled (d.identifier)) names.add (d.name);
    inputs.setText ("Entradas activas: " + (names.isEmpty() ? String ("(ninguna - activalas en Configuracion de audio y MIDI)") : names.joinIntoString (", ")),
                    dontSendNotification);
}

void MidiMonitor::timerCallback()
{
    std::vector<MidiLog::Entry> fresh;
    MidiLog::readSince (lastSeq, fresh);
    if (fresh.empty()) return;
    lastSeq = fresh.back().seq;
    if (pause.getToggleState()) return;
    for (auto& e : fresh)
    {
        const auto* r = e.msg.getRawData();
        if (hideClock.getToggleState() && e.msg.getRawDataSize() > 0 && (r[0] == 0xF8 || r[0] == 0xFE))
            continue;
        rows.push_back (e);
    }
    while (rows.size() > 1000) rows.pop_front();
    list.updateContent();
    list.scrollToEnsureRowIsOnscreen ((int) rows.size() - 1);
    list.repaint();
    if ((lastSeq % 50) == 0) refreshInputs();
}

String MidiMonitor::describe (const MidiMessage& m)
{
    String d = m.getDescription();
    if (m.isNoteOn() && m.getChannel() == 1)
    {
        const int n = m.getNoteNumber();
        static const std::pair<int, const char*> mcu[] = { { 0x5B, "REW" }, { 0x5C, "FF" }, { 0x5D, "STOP" }, { 0x5E, "PLAY" }, { 0x5F, "REC" },
                                                            { 0x56, "LOOP" }, { 0x2E, "BANK <" }, { 0x2F, "BANK >" }, { 0x30, "CHANNEL <" },
                                                            { 0x31, "CHANNEL >" }, { 0x50, "HOME" }, { 0x51, "END" } };
        for (auto& p : mcu)
            if (p.first == n) return d + "   [MCU " + p.second + "]";
        if (n < 0x20)
        {
            const char* g[] = { "REC", "SOLO", "MUTE", "SELECT" };
            return d + "   [MCU " + g[n / 8] + " " + String (n % 8 + 1) + "]";
        }
    }
    if (m.isPitchWheel())
        return d + "   [MCU fader " + (m.getChannel() == 9 ? String ("maestro") : String (m.getChannel())) + ": "
                 + String (ControlSurface::faderToDb (m.getPitchWheelValue()), 1) + " dB]";
    if (m.isController())
    {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc >= 0x10 && cc <= 0x17) return d + "   [MCU V-Pot " + String (cc - 0x0F) + "]";
        if (cc == 0x0F) return d + "   [HUI zona " + String::toHexString (v) + "]";
        if (cc == 0x2F) return d + "   [HUI puerto " + String (v & 0x0F) + ((v & 0x40) ? " pulsado]" : " soltado]");
        if (cc >= 0x40 && cc <= 0x47) return d + "   [HUI V-Pot " + String (cc - 0x3F) + "]";
        if (cc <= 0x07 || (cc >= 0x20 && cc <= 0x27)) return d + "   [HUI fader " + String ((cc & 0x07) + 1) + "]";
    }
    return d;
}

void MidiMonitor::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, (int) rows.size())) return;
    const auto& e = rows[(size_t) row];
    if (selected) g.fillAll (Colour (0xff1e3a2a));
    g.setFont (theme::monoFont (12.0f));
    g.setColour (theme::textDim);
    g.drawText (String (e.timeMs / 1000.0, 3), 4, 0, 70, h, Justification::centredRight);
    g.drawText (e.source, 84, 0, 150, h, Justification::centredLeft, true);
    g.setColour (Colour (0xffffd060));
    g.drawText (String::toHexString (e.msg.getRawData(), jmin (e.msg.getRawDataSize(), 8)).toUpperCase(), 240, 0, 110, h, Justification::centredLeft, true);
    g.setColour (Colour (0xff00ff66));
    g.drawText (describe (e.msg), 356, 0, w - 360, h, Justification::centredLeft, true);
}

void MidiMonitor::paint (Graphics& g) { g.fillAll (theme::background); }

void MidiMonitor::resized()
{
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (26);
    clearBtn.setBounds (top.removeFromRight (80));
    top.removeFromRight (8);
    pause.setBounds (top.removeFromRight (80));
    hideClock.setBounds (top);
    inputs.setBounds (r.removeFromBottom (22));
    r.removeFromTop (6);
    list.setBounds (r);
}

// ============================================================================
// Simulador de superficie
// ============================================================================
SurfaceSimulator::SurfaceSimulator (seq::SequencerEngine& s, Hooks h) : sequencer (s), hooks (std::move (h))
{
    for (int i = 0; i < 9; ++i)
    {
        auto& st = strips[(size_t) i];
        const bool master = i == 8;
        st.name.setText (master ? "MAESTRO" : String (i + 1), dontSendNotification);
        st.name.setJustificationType (Justification::centred);
        st.name.setFont (theme::uiFont (12.0f, true));
        addAndMakeVisible (st.name);
        st.fader.textFromValueFunction = [] (double v) { const float db = ControlSurface::faderToDb ((int) v); return db < -69.0f ? String ("-inf") : String (std::abs (db) < 0.05f ? 0.0f : db, 1) + " dB"; };
        st.fader.setRange (0, 16383, 1);
        st.fader.setValue (ControlSurface::dbToFader (0.0f), dontSendNotification);
        st.fader.setTextBoxStyle (Slider::TextBoxBelow, true, 66, 18);
        st.fader.updateText();
        st.fader.onValueChange = [this, i] { moveFader (i, (int) strips[(size_t) i].fader.getValue()); };
        addAndMakeVisible (st.fader);
        if (master) continue;
        st.vpot.setRange (-1000, 1000, 1);
        st.vpot.setValue (0, dontSendNotification);
        st.vpot.onValueChange = [this, i] {
            auto& sp = strips[(size_t) i];
            const int delta = jlimit (-15, 15, (int) (sp.vpot.getValue() - sp.lastPot) / 4);
            if (delta != 0) { sp.lastPot = sp.vpot.getValue(); turnPot (i, delta); }
        };
        st.vpot.onDragEnd = [this, i] { auto& sp = strips[(size_t) i]; sp.vpot.setValue (0, dontSendNotification); sp.lastPot = 0; };
        addAndMakeVisible (st.vpot);
        st.rec.onClick = [this, i] { pressButton (0x00 + i, i, 7); };
        st.solo.onClick = [this, i] { pressButton (0x08 + i, i, 3); };
        st.mute.onClick = [this, i] { pressButton (0x10 + i, i, 2); };
        st.sel.onClick = [this, i] { pressButton (0x18 + i, i, 1); };
        st.rec.setColour (TextButton::buttonColourId, Colour (0xff5a2020));
        st.solo.setColour (TextButton::buttonColourId, Colour (0xff5a5020));
        st.mute.setColour (TextButton::buttonColourId, Colour (0xff20405a));
        for (auto* b : { &st.rec, &st.solo, &st.mute, &st.sel }) addAndMakeVisible (b);
    }
    protoBox.addItem ("Mackie Control (MCU)", 1);
    protoBox.addItem ("HUI (Pro Tools)", 2);
    protoBox.setSelectedId (isHui() ? 2 : 1, dontSendNotification);
    protoBox.onChange = [this] { if (hooks.setProtocol) hooks.setProtocol (protoBox.getSelectedId() - 1); };
    addAndMakeVisible (protoBox);
    bankL.onClick = [this] { pressButton (0x2E, 0x0A, 1); };
    bankR.onClick = [this] { pressButton (0x2F, 0x0A, 3); };
    rew.onClick = [this] { pressButton (0x5B, 0x0E, 1); };
    ff.onClick = [this] { pressButton (0x5C, 0x0E, 2); };
    stopB.onClick = [this] { pressButton (0x5D, 0x0E, 3); };
    play.onClick = [this] { pressButton (0x5E, 0x0E, 4); };
    recB.onClick = [this] { pressButton (0x5F, 0x0E, 5); };
    loop.onClick = [this] { pressButton (0x56, 0x0F, 3); };
    for (Component* c : { (Component*) &bankL, (Component*) &bankR, (Component*) &rew, (Component*) &ff, (Component*) &stopB, (Component*) &play,
                          (Component*) &recB, (Component*) &loop, (Component*) &activity, (Component*) &clockTitle, (Component*) &bpm,
                          (Component*) &clockOn, (Component*) &follow, (Component*) &startB, (Component*) &contB, (Component*) &stopClock, (Component*) &help })
        addAndMakeVisible (c);
    play.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    recB.setColour (TextButton::buttonColourId, Colour (0xff7a2020));
    activity.setFont (theme::monoFont (13.0f, true));
    activity.setColour (Label::textColourId, Colour (0xff7dff9a));
    clockTitle.setText ("Reloj externo simulado (como una MPC o la Model 12 enviando MIDI Clock)", dontSendNotification);
    clockTitle.setFont (theme::uiFont (13.0f, true));
    bpm.setRange (40.0, 240.0, 0.1);
    bpm.setValue (120.0, dontSendNotification);
    bpm.setTextValueSuffix (" BPM");
    bpm.onValueChange = [this] { clockBpm = bpm.getValue(); };
    clockOn.onClick = [this] {
        nextClockMs = Time::getMillisecondCounterHiRes();
        clockRunning = clockOn.getToggleState();
    };
    follow.setToggleState (hooks.getFollowClock && hooks.getFollowClock(), dontSendNotification);
    follow.onClick = [this] { if (hooks.setFollowClock) hooks.setFollowClock (follow.getToggleState()); };
    startB.onClick = [this] { toSequencer (MidiMessage::songPositionPointer (0)); toSequencer (MidiMessage::midiStart()); };
    contB.onClick = [this] { toSequencer (MidiMessage::midiContinue()); };
    stopClock.onClick = [this] { toSequencer (MidiMessage::midiStop()); };
    help.setFont (theme::uiFont (12.0f));
    help.setColour (Label::textColourId, theme::textDim);
    help.setJustificationType (Justification::topLeft);
    help.setText ("Los faders, V-Pots y botones envian a la superficie de control los mismos mensajes que la Model 12 "
                  "(MCU o HUI). Los faders controlan el banco actual de 8 pistas del multipista. "
                  "Para el reloj: activa \"Enviar MIDI Clock\" y \"El secuenciador sigue el reloj\", ve a la seccion Crear y pulsa START.",
                  dontSendNotification);
    startTimerHz (10);
    HighResolutionTimer::startTimer (1);
    setSize (900, 600);
}

SurfaceSimulator::~SurfaceSimulator()
{
    HighResolutionTimer::stopTimer();
    Timer::stopTimer();
}

void SurfaceSimulator::toSurface (const MidiMessage& m)
{
    MidiLog::push ("Simulador", m);
    if (auto* s = hooks.surface ? hooks.surface() : nullptr)
        s->handleMessage (m);
}

void SurfaceSimulator::toSequencer (const MidiMessage& msg)
{
    auto m = msg;
    m.setTimeStamp (Time::getMillisecondCounterHiRes() * 0.001);
    if (! m.isMidiClock()) MidiLog::push ("Simulador (reloj)", m);
    sequencer.getMidiCollector().addMessageToQueue (m);
}

void SurfaceSimulator::pressButton (int mcuNote, int zone, int port)
{
    if (isHui())
    {
        toSurface (MidiMessage::controllerEvent (1, 0x0F, zone));
        toSurface (MidiMessage::controllerEvent (1, 0x2F, 0x40 | port));
        toSurface (MidiMessage::controllerEvent (1, 0x0F, zone));
        toSurface (MidiMessage::controllerEvent (1, 0x2F, port));
    }
    else
    {
        toSurface (MidiMessage::noteOn (1, mcuNote, (uint8) 127));
        toSurface (MidiMessage::noteOn (1, mcuNote, (uint8) 0));
    }
}

void SurfaceSimulator::moveFader (int ch, int value)
{
    if (isHui())
    {
        if (ch >= 8) return; // HUI no tiene fader maestro
        toSurface (MidiMessage::controllerEvent (1, ch, (value >> 7) & 0x7F));
        toSurface (MidiMessage::controllerEvent (1, 0x20 + ch, value & 0x7F));
    }
    else
        toSurface (MidiMessage::pitchWheel (ch + 1, value));
}

void SurfaceSimulator::turnPot (int ch, int delta)
{
    if (isHui()) toSurface (MidiMessage::controllerEvent (1, 0x40 + ch, 0x40 + delta));
    else toSurface (MidiMessage::controllerEvent (1, 0x10 + ch, delta > 0 ? delta : (0x40 | -delta)));
}

void SurfaceSimulator::timerCallback()
{
    if (auto* s = hooks.surface ? hooks.surface() : nullptr)
    {
        String t = s->getLastActivity();
        t << "    |  Banco " << (s->getBank() + 1) << " (pistas " << (s->getBank() * 8 + 1) << "-" << (s->getBank() * 8 + 8) << ")";
        if (sequencer.isExternalClockPresent())
            t << "  |  Reloj: " << String (sequencer.getExternalTempo(), 2) << " BPM";
        activity.setText (t, dontSendNotification);
        for (int i = 0; i < 8; ++i)
            strips[(size_t) i].name.setText (String (s->getBank() * 8 + i + 1), dontSendNotification);
    }
    const int want = isHui() ? 2 : 1;
    if (protoBox.getSelectedId() != want) protoBox.setSelectedId (want, dontSendNotification);
    strips[8].fader.setEnabled (! isHui());
}

void SurfaceSimulator::hiResTimerCallback()
{
    if (! clockRunning.load()) return;
    const double now = Time::getMillisecondCounterHiRes();
    if (nextClockMs < now - 200.0) nextClockMs = now;
    const double iv = 60000.0 / (clockBpm.load() * 24.0);
    while (nextClockMs <= now)
    {
        auto m = MidiMessage::midiClock();
        m.setTimeStamp (nextClockMs * 0.001);
        sequencer.getMidiCollector().addMessageToQueue (m);
        nextClockMs += iv;
    }
}

void SurfaceSimulator::paint (Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (Colour (0xff3a4452));
    g.drawRect (getLocalBounds().reduced (6).withTrimmedBottom (190), 1);
}

void SurfaceSimulator::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto top = r.removeFromTop (28);
    protoBox.setBounds (top.removeFromLeft (220));
    top.removeFromLeft (10);
    activity.setBounds (top);
    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (180);
    auto transport = r.removeFromBottom (32);
    for (auto* b : { &bankL, &bankR, &rew, &ff, &stopB, &play, &recB, &loop })
    {
        b->setBounds (transport.removeFromLeft (90).reduced (2, 0));
        transport.removeFromLeft (4);
    }
    r.removeFromBottom (8);
    const int w = r.getWidth() / 9;
    for (int i = 0; i < 9; ++i)
    {
        auto c = r.removeFromLeft (w).reduced (4, 0);
        auto& st = strips[(size_t) i];
        st.name.setBounds (c.removeFromTop (18));
        if (i < 8)
        {
            st.vpot.setBounds (c.removeFromTop (44).withSizeKeepingCentre (44, 44));
            for (auto* b : { &st.rec, &st.solo, &st.mute, &st.sel })
                b->setBounds (c.removeFromTop (24).reduced (2, 2));
        }
        else
            c.removeFromTop (44 + 96);
        st.fader.setBounds (c);
    }
    bottom.removeFromTop (10);
    clockTitle.setBounds (bottom.removeFromTop (22));
    auto row = bottom.removeFromTop (28);
    bpm.setBounds (row.removeFromLeft (300));
    row.removeFromLeft (10);
    clockOn.setBounds (row.removeFromLeft (170));
    follow.setBounds (row);
    row = bottom.removeFromTop (32).reduced (0, 2);
    for (auto* b : { &startB, &contB, &stopClock })
    {
        b->setBounds (row.removeFromLeft (110));
        row.removeFromLeft (6);
    }
    bottom.removeFromTop (6);
    help.setBounds (bottom);
}
}
