#include "plugin/EmuSounds.h"
#include "plugin/RomWaves.h"
#include "../../../RomStudio/src/plugin/RomProcessors.h"
#include "core/RealSounds.h"

namespace emu
{
using namespace kingston; namespace rw = romwaves;
const std::vector<Sound>& sounds()
{
    static const std::vector<Sound> v {
        { "DX100 Solid Bass", rw::Dx100, 24, Bass, true }, { "M1 SynthBass1", rw::M1, 36, Bass, true }, { "DX100 SyntheBass", rw::Dx100, 25, Bass, true }, { "PROTEUS MiniMoogBass", rw::Proteus, 8, Bass, true }, { "DX100 Mono Bass", rw::Dx100, 26, Bass, true }, { "M1 Fretless", rw::M1, 6, Bass, true },
        { "DX100 SynthBass1", rw::Dx100, 129, Bass, true }, { "U-110 Synth Bass", rw::U110, 26, Bass, true }, { "DX100 RubberBand", rw::Dx100, 156, Bass, true }, { "M1 SynthBass2", rw::M1, 56, Bass, true }, { "U-110 Fing Bass", rw::U110, 22, Bass, true }, { "PROTEUS Fat Boy Bass", rw::Proteus, 150, Bass, true },
        { "M1 Piano 16", rw::M1, 1, Piano, false }, { "U-110 Brt Piano", rw::U110, 1, Piano, false }, { "M1 Piano 8", rw::M1, 41, Piano, false }, { "PROTEUS Bright Piano", rw::Proteus, 161, Piano, false },
        { "DX100 Clav 1", rw::Dx100, 150, Clav, false }, { "M1 Clav", rw::M1, 61, Clav, false }, { "DX100 NewElectro", rw::Dx100, 7, Clav, false }, { "M1 E.Piano 1", rw::M1, 11, Clav, false }, { "U-110 E.Piano", rw::U110, 6, Clav, false },
        { "M1 Organ 2", rw::M1, 17, Organ, false }, { "DX100 Club Organ", rw::Dx100, 14, Organ, false }, { "M1 Organ 1", rw::M1, 67, Organ, false }, { "U-110 E.Organ", rw::U110, 32, Organ, false },
        { "PROTEUS Guitar Mutes", rw::Proteus, 173, Guitar, false }, { "U-110 Mute Sw EG", rw::U110, 17, Guitar, false }, { "M1 PickGuitar", rw::M1, 74, Guitar, false }, { "DX100 Jazz Guit", rw::Dx100, 20, Guitar, false },
        { "PROTEUS SectionHorns", rw::Proteus, 148, Brass, false }, { "M1 Brass 1", rw::M1, 2, Brass, false }, { "U-110 Brass", rw::U110, 42, Brass, false }, { "DX100 Hard Brass", rw::Dx100, 31, Brass, false }, { "M1 SynthBrass", rw::M1, 92, Brass, false },
        { "PROTEUS OrchestraHit", rw::Proteus, 151, Hit, false },
        { "M1 Solo Sax", rw::M1, 22, Sax, true }, { "U-110 Sax", rw::U110, 38, Sax, true }, { "PROTEUS Alto Sax", rw::Proteus, 167, Sax, true }, { "M1 Pan Flute", rw::M1, 8, Sax, true }, { "DX100 Mono Lead", rw::Dx100, 57, Sax, true },
        { "M1 Kalimba", rw::M1, 25, Bell, false }, { "PROTEUS Marimba", rw::Proteus, 180, Bell, false }, { "DX100 HeiferBell", rw::Dx100, 71, Bell, false }, { "M1 BottleBell", rw::M1, 5, Bell, false }, { "PROTEUS Steel Drums", rw::Proteus, 141, Bell, false }, { "U-110 Marimba", rw::U110, 13, Bell, false },
        { "M1 Strings", rw::M1, 27, Strings, false }, { "PROTEUS Hall Strings", rw::Proteus, 1, Strings, false }, { "U-110 Strings", rw::U110, 30, Strings, false },
        { "HR-16", rw::Hr16, -1, Kit, false }, { "TR-707", rw::Tr707, -1, Kit, false }, { "MPC60", rw::Mpc60, -1, Kit, false } };
    return v;
}
juce::File folder() { const auto e = juce::SystemStats::getEnvironmentVariable ("KINGSTON_EMU_CACHE", {}); return e.isNotEmpty() ? juce::File (e) : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XStudio").getChildFile ("Kingston maquinas"); }
static juce::File fileOf (const juce::String& name) { return folder().getChildFile (juce::File::createLegalFileName (name) + ".k9e"); }
static const char* const kMark = "K9E1";
// la Proteus se grabo con ondas prestadas; si despues aparecen sus 8 ROM de sonido, se graba otra vez con las suyas
static juce::File proteusMark() { return folder().getChildFile ("proteus con sus ondas.txt"); }
bool mayRenew() { return ! proteusMark().existsAsFile(); }
bool ready() { for (auto& s : sounds()) if (! fileOf (s.name).existsAsFile()) return false; return true; }

bool load (const std::string& source, Sample& out)
{
    if (source.rfind ("EMU/", 0) != 0) return false; const juce::String s (source.substr (4)); const auto name = s.upToFirstOccurrenceOf ("#", false, false); const int key = s.containsChar ('#') ? s.fromFirstOccurrenceOf ("#", false, false).getIntValue() : -1;
    const auto in = fileOf (name).createInputStream(); char mark[4] {}; if (in == nullptr || in->read (mark, 4) != 4 || std::memcmp (mark, kMark, 4) != 0) return false; const bool kit = in->readInt() != 0;
    for (int n = in->readInt(); --n >= 0 && ! in->isExhausted();)
    {
        Zone z; z.rate = in->readFloat(); z.root = in->readFloat(); const int loop = in->readInt(), len = in->readInt(); if (len <= 0 || len > (1 << 22)) return false; const int note = juce::roundToInt (z.root);
        if (kit && key >= 0 && note != key) { in->skipNextBytes ((juce::int64) len * 2); continue; }
        std::vector<juce::int16> d ((size_t) len); if (in->read (d.data(), len * 2) != len * 2) return false; z.data.resize ((size_t) len); for (size_t i = 0; i < d.size(); ++i) z.data[i] = (float) (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) d[i]) / 32767.0f;
        z.loop = loop >= 0; z.loopStart = juce::jmax (0, loop); if (kit) { if (key >= 0) z.root = 60; else z.key = (float) note; } out.zones.push_back (std::move (z));
    }
    out.user = true; return ! out.zones.empty();
}
Patch patch (const Sound& s)
{
    Patch q; q.name = s.name; q.source = std::string ("EMU/") + s.name; q.volume = 0.6f; q.mono = s.mono; q.k[kSustain] = 1; q.k[kRelease] = s.role == Strings ? 0.4f : s.role == Kit ? 0.3f : 0.18f; q.oneShot = s.role == Kit; if (s.role == Kit) q.padNote = 36; if (s.role == Bass) q.padNote = 36; return q;
}
void dress (Project& p, int seed)
{
    static const auto by = [] { std::array<std::vector<const Sound*>, kRoles> r; for (auto& s : sounds()) r[(size_t) s.role].push_back (&s); return r; }();
    auto pick = [&] (Role r, int n) { const auto& v = by[(size_t) r]; return v[(size_t) (n % (int) v.size())]; };
    auto keep = [] (Patch& c, const std::string& source, const std::string& name) { c.engine = Engine::Rompler; c.source = source; c.source2.clear(); c.rom.clear(); c.name = name.substr (0, 40); c.k[kTune] = 0.5f; };
    // la caja: una maquina por riddim, con sus propios golpes; percusion y redobles, de la MPC60 y la HR-16
    static const char* const kits[3] = { "HR-16", "TR-707", "MPC60" }; const std::string kit = kits[seed % 3]; static const std::pair<int, const char*> parts[5] = { { 36, "Bombo" }, { 38, "Caja" }, { 39, "Palmas" }, { 42, "Hat" }, { 46, "Hat Abierto" } };
    for (int i = 0; i < 5; ++i) keep (p.ch[(size_t) i], "EMU/" + kit + "#" + std::to_string (parts[i].first), std::string (parts[i].second) + " " + kit);
    for (int i : { 5, 6 }) { auto& c = p.ch[(size_t) i]; const char* k = i == 5 ? "MPC60" : seed % 2 ? "TR-707" : "HR-16"; if (c.source.find ("Kit") != std::string::npos) keep (c, std::string ("EMU/") + k, (i == 5 ? std::string ("Percusion ") : std::string ("Redobles ")) + k); }
    for (int i = 8; i < kChannels; ++i)
    {
        auto& c = p.ch[(size_t) i]; if (c.engine != Engine::Rompler || c.source.rfind ("D50P/", 0) == 0) continue;      // el D-50 ya es su emulacion
        const juce::String s (c.source), n (c.name); auto has = [&] (const char* w) { return s.containsIgnoreCase (w) || n.containsIgnoreCase (w); };
        Role r = i == 8 ? Bass : has ("orquesta") ? Hit : has ("organ") ? Organ : has ("clavi") || has ("wurlitzer") || has ("cp80") || has ("electrico") ? Clav : has ("guitarra") ? Guitar : has ("saxo") || has ("trompeta") || has ("flauta") ? Sax : has ("cuerdas") && ! has ("piano") ? Strings : has ("pizzicato") || has ("campana") || has ("marimba") || has ("agogo") ? Bell : has ("metales") || has ("vientos") || has ("stab") || has ("trombon") ? Brass : Piano;
        const auto* t = pick (r, r == Bass ? seed : seed / 2 + (r == Brass || r == Sax ? 1 : 0)); keep (c, std::string ("EMU/") + t->name, t->name); if (r == Piano) { c.k[kDecay] = juce::jmax (c.k[kDecay], 0.5f); } else if (r != Bass && r != Clav) c.k[kSustain] = 1; if (r == Bass || r == Sax) c.mono = true;
    }
}
//------------------------------------------------------------------------------ grabar las maquinas
void Baker::run()
{
    std::vector<uint8_t> chip; const bool renew = mayRenew() && xstudio::MachineFiles::rom (0xecb30a59, { "proteus", "emu", "e-mu" }, chip);
    if (ready() && ! renew) return; folder().createDirectory();
    for (int m : { rw::Tr707, rw::Hr16, rw::Dx100, rw::Mpc60, rw::U110, rw::Proteus, rw::M1 }) { if (threadShouldExit()) return; bool missing = renew && m == rw::Proteus; for (auto& s : sounds()) missing = missing || (s.machine == m && ! fileOf (s.name).existsAsFile()); if (missing && ! machine (m) && ! threadShouldExit()) problems.add (rw::kIds[m]); }
    tell ({}); done = true;
}
bool Baker::machine (int m)
{
    constexpr int kBlock = 64; constexpr double kRate = 44100; const juce::String id (rw::kIds[m]); tell ("Preparando los sonidos de " + id + " para los riddims (solo la primera vez)..."); auto p = rw::make (m, " riddims"); p->setRateAndBufferSizeDetails (kRate, kBlock); p->prepareToPlay (kRate, kBlock);
    juce::AudioBuffer<float> b (2, kBlock); std::vector<float> take; bool keep = false; auto run = [&] (double sec, const juce::MidiMessage* e = nullptr) { for (int k = 0, n = juce::jmax (1, (int) (sec * kRate / kBlock)); k < n && ! threadShouldExit(); ++k) { juce::MidiBuffer q; if (e && k == 0) q.addEvent (*e, 0); p->processBlock (b, q); if (keep) for (int i = 0; i < kBlock; ++i) take.push_back (0.5f * (b.getSample (0, i) + b.getSample (1, i))); } };
    // que termine de encender y de montar sus ondas
    auto busy = [&] { const auto s = p->status(); return s.startsWith ("Preparando") || s.startsWith ("Encendiendo") || s.startsWith ("Cargando"); }; for (int i = 0; i < 2400 && busy() && ! threadShouldExit(); ++i) wait (50); run (m == rw::Dx100 || m == rw::Hr16 ? 9 : 5); if (! p->running() || busy()) return false; if (m == rw::Mpc60) static_cast<Mpc60Processor*> (p.get())->loadKit(); for (int i = 0; i < 2400 && busy() && ! threadShouldExit(); ++i) wait (50); run (1);
    bool good = true;
    for (auto& s : sounds())
    {
        if (s.machine != m || threadShouldExit()) continue; const bool kit = s.role == Kit; if (! kit)
        {
            auto screen = [&] { return m == rw::Dx100 ? juce::String (static_cast<Dx100Processor*> (p.get())->m.text()) : m == rw::M1 ? juce::String (static_cast<M1Processor*> (p.get())->m.text (0)) : m == rw::U110 ? juce::String (static_cast<U110Processor*> (p.get())->m.lcd.text()) : juce::String (static_cast<ProteusProcessor*> (p.get())->m.lcd.text()); };
            auto ask = [&] { if (m == rw::Dx100) static_cast<Dx100Processor*> (p.get())->voiceNow (s.program); else if (m == rw::M1) { const auto pc = juce::MidiMessage::programChange (1, s.program); run (0.1, &pc); } else p->setCurrentProgram (s.program); run (1.5); };
            // no se graba nada hasta que su pantalla dice que es ese programa
            const auto want = p->getProgramName (s.program).trim().substring (0, 9); ask(); for (int i = 0; i < 6 && ! screen().contains (want) && ! threadShouldExit(); ++i) { if (i % 2) ask(); else run (1.5); } run (0.5); if (heard) heard (s.name, screen()); if (! screen().contains (want)) { good = false; continue; }
        }
        std::vector<int> notes; if (kit) { std::set<int> all; for (bool perc : { false, true }) for (auto& h : kitHits (perc)) all.insert (h.note); notes.assign (all.begin(), all.end()); } else if (s.role == Bass) notes = { 28, 33, 38, 43, 48, 55 }; else notes = { 43, 50, 57, 64, 71, 78 };
        const bool held = s.role == Strings || s.role == Brass || s.role == Sax || s.role == Organ; const double hold = kit ? 0.12 : held ? 2.6 : 2.0; std::vector<Zone> zones; float peak = 0;
        for (int n : notes)
        {
            const auto on = juce::MidiMessage::noteOn (1, n, (juce::uint8) 110), off = juce::MidiMessage::noteOff (1, n); take.clear(); keep = true; run (hold, &on); if (kit) run (n == 49 || n == 51 ? 2.0 : n == 46 ? 1.0 : 0.7, &off); keep = false; if (! kit) run (0.02, &off); run (kit ? 0.15 : s.role == Strings ? 1.6 : 0.7); if (threadShouldExit()) return false;
            float top = 0; for (float v : take) top = juce::jmax (top, std::abs (v)); if (top < 0.004f) continue;
            // desde el golpe: fuera el silencio de antes; al final, un fundido corto
            size_t a = 0; while (a < take.size() && std::abs (take[a]) < top * 0.02f) ++a; a = a > 32 ? a - 32 : 0; Zone z; z.data.assign (take.begin() + (long) a, take.end()); for (size_t i = 0; i < 32 && i < z.data.size(); ++i) z.data[i] *= (float) i / 32; z.rate = (float) kRate; z.root = (float) n;
            if (kit) { size_t e = z.data.size(); while (e > 2000 && std::abs (z.data[e - 1]) < top * 0.002f) --e; z.data.resize (e); }
            if (held) { const size_t len = z.data.size(), from = (size_t) (kRate * 1.0), fade = (size_t) (kRate * 0.35); if (len > from + fade * 2) { for (size_t i = 0; i < fade; ++i) { const float t = (float) i / (float) fade; auto& v = z.data[len - fade + i]; v = v * std::sqrt (1 - t) + z.data[from - fade + i] * std::sqrt (t); } z.loop = true; z.loopStart = (int) from; } }
            else for (size_t i = 0, f = juce::jmin<size_t> (1500, z.data.size()); i < f; ++i) z.data[z.data.size() - 1 - i] *= (float) i / (float) f;
            peak = juce::jmax (peak, top); zones.push_back (std::move (z));
        }
        if (zones.size() < (kit ? 8u : 3u)) { good = false; continue; }      // muda: mejor sin ella
        juce::MemoryOutputStream o; o.write (kMark, 4); o.writeInt (kit); o.writeInt ((int) zones.size()); for (auto& z : zones) { float own = 0; for (float v : z.data) own = juce::jmax (own, std::abs (v)); const float g = 0.9f / (kit ? own : peak); o.writeFloat (z.rate); o.writeFloat (z.root); o.writeInt (z.loop ? z.loopStart : -1); o.writeInt ((int) z.data.size()); for (float v : z.data) o.writeShort ((short) juce::jlimit (-32767, 32767, juce::roundToInt (v * g * 32767))); }
        fileOf (s.name).replaceWithData (o.getData(), o.getDataSize());
    }
    if (m == rw::Proteus && good && static_cast<ProteusProcessor*> (p.get())->m.originalWaves) proteusMark().replaceWithText ("Grabada con sus 8 ROM de sonido");
    return good;
}
}
