#include "core/ControlSurface.h"

namespace syntri
{
using namespace juce;

namespace
{
    // Notas del protocolo Mackie Control
    enum : int
    {
        mcuRec = 0x00, mcuSolo = 0x08, mcuMute = 0x10, mcuSelect = 0x18,
        mcuBankLeft = 0x2E, mcuBankRight = 0x2F, mcuChanLeft = 0x30, mcuChanRight = 0x31,
        mcuCycle = 0x56, mcuRewind = 0x5B, mcuForward = 0x5C, mcuStop = 0x5D, mcuPlay = 0x5E, mcuRecord = 0x5F,
        mcuHome = 0x50, mcuEnd = 0x51
    };
}

ControlSurface::ControlSurface (Session& s) : session (s) { startTimerHz (10); }

ControlSurface::~ControlSurface()
{
    stopTimer();
    cancelPendingUpdate();
}

float ControlSurface::faderToDb (int v)
{
    // 0 = -inf, unidad (0 dB) en ~75 % del recorrido, +12 dB arriba (como la consola)
    const float n = jlimit (0.0f, 1.0f, v / 16383.0f);
    if (n < 0.002f) return -96.0f;
    return n <= 0.75f ? jmap (std::pow (n / 0.75f, 0.5f), -70.0f, 0.0f) : jmap ((n - 0.75f) / 0.25f, 0.0f, 12.0f);
}

int ControlSurface::dbToFader (float db)
{
    if (db <= -70.0f) return 0;
    float n;
    if (db <= 0.0f) { const float t = (db + 70.0f) / 70.0f; n = t * t * 0.75f; }
    else n = 0.75f + jlimit (0.0f, 12.0f, db) / 12.0f * 0.25f;
    return jlimit (0, 16383, roundToInt (n * 16383.0f));
}

void ControlSurface::setPorts (AudioDeviceManager& dm, const String& inputId, const String& outputId)
{
    close (dm);
    inId = inputId;
    outId = outputId;
    if (inId.isNotEmpty())
    {
        dm.setMidiInputDeviceEnabled (inId, true);
        dm.addMidiInputDeviceCallback (inId, this);
    }
    if (outId.isNotEmpty())
        output = MidiOutput::openDevice (outId);
    ledState.fill (-1);
}

void ControlSurface::close (AudioDeviceManager& dm)
{
    if (inId.isNotEmpty())
        dm.removeMidiInputDeviceCallback (inId, this);
    output.reset();
}

void ControlSurface::handleIncomingMidiMessage (MidiInput*, const MidiMessage& m)
{
    {
        const ScopedLock sl (queueLock);
        if (queue.size() < 512) queue.push_back (m);
    }
    triggerAsyncUpdate();
}

void ControlSurface::handleAsyncUpdate()
{
    std::vector<MidiMessage> msgs;
    {
        const ScopedLock sl (queueLock);
        std::swap (msgs, queue);
    }
    for (auto& m : msgs) handleMessage (m);
}

String ControlSurface::getLastActivity() const { return lastActivity; }

void ControlSurface::setProtocol (int p)
{
    protocol = jlimit (0, 1, p);
    huiZone = -1;
    ledState.fill (-1);
}

void ControlSurface::setFader (int ch, float db)
{
    const auto& st = session.getState();
    if (ch == 8)
    {
        session.modifyLive ([db] (SessionState& s) { s.masterDb = db; });
        lastActivity = "Fader maestro " + String (db, 1) + " dB";
        return;
    }
    const int t = bank.load() * 8 + ch;
    if (isPositiveAndBelow (t, (int) st.tracks.size()))
    {
        session.modifyLive ([t, db] (SessionState& s) { s.tracks[(size_t) t].volumeDb = db; });
        lastActivity = "Fader " + String (t + 1) + ": " + String (db, 1) + " dB";
    }
}

void ControlSurface::nudgePan (int ch, int delta)
{
    const auto& st = session.getState();
    const int t = bank.load() * 8 + ch;
    if (isPositiveAndBelow (t, (int) st.tracks.size()))
    {
        const float pan = jlimit (-1.0f, 1.0f, st.tracks[(size_t) t].pan + delta * 0.02f);
        session.modifyLive ([t, pan] (SessionState& s) { s.tracks[(size_t) t].pan = pan; });
        lastActivity = "Paneo " + String (t + 1) + ": " + String (roundToInt (pan * 100));
    }
}

void ControlSurface::stripButton (Strip what, int ch)
{
    const auto& st = session.getState();
    const int t = bank.load() * 8 + ch;
    if (! isPositiveAndBelow (t, (int) st.tracks.size())) return;
    if (what == stripSelect)
    {
        session.selectedTrack = t;
        session.sendChangeMessage();
        lastActivity = "Pista " + String (t + 1) + " seleccionada";
        return;
    }
    const char* name = what == stripRec ? "Armar" : what == stripSolo ? "Solo" : "Mute";
    session.modify (name, [t, what] (SessionState& s) {
        auto& tr = s.tracks[(size_t) t];
        if (what == stripRec) tr.armed = ! tr.armed;
        else if (what == stripSolo) tr.solo = ! tr.solo;
        else tr.mute = ! tr.mute;
    });
    lastActivity = String (name) + " pista " + String (t + 1);
}

void ControlSurface::bankStep (int delta)
{
    const auto& st = session.getState();
    if (delta < 0) bank = jmax (0, bank.load() - 1);
    else if ((bank.load() + 1) * 8 < (int) st.tracks.size()) bank = bank.load() + 1;
    lastActivity = "Banco " + String (bank.load() + 1);
    ledState.fill (-1);
}

void ControlSurface::handleMessage (const MidiMessage& m)
{
    if (protocol.load() == hui)
    {
        handleHui (m);
        return;
    }
    if (m.isPitchWheel())
    {
        const int ch = m.getChannel() - 1;   // 0..7 pistas, 8 maestro
        if (ch >= 0 && ch <= 8)
            setFader (ch, faderToDb (m.getPitchWheelValue()));
        return;
    }
    if (m.isController() && m.getControllerNumber() >= 0x10 && m.getControllerNumber() <= 0x17)
    {
        // V-Pot relativo: bit 6 = sentido, bits 0-5 = cantidad
        const int v = m.getControllerValue();
        nudgePan (m.getControllerNumber() - 0x10, (v & 0x40) ? -(v & 0x3F) : (v & 0x3F));
        return;
    }
    if (! m.isNoteOn() || m.getVelocity() == 0)
        return;   // solo pulsaciones (la liberacion llega como velocidad 0)
    const int n = m.getNoteNumber();
    if (n >= mcuRec && n < mcuRec + 8)              stripButton (stripRec, n - mcuRec);
    else if (n >= mcuSolo && n < mcuSolo + 8)       stripButton (stripSolo, n - mcuSolo);
    else if (n >= mcuMute && n < mcuMute + 8)       stripButton (stripMute, n - mcuMute);
    else if (n >= mcuSelect && n < mcuSelect + 8)   stripButton (stripSelect, n - mcuSelect);
    else if (n == mcuBankLeft || n == mcuChanLeft)   bankStep (-1);
    else if (n == mcuBankRight || n == mcuChanRight) bankStep (1);
    else if (n == mcuPlay)    { if (onPlay) onPlay(); lastActivity = "PLAY"; }
    else if (n == mcuStop)    { if (onStop) onStop(); lastActivity = "STOP"; }
    else if (n == mcuRecord)  { if (onRecord) onRecord(); lastActivity = "REC"; }
    else if (n == mcuRewind)  { if (onRewind) onRewind(); lastActivity = "REW"; }
    else if (n == mcuForward) { if (onForward) onForward(); lastActivity = "FF"; }
    else if (n == mcuHome)    { if (onToStart) onToStart(); }
    else if (n == mcuEnd)     { if (onToEnd) onToEnd(); }
    else if (n == mcuCycle)   { if (onLoop) onLoop(); }
}

/*  HUI (protocolo de Pro Tools):
    - Faders: CC 0x00-0x07 (MSB) seguido de CC 0x20-0x27 (LSB), 14 bits.
    - V-Pots: CC 0x40-0x47, relativo (0x40 + desplazamiento).
    - Botones: CC 0x0F = zona, despues CC 0x2F = puerto (bit 0x40 = pulsado).
      Zonas 0-7 = canales (1 select, 2 mute, 3 solo, 7 rec), 0x0A = bancos,
      0x0E = transporte (1 rew, 2 ff, 3 stop, 4 play, 5 rec), 0x0F = (0 inicio, 1 fin, 3 loop).
    - Ping: el ordenador envia Nota 0 vel 0 cada segundo y la superficie contesta. */
void ControlSurface::handleHui (const MidiMessage& m)
{
    if (m.isNoteOnOrOff() && m.getNoteNumber() == 0)
        return; // respuesta al ping
    if (! m.isController())
        return;
    const int cc = m.getControllerNumber(), v = m.getControllerValue();
    if (cc >= 0x00 && cc <= 0x07) { huiFaderMsb[(size_t) cc] = v; return; }
    if (cc >= 0x20 && cc <= 0x27)
    {
        const int value = (huiFaderMsb[(size_t) (cc - 0x20)] << 7) | v;
        setFader (cc - 0x20, faderToDb (value));
        return;
    }
    if (cc >= 0x40 && cc <= 0x47)
    {
        nudgePan (cc - 0x40, v - 0x40);
        return;
    }
    if (cc == 0x0F) { huiZone = v; return; }
    if (cc != 0x2F || (v & 0x40) == 0 || huiZone < 0)
        return; // solo pulsaciones
    const int port = v & 0x0F, zone = huiZone;
    if (zone >= 0 && zone <= 7)
    {
        if (port == 1)      stripButton (stripSelect, zone);
        else if (port == 2) stripButton (stripMute, zone);
        else if (port == 3) stripButton (stripSolo, zone);
        else if (port == 7) stripButton (stripRec, zone);
    }
    else if (zone == 0x0A)
    {
        if (port == 0 || port == 1)      bankStep (-1);
        else if (port == 2 || port == 3) bankStep (1);
    }
    else if (zone == 0x0E)
    {
        if (port == 1)      { if (onRewind) onRewind(); lastActivity = "REW"; }
        else if (port == 2) { if (onForward) onForward(); lastActivity = "FF"; }
        else if (port == 3) { if (onStop) onStop(); lastActivity = "STOP"; }
        else if (port == 4) { if (onPlay) onPlay(); lastActivity = "PLAY"; }
        else if (port == 5) { if (onRecord) onRecord(); lastActivity = "REC"; }
    }
    else if (zone == 0x0F)
    {
        if (port == 0)      { if (onToStart) onToStart(); }
        else if (port == 1) { if (onToEnd) onToEnd(); }
        else if (port == 3) { if (onLoop) onLoop(); }
    }
}

void ControlSurface::sendHuiLed (int zone, int port, bool on)
{
    if (output == nullptr) return;
    output->sendMessageNow (MidiMessage::controllerEvent (1, 0x0C, zone));
    output->sendMessageNow (MidiMessage::controllerEvent (1, 0x2C, (on ? 0x40 : 0x00) | port));
}

void ControlSurface::sendLed (int note, bool on)
{
    if (output != nullptr)
        output->sendMessageNow (MidiMessage::noteOn (1, note, (uint8) (on ? 127 : 0)));
}

void ControlSurface::timerCallback()
{
    if (output == nullptr) return;
    const bool isHui = protocol.load() == hui;
    if (isHui && ++timerTicks % 10 == 0)
        output->sendMessageNow (MidiMessage::noteOn (1, 0, (uint8) 0)); // ping HUI (cada segundo)
    const auto& st = session.getState();
    const int base = bank.load() * 8;
    for (int i = 0; i < 8; ++i)
    {
        const int t = base + i;
        const bool has = isPositiveAndBelow (t, (int) st.tracks.size());
        const int vals[3] = { has && st.tracks[(size_t) t].armed, has && st.tracks[(size_t) t].solo, has && st.tracks[(size_t) t].mute };
        const int notes[3] = { mcuRec + i, mcuSolo + i, mcuMute + i };
        for (int k = 0; k < 3; ++k)
            if (ledState[(size_t) (k * 8 + i)] != vals[k])
            {
                ledState[(size_t) (k * 8 + i)] = vals[k];
                if (isHui) sendHuiLed (i, k == 0 ? 7 : k == 1 ? 3 : 2, vals[k] != 0);
                else       sendLed (notes[k], vals[k] != 0);
            }
    }
}
}
