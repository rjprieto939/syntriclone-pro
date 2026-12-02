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

void ControlSurface::handleMessage (const MidiMessage& m)
{
    const auto& st = session.getState();
    const int base = bank.load() * 8;
    if (m.isPitchWheel())
    {
        const int ch = m.getChannel() - 1;   // 0..7 pistas, 8 maestro
        const float db = faderToDb (m.getPitchWheelValue());
        if (ch == 8)
        {
            session.modifyLive ([db] (SessionState& s) { s.masterDb = db; });
            lastActivity = "Fader maestro " + String (db, 1) + " dB";
        }
        else
        {
            const int t = base + ch;
            if (isPositiveAndBelow (t, (int) st.tracks.size()))
            {
                session.modifyLive ([t, db] (SessionState& s) { s.tracks[(size_t) t].volumeDb = db; });
                lastActivity = "Fader " + String (t + 1) + ": " + String (db, 1) + " dB";
            }
        }
        return;
    }
    if (m.isController() && m.getControllerNumber() >= 0x10 && m.getControllerNumber() <= 0x17)
    {
        // V-Pot relativo: bit 6 = sentido, bits 0-5 = cantidad
        const int t = base + m.getControllerNumber() - 0x10;
        const int v = m.getControllerValue();
        const int delta = (v & 0x40) ? -(v & 0x3F) : (v & 0x3F);
        if (isPositiveAndBelow (t, (int) st.tracks.size()))
        {
            const float pan = jlimit (-1.0f, 1.0f, st.tracks[(size_t) t].pan + delta * 0.02f);
            session.modifyLive ([t, pan] (SessionState& s) { s.tracks[(size_t) t].pan = pan; });
            lastActivity = "Paneo " + String (t + 1) + ": " + String (roundToInt (pan * 100));
        }
        return;
    }
    if (! m.isNoteOn() || m.getVelocity() == 0)
        return;   // solo pulsaciones (la liberacion llega como velocidad 0)
    const int n = m.getNoteNumber();
    auto toggleTrack = [&] (int t, const char* what, std::function<void (Track&)> fn) {
        if (! isPositiveAndBelow (t, (int) st.tracks.size())) return;
        session.modify (what, [t, fn] (SessionState& s) { fn (s.tracks[(size_t) t]); });
        lastActivity = String (what) + " pista " + String (t + 1);
    };
    if (n >= mcuRec && n < mcuRec + 8)        toggleTrack (base + n - mcuRec, "Armar", [] (Track& t) { t.armed = ! t.armed; });
    else if (n >= mcuSolo && n < mcuSolo + 8) toggleTrack (base + n - mcuSolo, "Solo", [] (Track& t) { t.solo = ! t.solo; });
    else if (n >= mcuMute && n < mcuMute + 8) toggleTrack (base + n - mcuMute, "Mute", [] (Track& t) { t.mute = ! t.mute; });
    else if (n >= mcuSelect && n < mcuSelect + 8)
    {
        const int t = base + n - mcuSelect;
        if (isPositiveAndBelow (t, (int) st.tracks.size())) { session.selectedTrack = t; session.sendChangeMessage(); lastActivity = "Pista " + String (t + 1) + " seleccionada"; }
    }
    else if (n == mcuBankLeft || n == mcuChanLeft)  { bank = jmax (0, bank.load() - 1); lastActivity = "Banco " + String (bank.load() + 1); ledState.fill (-1); }
    else if (n == mcuBankRight || n == mcuChanRight)
    {
        if ((bank.load() + 1) * 8 < (int) st.tracks.size()) bank = bank.load() + 1;
        lastActivity = "Banco " + String (bank.load() + 1);
        ledState.fill (-1);
    }
    else if (n == mcuPlay)    { if (onPlay) onPlay(); lastActivity = "PLAY"; }
    else if (n == mcuStop)    { if (onStop) onStop(); lastActivity = "STOP"; }
    else if (n == mcuRecord)  { if (onRecord) onRecord(); lastActivity = "REC"; }
    else if (n == mcuRewind)  { if (onRewind) onRewind(); lastActivity = "REW"; }
    else if (n == mcuForward) { if (onForward) onForward(); lastActivity = "FF"; }
    else if (n == mcuHome)    { if (onToStart) onToStart(); }
    else if (n == mcuEnd)     { if (onToEnd) onToEnd(); }
    else if (n == mcuCycle)   { if (onLoop) onLoop(); }
}

void ControlSurface::sendLed (int note, bool on)
{
    if (output != nullptr)
        output->sendMessageNow (MidiMessage::noteOn (1, note, (uint8) (on ? 127 : 0)));
}

void ControlSurface::timerCallback()
{
    if (output == nullptr) return;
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
                sendLed (notes[k], vals[k] != 0);
            }
    }
}
}
