#include <set>
#include "RomProcessors.h"
#include "Tr707Rhythms.h"
#include "../../../KingstonStudio/src/plugin/Kits.h"
#include "../core/RiddimKit.h"
#include "plugin/RomWaves.h"
#include "plugin/RiddimPrograms.h"
using xstudio::MachineFiles; using Mpk = xstudio::MpkMini;

//============================================================================== MPK mini: lo que hace cada perilla (K1-K8), el transporte y PROG CHANGE en cada maquina
bool Dx100Processor::knob (int k, float v)      // volumen, DATA ENTRY, modulacion, soplido, portamento, doblar, pedal, voz
{
    switch (k) { case 0: volume = v; break; case 1: m.analog[3] = (uint8_t) juce::roundToInt (v * 255); break; case 2: m.analog[1] = (uint8_t) juce::roundToInt (v * 255); break; case 3: cc (2, v); break; case 4: cc (5, v); break; case 5: m.analog[0] = (uint8_t) juce::jlimit (0, 255, juce::roundToInt (v * 255)); break; case 6: cc (4, v); break; default: if (const int n = juce::roundToInt (v * 191); n != current) preset (n); } return true;
}
bool ProteusProcessor::knob (int k, float v)      // volumen, panorama, controles A-D, rueda, programa
{
    switch (k) { case 0: m.volume = v; break; case 1: cc (10, v); break; case 2: case 3: case 4: case 5: cc (k - 1, v); break; case 6: if (const int n = mpk.nudge (6, v, 64); n != 0) turn (n); break; default: if (const int n = juce::roundToInt (v * 191); n != preset()) preset (n); } return true;
}
bool U110Processor::knob (int k, float v)      // volumen, modulacion, panorama, expresion, cursor, valor, parte, patch
{
    using M = rom90::U110Machine; switch (k) { case 0: m.volume = v; break; case 1: cc (1, v); break; case 2: cc (10, v); break; case 3: cc (11, v); break; case 4: { const int n = mpk.nudge (4, v, 16); for (int i = juce::jmin (4, std::abs (n)); i > 0; --i) tap (n < 0 ? M::Left : M::Right, 0, 1 + (i - 1) * 180); break; } case 5: { const int n = mpk.nudge (5, v); for (int i = juce::jmin (4, std::abs (n)); i > 0; --i) tap (n < 0 ? M::Dec : M::Inc, 0, 1 + (i - 1) * 180); break; } case 6: if (mpk.nudge (6, v, 8) != 0) tap (M::Part, 0); break; default: if (const int n = juce::roundToInt (v * 63); n != patch()) patch (n); } return true;
}
bool Tr707Processor::button (int b) { using T2 = rom90::Tr707Machine; if (b == Mpk::Play) transport (! m.running()); else if (b == Mpk::Stop) transport (false); else if (b == Mpk::Record) mode (m.legend (6) ? Playing : TapWrite, true); else tap (b == Mpk::Rewind ? T2::GroupA : T2::GroupB); return true; }
bool Tr707Processor::programChange (int n) { pattern (n & 63); return true; }
bool Hr16Processor::knob (int k, float v)      // volumen, VALUE, cursor, y las paginas TEMPO, MIX, TUNE, VOICE y SWING con el mismo VALUE
{
    if (k == 0) { volume = v; return true; } if (k == 2) { nudge (3, 3, 4, mpk.nudge (2, v, 16)); return true; }
    static constexpr int page[8][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 7 }, { 3, 7 }, { 3, 6 }, { 3, 5 }, { 0, 2 } }; if (k >= 3 && k != lastPage) { lastPage = k; tap (page[k][0], page[k][1]); } if (k == 1) lastPage = -1; m.slider = juce::roundToInt (v * 255); return true;
}
bool Hr16Processor::button (int b)
{
    if (b == Mpk::Play) tap (3, 0); else if (b == Mpk::Stop) tap (3, 1); else if (b == Mpk::Record) { press (3, 2, true); tap (3, 0, 90); juce::Timer::callAfterDelay (260, [w = std::weak_ptr<bool> (alive), this] { if (! w.expired()) press (3, 2, false); }); } else tap (3, b == Mpk::Rewind ? 3 : 4); return true;
}
bool Hr16Processor::programChange (int n) { static constexpr int digit[10][2] = { { 2, 7 }, { 1, 3 }, { 1, 4 }, { 1, 5 }, { 1, 6 }, { 1, 7 }, { 2, 3 }, { 2, 4 }, { 2, 5 }, { 2, 6 } }; tap (0, 5); n = juce::jlimit (0, 99, n); tap (digit[n / 10][0], digit[n / 10][1], 220); tap (digit[n % 10][0], digit[n % 10][1], 440); return true; }
bool Mpc60Processor::knob (int k, float v)      // volumen, rueda, NOTE VARIATION, nivel de grabacion, contraste, cursor a los lados, cursor arriba y abajo, tempo
{
    switch (k)
    {
        case 0: volume = v; break; case 1: if (const int n = mpk.nudge (1, v, 64); n != 0) turn (n); break; case 2: slide (v); break; case 3: inputLevel = v; break; case 4: contrast = v; break; case 5: nudge (0x6a, 0, 0, mpk.nudge (5, v, 24), 0x6c); break; case 6: nudge (0x62, 0, 0, mpk.nudge (6, v, 16), 0x6b); break;
        default: wantedTempo = 60 + juce::roundToInt (v * 120); juce::Timer::callAfterDelay (400, [w = std::weak_ptr<bool> (alive), this, t = wantedTempo] { if (! w.expired() && t == wantedTempo) setTempo (t); });
    }
    return true;
}
bool Mpc60Processor::button (int b) { if (m.text (0).find ("Song Mode") != std::string::npos && (b == Mpk::Play || b == Mpk::Stop)) { const int k = b == Mpk::Stop || m.led (13) ? 0x76 : 0x78; press (k, true); press (k, false); return true; } if (b == Mpk::Rewind || b == Mpk::Forward) tap (b == Mpk::Rewind ? 0x6f : 0x73, 0); else prepareTrack (b == Mpk::Stop ? xstudio::TrackSetter::Stop : b == Mpk::Play ? (m.led (13) ? xstudio::TrackSetter::Stop : xstudio::TrackSetter::Play) : xstudio::TrackSetter::Overdub); return true; }
bool Mpc60Processor::programChange (int n) { if ((n & 1) != (m.led (10) ? 1 : 0)) tap (0x5c, 0); return true; }      // PROG CHANGE: banco 1 o 2
bool M1Processor::knob (int k, float v)      // volumen, VALUE, joystick arriba, joystick abajo (filtro), presion, pagina, UP/DOWN, programa
{
    switch (k) { case 0: m.volume = v; break; case 1: slide (v); break; case 2: modulation (v); break; case 3: cc (2, v); break; case 4: { const juce::ScopedLock l (lock); if (ok.load()) midiIn (juce::MidiMessage::channelPressureChange (1, juce::roundToInt (v * 127)), 0); break; } case 5: nudge (6, 4, 5, mpk.nudge (5, v, 16)); break; case 6: nudge (2, 1, 0, mpk.nudge (6, v)); break; default: if (const int n = shown / 100 * 100 + juce::roundToInt (v * 99); n != shown) program (n); } return true;
}
bool M1Processor::button (int b) { if (b == Mpk::Rewind) tap (3, 4); else if (b == Mpk::Forward) tap (6, 5); else sequencer (b == Mpk::Stop ? M1Sequencer::Stop : b == Mpk::Play ? (playing.load() ? M1Sequencer::Stop : M1Sequencer::Play) : M1Sequencer::Record); return true; }


//============================================================================== DX100
Dx100Processor::Dx100Processor() : RomProcessor ("DX100") { load ({}); }
Dx100Processor::~Dx100Processor() { saveMemory(); }
void Dx100Processor::load (const juce::File& f)
{
    std::vector<uint8_t> os; if (! MachineFiles::rom (0xc3ed7c86, { "dx100", "dx 100", "dx27" }, os, f)) { text = "Falta el sistema del DX100 (v1.1, 32 KB): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    const juce::ScopedLock l (lock); m.loadRom (os); juce::MemoryBlock mb; if (memoryFile().loadFileAsData (mb) && mb.getSize() == m.nvram.size()) std::memcpy (m.nvram.data(), mb.getData(), mb.getSize()); else m.factoryMemory(); reset(); text = "Sistema original 1.1, 192 voces de fabrica"; ok = true;
}
void Dx100Processor::saveMemory() { if (! ok.load()) return; const juce::ScopedLock l (lock); m.giveBack(); memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (m.nvram.data(), m.nvram.size()); }
void Dx100Processor::tick (float* c)
{
    m.tick (c); const float v = volume.load() * 2.4f; c[0] *= v; c[1] *= v; const double was = ready; ready += 1 / rom90::Dx100Machine::kRate;
    // tras el saludo de la pantalla se entra solo en modo PLAY, con la primera voz
    if (was < 5.6 && ready >= 5.6) m.key (0, 5, true); if (was < 5.7 && ready >= 5.7) m.key (0, 5, false); if (was < 5.8 && ready >= 5.8) { for (uint8_t b : waiting) m.cpu.serialIn (b); waiting.clear(); if (slot < 0) for (uint8_t b : { 0xc0, 1, 0xc0, 0 }) m.cpu.serialIn (b); /* pedir la que ya esta puesta no la carga */ }
    if (slot >= 0 && ready > 5.9 && --slotAt <= 0) { if (slotAt == 0) m.lend (slot); if (slotAt < -28000) { m.giveBack(); slot = -1; } }
}
void Dx100Processor::preset (int v) { if (v < 0 || v > 191) return; current = v; press (0, 5, true); juce::Timer::callAfterDelay (80, [w = std::weak_ptr<bool> (alive), this, v] { if (w.expired()) return; press (0, 5, false); const juce::ScopedLock l (lock); m.giveBack(); slot = v; slotAt = 3000; }); }
void Dx100Processor::midiIn (const juce::MidiMessage& e, int at)
{
    if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.getRawDataSize() < 1 || e.getRawData()[0] >= 0xf8) return;
    if (ready < 5.8) { if (e.isProgramChange()) for (int i = 0; i < e.getRawDataSize(); ++i) waiting.push_back (e.getRawData()[i]); return; }
    // el DX100 tiene 8 voces de verdad: si llegan muchas notas juntas se reparten como en la original
    for (int i = 0; i < e.getRawDataSize(); ++i) m.cpu.serialIn (i == 0 && e.getChannel() > 0 ? (uint8_t) (e.getRawData()[0] & 0xf0) : e.getRawData()[i]);
}
void Dx100Processor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("DX100"); { const juce::ScopedLock l (lock); if (ok.load()) t.setProperty ("ram", juce::Base64::toBase64 (m.nvram.data(), m.nvram.size()), nullptr); } t.setProperty ("voz", current, nullptr); t.setProperty ("volumen", volume.load(), nullptr); t.setProperty ("rueda", (int) m.analog[1], nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void Dx100Processor::setStateInformation (const void* d, int n) { const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("DX100")) return; juce::MemoryOutputStream o; if (juce::Base64::convertFromBase64 (o, t["ram"].toString()) && o.getDataSize() == m.nvram.size()) { const juce::ScopedLock l (lock); std::memcpy (m.nvram.data(), o.getData(), o.getDataSize()); reset(); } volume = (float) t.getProperty ("volumen", 0.8); m.analog[1] = (uint8_t) (int) t["rueda"]; slot = -1; preset ((int) t["voz"]); }

//============================================================================== TR-707
Tr707Processor::Tr707Processor() : RomProcessor ("TR-707") { load ({}); }
Tr707Processor::~Tr707Processor() { saveMemory(); }
void Tr707Processor::load (const juce::File& f)
{
    const juce::StringArray h { "707" }; std::vector<uint8_t> o, a, b, c, r; if (! (MachineFiles::rom (0x3517ea00, h, o, f) && MachineFiles::rom (0xa196489b, h, a, f) && MachineFiles::rom (0xb05302e5, h, b, f) && MachineFiles::rom (0xb0bea07f, h, c, f) && MachineFiles::rom (0x9411943a, h, r, f))) { text = "Faltan las ROM de la TR-707 (sistema IC13 y sonidos IC19, IC22, IC34, IC35): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    const juce::ScopedLock l (lock); juce::MemoryBlock mb; if (memoryFile().loadFileAsData (mb) && mb.getSize() == m.nvram.size() + m.cartridge.size()) { std::memcpy (m.nvram.data(), mb.getData(), m.nvram.size()); std::memcpy (m.cartridge.data(), static_cast<const char*> (mb.getData()) + m.nvram.size(), m.cartridge.size()); }
    if (tag.isNotEmpty()) demoPatterns (false);      // dentro de la Kingston no: sonarian encima del riddim
    m.loadRoms (o, a, b, c, r); m.setBpm (100); text = "Sistema original, 16 sonidos de fabrica y cartucho M-64C"; ok = true;
}
void Tr707Processor::saveMemory() { if (! ok.load()) return; juce::MemoryBlock b; { const juce::ScopedLock l (lock); b.append (m.nvram.data(), m.nvram.size()); b.append (m.cartridge.data(), m.cartridge.size()); } memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (b.getData(), b.getSize()); }
namespace { struct Note { int note, voice; bool second; int key; }; using T = rom90::Tr707Machine;
// notas GM -> sonido y, para grabar en vivo (TAP WRITE), su tecla
constexpr Note kNotes[] = { { 36, T::Bass, false, 0 }, { 35, T::Bass, true, 1 }, { 38, T::Snare, false, 2 }, { 40, T::Snare, true, 3 }, { 41, T::LowTom, false, 4 }, { 43, T::LowTom, false, 4 }, { 45, T::MidTom, false, 5 }, { 47, T::MidTom, false, 5 }, { 48, T::HiTom, false, 6 }, { 50, T::HiTom, false, 6 }, { 37, T::Rim, false, 7 }, { 56, T::Rim, true, 8 }, { 39, T::Clap, false, 9 }, { 54, T::Clap, true, 10 }, { 42, T::Hat, true, 11 }, { 44, T::Hat, true, 12 }, { 46, T::Hat, false, 13 }, { 49, T::Crash, false, 14 }, { 57, T::Crash, false, 14 }, { 51, T::Ride, false, 15 }, { 53, T::Ride, false, 15 }, { 59, T::Ride, false, 15 } }; constexpr int kOut[T::Voices] = { 36, 38, 41, 45, 48, 37, 39, 42, 49, 51 }; }
juce::String Tr707Processor::soundOf (int note) const
{
    int key = note % 16; for (auto& n : kNotes) if (n.note == note) key = n.key; for (auto& s : tr707::kSounds) if (s.key == key) return s.name; return {};
}
void Tr707Processor::midiIn (const juce::MidiMessage& e, int)
{
    if (e.isMidiStart()) { m.hostStart(); return; } if (e.isMidiStop()) { m.hostStop(); return; } if (e.isMidiClock()) { m.hostClock(); return; }
    // las notas que no son de bateria GM tambien tocan: las 16 teclas, por orden
    int number = e.isNoteOnOrOff() ? e.getNoteNumber() : -1; if (number >= 0 && std::none_of (std::begin (kNotes), std::end (kNotes), [number] (const Note& n) { return n.note == number; })) for (auto& n : kNotes) if (n.key == number % 16) { number = n.note; break; }
    if (e.isNoteOnOrOff()) { const Note* hit = nullptr; for (auto& n : kNotes) if (n.note == number) { hit = &n; break; } if (hit != nullptr) { if (e.isNoteOn()) marks.on (0, hit->key, e.getNoteNumber()); else marks.off (e.getNoteNumber());
        // en EDIT, tocar un pad o una tecla elige ese instrumento para escribirlo
        if (m.legend (StepWrite)) { if (e.isNoteOn()) { m.hit (hit->voice, hit->second, e.getFloatVelocity()); if (picking.load() < 0) { picking = hit->key; pickAt = 26000; m.key (T::InstSelect, true); } } return; } } }
    const bool writing = m.legend (6) && m.running(); if (e.isNoteOnOrOff()) for (auto& n : kNotes) if (n.note == number) { if (writing) m.key (n.key, e.isNoteOn()); else if (e.isNoteOn()) m.hit (n.voice, n.second, e.getFloatVelocity()); else m.key (n.key, false); break; }
    if (e.isController()) { const int c = e.getControllerNumber(); const float v = (float) e.getControllerValue() / 127; if (c >= 70 && c <= 77) m.level[(size_t) (c - 70)] = v; else if (c == 7) m.volume = v; }
}
void Tr707Processor::after (int at) { if (const auto h = m.newHits) { m.newHits = 0; heard |= (uint32_t) h; for (int i = 0; i < T::Voices; ++i) if (h >> i & 1) recorder.note (kOut[i], 100, at); } }
void Tr707Processor::advance (int want, int tries, std::function<void()> then)
{
    if (m.legend (want) && ! (want == Playing && (m.legend (StepWrite) || m.legend (TapWrite)))) { if (then) then(); return; } if (tries <= 0) return;
    if (m.running()) tap (T::Stop); else if (want == Playing) tap (T::Pattern); else { press (T::Shift, true); tap (T::Pattern, 60); juce::Timer::callAfterDelay (230, [this, w = std::weak_ptr<bool> (here)] { if (! w.expired()) press (T::Shift, false); }); }
    juce::Timer::callAfterDelay (380, [this, w = std::weak_ptr<bool> (here), want, tries, then] { if (! w.expired()) advance (want, tries - 1, then); });
}
void Tr707Processor::mode (int want, bool runAfter, std::function<void()> then) { advance (want, 8, [this, runAfter, then] { if (then) then(); if (runAfter) juce::Timer::callAfterDelay (then ? 300 : 60, [this, w = std::weak_ptr<bool> (here)] { if (! w.expired() && ! m.running()) tap (T::Start); }); }); }
void Tr707Processor::scale()
{
    if (m.legend (StepWrite) || m.legend (TapWrite)) { tap (T::Scale); return; } const bool was = m.running();
    mode (StepWrite, false, [this, was] { tap (T::Scale); juce::Timer::callAfterDelay (300, [this, was, w = std::weak_ptr<bool> (here)] { if (! w.expired()) mode (Playing, was); }); });
}
void Tr707Processor::step (int i, bool down)      // tocando un patron, la tecla ademas suena
{
    if (down && ! m.legend (StepWrite) && ! m.legend (TapWrite)) for (auto& n : kNotes) if (n.key == i) { const juce::ScopedLock l (lock); m.hit (n.voice, n.second, 0.85f); break; } press (i, down);
}
// los 64 ritmos de muestra: cada grupo de la memoria interna que este sin usar, y el cartucho entero si esta en blanco. all: los pone aunque haya algo
void Tr707Processor::demoPatterns (bool all) { for (int g = 0; g < 4; ++g) factory (0, g, all); for (int g = 0; g < 4; ++g) factory (1, g, false); }
void Tr707Processor::factory (int b, int g, bool force)
{
    { const juce::ScopedLock l (lock); const auto* q = bankMemory (b); int used = 0; for (int p = g * 16; p < g * 16 + 16; ++p) for (int i = 0; i < 16; ++i) for (int k = 0; k < 16; ++k) { const auto c = tr707::cell (p, i, k); used += (q[c.at] & c.bit) != 0; } if (! force && used > 0) return; }
    for (int p = 0; p < 16; ++p) rhythm (g * 16 + p, g * 16 + p, b);
}
void Tr707Processor::rhythm (int which, int p, int b)
{
    const auto& r = tr707::kRhythms[(size_t) (which & 63)]; const juce::ScopedLock l (lock); auto* q = bankMemory (b); for (int i = 0; i < 16; ++i) for (int k = 0; k < 16; ++k) { const auto c = tr707::cell (p, i, k); q[c.at] &= (uint8_t) ~c.bit; }
    for (const char* c = r.steps; *c != 0;) { if (*c == ' ') { ++c; continue; } int v = 0; for (int i = 1; i < 5; ++i) v = v * 16 + juce::CharacterFunctions::getHexDigitValue ((juce::juce_wchar) c[i]); for (int k = 0; k < 16; ++k) if (tr707::kSounds[k].letter == *c) for (int i = 0; i < 16; ++i) if (v >> (15 - i) & 1) { const auto z = tr707::cell (p, i, k); q[z.at] |= z.bit; } c += 5; }
    q[0xe40 + (size_t) p] = juce::String (r.name).contains ("12 pasos") ? 0x1b : 0x0f;
}
// elegir patron: la maquina solo lo admite tocando patrones; si se estaba escribiendo, sale, cambia y vuelve
void Tr707Processor::pattern (int n)
{
    n &= 63; auto go = [this, n] { if (n / 16 != patternNow() / 16) tap (T::GroupA + n / 16); tap (n % 16, n / 16 != patternNow() / 16 ? 240 : 1); };
    if (! writing()) { if (! m.legend (Playing)) mode (Playing, m.running(), go); else go(); return; } const int back = m.legend (TapWrite) ? TapWrite : StepWrite; const bool run = m.running();
    mode (Playing, false, [this, go, back, run, w = std::weak_ptr<bool> (here)] { go(); juce::Timer::callAfterDelay (700, [this, w, back, run] { if (! w.expired()) mode (back, run); }); });
}
// BANCO: con la maquina parada y en TRACK, SHIFT + CARTRIDGE (ENTER) pasa al siguiente; aqui se mantiene SHIFT hasta llegar
void Tr707Processor::bank (int b, std::function<void()> then)
{
    const bool run = m.running(); if (b == bankNow()) { if (then) then(); return; } int at = 1; if (run) { tap (T::Stop); at = 350; } tap (T::Track, at); at += 420; const std::weak_ptr<bool> w (here);
    juce::Timer::callAfterDelay (at, [this, w] { if (! w.expired()) press (T::Shift, true); }); at += 90; for (int i = (b - bankNow() + 3) % 3; i > 0; --i) { tap (T::Enter, at); at += 330; }
    juce::Timer::callAfterDelay (at, [this, w, run, then] { if (w.expired()) return; press (T::Shift, false); tap (T::Pattern, 120); juce::Timer::callAfterDelay (520, [this, w, run, then] { if (w.expired()) return; if (then) then(); if (run && ! m.running()) tap (T::Start, 60); }); });
}
void Tr707Processor::pick (int k) { if (k < 0) return; for (auto& n : kNotes) if (n.key == k) { const juce::ScopedLock l (lock); m.hit (n.voice, n.second, 0.85f); if (m.legend (StepWrite) && picking.load() < 0) { picking = k; pickAt = 26000; m.key (T::InstSelect, true); } break; } }
juce::String Tr707Processor::copyBank (int from, int to)
{
    static const char* const n[3] = { "la memoria interna", "el cartucho, banco 2", "el cartucho, banco 3" }; if (m.running()) return "Para la maquina antes de copiar"; { const juce::ScopedLock l (lock); std::memcpy (bankMemory (to), bankMemory (from), 0xf00); } saveMemory(); return juce::String ("Copiado: de ") + n[from] + (to == 0 ? " a " : " al ") + juce::String (n[to]).replace ("el ", "");
}
juce::String Tr707Processor::openCartridge (const juce::File& f)
{
    juce::MemoryBlock b; if (! f.loadFileAsData (b) || (b.getSize() != 0x2000 && b.getSize() != 0x1000)) return "Ese archivo no es un cartucho M-64C (tienen 8192 bytes, o 4096 si es medio)"; { const juce::ScopedLock l (lock); std::memcpy (m.cartridge.data() + (b.getSize() == 0x1000 ? 0x1000 : 0), b.getData(), b.getSize()); } saveMemory(); return "Cartucho puesto: " + f.getFileNameWithoutExtension();
}
bool Tr707Processor::saveCartridge (const juce::File& f) { const juce::ScopedLock l (lock); return f.replaceWithData (m.cartridge.data(), m.cartridge.size()); }
//--- juegos de mandos: afinacion, caida y sala de cada instrumento
juce::StringArray Tr707Processor::kits() { return { "Original", "Pop de los 80", "Dancehall", "Hip hop", "Electro", "House", "Lo-fi", "Seco y corto", "Sala grande" }; }
void Tr707Processor::kit (int i)
{
    if (panel == 0) setPanel (1); kitNow = i; for (int v = 0; v < T::Voices; ++v) { const auto k = (size_t) v; m.tune[k] = m.decay[k] = 0.5f; m.fx[k] = 0; } m.attack = 0; m.snappySd = 0; m.snappyHh = 0;
    auto all = [this] (float t, float d, float f) { for (size_t k = 0; k < T::Voices; ++k) { m.tune[k] = t; m.decay[k] = d; m.fx[k] = f; } };
    switch (i)
    {
        case 1: m.fx[T::Snare] = 0.45f; m.fx[T::Clap] = 0.4f; m.fx[T::LowTom] = m.fx[T::MidTom] = m.fx[T::HiTom] = 0.3f; m.snappySd = 0.35f; m.attack = 0.2f; break; case 2: m.tune[T::Bass] = 0.36f; m.decay[T::Bass] = 0.7f; m.attack = 0.35f; m.tune[T::Snare] = 0.6f; m.fx[T::Rim] = 0.3f; m.decay[T::Hat] = 0.35f; break;
        case 3: all (0.38f, 0.55f, 0.06f); m.attack = 0.4f; m.decay[T::Hat] = 0.4f; break; case 4: m.tune[T::Bass] = 0.4f; m.decay[T::Bass] = 0.85f; m.tune[T::Rim] = 0.62f; m.fx[T::Clap] = 0.35f; m.snappyHh = 0.4f; break; case 5: m.attack = 0.55f; m.decay[T::Bass] = 0.62f; m.snappyHh = 0.35f; m.fx[T::Clap] = 0.25f; break;
        case 6: all (0.28f, 0.45f, 0.1f); break; case 7: all (0.5f, 0.2f, 0); m.attack = 0.3f; break; case 8: all (0.48f, 0.65f, 0.5f); m.fx[T::Bass] = 0.15f; break; default: break;
    }
}
// PANEL: 0 ORG (solo la original, los mandos anadidos no actuan), 1 los mandos, 2 el secuenciador
void Tr707Processor::setPanel (int p)
{
    p = juce::jlimit (0, 2, p); if (p == panel) return; size_t n = 0; auto each = [&] (auto f) { n = 0; for (auto* a : { &m.tune, &m.decay, &m.fx }) for (size_t i = 0; i < T::Voices; ++i) f ((*a)[i], a == &m.fx ? 0.0f : 0.5f, kept[n++]); for (auto* a : { &m.attack, &m.snappySd, &m.snappyHh, &m.shuffle }) f (*a, 0.0f, kept[n++]); };
    if (p == 0) each ([] (std::atomic<float>& a, float home, float& k) { k = a.load(); a = home; }); else if (panel == 0) each ([] (std::atomic<float>& a, float, float& k) { a = k; }); panel = p;
}
void Tr707Processor::transport (bool play) { if (play != m.running()) tap (play ? T::Start : T::Stop); }
void Tr707Processor::getStateInformation (juce::MemoryBlock& d)
{
    juce::ValueTree t ("TR707"); { const juce::ScopedLock l (lock); if (ok.load()) { t.setProperty ("ram", juce::Base64::toBase64 (m.nvram.data(), m.nvram.size()), nullptr); t.setProperty ("cartucho", juce::Base64::toBase64 (m.cartridge.data(), m.cartridge.size()), nullptr); } }
    for (int i = 0; i < T::Voices; ++i) { const auto n = juce::String (i); const auto k = (size_t) i; t.setProperty ("l" + n, m.level[k].load(), nullptr); t.setProperty ("t" + n, m.tune[k].load(), nullptr); t.setProperty ("d" + n, m.decay[k].load(), nullptr); t.setProperty ("f" + n, m.fx[k].load(), nullptr); }
    for (auto [n, p] : { std::pair { "volumen", &m.volume }, { "acento", &m.accent }, { "tempo", &m.tempo }, { "shuffle", &m.shuffle }, { "ataque", &m.attack }, { "sd", &m.snappySd }, { "hh", &m.snappyHh } }) t.setProperty (n, p->load(), nullptr); t.setProperty ("sigue", m.followsHost(), nullptr); t.setProperty ("kit", kitNow, nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o);
}
void Tr707Processor::setStateInformation (const void* d, int n)
{
    const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("TR707")) return; auto put = [&] (const juce::String& k, std::atomic<float>& v) { if (t.hasProperty (k)) v = (float) t[k]; };
    { const juce::ScopedLock l (lock); juce::MemoryOutputStream a, b; if (juce::Base64::convertFromBase64 (a, t["ram"].toString()) && a.getDataSize() == m.nvram.size()) std::memcpy (m.nvram.data(), a.getData(), a.getDataSize()); if (juce::Base64::convertFromBase64 (b, t["cartucho"].toString()) && b.getDataSize() == m.cartridge.size()) std::memcpy (m.cartridge.data(), b.getData(), b.getDataSize()); if (ok.load()) m.reset(); }
    for (int i = 0; i < T::Voices; ++i) { const auto k = juce::String (i); const auto j = (size_t) i; put ("l" + k, m.level[j]); put ("t" + k, m.tune[j]); put ("d" + k, m.decay[j]); put ("f" + k, m.fx[j]); }
    for (auto [k, p] : { std::pair { "volumen", &m.volume }, { "acento", &m.accent }, { "tempo", &m.tempo }, { "shuffle", &m.shuffle }, { "ataque", &m.attack }, { "sd", &m.snappySd }, { "hh", &m.snappyHh } }) put (k, *p); if (t.hasProperty ("sigue")) m.follow ((bool) t["sigue"]);
}

//============================================================================== HR-16
Hr16Processor::Hr16Processor() : RomProcessor ("HR-16") { load ({}); }
Hr16Processor::~Hr16Processor() { saveMemory(); }
void Hr16Processor::load (const juce::File& f)
{
    const juce::StringArray h { "hr16", "hr-16", "alesis" }; std::vector<uint8_t> o, a, b; const uint32_t c[2][3] = { { 0xa9bdbf20, 0xd6e8ab25, 0x505debac }, { 0x19cf0fce, 0x319746db, 0x11ca930e } }; const auto& k = c[modelB ? 1 : 0];
    if (! (MachineFiles::rom (k[0], h, o, f) && MachineFiles::rom (k[1], h, a, f) && MachineFiles::rom (k[2], h, b, f))) { text = juce::String ("Faltan las ROM de la HR-16") + (modelB ? "B" : "") + " (sistema y sonidos U15 y U16): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    const juce::ScopedLock l (lock); m.nvram.fill (0); juce::MemoryBlock mb; if (memory().loadFileAsData (mb) && mb.getSize() == m.nvram.size()) std::memcpy (m.nvram.data(), mb.getData(), mb.getSize()); m.loadRoms (o, a, b); text = modelB ? "HR-16B, sistema 2.00 y sus sonidos originales" : "HR-16, sistema 1.09 y sus 49 sonidos originales"; ok = true;
}
void Hr16Processor::saveMemory() { if (! ok.load()) return; const juce::ScopedLock l (lock); memory().getParentDirectory().createDirectory(); memory().replaceWithData (m.nvram.data(), m.nvram.size()); }
void Hr16Processor::key (const Ev& e) { if (e.row >= 100) { const int i = e.row - 100; if (e.down) m.strike ((float) e.bit / 100); m.key (i < 8 ? 4 : 5, i & 7, e.down); } else m.key (e.row, e.bit, e.down); }
int Hr16Processor::padOf (int note)      // pads: toms 1-4, ride, crash, perc 1-2 / bombo, caja, charles cerrado, medio y abierto, palmas, perc 3-4. Las notas de fuera de la bateria tambien tocan, por orden
{
    static constexpr int8_t gm[][2] = { { 35, 8 }, { 36, 8 }, { 37, 6 }, { 38, 9 }, { 39, 13 }, { 40, 9 }, { 41, 2 }, { 42, 10 }, { 43, 3 }, { 44, 11 }, { 45, 1 }, { 46, 12 }, { 47, 1 }, { 48, 0 }, { 49, 5 }, { 50, 0 }, { 51, 4 }, { 52, 5 }, { 53, 4 }, { 54, 7 }, { 56, 14 }, { 57, 5 }, { 59, 4 }, { 62, 7 }, { 63, 3 }, { 65, 6 }, { 67, 14 }, { 68, 15 }, { 70, 15 }, { 76, 14 }, { 77, 15 } };
    for (auto& g : gm) if (g[0] == note) return g[1]; static constexpr int order[16] = { 8, 6, 9, 13, 10, 11, 12, 3, 2, 1, 0, 5, 4, 7, 14, 15 }; return order[note & 15];
}
void Hr16Processor::midiIn (const juce::MidiMessage& e, int)
{
    if (e.getRawDataSize() < 1) return; if (e.isController()) { if (e.getControllerNumber() == 7) volume = (float) e.getControllerValue() / 127; else if (e.getControllerNumber() == 70) m.slider = e.getControllerValue() * 2; return; }
    uint8_t d[3] = { e.getRawData()[0], e.getRawDataSize() > 1 ? e.getRawData()[1] : (uint8_t) 0, e.getRawDataSize() > 2 ? e.getRawData()[2] : (uint8_t) 0 };
    if (e.isNoteOnOrOff())
    {
        // las notas GM que no trae de fabrica van a su pad equivalente
        const int pad = padOf (d[1]), was = d[1]; static constexpr uint8_t own[16] = { 48, 45, 41, 63, 51, 49, 65, 62, 35, 38, 42, 44, 46, 39, 67, 68 }; d[1] = own[pad]; if (e.isNoteOn()) marks.on (0, pad, was); else marks.off (was); if (! e.isNoteOn()) { d[0] = (uint8_t) (0x90 | (d[0] & 15)); d[2] = 0; }
    }
    if (d[0] < 0xf0) d[0] = (uint8_t) ((d[0] & 0xf0) | m.nvram[0x2c8]); for (int i = 0; i < juce::jmin (3, e.getRawDataSize()); ++i) m.cpu.serialIn (d[i]);
}
void Hr16Processor::after (int at) { if (const auto h = m.newHits) { static constexpr int n[16] = { 36, 38, 42, 39, 67, 68, 48, 45, 41, 43, 51, 49, 65, 65, 62, 62 }; m.newHits = 0; for (int i = 0; i < 16; ++i) if (h >> i & 1) recorder.note (n[i], 100, at); } }
void Hr16Processor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("HR16"); { const juce::ScopedLock l (lock); if (ok.load()) t.setProperty ("ram", juce::Base64::toBase64 (m.nvram.data(), m.nvram.size()), nullptr); } t.setProperty ("b", modelB, nullptr); t.setProperty ("volumen", volume.load(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void Hr16Processor::setStateInformation (const void* d, int n) { const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("HR16")) return; setModel ((bool) t["b"]); juce::MemoryOutputStream o; if (juce::Base64::convertFromBase64 (o, t["ram"].toString()) && o.getDataSize() == m.nvram.size()) { const juce::ScopedLock l (lock); std::memcpy (m.nvram.data(), o.getData(), o.getDataSize()); if (ok.load()) m.reset(); } volume = (float) t.getProperty ("volumen", 0.8); }

//============================================================================== PLANET PHATT
PhattProcessor::PhattProcessor() : RomProcessor ("PLANET PHATT", BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true).withOutput ("Sub 1", juce::AudioChannelSet::stereo(), false).withOutput ("Sub 2", juce::AudioChannelSet::stereo(), false)) { load ({}); }
PhattProcessor::~PhattProcessor() { saveMemory(); }
bool PhattProcessor::knob (int k, float v)      // volumen, rueda DATA, controles A-D, panorama, preset
{
    switch (k) { case 0: m.volume = v; break; case 1: if (const int n = mpk.nudge (1, v, 64); n != 0) turn (n); break; case 2: case 3: case 4: case 5: cc (k - 1, v); break; case 6: cc (10, v); break; default: if (const int n = juce::roundToInt (v * 639); n != preset()) preset (n); } return true;
}
bool PhattProcessor::button (int b)      // el transporte lleva el modo BEATS
{
    using M = rom90::PhattMachine; if (b == Mpk::Rewind || b == Mpk::Forward) { if (m.beats()) turn (b == Mpk::Rewind ? -1 : 1); else preset (juce::jlimit (0, M::kPresets - 1, preset() + (b == Mpk::Rewind ? -1 : 1))); return true; } if (b == Mpk::Record) return true;
    const bool want = b == Mpk::Play && ! m.playing(); if (want == m.playing()) return true; int wait = 1; if (! m.beats()) { beats(); wait = 700; } RomProcessor::tap (M::Enter, 0, wait); return true;
}
// MASTER y EDIT a la vez (la segunda un instante despues, como con los dedos)
void PhattProcessor::beats() { using M = rom90::PhattMachine; press (M::Master, true); auto later = [this] (int ms, int k, bool on) { juce::Timer::callAfterDelay (ms, [w = std::weak_ptr<bool> (alive), this, k, on] { if (! w.expired()) press (k, on); }); }; later (40, M::Edit, true); later (260, M::Master, false); later (260, M::Edit, false); }
void PhattProcessor::load (const juce::File& f)
{
    const juce::StringArray h { "phatt" }; std::vector<uint8_t> a, b, w; if (! (MachineFiles::rom (0x4db960c2, h, a, f) && MachineFiles::rom (0x0b2deb2b, h, b, f))) { text = "Falta el sistema de la Planet Phatt (1.01, dos ROM de 256 KB): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    const bool sounds = MachineFiles::rom (0xbf9342bf, h, w, f); const juce::ScopedLock l (lock); m.loadSystem (a, b); if (sounds) m.loadWaves (w); juce::MemoryBlock mb; if (memoryFile().loadFileAsData (mb) && mb.getSize() == m.ram.size()) { std::memcpy (m.ram.data(), mb.getData(), mb.getSize()); m.reset(); m.boot(); } else m.factoryMemory(); ok = true;
    text = sounds ? "Sistema original 1.01, sus 640 presets y sus sonidos" : "Sistema 1.01 en marcha, pero faltan sus sonidos (8 MB)";
}
void PhattProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
{
    // cada salida a su bus; sin pistas para las SUB, todo por MAIN
    std::array<float*, 6> to {}; for (int bus = 0; bus < juce::jmin (3, getBusCount (false)); ++bus) if (auto* q = getBus (false, bus); q != nullptr && q->isEnabled()) for (int c = 0; c < 2; ++c) if (const int ch = getChannelIndexInProcessBlockBuffer (false, bus, juce::jmin (c, q->getNumberOfChannels() - 1)); ch < b.getNumChannels()) to[(size_t) (bus * 2 + c)] = b.getWritePointer (ch);
    if (to[0] == nullptr || to[1] == nullptr) { b.clear(); midi.clear(); return; }
    render (b, midi, six, [&to] (float* o, int i, juce::AudioBuffer<float>&) { for (size_t k = 0; k < 6; ++k) (to[k] != nullptr ? to[k] : to[k & 1])[i] += o[k]; });
}
void PhattProcessor::saveMemory() { if (! ok.load()) return; std::array<uint8_t, 0x10000> r; { const juce::ScopedLock l (lock); r = m.ram; } memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (r.data(), r.size()); }
void PhattProcessor::factory() { const juce::ScopedLock l (lock); if (ok.load()) m.factoryMemory(); }
void PhattProcessor::preset (int n) { shown = juce::jlimit (0, rom90::PhattMachine::kPresets - 1, n); RomProcessor::press (101, shown, true); }
void PhattProcessor::send (const std::vector<uint8_t>& s) { const juce::ScopedLock l (lock); for (auto x : s) m.midi (x); }
void PhattProcessor::midiIn (const juce::MidiMessage& e, int at) { if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.getRawDataSize() < 1 || e.isActiveSense()) return; for (int i = 0; i < e.getRawDataSize(); ++i) m.midi (e.getRawData()[i]); }
// lo que manda la maquina: notas y reloj de BEATS al MIDI OUT; los volcados, a un archivo
void PhattProcessor::midiOut (juce::MidiBuffer& out, int n)
{
    if (m.sent.empty()) return; for (uint8_t b : m.sent) { outBytes.push (b, out, juce::jmax (0, n - 1)); if (b == 0xf0) dump.reset(); if (b < 0xf8 && (b == 0xf0 || dump.getSize() > 0)) dump.append (&b, 1); if (b == 0xf7 && dump.getSize() > 2) { dumps.append (dump.getData(), dump.getSize()); dump.reset(); triggerAsyncUpdate(); } } m.sent.clear();
}
void PhattProcessor::handleAsyncUpdate()      // los de un mismo envio llegan seguidos: se guardan juntos al terminar
{
    const int mine = ++dumpTurn; juce::Timer::callAfterDelay (1500, [w = std::weak_ptr<bool> (alive), this, mine] { if (w.expired() || mine != dumpTurn) return; juce::MemoryBlock d; { const juce::ScopedLock l (lock); d = dumps; dumps.reset(); } if (d.getSize() > 0 && onDump) onDump (d); });
}
void PhattProcessor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("PHATT"); std::array<uint8_t, 0x10000> r {}; { const juce::ScopedLock l (lock); r = m.ram; } if (ok.load()) t.setProperty ("ram", juce::Base64::toBase64 (r.data(), r.size()), nullptr); t.setProperty ("preset", preset(), nullptr); t.setProperty ("volumen", m.volume.load(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void PhattProcessor::setStateInformation (const void* d, int n) { const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("PHATT")) return; juce::MemoryOutputStream o; if (juce::Base64::convertFromBase64 (o, t["ram"].toString()) && o.getDataSize() == m.ram.size()) { const juce::ScopedLock l (lock); std::memcpy (m.ram.data(), o.getData(), o.getDataSize()); if (ok.load()) { m.reset(); m.boot(); } } if (t.hasProperty ("preset")) preset ((int) t["preset"]); m.volume = (float) t.getProperty ("volumen", 0.8); }

//============================================================================== TRITON
// Todo lo largo va aparte: el arranque, meter los sonidos de fabrica la primera vez (con su propia orden de cargar disco) y preparar las ondas
struct TritonProcessor::Worker final : public juce::Thread
{
    TritonProcessor& p; explicit Worker (TritonProcessor& o) : juce::Thread ("Triton"), p (o) {} ~Worker() override { stopThread (30000); }
    void say (const juce::String& s) { const juce::ScopedLock l (p.lock); p.text = s; }
    bool go (double seconds) { auto& m = p.m; for (int i = 0; i < (int) (seconds * 100); ++i) { if (threadShouldExit()) return false; m.run (280000); } return true; }
    void run() override
    {
        auto& m = p.m; juce::MemoryBlock mb; const bool kept = ! p.renew && p.memoryFile().loadFileAsData (mb) && m.setMemory ({ static_cast<const uint8_t*> (mb.getData()), static_cast<const uint8_t*> (mb.getData()) + mb.getSize() }); p.renew = false; say (kept ? "Arrancando el sistema 2.5.3..." : "Preparando la Triton con sus sonidos de fabrica (solo la primera vez)..."); m.reset();
        std::vector<std::string> left; std::vector<std::pair<std::string, std::vector<uint8_t>>> files; if (! p.pcg.empty()) files.push_back ({ "PRELOAD.PCG", p.pcg }); if (! p.sng.empty()) files.push_back ({ "PRELOAD.SNG", p.sng }); m.fdc.disk = rom90::Fdc::makeDisk (files, left); p.lastDisk = m.fdc.disk; if (! go (kept ? 5.2 : 7.5)) return;
        if (! kept && ! p.pcg.empty())      // DISK, menu, "Load selected", OK
        {
            m.type (M::Disk, 2600); m.tapAt (298, 9, 900); m.tapAt (190, 91, 1600); m.tapAt (222, 200, 100); while (m.busy()) if (! go (0.2)) return; if (! go (22)) return; m.type (M::Prog, 500); if (! go (1.5)) return; m.reset(); if (! go (5.2)) return;
        }
        m.type (M::Prog, 300); if (! go (0.7)) return; m.midiOut.clear(); p.saveNow(); say ("Sistema original 2.5.3"); { const juce::ScopedLock l (p.lock); if (p.pending.getSize() > 0) { p.restore (p.pending); p.pending.reset(); } } p.ok = true;
        const juce::String card = p.exb.empty() ? "" : " y tu tarjeta EXB-PCM01"; juce::MemoryBlock w; const auto file = MachineFiles::privateFolder().getChildFile ("triton-ondas-1.bin"); constexpr size_t N = 0xc20000; const juce::String good = "Sistema original 2.5.3, sus sonidos de fabrica" + card + "; ondas prestadas (falta su ROM interna de 32 MB)";
        if (p.internalRom()) { say ("Sistema original 2.5.3, sus sonidos de fabrica, su ROM de 32 MB" + card); return; }
        if (file.loadFileAsData (w) && w.getSize() == N * 4) { const auto* q = static_cast<const int16_t*> (w.getData()); std::vector<int16_t> a (q, q + N), b (q + N, q + N * 2); const juce::ScopedLock l (p.lock); m.wave[4].swap (a); m.wave[5].swap (b); p.text = good; return; }
        std::vector<int16_t> a, b; int shownPart = -1; if (! ProteusProcessor::sounds() && p.exb.empty()) { say ("Sistema 2.5.3 en marcha, pero faltan sus sonidos (ROM interna de 32 MB)"); return; }
        if (! rom90::makeTritonWaves (m.flash, m.pcm[7], m.wave[7], ProteusProcessor::sounds(), a, b, [&] (float v) { if (const int n = (int) (v * 100); n != shownPart) { shownPart = n; say ("Preparando sus 3848 ondas (solo la primera vez): " + juce::String (n) + " %"); } return ! threadShouldExit(); })) { if (! threadShouldExit()) say ("Sistema 2.5.3 en marcha, pero no se han podido preparar las ondas"); return; }
        file.getParentDirectory().createDirectory(); { juce::FileOutputStream o (file); if (o.openedOk()) { o.setPosition (0); o.truncate(); o.write (a.data(), a.size() * 2); o.write (b.data(), b.size() * 2); } } const juce::ScopedLock l (p.lock); m.wave[4].swap (a); m.wave[5].swap (b); p.text = good;
    }
};
TritonProcessor::TritonProcessor() : RomProcessor ("TRITON", BusesProperties().withOutput ("L/R", juce::AudioChannelSet::stereo(), true).withOutput ("Individual 1/2", juce::AudioChannelSet::stereo(), false).withOutput ("Individual 3/4", juce::AudioChannelSet::stereo(), false)) { for (auto& x : pots) x = 0.5f; load ({}); }
TritonProcessor::~TritonProcessor() { worker.reset(); saveMemory(); }
void TritonProcessor::load (const juce::File& f)
{
    worker.reset(); if (ok.load()) saveMemory(); { const juce::ScopedLock l (lock); ok = false; } const juce::StringArray h { "triton" }; static constexpr uint32_t crc[6][2] = { { 0x135bfd09, 0xfa40498d }, { 0xd1b8ce69, 0x28f92402 }, { 0x84166ac3, 0xadffd02c }, { 0xbd949d24, 0x9091b055 }, { 0xe50c0186, 0x239ceecd }, { 0xd49503f8, 0xe19e3a65 } };
    // los archivos del disquete llevan delante dos bytes de comprobacion
    for (size_t i = 0; i < 6; ++i) { if (MachineFiles::rom (crc[i][0], h, parts[i], f)) continue; if (! MachineFiles::rom (crc[i][1], h, parts[i], f)) { text = "Falta el sistema de la Triton (2.5.3: INT01092, INT13092, EXT03092, EXT34092, EXT74092 y EXTB1092): elige su carpeta en \"Carpeta ROM...\""; return; } parts[i].erase (parts[i].begin(), parts[i].begin() + 2); }
    MachineFiles::rom (0xea16f779, h, pcg, f); MachineFiles::rom (0x180236d7, h, sng, f); MachineFiles::rom (0xe0d067d3, h, exb, f); { const juce::ScopedLock l (lock); m.loadSystem (parts); if (! exb.empty()) m.loadPcm (7, exb); exb.resize (exb.empty() ? 0 : 1); romFolder = f; text = "Arrancando el sistema 2.5.3..."; } worker = std::make_unique<Worker> (*this); worker->startThread (juce::Thread::Priority::normal);
}
// la ROM interna, si algun dia esta: un archivo de 32 MB en su carpeta (los dos bancos seguidos)
bool TritonProcessor::internalRom()
{
    juce::Array<juce::File> all; auto look = [&] (const juce::File& d) { if (d.isDirectory()) d.findChildFiles (all, juce::File::findFiles, true, "*.bin;*.rom"); }; look (romFolder); for (const auto& r : MachineFiles::roots()) look (r.getChildFile ("korg triton"));
    for (const auto& f : all) if (f.getSize() == 0x2000000) { juce::MemoryBlock b; if (! f.loadFileAsData (b)) continue; const auto* q = static_cast<const uint8_t*> (b.getData()); std::vector<uint8_t> x (q, q + 0x1000000), y (q + 0x1000000, q + 0x2000000); auto wx = rom90::unpackPcm (x), wy = rom90::unpackPcm (y); const juce::ScopedLock l (lock); m.wave[4].swap (wx); m.wave[5].swap (wy); m.pcm[4].swap (x); m.pcm[5].swap (y); return true; } return false;
}
void TritonProcessor::saveNow() { std::vector<uint8_t> v; { const juce::ScopedLock l (lock); v = m.memory(); } memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (v.data(), v.size()); }
void TritonProcessor::saveMemory() { if (ok.load()) saveNow(); }
void TritonProcessor::factory() { worker.reset(); { const juce::ScopedLock l (lock); if (! ok.load()) return; ok = false; m.loadSystem (parts); } renew = true; worker = std::make_unique<Worker> (*this); worker->startThread(); }
// un trabajo con la maquina para ella sola, a camara rapida
struct TritonProcessor::Job final : public juce::Thread { TritonProcessor& p; std::function<void (Job&)> f; Job (TritonProcessor& o, std::function<void (Job&)> g) : juce::Thread ("Triton"), p (o), f (std::move (g)) {} ~Job() override { stopThread (30000); } void run() override { const juce::ScopedLock l (p.lock); f (*this); } bool go (double s) { for (int i = 0; i < (int) (s * 100); ++i) { if (threadShouldExit()) return false; p.m.run (280000); } return true; } };
// el riddim en su secuenciador: cada parte y la cancion entran por disquete como MIDI estandar, con un programa suyo por pista (16 pistas, 192 tics por negra)
void TritonProcessor::playRiddim (int index)
{
    if (! ok.load() || preparing()) return; { const juce::ScopedLock l (lock); text = "La Triton carga el riddim en su secuenciador..."; } auto job = std::make_unique<Job> (*this, [this, index] (Job& j)
    {
        rid::Score s; if (! romwaves::riddim (index, s)) return; const auto loud = romwaves::riddimLoudness (s); const juce::String title (juce::CharPointer_UTF8 (s.name.c_str())); struct T { rid::SmfTrack t; float want = 0; int channel = 0; std::map<int, std::pair<int, float>> drum; int shift = 0; }; std::vector<T> tracks; float top = 0.0001f;
        for (int c = 0; c < rid::kChannels; ++c)
        {
            const auto [a, b] = rid::range (s, c); if (b < 0) continue; T x; x.channel = c; x.t.name = rid::channelName (c); x.t.msb = 63; const auto role = romwaves::roleOf (s, c);
            if (c < rid::Bass) { std::map<int, int> count; for (const auto& p : s.parts) for (const auto& n : p.n[(size_t) c]) ++count[n.note]; int program = -1, most = 0; std::map<int, int> votes; for (auto [n, k] : count) { float g = 1; if (const auto* d = romwaves::drumOf (false, romwaves::drumSound (s, c, n, g))) if ((votes[d->program] += k) > most) { most = votes[d->program]; program = d->program; } } if (program < 0) continue;
                for (auto [n, k] : count) { juce::ignoreUnused (k); float g = 1; const auto sound = romwaves::drumSound (s, c, n, g); if (const auto* d = romwaves::drumOf (false, sound)) { const float want = romwaves::soundLoudness (sound, 60) * g * s.gain[(size_t) c]; x.drum[n] = { d->note, want / d->loud }; if (d->program != program) { T y = x; y.drum.clear(); y.drum[n] = x.drum[n]; x.drum.erase (n); y.t.lsb = d->program / 128; y.t.program = d->program % 128; y.want = want / d->loud; if (tracks.size() < 14) tracks.push_back (std::move (y)); } } } if (x.drum.empty()) continue; for (auto& [n, q] : x.drum) { juce::ignoreUnused (n); x.want = std::max (x.want, q.second); } x.t.lsb = program / 128; x.t.program = program % 128; }
            else { const auto& p = romwaves::kTritonPrograms[(int) role]; x.t.lsb = p.bank; x.t.program = p.number; x.want = loud[(size_t) c] / p.loud; }
            top = std::max (top, x.want); if (tracks.size() < 16) tracks.push_back (std::move (x));
        }
        { std::vector<float> w; for (const auto& x : tracks) w.push_back (x.want); std::sort (w.begin(), w.end()); if (! w.empty()) top = std::max (0.0001f, w[w.size() * 55 / 100]); } volume = 1.0f;      // las que suenan flojas de por si van al tope: si no, todo lo demas quedaria muy bajo
        for (size_t i = 0; i < tracks.size(); ++i) { tracks[i].t.channel = (int) i; tracks[i].t.volume = juce::jlimit (12, 127, juce::roundToInt (127 * std::sqrt (tracks[i].want / top))); }
        const auto fill = [&] (const rid::Part& p, int from) { for (auto& x : tracks) { const int c = x.channel, g = rid::grid (s, p, c, 192); for (const auto& n : p.n[(size_t) c]) { rid::Note o { from + rid::place (s, n.tick, 192, g), n.len, n.note, n.vel }; if (c < rid::Bass) { const auto it = x.drum.find (n.note); if (it == x.drum.end()) continue; o.note = it->second.first; o.vel = juce::jlimit (1, 127, juce::roundToInt ((float) n.vel * std::min (1.0f, std::sqrt (it->second.second / std::max (0.0001f, x.want))))); o.len = std::max (o.len, 60); } x.t.notes.push_back (o); } } };
        const auto load = [&] (const juce::String& name, int bars, int number) { std::vector<rid::SmfTrack> t; for (auto& x : tracks) { t.push_back (x.t); x.t.notes.clear(); } std::vector<std::string> left; m.fdc.disk = rom90::Fdc::makeDisk ({ { "RIDDIM.MID", rid::smf (name.toStdString(), s.bpm, bars, t, 192) } }, left); m.fdc.changed = true; m.type (M::Disk, 2300); m.tapAt (298, 9, 800); m.tapAt (190, 91, 1500); m.type (number == 0 ? M::N0 : number > 9 ? M::N1 : number == 1 ? M::N1 : number == 2 ? M::N2 : number == 3 ? M::N3 : number == 4 ? M::N4 : number == 5 ? M::N5 : number == 6 ? M::N6 : number == 7 ? M::N7 : number == 8 ? M::N8 : M::N9, 150); if (number > 9) m.type (M::N0, 150); m.type (M::Enter, 700); m.tapAt (217, 157, 100); while (m.busy()) if (! j.go (0.2)) return false; return j.go (2.5 + bars * 0.03); };
        const auto keep = m.fdc.disk; int number = 1; m.type (M::Seq, 800); int bars = 0; for (auto [i, times] : s.song) for (int r = 0; r < times && i >= 0 && i < (int) s.parts.size(); ++r) { fill (s.parts[(size_t) i], bars * 768); bars += s.parts[(size_t) i].bars; } if (bars > 0 && ! load (title, bars, 0)) return;
        for (const auto& p : s.parts) { if (number > 10) break; fill (p, 0); if (! load (juce::String (p.name), p.bars, number++)) return; } m.fdc.disk = keep; m.fdc.changed = true; m.type (M::Seq, 900); m.type (M::N0, 150); m.type (M::Enter, 900); m.type (M::Locate, 300); while (m.busy()) if (! j.go (0.2)) return; m.midiOut.clear(); text = "Riddim " + title + ": START/STOP toca la cancion (S000); S001 a S0" + juce::String (number - 1).paddedLeft ('0', 2) + ", cada parte";
    }); job->startThread(); worker = std::move (job);
}
bool TritonProcessor::knob (int k, float v)      // volumen, rueda, perillas 1-4 de la Triton, VALUE, sonido
{
    switch (k) { case 0: volume = v; break; case 1: if (const int n = mpk.nudge (1, v, 64); n != 0) turn (n); break; case 2: pot (M::Knob1, v); break; case 3: pot (M::Knob2, v); break; case 4: pot (M::Knob3, v); break; case 5: pot (M::Knob4, v); break; case 6: pot (M::Value, v); break; default: if (const int n = juce::roundToInt (v * 127); n != shown % 1000 % 128) sound (shown % 1000 / 128, n, shown >= 1000); } return true;
}
bool TritonProcessor::button (int b)      // el transporte lleva su secuenciador (y en PROG y COMBI, << y >> cambian de sonido)
{
    const bool seq = m.lamp (0x09) || m.lamp (0x11), going = playing.load() || m.lamp (0x0e); if (b == Mpk::Rewind || b == Mpk::Forward) { push (seq ? (b == Mpk::Rewind ? M::Rew : M::Ff) : b == Mpk::Rewind ? M::Dec : M::Inc); return true; } if (b == Mpk::Stop && ! going) return true;
    int wait = 1; if (! seq && b != Mpk::Stop) { push (M::Seq); wait = 700; } if (b == Mpk::Play && going) return true; if (b == Mpk::Record && ! going) { RomProcessor::tap (0, M::Rec, wait); wait += 260; } RomProcessor::tap (0, M::Start, wait); return true;
}
void TritonProcessor::key (const Ev& e)
{
    if (e.row == 0) m.press (e.bit, e.down); else if (e.row == 100) m.turn (e.bit); else if (e.row == 101 || e.row == 102) m.sound (e.bit / 128, e.bit % 128, e.row == 102); else if (e.row >= 110 && e.row < 126) m.pot (e.row - 110, (float) e.bit / 255); else if (e.row >= 2000) { const int k = e.row - 2000; m.touch ((float) (k % 400) / 319, (float) e.bit / 239, k / 400); }
}
void TritonProcessor::tick6 (float* o) { m.nextAudio (o); const float v = volume.load() * 0.42f; for (int i = 0; i < 6; ++i) { const float x = o[i] * v; o[i] = std::abs (x) < 0.7f ? x : (x < 0 ? -1.0f : 1.0f) * (0.7f + 0.3f * std::tanh ((std::abs (x) - 0.7f) / 0.3f)); } }
void TritonProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
{
    if (isNonRealtime()) for (int i = 0; i < 9000 && preparing(); ++i) juce::Thread::sleep (10);      // al exportar nada mas abrir, espera a que arranque
    std::array<float*, 6> to {}; for (int bus = 0; bus < juce::jmin (3, getBusCount (false)); ++bus) if (auto* q = getBus (false, bus); q != nullptr && q->isEnabled()) for (int c = 0; c < 2; ++c) if (const int ch = getChannelIndexInProcessBlockBuffer (false, bus, juce::jmin (c, q->getNumberOfChannels() - 1)); ch < b.getNumChannels()) to[(size_t) (bus * 2 + c)] = b.getWritePointer (ch);
    if (to[0] == nullptr || to[1] == nullptr) { b.clear(); midi.clear(); return; } const int n = b.getNumSamples(); juce::ignoreUnused (n);
    render (b, midi, six, [&to] (float* o, int i, juce::AudioBuffer<float>&) { for (size_t k = 0; k < 6; ++k) (to[k] != nullptr ? to[k] : to[k & 1])[i] += o[k]; });
}
void TritonProcessor::midiIn (const juce::MidiMessage& e, int at) { if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.getRawDataSize() < 1 || e.isActiveSense()) return; for (int i = 0; i < e.getRawDataSize(); ++i) m.midi (e.getRawData()[i]); }
void TritonProcessor::midiOut (juce::MidiBuffer& out, int n) { if (m.midiOut.empty()) return; for (uint8_t b : m.midiOut) if (b == 0xfa || b == 0xfb) playing = true; else if (b == 0xfc) playing = false; for (uint8_t b : m.midiOut) if (b != 0xfe && (b != 0xf8 || playing.load())) outBytes.push (b, out, juce::jmax (0, n - 1)); m.midiOut.clear(); }
// disquete: los archivos elegidos (o una imagen ya hecha); al cambiarlo, lo que la Triton haya grabado se guarda en la carpeta
juce::String TritonProcessor::insertDisk (const juce::Array<juce::File>& files)
{
    std::vector<uint8_t> d; std::vector<std::string> left; if (files.size() == 1 && (files[0].getSize() == 1474560 || files[0].getSize() == 737280)) { juce::MemoryBlock b; files[0].loadFileAsData (b); const auto* q = static_cast<const uint8_t*> (b.getData()); d.assign (q, q + b.getSize()); }
    else { std::vector<std::pair<std::string, std::vector<uint8_t>>> v; for (const auto& f : files) { juce::MemoryBlock b; if (f.getSize() > 1500000 || ! f.loadFileAsData (b)) { left.push_back (f.getFileName().toStdString()); continue; } const auto* q = static_cast<const uint8_t*> (b.getData()); v.push_back ({ f.getFileName().toStdString(), { q, q + b.getSize() } }); } d = rom90::Fdc::makeDisk (v, left); }
    { const juce::ScopedLock l (lock); lastDisk = d; m.fdc.disk = std::move (d); m.fdc.written = false; } return left.empty() ? "Disquete puesto: pulsa DISK" : "No han cabido en el disquete: " + juce::String (left[0]) + (left.size() > 1 ? "..." : "");
}
int TritonProcessor::saveDisk (const juce::File& folder) { std::vector<uint8_t> d; { const juce::ScopedLock l (lock); d = m.fdc.disk; m.fdc.written = false; } int n = 0; folder.createDirectory(); for (auto& [name, data] : rom90::Fdc::list (d)) { folder.getChildFile (juce::File::createLegalFileName (name)).replaceWithData (data.data(), data.size()); ++n; } return n; }
juce::StringArray TritonProcessor::diskFiles() const { std::vector<uint8_t> d; { const juce::ScopedLock l (lock); d = m.fdc.disk; } juce::StringArray s; for (auto& [name, data] : rom90::Fdc::list (d)) s.add (juce::String (name) + "  (" + juce::String ((int) (data.size() + 1023) / 1024) + " KB)"); return s; }
void TritonProcessor::getStateInformation (juce::MemoryBlock& d)
{
    if (! ok.load()) { if (pending.getSize() > 0) d = pending; return; } std::vector<uint8_t> v; { const juce::ScopedLock l (lock); m.saveState (v); } juce::MemoryBlock packed; { juce::MemoryOutputStream o (packed, false); juce::GZIPCompressorOutputStream z (o, 3); z.write (v.data(), v.size()); }
    juce::ValueTree t ("TRITON"); t.setProperty ("maquina", juce::var (packed), nullptr); t.setProperty ("sonido", shown, nullptr); t.setProperty ("volumen", volume.load(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o);
}
void TritonProcessor::restore (const juce::MemoryBlock& d)
{
    const auto t = juce::ValueTree::readFromData (d.getData(), d.getSize()); if (! t.hasType ("TRITON")) return; shown = t["sonido"]; volume = (float) t.getProperty ("volumen", 0.8); const auto* b = t["maquina"].getBinaryData(); if (b == nullptr) return;
    juce::MemoryInputStream in (*b, false); juce::GZIPDecompressorInputStream z (in); juce::MemoryBlock raw; z.readIntoMemoryBlock (raw); const auto* q = static_cast<const uint8_t*> (raw.getData()); const juce::ScopedLock l (lock); m.loadState ({ q, q + raw.getSize() });
}
void TritonProcessor::setStateInformation (const void* d, int n) { const juce::MemoryBlock b (d, (size_t) n); { const juce::ScopedLock l (lock); if (! ok.load()) { pending = b; return; } } restore (b); }

//============================================================================== PROTEUS/1
// las ondas prestadas tardan unos segundos: se hacen una vez, aparte, y quedan guardadas
struct ProteusProcessor::Maker final : public juce::Thread
{
    ProteusProcessor& p; juce::File file; std::vector<uint8_t> os; Maker (ProteusProcessor& o, juce::File f) : juce::Thread ("Ondas del Proteus"), p (o), file (std::move (f)), os (o.m.rom()) {} ~Maker() override { stopThread (20000); }
    void run() override
    {
        std::vector<int16_t> w; if (! rom90::makeProteusWaves (os, sounds(), w, [this] { return threadShouldExit(); })) { const juce::ScopedLock l (p.lock); if (! threadShouldExit()) p.text = "Sistema 2.05 en marcha, pero sin ondas: faltan sus 8 ROM de sonido"; return; }
        file.getParentDirectory().createDirectory(); file.replaceWithData (w.data(), w.size() * 2); const juce::ScopedLock l (p.lock); p.m.waves = std::move (w); p.text = "Sistema original 2.05 y sus 192 memorias; ondas prestadas de la Kingston (faltan sus 8 ROM de sonido)";
    }
};
ProteusProcessor::ProteusProcessor() : RomProcessor ("PROTEUS") { load ({}); }
ProteusProcessor::~ProteusProcessor() { maker.reset(); saveMemory(); }
void ProteusProcessor::load (const juce::File& f)
{
    maker.reset(); const juce::StringArray h { "proteus", "emu", "e-mu" }; std::vector<uint8_t> a, b; if (! (MachineFiles::rom (0x6a84ac60, h, a, f) && MachineFiles::rom (0x3ae786b4, h, b, f))) { text = "Falta el sistema del Proteus/1 (2.05, dos ROM de 64 KB): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    // sus 8 ROM de sonido, si algun dia estan: por parejas alta y baja
    static constexpr uint32_t crc[8] = { 0xecb30a59, 0xf30101b6, 0xab2086ec, 0x8df7c2d2, 0xfd8fd68a, 0xb1bea229, 0x80d1a873, 0x375ca330 }; std::array<std::vector<uint8_t>, 8> chips; bool all = true; for (size_t i = 0; all && i < 8; ++i) all = MachineFiles::rom (crc[i], h, chips[i], f);
    const juce::ScopedLock l (lock); m.loadSystem (a, b); juce::MemoryBlock mb; if (memoryFile().loadFileAsData (mb) && mb.getSize() == m.ram.size()) { std::memcpy (m.ram.data(), mb.getData(), mb.getSize()); m.reset(); } else m.factoryMemory(); ok = true;
    if (all && m.loadWaves (chips)) { text = "Sistema original 2.05, sus 192 memorias y sus ondas originales"; return; } const auto file = MachineFiles::privateFolder().getChildFile ("proteus-ondas-1.bin"); juce::MemoryBlock w; m.originalWaves = false;
    if (file.loadFileAsData (w) && w.getSize() == (1u << 22)) { m.waves.resize (1u << 21); std::memcpy (m.waves.data(), w.getData(), w.getSize()); text = "Sistema original 2.05 y sus 192 memorias; ondas prestadas de la Kingston (faltan sus 8 ROM de sonido)"; }
    else if (sounds()) { text = "Preparando las ondas (solo la primera vez)..."; maker = std::make_unique<Maker> (*this, file); maker->startThread (juce::Thread::Priority::low); } else text = "Sistema 2.05 en marcha, pero sin ondas: faltan sus 8 ROM de sonido";
}
void ProteusProcessor::saveMemory() { if (! ok.load()) return; const juce::ScopedLock l (lock); memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (m.ram.data(), m.ram.size()); }
void ProteusProcessor::factory() { const juce::ScopedLock l (lock); if (ok.load()) m.factoryMemory(); }
// 0-63 y 128-191 en la ROM; 64-127 son las del usuario, en su memoria
juce::String ProteusProcessor::presetName (int n) const { if (n < 0 || n > 191 || ! m.ready()) return {}; juce::String s; const auto* q = n >= 64 && n < 128 ? &m.ram[0 + (size_t) (n - 64) * 120] : &m.rom()[0x8802 + (size_t) (n < 64 ? n : n - 64) * 120]; for (int i = 0; i < 12; ++i) s += juce::String::charToString ((juce::juce_wchar) (q[i] >= 32 && q[i] < 127 ? q[i] : 32)); return s.trim(); }
void ProteusProcessor::preset (int n) { shown = juce::jlimit (0, 191, n); RomProcessor::press (101, shown, true); }
void ProteusProcessor::midiIn (const juce::MidiMessage& e, int at) { if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.getRawDataSize() < 1 || e.getRawData()[0] >= 0xf8) return; for (int i = 0; i < e.getRawDataSize(); ++i) m.midi (e.getRawData()[i]); }
void ProteusProcessor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("PROTEUS"); { const juce::ScopedLock l (lock); if (ok.load()) t.setProperty ("ram", juce::Base64::toBase64 (m.ram.data(), m.ram.size()), nullptr); } t.setProperty ("volumen", m.volume.load(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void ProteusProcessor::setStateInformation (const void* d, int n) { const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("PROTEUS")) return; juce::MemoryOutputStream o; if (juce::Base64::convertFromBase64 (o, t["ram"].toString()) && o.getDataSize() == m.ram.size()) { const juce::ScopedLock l (lock); std::memcpy (m.ram.data(), o.getData(), o.getDataSize()); if (ok.load()) m.reset(); } m.volume = (float) t.getProperty ("volumen", 1.0); }

//============================================================================== U-110
// tablas (16 KB) y las 4 mitades de ondas, en un solo archivo
struct U110Processor::Maker final : public juce::Thread
{
    U110Processor& p; juce::File file; Maker (U110Processor& o, juce::File f) : juce::Thread ("Ondas de la U-110"), p (o), file (std::move (f)) {} ~Maker() override { stopThread (20000); }
    void run() override
    {
        std::vector<uint8_t> w; std::vector<int16_t> x; if (! rom90::makeU110Waves (sounds(), w, x, [this] { return threadShouldExit(); })) { const juce::ScopedLock l (p.lock); if (! threadShouldExit()) p.text = "Su sistema esta en marcha, pero sin ondas: faltan sus 4 ROM de sonido"; return; }
        juce::MemoryOutputStream o; o.write (w.data(), 0x4000); for (int b = 0; b < 4; ++b) o.write (x.data() + ((size_t) b << 20), 1u << 20); file.getParentDirectory().createDirectory(); file.replaceWithData (o.getData(), o.getDataSize()); const juce::ScopedLock l (p.lock); p.blend (o.getMemoryBlock()); p.m.reset(); p.text = p.ready();
    }
};
U110Processor::U110Processor() : RomProcessor ("U-110") { load ({}); }
U110Processor::~U110Processor() { maker.reset(); saveMemory(); }
juce::String U110Processor::ready() const { return m.originalWaves ? "Su sistema, sus 64 patches y sus ondas originales" : "Su sistema original y sus 64 patches; tonos montados con ondas de la Kingston (faltan sus 4 ROM de sonido)"; }
void U110Processor::blend (const juce::MemoryBlock& b) { if (b.getSize() != 0x4000u + (4u << 20)) return; std::memcpy (m.wave.data(), b.getData(), 0x4000); for (int i = 0; i < 4; ++i) std::memcpy (m.pcm.data() + ((size_t) i << 20), static_cast<const char*> (b.getData()) + 0x4000 + ((size_t) i << 20), 1u << 20); m.originalWaves = false; }
void U110Processor::load (const juce::File& f)
{
    maker.reset(); const juce::StringArray h { "u110", "u-110", "u 110", "roland" }; std::vector<uint8_t> os; if (! (MachineFiles::rom (0x73e70eae, h, os, f) || MachineFiles::rom (0x88e1aa9f, h, os, f))) { text = "Falta el sistema de la U-110 (2.03 o 2.00, una ROM de 64 KB): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    static constexpr uint32_t crc[4] = { 0xd5475560, 0x43a5b26c, 0xe79ee88a, 0xda9fbf6d }; std::array<std::vector<uint8_t>, 4> chips; bool all = true; for (size_t i = 0; all && i < 4; ++i) all = MachineFiles::rom (crc[i], h, chips[i], f);
    const juce::ScopedLock l (lock); m.clearWaves(); m.loadSystem (os); juce::MemoryBlock mb; if (memoryFile().loadFileAsData (mb)) unblob (mb); ok = true; if (all) { for (int i = 0; i < 4; ++i) m.loadChip (i * 2, chips[(size_t) i]); m.originalWaves = true; text = ready(); return; }
    const auto file = MachineFiles::privateFolder().getChildFile ("u110-ondas-1.bin"); juce::MemoryBlock w; if (file.loadFileAsData (w) && w.getSize() == 0x4000u + (4u << 20)) { blend (w); text = ready(); } else if (sounds()) { text = "Preparando las ondas (solo la primera vez)..."; maker = std::make_unique<Maker> (*this, file); maker->startThread (juce::Thread::Priority::low); } else text = "Su sistema esta en marcha, pero sin ondas: faltan sus 4 ROM de sonido";
}
juce::MemoryBlock U110Processor::blob() const { juce::MemoryBlock b; b.append (m.work.data(), m.work.size()); b.append (m.patches.data(), m.patches.size()); return b; }
void U110Processor::unblob (const juce::MemoryBlock& b) { if (b.getSize() != m.work.size() + m.patches.size()) return; std::memcpy (m.work.data(), b.getData(), m.work.size()); std::memcpy (m.patches.data(), static_cast<const char*> (b.getData()) + m.work.size(), m.patches.size()); m.reset(); }
void U110Processor::saveMemory() { if (! ok.load()) return; const juce::ScopedLock l (lock); const auto b = blob(); memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (b.getData(), b.getSize()); }
void U110Processor::factory() { const juce::ScopedLock l (lock); if (! ok.load()) return; m.work.fill (0); m.patches.fill (0); m.reset(); shown = 0; }
juce::String U110Processor::patchName (int n) const { if (n < 0 || n > 63 || ! m.ready()) return {}; juce::String s; const auto* q = m.patches[4] >= 32 ? &m.patches[(size_t) n * 128 + 4] : &m.rom()[0xe004 + (size_t) n * 128]; for (int i = 0; i < 10; ++i) s += juce::String::charToString ((juce::juce_wchar) (q[i] >= 32 && q[i] < 127 ? q[i] : 32)); return s.trim(); }
// los patches se eligen con un cambio de programa por su canal de control (el 16 de fabrica)
int U110Processor::control() const { return m.work[0x1c01] & 15; }
void U110Processor::patch (int n) { shown = juce::jlimit (0, 63, n); const juce::ScopedLock l (lock); if (! ok.load()) return; m.midi ((uint8_t) (0xc0 | control())); m.midi ((uint8_t) shown); }
bool U110Processor::insert (int slot, const juce::File& f) { juce::MemoryBlock b; if (! f.loadFileAsData (b) || b.getSize() < 0x10000 || b.getSize() > 0x80000) return false; const auto* d = static_cast<const uint8_t*> (b.getData()); const juce::ScopedLock l (lock); m.loadChip (slot * 2 + 1, { d, d + b.getSize() }); m.card (slot, true); return true; }
void U110Processor::midiIn (const juce::MidiMessage& e, int at) { if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.getRawDataSize() < 1 || e.getRawData()[0] >= 0xf8) return; if (e.isProgramChange() && e.getChannel() - 1 == control()) shown = e.getProgramChangeNumber() & 63; for (int i = 0; i < e.getRawDataSize(); ++i) m.midi (e.getRawData()[i]); }
void U110Processor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("U110"); { const juce::ScopedLock l (lock); if (ok.load()) t.setProperty ("ram", blob().toBase64Encoding(), nullptr); } t.setProperty ("patch", shown, nullptr); t.setProperty ("volumen", m.volume.load(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void U110Processor::setStateInformation (const void* d, int n) { const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("U110")) return; juce::MemoryBlock b; if (b.fromBase64Encoding (t["ram"].toString())) { const juce::ScopedLock l (lock); if (ok.load()) unblob (b); } shown = t["patch"]; m.volume = (float) t.getProperty ("volumen", 1.0); }

//============================================================================== MPC60
namespace
{
    using Mpc = rom90::Mpc60Machine; enum Keys { SoftKey1 = 0x46, KDisk = 0x4e, KTempo = 0x4f, KFive = 0x4c, KDot = 0x5d, KEnter = 0x5f, KUp = 0x62, KDown = 0x6b, KMain = 0x6d, KStop = 0x76, KPlayStart = 0x78 };
    int digit (int n) { static constexpr int k[10] = { 0x5e, 0x54, 0x55, 0x56, 0x4b, 0x4c, 0x4d, 0x43, 0x44, 0x45 }; return k[juce::jlimit (0, 9, n)]; }
    const char* const kDrumNames[rom90::Mpc60Drums] = { "HIHT-CLSD", "HIHT-MEDM", "HIHT-OPEN", "SNR1", "SNR2", "BASS", "TOM1", "TOM2", "TOM3", "TOM4", "RID1", "RID2", "CRS1", "CRS2", "PRC1", "PRC2", "PRC3", "PRC4", "DR01", "DR02", "DR03", "DR04", "DR05", "DR06", "DR07", "DR08", "DR09", "DR10", "DR11", "DR12", "DR13", "DR14", "DR15", "DR16" };
}
// pads del panel: 0-3 la fila de arriba. El banco 2 son DR01-DR16 desde abajo a la izquierda
int Mpc60Processor::drumOfPad (int p, bool bank2) { using namespace rom90; static constexpr int a[16] = { Perc1, Perc2, Perc3, Perc4, Ride1, Ride2, Crash1, Crash2, Tom1, Tom2, Tom3, Tom4, HihatClosed, Snare1, Snare2, Bass }; p &= 15; return bank2 ? Drum1 + (3 - p / 4) * 4 + p % 4 : a[p]; }
struct Mpc60Processor::Maker final : public juce::Thread
{
    Mpc60Processor& p; std::function<bool (Maker&)> job; Maker (Mpc60Processor& o, std::function<bool (Maker&)> j) : juce::Thread ("MPC60"), p (o), job (std::move (j)) {} ~Maker() override { stopThread (30000); }
    void run() override { const bool good = job (*this); const juce::ScopedLock l (p.lock); if (! threadShouldExit()) p.text = good ? p.ready : "La MPC60 no pudo: " + why; }
    juce::String why; bool stop() { why.clear(); for (int i = 0; i < 6; ++i) { const auto s = juce::String (p.m.text (i)).removeCharacters ("=|").trim(); if (s.isNotEmpty()) why << s << "  "; } why = why.substring (0, 150); key (KMain); return false; }      // lo que dice su pantalla
    void wait (double s) { float o[2]; for (long i = 0, n = (long) (s * Mpc::kRate); i < n && ! threadShouldExit(); ++i) p.m.tick (o); }
    void key (int k, double after = 0.2) { p.m.key (k, true); wait (0.08); p.m.key (k, false); wait (after); }
    bool until (int row, const char* what, double limit, bool there = true) { for (double t = 0; t < limit && ! threadShouldExit(); t += 0.1) { if ((p.m.text (row).find (what) != std::string::npos) == there) { wait (0.1); return true; } wait (0.1); } return false; }
    // carga el unico archivo del disquete puesto
    bool file (const char* type, const char* title, int drum = -1)
    {
        key (KMain); key (KDisk); if (! until (0, "Save / Load", 3)) return stop(); key (KFive); if (! until (2, type, 8)) return stop(); wait (0.4); key (SoftKey1); if (! until (0, title, 6)) return stop(); wait (0.4);
        auto shown = [this] { const auto t = juce::String (p.m.text (2)).fromFirstOccurrenceOf (":", false, false).trim(); int best = -1; for (int i = 0; i < (int) std::size (kDrumNames); ++i) if (t.startsWith (kDrumNames[i]) && (best < 0 || std::strlen (kDrumNames[i]) > std::strlen (kDrumNames[best]))) best = i; return best; };
        if (drum >= 0) for (int i = 0; i < 40; ++i) { const int now = shown(); if (now == drum) break; p.m.wheel (now < 0 ? (i < 20 ? 1 : -1) : drum < now ? -1 : 1); wait (0.12); if (i == 39) return stop(); }
        key (SoftKey1); const bool good = until (0, "Load/View", 30); if (! good) return stop(); wait (0.2); key (KMain); return good;
    }
    bool sounds (const Sounds& s, bool flat = false, const std::vector<int>* level = nullptr) { const auto keep = std::move (p.m.disk); const bool was = p.m.diskIn; p.m.disk = rom90::mpc60Disk ("ALL_SNDS", "SET", rom90::mpc60SoundSet (s, flat, level)); p.m.diskIn = ! p.m.disk.empty(); wait (0.3); const bool good = file (".SET", "Load an All"); p.m.disk = keep; p.m.diskIn = was; wait (0.3); return good; }
};
void Mpc60Processor::work (std::function<bool (Maker&)> j, const juce::String& what)
{
    if (! ok.load() || working()) return; { const juce::ScopedLock l (lock); text = what; feedAt = -1; } maker.reset(); auto t = std::make_unique<Maker> (*this, [this, j] (Maker& k) { const juce::ScopedLock l (lock); return j (k); }); t->startThread(); maker = std::move (t);
}
Mpc60Processor::Mpc60Processor() : RomProcessor ("MPC60") { load ({}); }
Mpc60Processor::~Mpc60Processor() { setter.reset(); tempo.reset(); maker.reset(); saveMemory(); }
juce::File Mpc60Processor::bootFile() const { return MachineFiles::privateFolder().getChildFile (m.version112() ? "mpc60-arrancada-1.bin" : "mpc60-arrancada-2.bin"); }
void Mpc60Processor::load (const juce::File& f)
{
    maker.reset(); const juce::StringArray h { "mpc60", "mpc 60", "mpc-60" }; std::array<std::vector<uint8_t>, 4> r; static constexpr uint32_t crc[2][4] = { { 0xddf26146, 0x9725d193, 0xf202dbb1, 0xba5a1640 }, { 0xe71b1acb, 0xf068838b, 0x1271bc73, 0xd922a66d } };
    int v = -1; for (int k = 0; k < 2 && v < 0; ++k) { bool all = true; for (size_t i = 0; all && i < 4; ++i) all = MachineFiles::rom (crc[k][i], h, r[i], f); if (all) v = k; } if (v < 0) { text = "Falta el sistema de la MPC60 (1.12 o 2.12, cuatro ROM de 64 KB): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    { const juce::ScopedLock l (lock); m.loadSystem (r[0], r[1], r[2], r[3]); ready = v == 0 ? "Sistema original 1.12, 12 bits a 40 kHz" : "Sistema original 2.12, 12 bits a 40 kHz"; text = ready; ok = true; }
    juce::MemoryBlock b; if (memoryFile().loadFileAsData (b) && put (b)) return; if (bootFile().loadFileAsData (b) && put (b)) return; restart();
}
// el primer arranque: su sistema se enciende, se le mete un disquete con los sonidos y carga ALL_SNDS.SET con sus teclas, todo a camara rapida
void Mpc60Processor::restart()
{
    work ([this] (Maker& k)
    {
        m.reset(); m.disk = rom90::mpc60Blank(); m.diskIn = true; if (! k.until (0, "Play/Record", 30)) { m.diskIn = false; if (! k.until (0, "Play/Record", 30)) return false; } m.diskIn = true; k.wait (0.3); const auto kit = factoryKit(); if (! kit.empty()) k.sounds (kit); notes (false);
        // el tempo manda desde MASTER: asi la Kingston lo cambia para todas las secuencias a la vez
        k.key (KTempo); k.key (KUp); k.key (KUp); for (int i = 0; i < 4 && m.text (1).find ("MASTER") == std::string::npos; ++i) { m.wheel (-1); k.wait (0.15); } k.key (KDown); for (int n : { digit (9), digit (0), (int) KDot, digit (0), (int) KEnter }) k.key (n); k.key (KMain); if (k.threadShouldExit()) return false;
        const auto s = take(); if (s.getSize() > 0) { MachineFiles::privateFolder().createDirectory(); bootFile().replaceWithData (s.getData(), s.getSize()); } settled = true; return true;
    }, "Encendiendo la MPC60 y cargando sus sonidos (solo la primera vez)...");
}
// notas MIDI que tocan cada sonido (mapa GM; de 84 en adelante, el banco 2). Es la tabla de su pantalla MIDI > Assign Incoming Note#s To Drums
void Mpc60Processor::notes (bool riddim)
{
    if (! m.version112()) return; static constexpr uint8_t gm[][2] = { { 35, 4 }, { 36, 4 }, { 37, 25 }, { 38, 2 }, { 39, 24 }, { 40, 3 }, { 41, 8 }, { 42, 1 }, { 43, 8 }, { 44, 1 }, { 45, 7 }, { 46, 31 }, { 47, 6 }, { 48, 5 }, { 49, 11 }, { 50, 5 }, { 51, 9 }, { 53, 10 }, { 54, 14 }, { 56, 13 }, { 57, 12 }, { 59, 9 }, { 62, 28 }, { 63, 27 }, { 64, 27 }, { 65, 15 }, { 66, 16 }, { 70, 26 }, { 71, 30 }, { 75, 29 } };
    auto* t = m.dram.data() + 0xb5b2; std::fill (t, t + 128, (uint8_t) 0); if (riddim) for (int i = 0; i < 16; ++i) { const int d = drumOfPad ((3 - i / 4) * 4 + i % 4, false); t[36 + i] = (uint8_t) (d < rom90::Snare1 ? 1 : d - 1); } else for (auto& n : gm) t[n[0]] = n[1]; for (int i = 0; i < 16; ++i) t[84 + i] = (uint8_t) (17 + i); m.dram[0xb3bf] = 1;
}
Mpc60Processor::Sounds Mpc60Processor::factoryKit()
{
    auto& src = ProteusProcessor::sounds(); Sounds out; if (! src) return out; using namespace rom90; struct K { int drum; const char* name; const char* from; float shift, seconds, gain; };
    static const K kit[] = { { HihatClosed, "Hat closed", "REAL/Hat Real", 0, 0.16f, 0.8f }, { HihatMedium, "Hat medium", "REAL/Hat Abierto Real", 0, 0.24f, 0.8f }, { HihatOpen, "Hat open", "REAL/Hat Abierto Real", 0, 0.4f, 0.8f }, { Snare1, "Snare 1", "REAL/Caja Real", 0, 0.4f, 1 }, { Snare2, "Rimshot", "REAL/Rimshot Real", 0, 0.4f, 1 }, { Bass, "Bass drum", "REAL/Bombo Real", 0, 0.42f, 1 },
        { Tom1, "Tom 1", "REAL/Tom Alto Real", 3, 0.45f, 1 }, { Tom2, "Tom 2", "REAL/Tom Alto Real", 0, 0.5f, 1 }, { Tom3, "Tom 3", "REAL/Tom Bajo Real", 2, 0.5f, 1 }, { Tom4, "Tom 4", "REAL/Tom Bajo Real", -2, 0.5f, 1 }, { Ride1, "Ride", "REAL/Ride Real", 0, 0.75f, 0.8f }, { Ride2, "Ride bell", "REAL/Campana de Ride", 0, 0.55f, 0.8f }, { Crash1, "Crash", "REAL/Platillo Real", 0, 1.05f, 0.9f }, { Crash2, "Low conga", "REAL/Tumba", 0, 0.35f, 1 },
        { Perc1, "Cowbell", "REAL/Cencerro Real", 0, 0.3f, 0.7f }, { Perc2, "Tambourine", "REAL/Pandereta Real", 0, 0.25f, 0.7f }, { Perc3, "Timbale high", "REAL/Timbal Alto", 0, 0.4f, 1 }, { Perc4, "Timbale low", "REAL/Timbal Bajo", 0, 0.45f, 1 }, { Drum1, "Yard kick", "REAL/Bombo Yard", 0, 0.4f, 1 }, { Drum1 + 1, "Yard kick hard", "REAL/Bombo Yard Duro", 0, 0.35f, 1 }, { Drum1 + 2, "Yard kick long", "REAL/Bombo Yard Largo", 0, 0.5f, 1 }, { Drum1 + 3, "Yard snare", "REAL/Caja Yard Alta", 0, 0.3f, 1 },
        { Drum1 + 4, "Yard snare dry", "REAL/Caja Yard Seca", 0, 0.25f, 1 }, { Drum1 + 5, "Yard snare timb", "REAL/Caja Yard Timbal", 0, 0.35f, 1 }, { Drum1 + 6, "Yard hat", "REAL/Hat Yard", 0, 0.12f, 0.8f }, { Drum1 + 7, "Claps", "REAL/Palmas Yard", 0, 0.3f, 1 }, { Drum1 + 8, "Side stick", "REAL/Aro Real", 0, 0.2f, 0.9f }, { Drum1 + 9, "Shaker", "REAL/Shaker Real", 0, 0.2f, 0.7f }, { Drum1 + 10, "Conga open", "REAL/Conga Abierta", 0, 0.4f, 1 }, { Drum1 + 11, "Conga mute", "REAL/Conga Tapada", 0, 0.22f, 1 },
        { Drum1 + 12, "Claves", "REAL/Claves Reales", 0, 0.18f, 0.7f }, { Drum1 + 13, "Whistle", "REAL/Silbato", 0, 0.3f, 0.6f }, { Drum1 + 14, "Hat open yard", "REAL/Hat Yard Abierto", 0, 0.35f, 0.8f }, { Drum16, "Horn stab", "REAL/Metales Cortos", 0, 0.4f, 0.9f } };
    for (auto& k : kit)
    {
        // la fuente entrega a 39062,5 Hz: medio semitono corto para que a 40 kHz quede en su altura
        Mpc60Sound s; s.name = k.name; s.drum = k.drum; s.data.resize ((size_t) (k.seconds * 40000)); if (! src (k.from, 60, k.shift - 0.4106f, false, s.data)) continue; float pk = 1e-5f; for (float v : s.data) pk = std::max (pk, std::abs (v)); for (float& v : s.data) v *= 0.8f * k.gain / pk; const size_t n = s.data.size(), f = n / 5; for (size_t i = 0; i < f; ++i) s.data[n - 1 - i] *= (float) i / (float) f; out.push_back (std::move (s));
    }
    return out;
}
juce::PopupMenu RomProcessor::riddimPopup() { juce::PopupMenu q; kits::addMenus (q, kitRiddims(), hasKits() ? std::function<void (int)> ([w = std::weak_ptr<bool> (alive), this] (int k) { if (! w.expired()) playKit (k); }) : nullptr); q.addSectionHeader ("Los riddims, en el secuenciador de esta maquina"); const auto n = romwaves::riddimNames(); for (int i = 0; i < n.size(); ++i) { if (i > 0 && i % 22 == 0) q.addColumnBreak(); q.addItem (juce::String (i + 1).paddedLeft ('0', 2) + "  " + n[i], [w = std::weak_ptr<bool> (alive), this, i] { if (! w.expired()) { riddimNow = i; playRiddim (i); } }); } return q; }
// el riddim entero: sus sonidos (32 golpes, notas de bajo y acordes, a 12 bits y 40 kHz) en un ALL_SNDS.SET, sus 10 partes y la cancion en un ALL_SEQS.ALL, y la maquina los carga de disquete
// el riddim en las canciones de la M1: S0 la cancion entera (sus compases repetidos, en patrones) y las demas, una parte cada una. 8 pistas: dos de bateria, bajo y cinco para lo demas
struct M1Loader final : juce::Thread { std::function<void()> f; explicit M1Loader (std::function<void()> g) : Thread ("Riddim M1"), f (std::move (g)) {} ~M1Loader() override { stopThread (30000); } void run() override { f(); } };
void M1Processor::playRiddim (int index)
{
    if (! ok.load() || working()) return; { const juce::ScopedLock l (lock); text = "La M1 prepara el riddim en su secuenciador..."; } auto t = std::make_unique<M1Loader> ([this, index]
    {
        rid::Score s; if (! romwaves::riddim (index, s)) return; const auto loud = romwaves::riddimLoudness (s); const juce::String title (juce::CharPointer_UTF8 (s.name.c_str()));
        struct Hit { int track, note; float want; }; std::map<std::pair<int, int>, Hit> drum; std::array<int, rid::kChannels> track; track.fill (-1); std::array<int, 8> program {}; std::array<float, 8> want {}; std::array<int, 8> channel; channel.fill (-1); program = { 9, 29, 0, 0, 0, 0, 0, 0 };
        for (int c = 0; c < rid::Bass; ++c) { std::set<int> notes; for (const auto& p : s.parts) for (const auto& n : p.n[(size_t) c]) notes.insert (n.note); for (int n : notes) { float g = 1; const auto sound = romwaves::drumSound (s, c, n, g); if (const auto* d = romwaves::drumOf (true, sound)) { const Hit h { d->program == 9 ? 0 : 1, d->note, romwaves::soundLoudness (sound, 60) * g * s.gain[(size_t) c] / d->loud }; drum[{ c, n }] = h; want[(size_t) h.track] = std::max (want[(size_t) h.track], h.want); } } }
        // cinco pistas para acordes y melodias: si hay mas canales que pistas, comparten las que llevan el mismo programa y luego los que nunca suenan a la vez
        std::vector<std::pair<int, int>> count; for (int c = rid::Bass; c < rid::kChannels; ++c) { int n = 0; for (const auto& p : s.parts) n += (int) p.n[(size_t) c].size(); if (n > 0) count.push_back ({ c == rid::Bass ? 1 << 30 : n, c }); } std::sort (count.rbegin(), count.rend()); int used = 2;
        for (auto [n, c] : count) { juce::ignoreUnused (n); const auto& p = romwaves::kM1Programs[(int) romwaves::roleOf (s, c)]; const float w = loud[(size_t) c] / p.loud * (c == rid::Bass ? 2.0f : 1.0f); int t = -1; for (int i = 3; i < used; ++i) if (program[(size_t) i] == p.number && c != rid::Bass) t = i; if (t < 0 && used < 8) { t = used++; program[(size_t) t] = p.number; } if (t < 0) continue; track[(size_t) c] = t; want[(size_t) t] = std::max (want[(size_t) t], w); }
        std::vector<float> w; for (int t = 0; t < used; ++t) if (want[(size_t) t] > 0) w.push_back (want[(size_t) t]); std::sort (w.begin(), w.end()); const float top = w.empty() ? 1 : std::max (0.0001f, w[w.size() * 6 / 10]);
        rid::M1Song base; base.bpm = s.bpm; base.program = program; for (size_t t = 0; t < 8; ++t) { base.volume[t] = want[t] > 0 ? juce::jlimit (5, 99, juce::roundToInt (62 * want[t] / top)) : 0; base.pan[t] = t < 3 ? 5 : 12; }
        // efecto 1, una sala corta para bateria y bajo; efecto 2, el eco de tres corcheas en semicorchea del dub con su reverb, para lo demas
        { const int echo = juce::jlimit (1, 500, juce::roundToInt (45000 / s.bpm)); base.fx = { 5, 25, 9, 9, 22, 22, 50, 50, 0x0f, 12, 0, 40, 10, 30, 0, 0, 0, (uint8_t) (echo & 255), (uint8_t) (echo >> 8), 38, 40, 30, 14, 10, 40 }; }
        const auto fill = [&] (rid::M1Song& o, const rid::Part& p, int from) { for (int c = 0; c < rid::kChannels; ++c) { const int g = rid::grid (s, p, c, 48); for (const auto& n : p.n[(size_t) c]) { rid::Note x { from * 192 + rid::place (s, n.tick, 48, g), juce::jlimit (1, 511, juce::roundToInt (n.len / 4.0)), n.note, n.vel }; int t = track[(size_t) c]; if (c < rid::Bass) { const auto it = drum.find ({ c, n.note }); if (it == drum.end()) continue; t = it->second.track; x.note = it->second.note; x.vel = juce::jlimit (1, 127, juce::roundToInt ((float) n.vel * std::min (1.0f, std::sqrt (it->second.want / std::max (0.0001f, want[(size_t) t]))))); x.len = std::max (x.len, 12); } if (t >= 0) o.track[(size_t) t].push_back (x); } } };
        std::vector<rid::M1Song> songs; rid::M1Song all = base; all.name = title.substring (0, 10).toStdString(); int bars = 0; for (auto [i, times] : s.song) for (int r = 0; r < times && i >= 0 && i < (int) s.parts.size(); ++r) { const auto& p = s.parts[(size_t) i]; if (bars + p.bars > 250) break; fill (all, p, bars); bars += p.bars; } all.bars = bars; songs.push_back (std::move (all));
        std::vector<size_t> order; for (size_t i = 0; i < s.parts.size(); ++i) if (! juce::String (juce::CharPointer_UTF8 (s.parts[i].name.c_str())).containsIgnoreCase ("bater")) order.push_back (i); for (size_t i : order) if (songs.size() < 10) { const auto& p = s.parts[i]; auto o = base; o.name = p.name.substr (0, 10); for (auto& ch : o.name) if ((ch & 0x80) != 0) ch = ' '; o.bars = p.bars; fill (o, p, 0); songs.push_back (std::move (o)); }
        const juce::ScopedLock l (lock); finish(); auto ram = m.ram; while (! rid::m1Write (ram, songs) && songs.size() > 1) songs.pop_back(); m.ram = ram; boot(); const auto press = [this] (int r, int b) { m.key (r, b, true); m.run (rom90::M1Machine::kClock / 14); m.key (r, b, false); m.run (rom90::M1Machine::kClock / 5); };
        press (1, 4); m.run (rom90::M1Machine::kClock / 2); for (int i = 0; i < 12 && m.text (1).rfind ("R/P", 0) != 0; ++i) press (6, 4); press (2, 3); for (int i = 0; i < 10 && m.text (0).rfind ("SONG0", 0) != 0; ++i) press (2, 1); press (3, 4); m.sent.clear(); playing = 0; trackChannel = 0;
        text = "Riddim " + title + ": START/STOP toca la cancion (S0, " + juce::String (bars) + " compases); S1 a S" + juce::String ((int) songs.size() - 1) + ", cada parte";
    }); t->startThread(); maker = std::move (t);
}
void Mpc60Processor::playRiddim (int i)
{
    work ([this, i] (Maker& k)
    {
        rid::Score s; if (! romwaves::riddim (i, s)) return false; const auto kit = romwaves::riddimKit (s, xstudio::userBank, 40000, 2.4); auto c = rid::chop (s, kit, 40000, 31, 12.4); using namespace rom90; std::array<int, 34> used {}; std::vector<int> drum (c.chops.size(), -1); int tom = 0, perc = 0; float top = 0.0001f; for (const auto& x : c.chops) top = std::max (top, x.gain);
        for (size_t q = 0; q < c.chops.size(); ++q) { const int ch = c.chops[q].channel; const int want = ch == rid::Kick ? Bass : ch == rid::Snare ? Snare1 : ch == rid::Clap ? Snare2 : ch == rid::Hat ? HihatClosed : ch == rid::OpenHat ? HihatOpen : ch == rid::Rolls && tom < 4 ? Tom1 + tom++ : ch == rid::Perc && perc < 4 ? Perc1 + perc++ : ch == rid::Shout ? Crash1 : -1; if (want >= 0 && ! used[(size_t) want]) { drum[q] = want; used[(size_t) want] = 1; } }
        used[HihatMedium] = 1; if (used[HihatClosed] == 0) used[HihatClosed] = 1; used[HihatOpen] = 1; int next = Drum1; for (auto& d : drum) if (d < 0) { while (next < Mpc60Drums && used[(size_t) next]) ++next; if (next >= Mpc60Drums) { next = Snare1; while (next < Mpc60Drums && used[(size_t) next]) ++next; } if (next < Mpc60Drums) { d = next; used[(size_t) next] = 1; } }
        Sounds snd; std::vector<int> level (32, 0); const auto event = [] (int d) { return d < Snare1 ? 0 : d - 2; }; for (size_t q = 0; q < c.chops.size(); ++q) { const int d = drum[q]; if (d < 0) continue; Mpc60Sound x; x.name = c.chops[q].name; x.drum = d; x.data.resize (c.chops[q].s.l.size()); for (size_t n = 0; n < x.data.size(); ++n) x.data[n] = (float) c.chops[q].s.l[n] / 32768 * 0.9f; auto& l = level[(size_t) event (d)]; l = std::max (l, juce::jlimit (3, 127, juce::roundToInt (118 * c.chops[q].gain / top))); if (d == HihatClosed) { auto y = x; y.drum = HihatMedium; y.name = "Hat medio"; y.data.resize (y.data.size() * 3 / 4); snd.push_back (std::move (y)); } snd.push_back (std::move (x)); }
        std::vector<rid::Mpc60Seq> seqs; for (size_t p = 0; p < s.parts.size(); ++p) { rid::Mpc60Seq q; q.name = s.parts[p].name; q.bars = s.parts[p].bars; q.bpm = s.bpm; q.level.fill (0x66); q.pan.fill (0x40); std::array<int, rid::kChannels> track; track.fill (-1); std::array<int, rid::kChannels> step {}; for (int ch = 0; ch < rid::kChannels; ++ch) step[(size_t) ch] = rid::grid (s, s.parts[p], ch, 96); for (int ch = 0; ch < rid::kChannels; ++ch) for (const auto& x : c.chops) if (x.channel == ch && track[(size_t) ch] < 0) { track[(size_t) ch] = (int) q.tracks.size(); q.tracks.push_back (rid::channelName (ch)); }
            for (const auto& h : c.parts[p]) { const auto& x = c.chops[(size_t) h.chop]; const int d = drum[(size_t) h.chop]; if (d >= 0) q.hits.push_back ({ rid::place (s, h.tick, 96, step[(size_t) x.channel]), track[(size_t) x.channel], event (d), h.vel, d == HihatOpen ? 127 : d == HihatClosed ? 0 : 64, h.len / 2 }); } seqs.push_back (std::move (q)); }
        std::vector<std::pair<int, int>> song; for (auto [a, b] : s.song) if (a >= 0 && a < (int) seqs.size()) song.push_back ({ a, b }); if (k.threadShouldExit()) return false; k.key (KStop); k.key (KMain); if (! k.sounds (snd, true, &level)) return false; notes (false);
        const auto keep = std::move (m.disk); const bool was = m.diskIn; m.disk = mpc60Disk ("ALL_SEQS", "ALL", rid::mpc60All (seqs, song)); m.diskIn = true; k.wait (0.3); const bool good = k.file (".ALL", "Load All"); m.disk = keep; m.diskIn = was; k.wait (0.3); if (! good) return false;
        k.key (KTempo); k.key (KUp); k.key (KUp); for (int t = 0; t < 4 && m.text (1).find ("SEQUENCE") == std::string::npos; ++t) { m.wheel (1); k.wait (0.15); } k.key (KMain); k.key (0x52, 0.5); ready = "Riddim " + juce::String (juce::CharPointer_UTF8 (s.name.c_str())) + juce::String (kits::tag (s.kit)) + ": PLAY START toca la cancion; MAIN SCREEN y la rueda, cada parte"; return true;
    }, "La MPC60 carga el riddim: sonidos, secuencias y cancion...");
}
// un kit del usuario en los 32 sonidos de la MPC60 (12,9 segundos): el banco 1, con la bateria en sus pads de siempre; el banco 2, los del B en orden
Mpc60Processor::Sounds Mpc60Processor::userKit (int kit, std::vector<int>& level, std::vector<std::pair<juce::String, juce::String>>* where)
{
    using namespace rom90; Sounds out; level.assign (32, 0); if (! juce::isPositiveAndBelow (kit, (int) kits::all().size())) return out; const auto& k = kits::all()[(size_t) kit]; std::array<bool, 34> used {}; used[HihatMedium] = true; double left = 12.7; float top = 0.01f; for (const auto& p : k.pads) top = std::max (top, p.gain);
    static constexpr int first[] = { Tom1, Tom2, Tom3, Tom4, Perc1, Perc2, Perc3, Perc4, Ride1, Ride2, Crash2, Crash1 }; struct Put { const kits::Pad* p; int drum; double seconds; }; std::vector<Put> v;
    for (const auto& p : k.pads) { int d = p.is ("kick") ? Bass : p.is ("snare") ? Snare1 : p.is ("snare2") ? Snare2 : p.is ("hat") ? HihatClosed : p.is ("ohat") ? HihatOpen : p.is ("crash") ? Crash1 : -1; if (d >= 0 && used[(size_t) d]) d = -1; if (d < 0) { if (p.pad < 16) { for (int x : first) if (! used[(size_t) x] && (x != Crash1 || k.find ({ "crash" }) == nullptr)) { d = x; break; } } else for (int x = Drum1; x < Mpc60Drums; ++x) if (! used[(size_t) x]) { d = x; break; } } if (d < 0) continue; used[(size_t) d] = true; v.push_back ({ &p, d, std::min ((double) p.seconds, p.is ("loop") ? (double) p.seconds / std::max (1.0f, p.bars) : p.pad < 16 ? p.is ("bass") ? 0.8 : 0.5 : 0.6) }); }
    if (const auto* o = k.find ({ "ohat" }); o != nullptr && ! used[Crash2]) v.push_back ({ o, Crash2, std::min ((double) o->seconds, 0.45) });      // el hat abierto, tambien en un pad suyo
    // primero los golpes; los loops, de a un compas, mientras quepan
    std::stable_sort (v.begin(), v.end(), [] (const Put& a, const Put& b) { return a.p->is ("loop") < b.p->is ("loop"); });
    for (auto& x : v)
    {
        if (x.seconds > left && x.p->is ("loop")) x.seconds /= 2; if (x.seconds > left) continue; const auto s = kits::load (*x.p); if (s == nullptr) continue; const auto f = rid::fit (*s, 40000, x.seconds); Mpc60Sound z; z.name = juce::String (juce::CharPointer_UTF8 (x.p->name.c_str())).substring (0, 16).toStdString(); z.drum = x.drum; z.data.resize (f.l.size()); for (size_t i = 0; i < f.l.size(); ++i) z.data[i] = (float) f.l[i] / 32768 * 0.95f; left -= (double) f.l.size() / 40000;
        const int e = x.drum < Snare1 ? 0 : x.drum - 2; level[(size_t) e] = std::max (level[(size_t) e], juce::jlimit (8, 127, juce::roundToInt (120 * x.p->gain / top))); if (x.drum == HihatClosed) { auto y = z; y.drum = HihatMedium; y.name = "Hat medio"; left -= (double) y.data.size() / 40000; out.push_back (std::move (y)); }
        if (where != nullptr) where->push_back ({ juce::String (kDrumNames[x.drum]), juce::String (z.name) }); out.push_back (std::move (z));
    }
    return out;
}
void Mpc60Processor::playKit (int i) { work ([this, i] (Maker& k) { std::vector<int> level; const auto s = userKit (i, level); if (s.empty()) return false; const bool g = k.sounds (s, true, &level); if (g) { notes (false); ready = "Kit " + kits::names()[i] + ": BANK 1 la bateria, BANK 2 lo demas"; } return g; }, "La MPC60 carga el kit de un disquete..."); }
void Mpc60Processor::loadKit() { work ([this] (Maker& k) { const bool g = k.sounds (factoryKit()); if (g) notes (false); return g; }, "Cargando los 34 sonidos de serie..."); }
void Mpc60Processor::loadRiddim()
{
    if (! riddim) return; auto s = riddim(); if (s.empty()) return; const size_t room = rom90::kMpc60Samples / std::max<size_t> (1, s.size()); size_t spare = 0; for (auto& x : s) spare += room - std::min (room, x.data.size()); const size_t most = room + spare / s.size(); int i = 0;
    for (auto& x : s) { x.drum = drumOfPad ((3 - (i & 15) / 4) * 4 + (i & 15) % 4, false); ++i; if (x.data.size() > most) { x.data.resize (most); for (size_t f = 0; f < most / 6; ++f) x.data[most - 1 - f] *= (float) f / (float) (most / 6); } }
    work ([this, s] (Maker& k) { const bool g = k.sounds (s, true); if (g) notes (true); return g; }, "Cargando los sonidos del riddim en los pads...");
}
static std::vector<float> readAt40k (const juce::File& f, double maxSeconds)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f)); if (r == nullptr || r->lengthInSamples < 32) return {}; const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * maxSeconds)); juce::AudioBuffer<float> b ((int) juce::jmax (1u, r->numChannels), n + 8); b.clear(); r->read (&b, 0, n, 0, true, true); std::vector<float> x ((size_t) n + 8); for (int c = 0; c < b.getNumChannels(); ++c) for (size_t i = 0; i < x.size(); ++i) x[i] += b.getSample (c, (int) i) / (float) b.getNumChannels();
    if (r->sampleRate > 41000) { juce::IIRFilter q; for (int k = 0; k < 2; ++k) { q.setCoefficients (juce::IIRCoefficients::makeLowPass (r->sampleRate, 17500, k ? 1.3 : 0.54)); q.reset(); q.processSamples (x.data(), (int) x.size()); } } std::vector<float> o ((size_t) ((double) n * 40000 / r->sampleRate)); juce::LagrangeInterpolator li; li.process (r->sampleRate / 40000, x.data(), o.data(), (int) o.size()); return o;
}
void Mpc60Processor::loadSound (int drum, const juce::File& f)
{
    auto x = readAt40k (f, 6); if (x.size() < 32) { text = "No pude leer " + f.getFileName(); return; } float pk = 1e-5f; for (float v : x) pk = std::max (pk, std::abs (v)); for (float& v : x) v *= 0.85f / pk; const auto name = f.getFileNameWithoutExtension().retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -").trim().substring (0, 16).toStdString();
    work ([this, x, name, drum] (Maker& k) { const auto keep = std::move (m.disk); const bool was = m.diskIn; m.disk = rom90::mpc60Disk ("SONIDO", "SND", rom90::mpc60Sound (name.empty() ? "Sonido" : name, x)); m.diskIn = true; k.wait (0.3); const bool g = k.file (".SND", "Load a Sound", drum); m.disk = keep; m.diskIn = was; k.wait (0.3); return g; }, "Cargando " + f.getFileName() + " en " + kDrumNames[drum] + "...");
}
bool Mpc60Processor::insertDisk (const juce::File& f) { juce::MemoryBlock b; if (! f.loadFileAsData (b) || b.getSize() < 600000 || b.getSize() > 1000000) return false; const auto* d = static_cast<const uint8_t*> (b.getData()); const juce::ScopedLock l (lock); m.disk.assign (d, d + b.getSize()); m.disk.resize (rom90::kMpc60Disk); m.diskIn = true; return true; }
void Mpc60Processor::blankDisk() { const juce::ScopedLock l (lock); m.disk = rom90::mpc60Blank(); m.diskIn = true; } void Mpc60Processor::eject() { const juce::ScopedLock l (lock); m.diskIn = false; } juce::MemoryBlock Mpc60Processor::diskImage() { const juce::ScopedLock l (lock); return { m.disk.data(), m.disk.size() }; }
void Mpc60Processor::feed (const juce::File& f) { auto x = readAt40k (f, 30); const juce::ScopedLock l (lock); feeding = rom90::mpc60Emphasis (x); feedAt = feeding.empty() ? -1 : 0; }
void Mpc60Processor::tick (float* c) { if (const int i = feedAt.load(); i >= 0) { const bool more = i < (int) feeding.size(); m.input = more ? feeding[(size_t) i] * inputLevel.load() * 0.6f : 0; feedAt = more ? i + 1 : -1; } else m.input = emphasis (external.read (rate, Mpc::kRate)) * inputLevel.load() * 0.75f; m.tick (c); const float v = volume.load() * volume.load() * 1.25f; c[0] *= v; c[1] *= v; }
void Mpc60Processor::key (const Ev& e) { if (e.row >= 300) { if (e.row == 300) m.wheel (e.bit); else m.panel (0xb0, 0, (uint8_t) e.bit); } else if (e.row >= 200) { const int v = e.down ? juce::jlimit (1, 127, (int) e.bit) : 0; m.pad (e.row - 200, v); if (v > 0) m.panel (0xa0, (uint8_t) (e.row - 200), (uint8_t) v); }      // la presion: con TIMING CORRECT hundida, repite
    else m.key (e.row, e.down); }
void Mpc60Processor::midiIn (const juce::MidiMessage& e, int at)
{
    if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.isController() && e.getControllerNumber() == 7) { volume = (float) e.getControllerValue() / 127; return; }
    // Sus sonidos escuchan el canal 16. Con una pista de bateria activa, todo lo que llega va ahi; con una pista que toca otra maquina (otro canal),
    // solo los pads del controlador (canal 10): lo demas entra tal cual y el sistema lo graba y lo manda por MIDI OUT al canal de la pista.
    const bool drums = trackChannel == 16 || trackChannel == 0 || e.getChannel() == 10;
    if (e.isNoteOnOrOff())
    {
        // BANK 1/2 vale tambien para el controlador: en el banco 2, sus pads y teclas pulsan los pads del panel (cualquier nota: cada controlador trae las suyas).
        // Asi toca siempre lo que esta en ese banco, con cualquier programa o proyecto cargado, y se graba igual que tocando la maquina
        const auto n = (size_t) e.getNoteNumber(); const bool on = e.isNoteOn(), keys = e.getChannel() == 10 || (fromKeys && e.getChannel() != 16);
        if (const int was = padOf[n]; was > 0) { m.pad (was - 1, 0); padOf[n] = 0; if (! on) { marks.off ((int) n); return; } }
        if (on && drums && keys && m.led (10)) { const int d = bankPad ((int) n), p = (3 - d / 4) * 4 + d % 4; padOf[n] = (uint8_t) (p + 1); marks.on (1, p, (int) n); m.pad (p, e.getVelocity()); m.panel (0xa0, (uint8_t) p, e.getVelocity()); return; }
        if (n >= 84 && n < 100 && m.version112() && m.dram[0xb5b2 + n] == 0) m.dram[0xb5b2 + n] = (uint8_t) (17 + n - 84);      // DR01-DR16, aunque la memoria venga de antes
        if (drums) mark ((int) n, on);
        if (on) sentTo[n] = (uint8_t) (0x90 | (drums ? 15 : e.getChannel() - 1));
        m.midi (0, sentTo[n]); m.midi (0, (uint8_t) n); m.midi (0, on ? e.getVelocity() : (uint8_t) 0);
    }
    else if (e.isController() || e.isPitchWheel()) for (int i = 0; i < 3; ++i) m.midi (0, i == 0 ? (uint8_t) ((e.getRawData()[0] & 0xf0) | (drums ? 15 : e.getChannel() - 1)) : e.getRawData()[i]);
}
// el pad del panel que tiene el sonido de esa nota (segun su tabla de notas), para encenderlo
void Mpc60Processor::mark (int note, bool on)
{
    if (! on) { marks.off (note); return; } const int v = m.version112() ? m.dram[0xb5b2 + (size_t) note] : 0; if (v == 0) return;
    for (int b = 0; b < 2; ++b) for (int p = 0; p < 16; ++p) { const int d = drumOfPad (p, b == 1); if ((d < rom90::Snare1 ? 1 : d - 1) == v) { marks.on (b, p, note); return; } }
}
void Mpc60Processor::midiOut (juce::MidiBuffer& out, int n)
{
    if ((++looked & 15) == 0) if (const auto s = m.text (0); s.find ("Play/Record") != std::string::npos) trackChannel = std::atoi (m.text (4).substr (5, 2).c_str());
    for (; ! m.midiOut[0].empty(); m.midiOut[0].pop_front()) outBytes.push (m.midiOut[0].front(), out, juce::jmax (0, n - 1)); m.midiOut[1].clear();
}
// el realce de su entrada (el inverso del filtro que pone al tocar)
float Mpc60Processor::emphasis (float y) { constexpr float a = float (0x9e227) / (1 << 20), b0 = float (0x5b708) / (1 << 20), b1 = float (0x645d) / (1 << 20), k = 19.0f / 16; empX = ((y - a * empY) / k - b1 * empX) / b0; empY = y; return empX; }
void Mpc60Processor::prepareTrack (int channel)
{
    if (setter != nullptr && setter->busy()) return; if (channel > 0 && m.led (13)) { text = "Para la secuencia (STOP) antes de preparar una pista"; return; } setter.reset();
    xstudio::SequencerPanel p; p.text = [this] (int l) { return juce::String (m.text (l)); }; p.key = [this] (int k, bool d) { press (k, d); }; p.wheel = [this] (int n) { turn (n); }; p.ready = [this] { return running() && ! working() && m.text (0).find ("Play/Record") != std::string::npos; };
    setter = std::make_unique<xstudio::TrackSetter> (p, channel, [this] (juce::String s) { text = s; });
}
juce::File Mpc60Processor::kitFolder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("XStudio").getChildFile ("Sonidos MPC60"); }
void Mpc60Processor::exportKit()
{
    const auto d = kitFolder(), mark = d.getChildFile ("version 2.txt"); if (mark.existsAsFile() && d.getNumberOfChildFiles (juce::File::findFiles, "*.wav") >= 34) return; const auto kit = factoryKit(); if (kit.empty()) return; d.createDirectory(); int extra = 33;
    for (auto& s : kit)
    {
        int pad = 0; for (int i = 0; i < 32 && pad == 0; ++i) if (drumOfPad ((3 - (i & 15) / 4) * 4 + i % 4, i > 15) == s.drum) pad = i + 1; if (pad == 0) pad = extra++;
        const auto f = d.getChildFile (juce::String (pad).paddedLeft ('0', 2) + " " + s.name + ".wav"); auto o = std::make_unique<juce::FileOutputStream> (f); if (! o->openedOk()) continue; o->setPosition (0); o->truncate();
        juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (o.get(), 40000, 1, 16, {}, 0)); if (wr == nullptr) continue; o.release(); const float* ch[1] { s.data.data() }; wr->writeFromFloatArrays (ch, 1, (int) s.data.size());
    }
    mark.replaceWithText ("Los 34 sonidos de serie de la MPC60, para la MPC3000 y la libreria. El numero es el pad.\r\n");
}
void Mpc60Processor::transport (bool play) { tap (play ? KPlayStart : KStop, 0); }
// el tempo se escribe en su pantalla TEMPO, como a mano: hasta el campo Master, los numeros y ENTER
struct Mpc60Processor::Tempo final : private juce::Timer
{
    Mpc60Processor& p; std::vector<int> keys; int held = -1, tries = 0; bool there = false; Tempo (Mpc60Processor& o, double bpm) : p (o) { const int t = juce::jlimit (300, 3000, juce::roundToInt (bpm * 10)); if (t >= 1000) keys.push_back (digit (t / 1000)); for (int k : { digit (t / 100 % 10), digit (t / 10 % 10), (int) KDot, digit (t % 10), (int) KEnter, (int) KMain }) keys.push_back (k); push (KTempo); startTimer (80); }
    ~Tempo() override { stopTimer(); if (held >= 0) p.press (held, false); } void push (int k) { p.press (k, true); held = k; }
    void timerCallback() override
    {
        if (held >= 0) { p.press (held, false); held = -1; return; } if (p.m.text (0).find ("Tempo") == std::string::npos && ! there) { if (++tries > 12) stopTimer(); return; }
        if (! there) { const int at = p.m.cursorCell(); if (at != 2 * 40 + 29 && ++tries < 24) { push (at > 2 * 40 + 29 ? KUp : KDown); return; } there = true; } if (keys.empty()) { stopTimer(); return; } push (keys.front()); keys.erase (keys.begin());
    }
};
void Mpc60Processor::setTempo (double bpm) { if (! running() || working() || m.led (13)) return; tempo.reset(); tempo = std::make_unique<Tempo> (*this, bpm); }
juce::MemoryBlock Mpc60Processor::take() { std::vector<uint8_t> s; { const juce::ScopedLock l (lock); if (ok.load()) s = m.snapshot(); }      // comprimirla tarda: ya sin parar su sonido
    juce::MemoryBlock b; if (s.empty()) return b; { juce::MemoryOutputStream o (b, false); juce::GZIPCompressorOutputStream z (o, 3); z.write (s.data(), s.size()); } return b; }
bool Mpc60Processor::put (const juce::MemoryBlock& b) { juce::MemoryInputStream i (b, false); juce::GZIPDecompressorInputStream z (i); juce::MemoryBlock d; z.readIntoMemoryBlock (d); const auto* p = static_cast<const uint8_t*> (d.getData()); const std::vector<uint8_t> v (p, p + d.getSize()); const juce::ScopedLock l (lock); if (! ok.load() || v.empty()) return false; const bool g = m.restore (v); if (g) { text = ready; settled = true; if (m.led (13)) { m.key (KStop, true); m.key (KStop, false); } } return g; }
void Mpc60Processor::saveMemory() { if (! ok.load() || ! settled || working()) return; const auto b = take(); if (b.getSize() == 0) return; memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (b.getData(), b.getSize()); }
void Mpc60Processor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("MPC60"); if (const auto b = take(); b.getSize() > 0) t.setProperty ("maquina", b.toBase64Encoding(), nullptr); t.setProperty ("volumen", volume.load(), nullptr); t.setProperty ("contraste", contrast.load(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void Mpc60Processor::setStateInformation (const void* d, int n) { const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("MPC60")) return; juce::MemoryBlock b; if (b.fromBase64Encoding (t["maquina"].toString()) && b.getSize() > 0) { maker.reset(); put (b); } volume = (float) t.getProperty ("volumen", 0.8); contrast = (float) t.getProperty ("contraste", 0.5); }

//============================================================================== M1
// la primera vez: se enciende, se le abre el filtro de exclusivos con sus teclas, recibe su banco de fabrica por MIDI y se preparan las ondas; despues abre al momento
struct M1Processor::Maker final : public juce::Thread
{
    M1Processor& p; std::vector<uint8_t> bank; juce::File file; bool waves; Maker (M1Processor& o, std::vector<uint8_t> b, juce::File f, bool w) : juce::Thread ("M1"), p (o), bank (std::move (b)), file (std::move (f)), waves (w) {} ~Maker() override { stopThread (30000); }
    void wait (double s) { for (int i = 0, n = (int) (s * 100); i < n && ! threadShouldExit(); ++i) p.m.run (rom90::M1Machine::kClock / 100); } void key (int r, int b) { p.m.key (r, b, true); wait (0.1); p.m.key (r, b, false); wait (0.2); }
    void run() override
    {
        if (! bank.empty())
        {
            const juce::ScopedLock l (p.lock); p.m.reset(); wait (4); key (1, 5); for (int i = 0; i < 30 && p.m.text (0).find ("MIDI FILTERING") == std::string::npos; ++i) key (6, 5); key (6, 3); for (int i = 0; i < 4 && p.m.text (1).find ("EXCL:ENA") == std::string::npos; ++i) key (2, 0); key (1, 2); for (auto b : bank) p.m.midi (b); wait (juce::jmax (6.0, (double) bank.size() * 10 / 31250 + 5)); key (0, 4); key (2, 0); key (2, 1); key (1, 2); key (2, 0); key (2, 1); p.shown = 0;
        }
        if (waves && ! threadShouldExit())
        {
            { const juce::ScopedLock l (p.lock); p.text = "Preparando las ondas (solo la primera vez)..."; } std::vector<int16_t> w; const bool good = sounds() && rom90::makeM1Waves (p.m.rom(), sounds(), w, [this] { return threadShouldExit(); }); const juce::ScopedLock l (p.lock); if (threadShouldExit()) return;
            if (good) { file.getParentDirectory().createDirectory(); file.replaceWithData (w.data(), w.size() * 2); p.m.pcm = std::move (w); } else { p.text = "Su sistema esta en marcha, pero sin ondas: faltan sus 8 ROM de sonido"; return; }
        }
        const juce::ScopedLock l (p.lock); if (! threadShouldExit()) p.text = p.ready();
    }
};
M1Processor::M1Processor() : RomProcessor ("M1") { load ({}); }
M1Processor::~M1Processor() { seq.reset(); maker.reset(); saveMemory(); }
juce::String M1Processor::ready() const { return names.isEmpty() ? "Su sistema original (rev. 19). Falta su banco de fabrica (.syx)" : "Su sistema original (rev. 19) y sus 100 programas y 100 combinaciones; ondas de la Kingston (faltan sus 8 ROM de sonido)"; }
void M1Processor::midiOut (juce::MidiBuffer& out, int n)
{
    // lo que tocan sus pistas; los cambios de programa y volumen que manda al entrar en SEQ cambiarian el sonido elegido en las otras maquinas
    juce::MidiBuffer all; for (uint8_t b : m.sent) { if (b == 0xfa || b == 0xfb) playing = 1; else if (b == 0xfc) playing = 0; outBytes.push (b, all, juce::jmax (0, n - 1)); } m.sent.clear();
    for (const auto e : all) { const int s = e.data[0] & 0xf0; if (s == 0xc0 || s == 0xf0 || (s == 0xb0 && e.data[1] == 7)) continue; out.addEvent (e.data, e.numBytes, e.samplePosition); }
}
void M1Processor::sequencer (int want)
{
    if (seq != nullptr && seq->busy()) return; seq.reset(); seq = std::make_unique<M1Sequencer> (trackChannel, want); seq->text = [this] (int l) { return juce::String (m.text (l)); }; seq->key = [this] (int r, int b, bool d) { press (r, b, d); }; seq->mode = [this] { return m.mode(); }; seq->ready = [this] { return running() && ! working(); }; seq->running = [this] { return playing.load() != 0; }; seq->tell = [this] (juce::String s) { text = s; }; seq->go();
}
void M1Processor::boot() { m.reset(); m.run ((int) (3.4 * rom90::M1Machine::kClock)); }
void M1Processor::load (const juce::File& f)
{
    maker.reset(); const juce::StringArray h { "m1", "korg" }; std::vector<uint8_t> hi, lo, bank; if (! (MachineFiles::rom (0x397bce2d, h, hi, f) && MachineFiles::rom (0x4e33fc09, h, lo, f))) { text = "Falta el sistema de la M1 (rev. 19: IC23 e IC32, 64 KB cada una): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    names.clear(); if (MachineFiles::m1Factory (bank, f))
    {
        // los nombres, para los menus: cada bloque son 7 datos con sus bits altos delante
        for (int code : { 0x4c, 0x4d }) for (size_t i = 0; i + 6 < bank.size(); ++i) if (bank[i] == 0xf0 && bank[i + 1] == 0x42 && bank[i + 3] == 0x19 && bank[i + 4] == code) { std::vector<uint8_t> d; for (size_t k = i + 6; k < bank.size() && bank[k] != 0xf7; k += 8) for (size_t j = 1; j < 8 && k + j < bank.size() && bank[k + j] != 0xf7; ++j) d.push_back ((uint8_t) (bank[k + j] | (bank[k] >> (j - 1) & 1) << 7)); const size_t size = code == 0x4c ? 143 : 124; for (size_t n = 0; n < 100; ++n) { juce::String s; for (size_t c = 0; c < 10; ++c) { const auto x = n * size + c < d.size() ? d[n * size + c] : 32; s += juce::String::charToString ((juce::juce_wchar) (x >= 32 && x < 127 ? x : 32)); } names.add (s.trim()); } break; }
        if (names.size() != 200) names.clear();
    }
    juce::MemoryBlock mb; bool kept = false; const auto file = MachineFiles::privateFolder().getChildFile ("m1-ondas-" + juce::String (variant()) + "c.bin"); juce::MemoryBlock w; const bool have = file.loadFileAsData (w) && w.getSize() == (4u << 20);
    { const juce::ScopedLock l (lock); m.loadSystem (hi, lo); if (memoryFile().loadFileAsData (mb) && mb.getSize() == m.ram.size()) { std::memcpy (m.ram.data(), mb.getData(), mb.getSize()); kept = true; } else std::fill (m.ram.begin(), m.ram.end(), (uint8_t) 0); if (have) std::memcpy (m.pcm.data(), w.getData(), w.getSize()); if (kept || names.isEmpty()) boot(); ok = true; text = ready(); }
    if ((! kept && ! names.isEmpty()) || ! have) { text = "Encendiendo la M1 y cargando su banco de fabrica (solo la primera vez)..."; auto t = std::make_unique<Maker> (*this, kept || names.isEmpty() ? std::vector<uint8_t>() : bank, file, ! have); t->startThread(); maker = std::move (t); }
}
void M1Processor::factory() { std::vector<uint8_t> bank; if (! ok.load() || working() || ! MachineFiles::m1Factory (bank)) return; text = "Cargando su banco de fabrica..."; maker.reset(); auto t = std::make_unique<Maker> (*this, bank, juce::File(), false); t->startThread(); maker = std::move (t); }
bool M1Processor::sendSysex (const juce::File& f) { juce::MemoryBlock mb; f.loadFileAsData (mb); const auto s = MachineFiles::sysex (mb.getData(), mb.getSize()); if (s.empty()) return false; const juce::ScopedLock l (lock); for (auto b : s) m.midi (b); return true; }
void M1Processor::program (int n) { shown = juce::jlimit (0, 199, n); RomProcessor::press (302, shown, true); }
void M1Processor::key (const Ev& e)
{
    if (e.row < 8) { m.key (e.row, e.bit, e.down); return; } if (e.row == 300) { m.midi (0xe0); m.midi ((uint8_t) (e.bit & 127)); m.midi ((uint8_t) (e.bit >> 7 & 127)); } else if (e.row == 301) { m.midi (0xb0); m.midi (1); m.midi ((uint8_t) e.bit); }
    else if (e.row == 302 && m.mode() == 2 && (playing.load() != 0 || (m.leds & 0x2000) != 0)) { m.midi ((uint8_t) (0xc0 | ((juce::jmax (1, trackChannel.load()) - 1) & 15))); m.midi ((uint8_t) (e.bit % 100)); }      // grabando o tocando no se sale de la cancion: cambia el programa de su pista
    else if (e.row == 302) { const bool combi = e.bit >= 100; if ((m.mode() == 1) != combi || m.mode() == 2) { m.key (combi ? 0 : 1, combi ? 4 : 2, true); m.release = 3200; m.after = e.bit % 100; } else { m.midi (0xc0); m.midi ((uint8_t) (e.bit % 100)); } }
}
void M1Processor::midiIn (const juce::MidiMessage& e, int at)
{
    if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.getRawDataSize() < 1 || (e.getRawData()[0] >= 0xf8 && ! (e.isMidiClock() || e.isMidiStart() || e.isMidiStop() || e.isMidiContinue()))) return; if (e.isProgramChange()) shown = juce::jlimit (0, 99, e.getProgramChangeNumber()) + (m.mode() == 1 ? 100 : 0);
    // en PROG solo escucha su canal global (el 1); en COMBI y SEQ, cada canal va a su parte
    for (int i = 0; i < e.getRawDataSize(); ++i) m.midi (i == 0 && e.getChannel() > 0 && m.mode() == 0 ? (uint8_t) (e.getRawData()[0] & 0xf0) : e.getRawData()[i]);
}
// guardada a mitad de una grabacion, su memoria queda como llena: antes se para como con START/STOP
void M1Processor::finish() { if (m.mode() != 2 || (playing.load() == 0 && (m.leds & 0x2000) == 0)) return; for (bool on : { true, false }) { m.key (3, 3, on); m.run ((int) ((on ? 0.08 : 0.8) * rom90::M1Machine::kClock)); } m.sent.clear(); playing = 0; }
void M1Processor::saveMemory() { if (! ok.load() || working()) return; const juce::ScopedLock l (lock); finish(); memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (m.ram.data(), m.ram.size()); }
void M1Processor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("M1"); { const juce::ScopedLock l (lock); if (ok.load()) finish(); if (ok.load()) t.setProperty ("ram", juce::Base64::toBase64 (m.ram.data(), m.ram.size()), nullptr); } t.setProperty ("programa", shown, nullptr); t.setProperty ("volumen", m.volume.load(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void M1Processor::setStateInformation (const void* d, int n) { const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("M1")) return; juce::MemoryOutputStream o; if (juce::Base64::convertFromBase64 (o, t["ram"].toString()) && o.getDataSize() == m.ram.size()) { const juce::ScopedLock l (lock); std::memcpy (m.ram.data(), o.getData(), o.getDataSize()); if (ok.load()) boot(); } m.volume = (float) t.getProperty ("volumen", 0.8); program ((int) t["programa"]); }
