#include "RomProcessors.h"
using xstudio::MachineFiles;

//============================================================================== DX100
Dx100Processor::Dx100Processor() : RomProcessor ("DX100") { load ({}); }
Dx100Processor::~Dx100Processor() { saveMemory(); }
void Dx100Processor::load (const juce::File& f)
{
    std::vector<uint8_t> os; if (! MachineFiles::rom (0xc3ed7c86, { "dx100", "dx 100", "dx27" }, os, f)) { text = "Falta el sistema del DX100 (v1.1, 32 KB): elige su carpeta en \"Carpeta ROM...\""; ok = false; return; }
    const juce::ScopedLock l (lock); m.loadRom (os); juce::MemoryBlock mb; if (memoryFile().loadFileAsData (mb) && mb.getSize() == m.nvram.size()) std::memcpy (m.nvram.data(), mb.getData(), mb.getSize()); else m.factoryMemory(); reset(); text = "Sistema original 1.1, 192 voces de fabrica"; ok = true;
}
void Dx100Processor::saveMemory() { if (! ok.load()) return; const juce::ScopedLock l (lock); memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (m.nvram.data(), m.nvram.size()); }
void Dx100Processor::tick (float* c)
{
    m.tick (c); const float v = volume.load() * 2.4f; c[0] *= v; c[1] *= v; const double was = ready; ready += 1 / rom90::Dx100Machine::kRate;
    // tras el saludo de la pantalla se entra solo en modo PLAY, con la primera voz
    if (was < 5.6 && ready >= 5.6) m.key (0, 5, true); if (was < 5.7 && ready >= 5.7) m.key (0, 5, false); if (was < 5.8 && ready >= 5.8) { for (uint8_t b : waiting) m.cpu.serialIn (b); waiting.clear(); if (slot < 0) for (uint8_t b : { 0xc0, 1, 0xc0, 0 }) m.cpu.serialIn (b); /* pedir la que ya esta puesta no la carga */ }
    if (slot >= 0 && ready > 5.9 && --slotAt <= 0) { if (slotAt == 0) { slotWas = m.nvram[0x739 + 95]; m.nvram[0x739 + 95] = (uint8_t) slot; m.nvram[0x72f] = m.nvram[0x730] = m.nvram[0x731] = 1; m.cpu.serialIn (0xc0); m.cpu.serialIn (119); } if (slotAt < -5600) { m.nvram[0x739 + 95] = slotWas; slot = -1; } }
}
void Dx100Processor::preset (int v) { if (v < 0 || v > 191) return; current = v; press (0, 5, true); juce::Timer::callAfterDelay (80, [w = std::weak_ptr<bool> (alive), this, v] { if (w.expired()) return; press (0, 5, false); const juce::ScopedLock l (lock); if (slot >= 0 && slotAt < 0) m.nvram[0x739 + 95] = slotWas; slot = v; slotAt = 3000; }); }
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
    m.loadRoms (o, a, b, c, r); m.setBpm (100); text = "Sistema original, 16 sonidos de fabrica y cartucho M-64C"; ok = true;
}
void Tr707Processor::saveMemory() { if (! ok.load()) return; juce::MemoryBlock b; { const juce::ScopedLock l (lock); b.append (m.nvram.data(), m.nvram.size()); b.append (m.cartridge.data(), m.cartridge.size()); } memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (b.getData(), b.getSize()); }
namespace { struct Note { int note, voice; bool second; int key; }; using T = rom90::Tr707Machine;
// notas GM -> sonido y, para grabar en vivo (TAP WRITE), su tecla
constexpr Note kNotes[] = { { 36, T::Bass, false, 0 }, { 35, T::Bass, true, 1 }, { 38, T::Snare, false, 2 }, { 40, T::Snare, true, 3 }, { 41, T::LowTom, false, 4 }, { 43, T::LowTom, false, 4 }, { 45, T::MidTom, false, 5 }, { 47, T::MidTom, false, 5 }, { 48, T::HiTom, false, 6 }, { 50, T::HiTom, false, 6 }, { 37, T::Rim, false, 7 }, { 56, T::Rim, true, 8 }, { 39, T::Clap, false, 9 }, { 54, T::Clap, true, 10 }, { 42, T::Hat, true, 11 }, { 44, T::Hat, true, 12 }, { 46, T::Hat, false, 13 }, { 49, T::Crash, false, 14 }, { 57, T::Crash, false, 14 }, { 51, T::Ride, false, 15 }, { 53, T::Ride, false, 15 }, { 59, T::Ride, false, 15 } }; constexpr int kOut[T::Voices] = { 36, 38, 41, 45, 48, 37, 39, 42, 49, 51 }; }
void Tr707Processor::midiIn (const juce::MidiMessage& e, int)
{
    if (e.isMidiStart()) { m.hostStart(); return; } if (e.isMidiStop()) { m.hostStop(); return; } if (e.isMidiClock()) { m.hostClock(); return; }
    const bool writing = m.legend (6) && m.running(); if (e.isNoteOnOrOff()) for (auto& n : kNotes) if (n.note == e.getNoteNumber()) { if (writing) m.key (n.key, e.isNoteOn()); else if (e.isNoteOn()) m.hit (n.voice, n.second, e.getFloatVelocity()); else m.key (n.key, false); break; }
    if (e.isController()) { const int c = e.getControllerNumber(); const float v = (float) e.getControllerValue() / 127; if (c >= 70 && c <= 77) m.level[(size_t) (c - 70)] = v; else if (c == 7) m.volume = v; }
}
void Tr707Processor::after (int at) { if (const auto h = m.newHits) { m.newHits = 0; for (int i = 0; i < T::Voices; ++i) if (h >> i & 1) recorder.note (kOut[i], 100, at); } }
void Tr707Processor::transport (bool play) { if (play != m.running()) tap (play ? T::Start : T::Stop); }
void Tr707Processor::getStateInformation (juce::MemoryBlock& d)
{
    juce::ValueTree t ("TR707"); { const juce::ScopedLock l (lock); if (ok.load()) { t.setProperty ("ram", juce::Base64::toBase64 (m.nvram.data(), m.nvram.size()), nullptr); t.setProperty ("cartucho", juce::Base64::toBase64 (m.cartridge.data(), m.cartridge.size()), nullptr); } }
    for (int i = 0; i < T::Voices; ++i) { const auto n = juce::String (i); const auto k = (size_t) i; t.setProperty ("l" + n, m.level[k].load(), nullptr); t.setProperty ("t" + n, m.tune[k].load(), nullptr); t.setProperty ("d" + n, m.decay[k].load(), nullptr); t.setProperty ("f" + n, m.fx[k].load(), nullptr); }
    for (auto [n, p] : { std::pair { "volumen", &m.volume }, { "acento", &m.accent }, { "tempo", &m.tempo }, { "shuffle", &m.shuffle }, { "ataque", &m.attack }, { "sd", &m.snappySd }, { "hh", &m.snappyHh } }) t.setProperty (n, p->load(), nullptr); t.setProperty ("sigue", m.followsHost(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o);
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
void Hr16Processor::midiIn (const juce::MidiMessage& e, int)
{
    if (e.getRawDataSize() < 1) return; if (e.isController()) { if (e.getControllerNumber() == 7) volume = (float) e.getControllerValue() / 127; else if (e.getControllerNumber() == 70) m.slider = e.getControllerValue() * 2; return; }
    uint8_t d[3] = { e.getRawData()[0], e.getRawDataSize() > 1 ? e.getRawData()[1] : (uint8_t) 0, e.getRawDataSize() > 2 ? e.getRawData()[2] : (uint8_t) 0 };
    if (e.isNoteOnOrOff())
    {
        // las notas GM que no trae de fabrica van a su pad equivalente
        static constexpr uint8_t alias[][2] = { { 36, 35 }, { 40, 38 }, { 43, 41 }, { 47, 45 }, { 50, 48 }, { 52, 49 }, { 57, 49 }, { 53, 51 }, { 59, 51 }, { 37, 65 }, { 54, 62 }, { 56, 67 }, { 70, 68 } }; for (auto& a : alias) if (a[0] == d[1]) { d[1] = a[1]; break; } if (! e.isNoteOn()) { d[0] = (uint8_t) (0x90 | (d[0] & 15)); d[2] = 0; }
    }
    if (d[0] < 0xf0) d[0] = (uint8_t) ((d[0] & 0xf0) | m.nvram[0x2c8]); for (int i = 0; i < juce::jmin (3, e.getRawDataSize()); ++i) m.cpu.serialIn (d[i]);
}
void Hr16Processor::after (int at) { if (const auto h = m.newHits) { static constexpr int n[16] = { 36, 38, 42, 39, 67, 68, 48, 45, 41, 43, 51, 49, 65, 62, 76, 77 }; m.newHits = 0; for (int i = 0; i < 16; ++i) if (h >> i & 1) recorder.note (n[i], 100, at); } }
void Hr16Processor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("HR16"); { const juce::ScopedLock l (lock); if (ok.load()) t.setProperty ("ram", juce::Base64::toBase64 (m.nvram.data(), m.nvram.size()), nullptr); } t.setProperty ("b", modelB, nullptr); t.setProperty ("volumen", volume.load(), nullptr); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void Hr16Processor::setStateInformation (const void* d, int n) { const auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("HR16")) return; setModel ((bool) t["b"]); juce::MemoryOutputStream o; if (juce::Base64::convertFromBase64 (o, t["ram"].toString()) && o.getDataSize() == m.nvram.size()) { const juce::ScopedLock l (lock); std::memcpy (m.nvram.data(), o.getData(), o.getDataSize()); if (ok.load()) m.reset(); } volume = (float) t.getProperty ("volumen", 0.8); }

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
