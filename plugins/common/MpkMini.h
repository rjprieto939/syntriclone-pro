// Lo que manda un Akai MPK mini (mk2, mk3, Plus) con su programa de fabrica, para que todas las maquinas lo entiendan igual:
// pads A y B (canal 10, notas 36-51; en modo CC, CC 16-31; en PROG CHANGE, programas 0-15), perillas K1-K8 (CC 70-77), joystick, pedal y transporte (CC 115-119 o MMC).
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_events/juce_events.h>
#include <array>
#include <atomic>
#include <functional>

namespace xstudio
{
struct MpkMini
{
    enum Button { Rewind = 0, Forward, Stop, Play, Record };
    static int knob (const juce::MidiMessage& m) { return m.isController() && m.getControllerNumber() >= 70 && m.getControllerNumber() <= 77 ? m.getControllerNumber() - 70 : -1; }
    static int transport (const juce::MidiMessage& m)
    {
        if (m.isController() && m.getControllerNumber() >= 115 && m.getControllerNumber() <= 119) return m.getControllerNumber() - 115;
        if (m.isSysEx() && m.getSysExDataSize() >= 4) { const auto* d = m.getSysExData(); if (d[0] == 0x7f && d[2] == 6) switch (d[3]) { case 1: case 9: return Stop; case 2: case 3: return Play; case 4: return Forward; case 5: return Rewind; case 6: return Record; default: break; } }
        return -1;
    }
    static bool pressed (const juce::MidiMessage& m) { return ! m.isController() || m.getControllerValue() > 0; }
    // los pads en modo CC, como notas
    static bool padAsCc (const juce::MidiMessage& m, juce::MidiMessage& note)
    {
        if (! m.isController() || m.getChannel() != 10 || m.getControllerNumber() < 16 || m.getControllerNumber() > 31) return false; const int n = 36 + m.getControllerNumber() - 16, v = m.getControllerValue();
        note = v > 0 ? juce::MidiMessage::noteOn (10, n, (juce::uint8) v) : juce::MidiMessage::noteOff (10, n); note.setTimeStamp (m.getTimeStamp()); return true;
    }
    // los pads en modo CC, banco A (CC 16-23): lo que una MPK mini sin botones de transporte no tiene. 0-4 = transporte, 5 y 6 = banco anterior y siguiente, 7 = callar todo
    static int padFunction (const juce::MidiMessage& m) { return m.isController() && m.getChannel() == 10 && m.getControllerNumber() >= 16 && m.getControllerNumber() <= 23 ? m.getControllerNumber() - 16 : -1; }
    static const char* const* names() { static const char* const n[5] = { "<<", ">>", "STOP", "PLAY", "REC" }; return n; }
};
// Que CC manda cada perilla de ESTE controlador. De serie valen CC 70-77 (mk3, Plus) y CC 1-8 (mk2: se reconoce sola en cuanto se mueve una de la 2 a la 8); si tiene otros, se aprenden girandolas en orden.
// Tambien entiende las perillas sin fin en modo relativo (1 = un paso a la derecha, 127 = a la izquierda). Se guarda para todas las maquinas
class MpkMap
{
public:
    static MpkMap& get() { static MpkMap m; return m; }
    /** Hilo MIDI: deja la perilla como CC 70-77. Devuelve true si el mensaje se uso para aprender. */
    bool translate (juce::MidiMessage& m)
    {
        if (! m.isController()) return false; const int n = m.getControllerNumber(), v = m.getControllerValue(); if (n >= 115 || n == 64 || MpkMini::padFunction (m) >= 0) return false; const int code = n + 128 * m.getChannel();
        if (const int l = learning.load(); l >= 0) { for (int i = 0; i < l; ++i) if (knob[(size_t) i].load() == code) return true; knob[(size_t) l] = code; if (l == 7) { learning = -1; learned = true; save(); } else learning = l + 1; return true; }
        int k = -1; if (learned.load()) { for (int i = 0; i < 8; ++i) if (knob[(size_t) i].load() == code) k = i; } else if (n >= 70 && n <= 77) k = n - 70; else if (n <= 8 && n >= 1) { if (n != 1 && n != 7) low = true; if (low.load()) k = n - 1; }
        if (k < 0) return false; const auto i = (size_t) k; int out = v;
        if (v == 1 || v == 127) { if (++ends[i] > 3 && turning[i]) relative[i] = true; turning[i] = true; } else if (! (v < 6 || v > 121)) { ends[i] = 0; relative[i] = false; turning[i] = false; }
        if (relative[i]) out = place[i] = juce::jlimit (0, 127, place[i] + (v < 64 ? v : v - 128) * 2); else place[i] = v;
        auto r = juce::MidiMessage::controllerEvent (m.getChannel(), 70 + k, out); r.setTimeStamp (m.getTimeStamp()); m = r; return false;
    }
    void learn() { learned = false; for (auto& k : knob) k = -1; learning = 0; } void cancel() { learning = -1; load(); } void factory() { learning = -1; learned = false; low = false; file().deleteFile(); }
    int step() const { return learning.load(); } bool own() const { return learned.load(); } int code (int i) const { return learned.load() ? knob[(size_t) i].load() & 127 : low.load() ? i + 1 : 70 + i; }
private:
    MpkMap() { for (auto& k : knob) k = -1; load(); }
    static juce::File file() { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XStudio").getChildFile ("mpk-perillas.txt"); }
    void save() { juce::StringArray s; for (auto& k : knob) s.add (juce::String (k.load())); file().getParentDirectory().createDirectory(); file().replaceWithText (s.joinIntoString (",")); }
    void load() { const auto s = juce::StringArray::fromTokens (file().loadFileAsString(), ",", {}); learned = s.size() == 8; for (int i = 0; i < 8 && s.size() == 8; ++i) knob[(size_t) i] = s[i].getIntValue(); }
    std::array<std::atomic<int>, 8> knob; std::atomic<int> learning { -1 }; std::atomic<bool> learned { false }, low { false }; std::array<int, 8> ends {}, place {}; std::array<bool, 8> relative {}, turning {};
};
// Del hilo MIDI o de audio al de mensajes: perillas (solo la ultima posicion), botones y programas. nudge() convierte el giro en pasos, para lo que en la maquina es una rueda o unas flechas
class MpkInbox final : private juce::AsyncUpdater
{
public:
    std::function<void (int, float)> onKnob; std::function<void (int)> onTransport, onProgram, onBank;
    MpkInbox() { for (auto& k : knobs) k = -1; for (auto& b : buttons) b = 0; banks = 0; for (auto& l : last) l = -1; } ~MpkInbox() override { cancelPendingUpdate(); }
    // devuelve si el mensaje era para aqui
    bool take (const juce::MidiMessage& m, bool wantKnobs, bool wantPrograms)
    {
        if (const int f = MpkMini::padFunction (m); f >= 0) { if (m.getControllerValue() > 0) { if (f < 5) ++buttons[(size_t) f]; else if (f < 7) banks += f == 5 ? -1 : 1; triggerAsyncUpdate(); } return true; }
        if (const int t = MpkMini::transport (m); t >= 0) { if (MpkMini::pressed (m)) { ++buttons[(size_t) t]; triggerAsyncUpdate(); } return true; }
        if (const int k = MpkMini::knob (m); k >= 0 && wantKnobs) { knobs[(size_t) k] = m.getControllerValue(); triggerAsyncUpdate(); return true; }
        if (m.isProgramChange() && wantPrograms) { program = m.getProgramChangeNumber(); triggerAsyncUpdate(); return true; } return false;
    }
    int nudge (int k, float v, int range = 32) { const int now = juce::roundToInt (v * (float) range), was = last[(size_t) k]; last[(size_t) k] = now; return was < 0 ? 0 : now - was; }
    void flush() { handleUpdateNowIfNeeded(); }
private:
    std::array<std::atomic<int>, 8> knobs; std::array<std::atomic<int>, 5> buttons; std::array<int, 8> last; std::atomic<int> program { -1 }, banks { 0 };
    void handleAsyncUpdate() override
    {
        for (int i = 0; i < 8; ++i) if (const int v = knobs[(size_t) i].exchange (-1); v >= 0 && onKnob) onKnob (i, (float) v / 127.0f);
        for (int i = 0; i < 5; ++i) for (int n = juce::jmin (3, buttons[(size_t) i].exchange (0)); n > 0; --n) if (onTransport) onTransport (i); if (const int b = banks.exchange (0); b != 0 && onBank) onBank (b > 0 ? 1 : -1); if (const int p = program.exchange (-1); p >= 0 && onProgram) onProgram (p);
    }
};
}
