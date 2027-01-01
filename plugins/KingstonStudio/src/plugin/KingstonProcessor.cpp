#include "plugin/KingstonProcessor.h"
#include "../../../common/MachineFiles.h"
#include "core/AsrDisk.h"
#include "gui/Asr10Host.h"
#include "plugin/KingstonEditor.h"
#include "KingstonData.h"
#include "KingstonReal.h"
#include "core/RealSounds.h"
#include "core/AkaiDisk.h"
#include "core/FromRecord.h"
#include "plugin/RomWaves.h"
#include "plugin/Kits.h"

#include <cmath>
#include <set>

using namespace kingston;

namespace
{
    constexpr double kMaxSample = 60.0;      // segundos por muestra
    juce::String slug (const juce::String& s) { return juce::File::createLegalFileName (s).trim(); }
    std::vector<uint8_t> bytes (const juce::File& f, juce::int64 limit)
    {
        juce::MemoryBlock mb; if (f.getSize() > limit || ! f.loadFileAsData (mb)) return {};
        auto* d = static_cast<const uint8_t*> (mb.getData()); return { d, d + mb.getSize() };
    }
}

//============================================================================== busqueda de ROM y bancos en segundo plano
struct KingstonProcessor::Scanner final : public juce::Thread
{
    KingstonProcessor& p; juce::File root;
    std::shared_ptr<SampleBank> bank = std::make_shared<SampleBank>();
    std::vector<std::pair<juce::String, std::vector<FmVoice>>> fm;
    juce::String text; std::atomic<bool> done { false };
    Scanner (KingstonProcessor& o, juce::File r) : juce::Thread ("Kingston ROMs"), p (o), root (std::move (r)) {}
    ~Scanner() override { stopThread (20000); }

    std::vector<RomFile> roms; std::set<juce::String> seen; std::vector<RomPreset> presets;
    // ROM sueltas o dentro de .zip
    void collect (const juce::File& dir)
    {
        if (! dir.isDirectory() || ! seen.insert (dir.getFullPathName()).second) return;
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*", juce::File::findFiles))
        {
            if (threadShouldExit()) return; const auto f = e.getFile();
            if (f.hasFileExtension ("syx")) { syx (f); continue; } if (f.hasFileExtension ("mid")) { if (f.getSize() < (1 << 20)) { const auto b = bytes (f, 1 << 20); bankDump (b.data(), b.size()); } continue; }
            if (f.hasFileExtension ("zip") && f.getSize() < (64 << 20))
            {
                juce::ZipFile z (f);
                for (int i = 0; i < z.getNumEntries(); ++i)
                {
                    const auto* q = z.getEntry (i); if (q == nullptr || q->filename.contains ("__MACOSX") || q->uncompressedSize < 1024 || q->uncompressedSize > (1 << 20)) continue;
                    if (std::unique_ptr<juce::InputStream> in (z.createStreamForEntry (i)); in != nullptr) { juce::MemoryBlock mb; in->readIntoMemoryBlock (mb); auto* d = static_cast<const uint8_t*> (mb.getData()); if (! bankDump (d, mb.getSize())) roms.push_back ({ q->filename.fromLastOccurrenceOf ("/", false, false).toStdString(), { d, d + mb.getSize() } }); }
                }
            }
            else if (f.hasFileExtension ("bin;rom;ic;epm;eprom") && f.getSize() >= 1024 && f.getSize() <= (1 << 20)) roms.push_back ({ f.getFileName().toStdString(), bytes (f, 1 << 20) });
        }
    }
    std::shared_ptr<AkaiLibrary> akai = std::make_shared<AkaiLibrary>(); std::vector<RomPreset> akaiList;      // al final de la lista: son cientos de volumenes
    void akaiDisks (const juce::File& dir)      // CD-ROM de Akai en imagen (.iso): solo se lee el indice; cada sonido, cuando se usa
    {
        if (! dir.isDirectory() || ! seen.insert ("akai:" + dir.getFullPathName()).second) return; juce::Array<juce::File> all; dir.findChildFiles (all, juce::File::findFiles, true, "*.iso;*.img;*.akai"); all.sort();
        for (auto& f : all) { if (threadShouldExit()) return; if (f.getSize() < (1 << 20)) continue; if (auto d = AkaiDisk::open (f.getFullPathName().toStdString(), f.getFileNameWithoutExtension().toStdString())) akai->add (d); }
    }
    void akaiPresets()
    {
        int n = 0;
        for (auto& d : akai->all())
        {
            juce::String s (d->label()); const auto v = s.fromLastOccurrenceOf ("Volume ", false, true).retainCharacters ("0123456789"); s = v.isNotEmpty() && s.containsIgnoreCase ("akai") ? "CD " + v.substring (0, 2) : s.substring (0, 18);
            for (auto& e : d->entries())
            {
                if (! e.program && e.size > (e.sector ? 700000u : 100000u)) continue;
                Patch q; q.name = e.name.substr (0, 24); q.source = "AKAI/" + e.volume + "/" + (e.program ? "" : "~") + e.name; q.volume = 0.62f; q.k[kSustain] = 1; q.k[kRelease] = 0.22f; if (! e.program) { q.oneShot = true; q.k[kRelease] = 0.3f; }
                if (! e.program) q.name = "* " + q.name.substr (0, 22); akaiList.push_back ({ (e.sector ? "CD-ROM  " + juce::String (e.volume) : "AKAI " + s + "  " + juce::String (e.volume)).toStdString(), q }); ++n;
            }
        }
        juce::ignoreUnused (n);
        // tus golpes pasados por el sonido de la MPC60 y de la SP-1200 (de las dos solo hay sistema: los sonidos se les cargaban)
        for (auto [machine, color, clock] : { std::tuple ("AKAI MPC60", Color::MPC60, 0.5f), { "E-MU SP-1200", Color::SP1200, 0.5f } })
        {
            for (auto& q : p.presets) if (q.category == (color == Color::MPC60 ? "Bateria MPC60" : "Bateria SP1200")) presets.push_back ({ machine, q.patch });
            for (auto& d : akai->all()) for (auto& e : d->entries())
            {
                if (e.program || e.sector || e.size > 100000 || e.name.find ("-R") == e.name.size() - 2) continue; const juce::String v (e.volume); bool drums = false; for (auto* w : { "REMIX", "DRYKIT", "HOUSEDR", "KICK", "SN", "RYTH", "HIP K", "V.M.PER", "PERC", "TIMBAL", "CONGA", "DRUM", "POWERDR", "BEAT" }) drums = drums || v.contains (w); if (! drums) continue;
                Patch q; q.name = e.name.substr (0, 24); q.source = "AKAI/" + e.volume + "/~" + e.name; q.oneShot = true; q.color = color; q.clock = clock; q.volume = 0.62f; q.k[kRelease] = 0.3f; presets.push_back ({ machine, q });
            }
        }
    }
    void folder (const juce::File& dir, const std::string& machine)
    {
        collect (dir);
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*", juce::File::findFiles))
        {
            if (threadShouldExit()) return;
            const auto f = e.getFile(); std::string note;
            if (f.hasFileExtension ("syx;txt;zip;pdf;jpg;jpeg;png;webp;avif;mid;exe;dll;json")) continue;
            if (isAudio (f) && ! f.hasFileExtension ("wav"))
            {
                Sample s; Zone z; double r = 44100; if (! p.readAudio (f, z.data, r, kMaxSample)) continue;
                z.rate = (float) r; s.user = true; s.zones.push_back (std::move (z)); bank->add (machine + "/" + f.getFileNameWithoutExtension().toStdString(), std::move (s)); continue;
            }
            RomFile r { f.getFileName().toStdString(), bytes (f, 64 << 20) };
            if (! r.data.empty() && (machine == "DMX" || ! isMachineRom (r))) addRomFile (*bank, machine, r.name, r.data, note);
        }
    }
    // las muestras de verdad del M1 que tenga el usuario en un SoundFont (.sf2 con "M1" en el nombre): su Piano 16' sustituye al calculado en todos los presets y riddims
    void m1Original()
    {
        const auto keep = xstudio::MachineFiles::privateFolder(); juce::Array<juce::File> all; for (const auto& r : xstudio::MachineFiles::roots()) { r.findChildFiles (all, juce::File::findFiles, false, "*M1*.sf2"); for (const auto& e : juce::RangedDirectoryIterator (r, false, "*", juce::File::findDirectories)) if (e.getFile().getFileName().toLowerCase().removeCharacters (" -_").contains ("korgm1")) e.getFile().findChildFiles (all, juce::File::findFiles, true, "*.sf2"); }
        root.findChildFiles (all, juce::File::findFiles, true, "*M1*.sf2"); keep.findChildFiles (all, juce::File::findFiles, false, "*M1*.sf2"); std::set<juce::String> done1;
        for (const auto& f : all)
        {
            if (threadShouldExit()) return; if (f.getSize() > (64 << 20) || ! done1.insert (f.getFileName().toLowerCase()).second) continue; auto v = readSf2 (bytes (f, 64 << 20)); if (v.empty()) continue; if (f.getParentDirectory() != keep) { keep.createDirectory(); f.copyFileTo (keep.getChildFile (f.getFileName().containsIgnoreCase ("M1") ? f.getFileName() : "M1 " + f.getFileName())); }
            for (auto& i : v) { const juce::String n (i.name); if (i.transpose == 0 && n.containsIgnoreCase ("piano")) bank->add ("M1/Piano 16", i.sample); auto q = tonePreset (i.name); presets.insert (presets.begin(), { "KORG M1 (muestras originales)", q }); bank->add (q.source, std::move (i.sample)); }
        }
    }
    static Patch tonePreset (const std::string& name) { Patch q; q.name = name.substr (0, 24); q.source = "M1 ORIGINAL/" + name; q.volume = 0.62f; q.k[kDecay] = 0.62f; q.k[kSustain] = 0.12f; q.k[kRelease] = 0.2f; return q; }
    void machinesFromRoms()
    {
        std::vector<std::vector<uint8_t>> all; for (auto& r : roms) if (r.data.size() == 65536 || r.data.size() == 524288) all.push_back (r.data);
        // las dos PCM del D-50 y su sistema, entre todo lo encontrado
        for (size_t i = 0; i < all.size() && ! haveD50; ++i) if (all[i].size() == 65536) { std::vector<std::vector<uint8_t>> t { all[i] }; for (auto& q : all) if (q.size() == 524288) t.push_back (q); if (t.size() > 7) t.resize (7); if ((haveD50 = addD50 (*bank, t))) d50.setRoms (t); }
        readMachineRoms (roms, *bank, presets);
        for (auto& n : bank->names())
        {
            if (n.rfind ("D50/", 0) != 0) continue;
            Patch q; q.name = n.substr (4); q.source = n; q.k[kRelease] = 0.25f; q.k[kSustain] = 1; q.volume = 0.62f; presets.push_back ({ "ROLAND D-50 (ondas PCM)", q });
        }
    }
    D50Patches d50; std::vector<std::vector<uint8_t>> m1Banks;      // volcados de programas del M1
    // programas del M1 o patches del D-50, en .syx o en .mid; el mismo banco repetido cuenta una vez
    std::set<uint32_t> dumps;
    bool bankDump (const uint8_t* d, size_t n)
    {
        auto b = xstudio::MachineFiles::sysex (d, n); if (b.size() < 400) return false; const bool m1 = b[1] == 0x42 && b[3] == 0x19; if (! m1 && b[1] != 0x41) return false;
        if (! dumps.insert (xstudio::crc32 (b.data(), b.size())).second) return true; if (m1) { m1Banks.push_back (std::move (b)); return true; } return d50.addSysex (b) > 0;
    }
    void syx (const juce::File& f)
    {
        { const auto b = bytes (f, 1 << 20); if (bankDump (b.data(), b.size())) return; }
        auto v = parseFmSysex (bytes (f, 1 << 20));
        if (! v.empty() && fm.size() < 60) fm.emplace_back (f.getFileNameWithoutExtension(), std::move (v));
    }
    void run() override
    {
        for (auto& m : machines()) folder (root.getChildFile (juce::String (m)), m);
        collect (root); akaiDisks (root);
        // lo que ya encontraron las otras maquinas de XStudio
        const auto app = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
        collect (app.getChildFile ("XS-50").getChildFile ("roms")); collect (app.getChildFile ("XS-12 Turbo"));
        if (const auto dmx = app.getChildFile ("XS-81").getChildFile ("roms"); dmx.isDirectory()) folder (dmx, "DMX");
        // carpetas del escritorio con nombre de maquina
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory); std::set<juce::String> desks;
        juce::Array<juce::File> places { juce::File::getSpecialLocation (juce::File::userDesktopDirectory), home.getChildFile ("OneDrive").getChildFile ("Desktop") }; places.addArray (xstudio::MachineFiles::inside (xstudio::MachineFiles::roots())); places.addArray (xstudio::MachineFiles::inside (places));
        for (const auto& desk : places)
        {
            if (! desk.isDirectory() || ! desks.insert (desk.getFullPathName()).second) continue;
            for (const auto& e : juce::RangedDirectoryIterator (desk, false, "*", juce::File::findDirectories))
            {
                if (threadShouldExit()) return;
                const auto n = e.getFile().getFileName().toLowerCase().removeCharacters (" -_");
                for (auto* w : { "iso", "akai", "sample", "libreria" }) if (n.contains (w)) { akaiDisks (e.getFile()); break; }
                if (n.contains ("oberheim") || n.contains ("dmx")) { folder (e.getFile(), "DMX"); continue; }
                for (auto* w : { "korgm1", "korm1", "m1prom", "proteus", "u110", "707", "hr16", "dx100", "dx7", "dx21", "tx81", "yamaha", "d50", "sp12" }) if (n.contains (w)) { collect (e.getFile()); break; }
            }
        }
        machinesFromRoms(); m1Original(); for (auto& b : m1Banks) readM1Programs (b, roms, *bank, presets); akaiPresets();
        const int n = bank->userCount(); int voices = 0; for (auto& b : fm) voices += (int) b.second.size();
        text = n == 0 && voices == 0 && presets.empty() ? juce::String ("Sonidos propios (la carpeta ROMs esta vacia)") : juce::String ((int) (presets.size() + akaiList.size())) + " presets y " + juce::String (n) + " sonidos leidos de tus ROM" + (akai->all().empty() ? juce::String() : ", " + juce::String (akai->all().size()) + " discos de Akai") + (voices ? ", " + juce::String (voices) + " voces .syx" : juce::String());
        done = true;
    }
    bool haveD50 = false;
};

//============================================================================== instrumentos de los discos del ASR-10
// Archivo por instrumento en la carpeta de datos: cabecera de texto y las muestras a 16 bits. Se lee solo cuando un canal lo usa.
struct KingstonProcessor::AsrBaker final : public juce::Thread
{
    std::atomic<bool> done { false }, news { false }; juce::CriticalSection cs; juce::String text; juce::File folder = asrFolder();
    AsrBaker() : juce::Thread ("Kingston ASR-10") {}
    ~AsrBaker() override { stopThread (20000); }
    juce::String now() { const juce::ScopedLock l (cs); return text; }
    void tell (const juce::String& t) { const juce::ScopedLock l (cs); text = t; }
    void run() override
    {
        const auto env = juce::SystemStats::getEnvironmentVariable ("KINGSTON_ASR", {}); const auto f = env.isNotEmpty() ? juce::File (env) : asr10::Asr10Host::findRomFolder(); const auto set = asr10::Asr10Host::scanFolder (f);
        if (! set.complete()) { done = true; return; }
        std::vector<std::vector<uint8_t>> disks; juce::StringArray seen; auto images = set.osImages; std::vector<juce::File> order;
        for (auto& i : images) if (i.hasFileExtension ("img")) order.push_back (i);
        // primero el sistema mas nuevo: es el que arranca
        std::stable_sort (order.begin(), order.end(), [] (auto& a, auto& b) { const auto v = [] (const juce::File& x) { return x.getFileName().containsIgnoreCase ("OS v") ? x.getFileName().fromFirstOccurrenceOf ("OS v", false, true).getDoubleValue() : 0.0; }; return v (a) > v (b); });
        for (auto& i : order) if (seen.addIfNotAlreadyThere (i.getFileName())) disks.push_back (bytes (i, 4 << 20));
        std::vector<std::string> have; for (auto& x : folder.findChildFiles (juce::File::findFiles, false, "*.k9")) have.push_back (header (x).name);
        folder.createDirectory(); std::string err;
        bakeAsr (bytes (set.hi, 1 << 20), bytes (set.lo, 1 << 20), disks, have,
            [this] (const std::string& what, double v) { tell ("ASR-10: preparando " + juce::String (what) + " (" + juce::String (juce::roundToInt (v * 100)) + " %)"); return ! threadShouldExit(); },
            [this] (AsrInstrument&& i) { save (i); news = true; }, err);
        tell ({}); done = true;
    }
    void save (const AsrInstrument& i)
    {
        juce::MemoryOutputStream o; juce::String h; h << "K9 1\n" << juce::String (i.name) << "\n" << (i.kit ? 1 : 0) << "\n"; for (auto& r : i.regions) h << r.key << "=" << juce::String (r.name) << ";"; h << "\n";
        o << h; o.writeInt ((int) i.sample.zones.size());
        for (auto& z : i.sample.zones) { o.writeFloat (z.rate); o.writeFloat (z.root); o.writeInt (z.loop ? z.loopStart : -1); o.writeInt ((int) z.data.size()); for (float v : z.data) o.writeShort ((short) juce::jlimit (-32767, 32767, juce::roundToInt (v * 32767))); }
        folder.getChildFile (slug (i.name) + ".k9").replaceWithData (o.getData(), o.getDataSize());
    }
    static AsrInstrument header (const juce::File& f, juce::InputStream* in = nullptr)
    {
        AsrInstrument i; std::unique_ptr<juce::InputStream> own; if (in == nullptr) { own = f.createInputStream(); in = own.get(); } if (in == nullptr || in->readNextLine() != "K9 1") return i;
        i.name = in->readNextLine().toStdString(); i.kit = in->readNextLine() == "1"; for (auto& t : juce::StringArray::fromTokens (in->readNextLine(), ";", {})) if (t.contains ("=")) { AsrRegion r; r.key = t.getIntValue(); r.name = t.fromFirstOccurrenceOf ("=", false, false).toStdString(); i.regions.push_back (r); }
        return i;
    }
};
juce::File KingstonProcessor::asrFolder() { const auto e = juce::SystemStats::getEnvironmentVariable ("KINGSTON_ASR_CACHE", {}); return e.isNotEmpty() ? juce::File (e) : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XStudio").getChildFile ("Kingston ASR-10"); }
void KingstonProcessor::addAsr()
{
    romPresets.erase (std::remove_if (romPresets.begin(), romPresets.end(), [] (auto& r) { return r.machine.rfind ("ENSONIQ", 0) == 0; }), romPresets.end());
    auto files = asrFolder().findChildFiles (juce::File::findFiles, false, "*.k9"); files.sort();
    for (auto& f : files)
    {
        const auto i = AsrBaker::header (f); if (i.name.empty()) continue;
        Patch q; q.name = i.name; q.source = "ASR10/" + i.name; q.volume = 0.66f; q.k[kSustain] = 1; q.k[kRelease] = i.kit ? 0.3f : 0.27f; if (i.kit) q.oneShot = true; const auto l = juce::String (i.name); if (l.contains ("BASS") || l.contains ("MOOG")) q.mono = true;
        romPresets.push_back ({ "ENSONIQ ASR-10", q });
        if (i.kit) for (auto& r : i.regions) { auto d = q; d.name = r.name.size() < 5 ? i.name + " " + r.name : r.name; d.source = q.source + "#" + std::to_string (r.key); d.padNote = r.key; d.k[kVelocity] = 0.7f; romPresets.push_back ({ "ENSONIQ ASR-10: " + i.name, d }); }
    }
}
bool KingstonProcessor::loadAsr (const std::string& source, Sample& out) const      // "ASR10/NOMBRE" o "ASR10/NOMBRE#tecla"
{
    const auto cut = source.find ('#'); const juce::String name (source.substr (6, cut == std::string::npos ? cut : cut - 6)); const int key = cut == std::string::npos ? -1 : std::atoi (source.c_str() + cut + 1);
    const auto in = asrFolder().getChildFile (slug (name) + ".k9").createInputStream(); if (in == nullptr || AsrBaker::header ({}, in.get()).name.empty()) return false;
    for (int n = in->readInt(); --n >= 0 && ! in->isExhausted();)
    {
        Zone z; z.rate = in->readFloat(); z.root = in->readFloat(); const int ls = in->readInt(), len = in->readInt(); if (len <= 0 || len > (1 << 22)) return false; z.loop = ls >= 0; z.loopStart = juce::jmax (0, ls);
        if (key >= 0 && juce::roundToInt (z.root) != key) { in->skipNextBytes ((juce::int64) len * 2); continue; }
        std::vector<juce::int16> d ((size_t) len); if (in->read (d.data(), len * 2) != len * 2) return false; z.data.resize ((size_t) len); for (size_t i = 0; i < d.size(); ++i) z.data[i] = (float) (juce::int16) juce::ByteOrder::swapIfBigEndian ((juce::uint16) d[i]) / 32767.0f;
        out.zones.push_back (std::move (z));
    }
    out.user = true; return ! out.zones.empty();
}

//============================================================================== maquinas en vivo
void KingstonProcessor::addLive()
{
    for (int c = 1; c <= 8; ++c) { Patch q; q.name = "ASR-10 canal " + std::to_string (c); q.source = LiveRack::source (LiveRack::Asr, c).toStdString(); q.volume = 0.7f; romPresets.push_back ({ "EN VIVO (con su sistema)", q }); }
    for (int c = 1; c <= 16; ++c) { Patch q; q.name = "MIDI OUT canal " + std::to_string (c); q.source = LiveRack::outSource (c).toStdString(); romPresets.push_back ({ "SALIDA MIDI (otras maquinas)", q }); }
    for (int i : { LiveRack::Sp12, LiveRack::Dmx, LiveRack::D50, LiveRack::Cs01, LiveRack::Dx100, LiveRack::Tr707, LiveRack::Hr16, LiveRack::Proteus, LiveRack::U110, LiveRack::M1, LiveRack::Phatt, LiveRack::Triton, LiveRack::Emu3, LiveRack::Emu2, LiveRack::Mpc60, LiveRack::Mpc }) { Patch q; q.name = LiveRack::name (i); q.source = LiveRack::source (i, 1).toStdString(); q.volume = 0.7f; q.padNote = i == LiveRack::D50 || i == LiveRack::Cs01 || i == LiveRack::Dx100 || i == LiveRack::U110 || i >= LiveRack::Phatt ? 60 : 36; romPresets.push_back ({ "EN VIVO (con su sistema)", q }); }
}
void KingstonProcessor::useMachine (int m, int c)
{
    rack.start (m); for (auto& q : proj.ch) if (LiveRack::route (q.source) / 16 == m && LiveRack::route (q.source) >= 0) return;      // ya tiene canal
    for (auto& r : romPresets) if (const int x = LiveRack::route (r.patch.source); x >= 0 && x / 16 == m) { loadPreset (r.patch, c); return; }
}

//============================================================================== exportacion de pistas
struct KingstonProcessor::Exporter final : public juce::Thread
{
    std::shared_ptr<const Compiled> c; StemJob job; int pattern = 0; double bpm = 96;
    std::atomic<float> progress { 0 }; std::atomic<bool> done { false }; juce::String result;
    Exporter() : juce::Thread ("Kingston stems") {}
    ~Exporter() override { stopThread (20000); }
    void run() override
    {
        const auto& P = c->p;
        double ticks = 0;
        if (job.song && ! P.song.empty()) for (auto& s : P.song) ticks += (double) P.pats[(size_t) juce::jlimit (0, (int) P.pats.size() - 1, s.pattern)].length() * juce::jmax (1, s.repeats);
        else ticks = P.pats[(size_t) pattern].length();
        const auto main = (juce::int64) std::ceil (ticks / kPpq * 60.0 / bpm * job.rate), total = main + (juce::int64) (8 * job.rate);
        job.folder.createDirectory();
        std::vector<std::unique_ptr<juce::AudioFormatWriter>> w (18);
        juce::WavAudioFormat wav;
        auto open = [&] (size_t i, const juce::String& name)
        {
            const auto f = job.folder.getChildFile (slug (name) + ".wav"); f.deleteFile();
            if (auto out = f.createOutputStream()) { w[i].reset (wav.createWriterFor (out.get(), job.rate, 2, job.bits, {}, 0)); if (w[i] != nullptr) out.release(); }
            return w[i] != nullptr;
        };
        bool ok = open (17, "00 Mezcla") && open (16, "17 Efectos (delay y reverb)");
        int stems = 0;
        for (size_t i = 0; i < kChannels && ok; ++i)
        {
            bool used = false; for (auto& q : P.pats) used = used || ! q.notes[i].empty();
            if (used && ! P.ch[i].mute) { ok = open (i, juce::String ((int) i + 1).paddedLeft ('0', 2) + " " + juce::String (P.ch[i].name)); ++stems; }
        }
        if (! ok) { result = "No pude escribir en " + job.folder.getFullPathName(); done = true; return; }
        Workstation e; e.prepare (job.rate); e.setProject (c.get()); e.setLoop (false);
        if (job.song && ! P.song.empty()) e.setSongMode (true); else e.setPattern (pattern);
        e.play();
        constexpr int B = 1024; juce::AudioBuffer<float> b (36, B);
        juce::int64 pos = 0;
        while (pos < total && ! threadShouldExit())
        {
            StemOut so; for (int i = 0; i < kChannels; ++i) for (int s = 0; s < 2; ++s) so.ch[i][s] = b.getWritePointer (i * 2 + s);
            so.fx[0] = b.getWritePointer (32); so.fx[1] = b.getWritePointer (33);
            e.render (b.getWritePointer (34), b.getWritePointer (35), B, &so);
            for (int i = 0; i < 18; ++i) if (auto* x = w[(size_t) i].get()) { const float* ch[2] = { b.getReadPointer (i * 2), b.getReadPointer (i * 2 + 1) }; x->writeFromFloatArrays (ch, 2, B); }
            pos += B; progress = (float) juce::jmin (0.99, (double) pos / (double) main);
            if (pos > main && e.silent()) break;
        }
        w.clear();
        result = threadShouldExit() ? juce::String ("Exportacion cancelada") : juce::String (stems) + " pistas + efectos + mezcla en " + job.folder.getFullPathName();
        done = true;
    }
};

//==============================================================================
juce::AudioProcessor::BusesProperties KingstonProcessor::makeBuses()
{
    BusesProperties b;
   #if ! defined (KINGSTON_EMBEDDED)
    b = b.withInput ("Sampler", juce::AudioChannelSet::stereo(), juce::JUCEApplicationBase::isStandaloneApp());
   #endif
    b = b.withOutput ("Mezcla", juce::AudioChannelSet::stereo(), true);
    for (int i = 1; i <= kChannels; ++i) b = b.withOutput ("Canal " + juce::String (i), juce::AudioChannelSet::stereo(), false);
    return b;
}

KingstonProcessor::KingstonProcessor() : AudioProcessor (makeBuses())
{
    formats.registerBasicFormats();
    rack.bank = [this] { return bank; };
    rack.riddim = [this] { std::vector<std::pair<std::string, std::vector<float>>> v; resolveD50 (proj); for (size_t i = 0; i < kChannels; ++i) if (auto x = channelSound (i, 40000); ! x.empty()) v.push_back ({ juce::String (proj.ch[i].name).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -").trim().substring (0, 16).toStdString(), std::move (x) }); return v; };
    for (auto& c : ccIn) c = -1;
    keyChannel.fill (-1);
    addParameter (pSiren = new juce::AudioParameterBool (juce::ParameterID ("siren", 1), "Dub Siren", false));
    addParameter (pThrow = new juce::AudioParameterBool (juce::ParameterID ("throw", 1), "Delay Throw", false));
    engine.setListener (heard, this);
    resetCcMap();
    // riddims y presets de fabrica
    RealSource real; for (int i = 0; i < KingstonReal::namedResourceListSize; ++i) real.names.push_back (juce::String (juce::CharPointer_UTF8 (KingstonReal::originalFilenames[i])).upToLastOccurrenceOf (".", false, false).toStdString());
    real.read = [] (const std::string& n)
    {
        for (int i = 0; i < KingstonReal::namedResourceListSize; ++i) if (n + ".k9r" == KingstonReal::originalFilenames[i]) { int size = 0; const auto* d = KingstonReal::getNamedResource (KingstonReal::namedResourceList[i], size); return std::vector<uint8_t> (d, d + size); }
        return std::vector<uint8_t>();
    };
    setRealSource (std::move (real));
    for (int i = 0; i < KingstonData::namedResourceListSize; ++i)
    {
        const juce::String file (KingstonData::originalFilenames[i]);
        if (! file.endsWith (".json")) continue;
        int size = 0; const auto* d = KingstonData::getNamedResource (KingstonData::namedResourceList[i], size);
        const auto text = juce::String::fromUTF8 (d, size);
        Json j; std::string err;
        if (! Json::parse (text.toStdString(), j, err)) { jassertfalse; continue; }
        if (file == "presets.json")
        {
            for (auto& e : j.a) if (auto* q = e.get ("patch")) presets.push_back ({ juce::String (e.str ("cat")), patchFromJson (*q) });
            for (auto& v : fmFactory())      // y todos los programas FM
            {
                Patch q; q.name = v.name; q.engine = Engine::FM; q.fm = v; q.engineDefaults(); q.k[kRelease] = 0.25f; q.volume = 0.6f;
                presets.push_back ({ "Programas FM", q });
            }
        }
        else riddims.push_back ({ file + "|" + juce::String (j.str ("name")), juce::String (j.str ("style")), text, j.num ("bpm", 0) });
    }
    std::sort (riddims.begin(), riddims.end(), [] (const Riddim& a, const Riddim& b) { return a.name < b.name; });
    for (auto& r : riddims) r.name = r.name.fromFirstOccurrenceOf ("|", false, false);
    for (auto& x : liveRoute) x = -1;
    openPack(); addLive(); addPack(); addKits(); addCs01(); addD50Patches(); addAsr();
    bank = std::make_shared<SampleBank>();
    loadSettings();
    if (! riddims.empty()) loadRiddim (0); else publish();
    undoList.clear();
    rescan();
    startTimerHz (60);
}

KingstonProcessor::~KingstonProcessor()
{
    stopTimer();
    maker.reset(); exporter.reset(); emuBaker.reset(); asrBaker.reset(); scanner.reset();
    saveSettings();
}

void KingstonProcessor::addCs01()      // la CS01 no tenia memorias: sus sonidos son los de la XS-01
{
    for (auto& q : presets) if (q.category == "YAMAHA CS01") romPresets.push_back ({ "YAMAHA CS01", q.patch });
}

void KingstonProcessor::addD50Patches()
{
    int i = 0; for (auto& n : d50.names())
    {
        Patch q; q.name = n.substr (0, 24); q.source = "D50P/" + n; q.k[kSustain] = 1; q.k[kRelease] = 0.38f; q.volume = 0.62f;
        const auto l = juce::String (n).toLowerCase(); if (l.contains ("bass") || l.contains ("bajo") || l.contains ("lead") || l.contains ("solo")) q.mono = true;
        romPresets.push_back ({ d50.group ((size_t) i++), q });
    }
}
// "Kingston sonidos.k9p": junto al programa, en Documentos\XStudio\Kingston, en Descargas o en el escritorio. Si esta suelto se copia a Documentos, para que tambien lo vean el VST3 y las versiones siguientes
void KingstonProcessor::openPack()
{
    if (pack = SoundPack::open (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName().toStdString()); pack != nullptr) return;      // va dentro del propio programa
    const juce::String name ("Kingston sonidos.k9p"); const auto keep = xstudio::bridgeFolder ("Kingston").getChildFile (name); using F = juce::File; std::vector<F> places;
    if (const auto env = juce::SystemStats::getEnvironmentVariable ("KINGSTON_PACK", {}); env.isNotEmpty()) places.push_back (F (env));
    const auto home = F::getSpecialLocation (F::userHomeDirectory), exe = F::getSpecialLocation (F::currentExecutableFile).getParentDirectory();
    for (const auto& d : { exe, exe.getParentDirectory(), home.getChildFile ("Downloads"), home.getChildFile ("Downloads").getChildFile ("Kingston"), F::getSpecialLocation (F::userDesktopDirectory), home.getChildFile ("OneDrive").getChildFile ("Desktop") }) places.push_back (d.getChildFile (name));
    F best = keep; for (auto& f : places) if (f.existsAsFile() && (! best.existsAsFile() || (f.getSize() != best.getSize() && f.getLastModificationTime() > best.getLastModificationTime()))) best = f;
    if (! best.existsAsFile()) return; pack = SoundPack::open (best.getFullPathName().toStdString()); if (pack == nullptr) { if (keep.existsAsFile()) pack = SoundPack::open (keep.getFullPathName().toStdString()); return; }
    if (best != keep && juce::SystemStats::getEnvironmentVariable ("KINGSTON_PACK", {}).isEmpty()) juce::Thread::launch ([best, keep] { juce::TemporaryFile t (keep); keep.getParentDirectory().createDirectory(); if (best.copyFileTo (t.getFile())) t.overwriteTargetFileWithTemporary(); });
}
void KingstonProcessor::addPack()
{
    if (pack == nullptr) return;
    for (auto& [n, e] : pack->entries())
    {
        if (n.find ('|') != std::string::npos || n.find ('@') != std::string::npos) continue; const auto a = n.find ('/'), b = n.rfind ('/'); const bool akaiOne = n.rfind ("AKAI/", 0) == 0; Patch q; q.name = n.substr (b + 1, 24); if (! q.name.empty() && q.name[0] == '~') q.name = "* " + q.name.substr (1);
        q.source = n; q.volume = 0.62f; q.oneShot = e.oneShot; q.k[kSustain] = 1; q.k[kRelease] = e.oneShot ? 0.3f : 0.22f; romPresets.push_back ({ akaiOne ? "INCLUIDO  " + n.substr (a + 1, b - a - 1) : "INCLUIDO  " + n.substr (0, a), q });
    }
}
// los kits del usuario: cada sonido, en MAQUINAS; el kit entero, uno por canal; y cualquier riddim hecho con ellos (el original no se toca)
void KingstonProcessor::addKits() { for (const auto& k : kits::all()) for (const auto& x : k.pads) romPresets.push_back ({ "KIT  " + k.name, kits::patch (k, x) }); }
void KingstonProcessor::loadKit (int k)
{
    if (! juce::isPositiveAndBelow (k, (int) kits::all().size())) return; stop(); edit ([k] (Project& p) { kits::project (p, k); }); resolveD50 (proj); send ({ Cmd::Pattern, 0 }); uiPattern = 0; setSongMode (false); currentRiddim = -1; pristine = false; ++rev; publish(); say ("Kit " + juce::String (juce::CharPointer_UTF8 (kits::all()[(size_t) k].name.c_str())) + ": 16 sonidos en los 16 pads; los demas, en MAQUINAS");
}
void KingstonProcessor::loadRiddimKit (int i, int k)
{
    if (! juce::isPositiveAndBelow (i, (int) riddims.size()) || ! juce::isPositiveAndBelow (k, (int) kits::all().size())) return; juce::String err; if (! readJson (riddims[(size_t) i].json, err)) return; auto clean = proj; for (auto& c : clean.ch) c.rom.clear();
    machineSounds(); const auto usual = proj; proj = clean; proj.name += kits::tag (k); kits::dress (proj, k); resolveD50 (proj); matchVolumes (clean); for (auto& c : proj.ch) if (c.source.rfind ("KIT/", 0) == 0 && std::abs (c.k[kTune] - 0.5f) > 0.3f) c.k[kTune] = 0.5f; for (size_t c = 0; c < kChannels; ++c) if (proj.ch[c].source == clean.ch[c].source) proj.ch[c] = usual.ch[c];      // lo que el kit no tiene se queda como suena siempre
    currentRiddim = -1; pristine = false; publish();
}
bool KingstonProcessor::resolveD50 (Project& p)
{
    std::shared_ptr<SampleBank> b;
    for (auto& c : p.ch) for (auto* s : { &c.source, &c.source2, &c.rom })
    {
            if (c.engine != Engine::Rompler || s->empty() || (b ? b : bank)->find (*s)) continue; Sample q; bool ok = pack != nullptr && pack->has (*s) && pack->load (*s, q); if (! ok) ok = kits::sample (*s, q);
            if (! ok) ok = D50Patches::isPatch (*s) ? d50.render (*s, q) : AkaiLibrary::isAkai (*s) ? akai != nullptr && akai->load (*s, q) : s->rfind ("EMU/", 0) == 0 ? emu::load (*s, q) : s->rfind ("ASR10/", 0) == 0 && loadAsr (*s, q);
            if (ok) { if (! b) b = std::make_shared<SampleBank> (*bank); b->add (*s, std::move (q)); }
        }
    if (b) bank = b; return b != nullptr;
}

//============================================================================== ajustes
void KingstonProcessor::loadSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Kingston"; o.filenameSuffix = ".settings"; o.folderName = "XStudio"; o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);
    stepIndex = juce::jlimit (0, kNumSteps - 1, settings->getIntValue ("timing", 3));
    countInEnabled = settings->getBoolValue ("countIn", true); multiChannelMidi = settings->getBoolValue ("multi", false);
    aMulti = multiChannelMidi;
    for (auto& s : juce::StringArray::fromTokens (settings->getValue ("cc"), ";", {}))
        if (s.contains ("=")) ccMap[juce::jlimit (0, 127, s.getIntValue())] = s.fromFirstOccurrenceOf ("=", false, false);
}
void KingstonProcessor::saveSettings()
{
    settings->setValue ("timing", stepIndex); settings->setValue ("countIn", countInEnabled); settings->setValue ("multi", multiChannelMidi);
    juce::String cc; for (auto& [n, id] : ccMap) cc << n << "=" << id << ";";
    settings->setValue ("cc", cc); settings->saveIfNeeded();
}
void KingstonProcessor::resetCcMap()
{
    ccMap = { { 70, "k0" }, { 71, "k1" }, { 72, "k2" }, { 73, "k8" }, { 74, "volume" }, { 75, "delaySend" }, { 76, "reverbSend" }, { 77, "fx.master" }, { 7, "volume" }, { 10, "pan" } };
}
juce::File KingstonProcessor::romFolder() const
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("KINGSTON_ROMS", {});
    if (env.isNotEmpty()) return juce::File (env);
    const juce::String s = settings->getValue ("roms");
    return s.isNotEmpty() && juce::File (s).isDirectory() ? juce::File (s) : xstudio::bridgeFolder ("Kingston").getChildFile ("ROMs");
}
void KingstonProcessor::setRomFolder (const juce::File& f) { settings->setValue ("roms", f.getFullPathName()); saveSettings(); rescan(); }
juce::File KingstonProcessor::libraryFolder() const
{
    const juce::File s (settings->getValue ("library", "/")); if (settings->getValue ("library").isNotEmpty() && s.isDirectory()) return s;
    const auto desk = juce::File::getSpecialLocation (juce::File::userDesktopDirectory);
    if (const auto e = desk.getChildFile ("mpc expansions"); e.isDirectory()) return e;
    for (const auto& r : xstudio::MachineFiles::roots()) if (const auto e = r.getChildFile ("mpc expansions"); e.isDirectory()) return e;
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory);
}
void KingstonProcessor::setLibraryFolder (const juce::File& f) { settings->setValue ("library", f.getFullPathName()); saveSettings(); }

void KingstonProcessor::rescan()
{
    const auto root = romFolder();
    if (! root.isDirectory() || root == xstudio::bridgeFolder ("Kingston").getChildFile ("ROMs"))
    {
        for (auto& m : machines()) root.getChildFile (juce::String (m)).createDirectory();
        root.getChildFile ("FM").createDirectory();
        if (const auto t = root.getChildFile ("LEEME.txt"); ! t.existsAsFile())
            t.replaceWithText ("Pon aqui tus ROM (.bin) o tus muestras (.wav, .aif, .mp3, .snd), cada una en la carpeta de su maquina,\r\ny los bancos .syx de DX7 / DX100 / TX81Z en FM. Luego pulsa ROMs > Volver a leer en la barra de la Kingston.\r\n"
                               "Un archivo que se llame como un sonido de fabrica (por ejemplo DMX\\Kick.wav) lo sustituye en todos los riddims.\r\n");
    }
    scanner = std::make_unique<Scanner> (*this, root);
    romText = "Leyendo la carpeta ROMs...";
    scanner->startThread();
}
void KingstonProcessor::setBank (std::shared_ptr<SampleBank> b)
{
    for (auto& [n, s] : userSamples) b->add (n, s);
    bank = std::move (b);
    publish();
}
std::vector<std::string> KingstonProcessor::soundNames() const
{
    std::set<std::string> seen; std::vector<std::string> out;
    for (auto* b : { static_cast<const SampleBank*> (bank.get()), &modeledBank() }) for (auto& n : b->names()) if (seen.insert (SampleBank::key (n)).second) out.push_back (n);
    for (auto& n : realNames()) out.push_back (n);
    std::sort (out.begin(), out.end());
    return out;
}

//============================================================================== edicion
void KingstonProcessor::publish()
{
    ++rev;
    if (const int k = allowedStep (proj.clock, stepIndex); k != stepIndex) { stepIndex = k; if (repeatOn) aRepeat = kTimingSteps[k == 0 ? 3 : k]; }
    resolveD50 (proj);
    for (size_t i = 0; i < kChannels; ++i) { const int r = proj.ch[i].engine == Engine::Rompler ? LiveRack::route (proj.ch[i].source) : -1; if (r >= 0 && ! LiveRack::goesOut (r)) rack.start (r / 16); liveRoute[i] = r; }
    auto c = compile (proj, bank);
    alive.push_back (c);
    live = c.get();
    // se sueltan los que el hilo de audio ya no puede estar mirando
    for (size_t i = 0; i + 1 < alive.size();)
        if (auto* q = alive[i].get(); q != taking.load() && q != using_.load() && q != live.load()) alive.erase (alive.begin() + (long) i); else ++i;
}
void KingstonProcessor::pushUndo (const juce::String& id)
{
    const auto now = juce::Time::getMillisecondCounter();
    if (id.isNotEmpty() && id == lastEditId && now - lastEditTime < 1500) { lastEditTime = now; return; }
    lastEditId = id; lastEditTime = now;
    undoList.push_back ({ proj, id }); if (undoList.size() > 60) undoList.erase (undoList.begin());
    redoList.clear();
}
void KingstonProcessor::edit (const std::function<void (Project&)>& f, const juce::String& id) { pushUndo (id); pristine = false; f (proj); if (proj.pats.empty()) proj.pats.emplace_back(); publish(); }
void KingstonProcessor::undo() { if (undoList.empty()) return; redoList.push_back ({ proj, {} }); proj = undoList.back().p; undoList.pop_back(); lastEditId = {}; publish(); }
void KingstonProcessor::redo() { if (redoList.empty()) return; undoList.push_back ({ proj, {} }); proj = redoList.back().p; redoList.pop_back(); lastEditId = {}; publish(); }

float* KingstonProcessor::param (Project& p, int selected, const juce::String& id)
{
    if (id.startsWith ("fx."))
    {
        auto& f = p.fx; const auto n = id.substring (3);
        const std::pair<const char*, float*> t[] = { { "delayFeedback", &f.delayFeedback }, { "delayTone", &f.delayTone }, { "delayMix", &f.delayMix }, { "springDecay", &f.springDecay }, { "springTone", &f.springTone }, { "springMix", &f.springMix },
            { "consoleHp", &f.consoleHp }, { "drive", &f.drive }, { "limiter", &f.limiter }, { "master", &f.master }, { "sirenPitch", &f.sirenPitch }, { "sirenRate", &f.sirenRate }, { "sirenDepth", &f.sirenDepth }, { "sirenLevel", &f.sirenLevel } };
        for (auto& [a, b] : t) if (n == a) return b;
        return nullptr;
    }
    const int ch = id.containsChar (':') ? juce::jlimit (1, kChannels, id.fromFirstOccurrenceOf (":", false, false).getIntValue()) - 1 : selected;
    const auto n = id.upToFirstOccurrenceOf (":", false, false); auto& c = p.ch[(size_t) ch];
    if (n.length() >= 2 && n[0] == 'k' && juce::CharacterFunctions::isDigit (n[1])) return &c.k[(size_t) juce::jlimit (0, kNumKnobs - 1, n.substring (1).getIntValue())];
    const std::pair<const char*, float*> t[] = { { "volume", &c.volume }, { "pan", &c.pan }, { "delaySend", &c.delaySend }, { "reverbSend", &c.reverbSend }, { "clock", &c.clock }, { "insRate", &c.insRate }, { "insDepth", &c.insDepth },
        { "insMix", &c.insMix }, { "eqLow", &c.eqLow }, { "eqMid", &c.eqMid }, { "eqHigh", &c.eqHigh } };
    for (auto& [a, b] : t) if (n == a) return b;
    return nullptr;
}
float KingstonProcessor::get (const juce::String& id) const { auto* f = param (const_cast<Project&> (proj), selected(), id); return f ? *f : 0.0f; }
void KingstonProcessor::set (const juce::String& id, float v)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    if (get (id) == v) return;
    edit ([&] (Project& p) { if (auto* f = param (p, selected(), id)) *f = v; }, id + "@" + juce::String (selected()));
}
void KingstonProcessor::select (int c) { sel = juce::jlimit (0, kChannels - 1, c); ++rev; }

//============================================================================== proyectos
void KingstonProcessor::loadRiddim (int i)
{
    if (! juce::isPositiveAndBelow (i, (int) riddims.size())) return;
    juce::String err;
    if (! readJson (riddims[(size_t) i].json, err)) return;
    if (const auto r = riddims[(size_t) i]; r.machines >= 0) { const auto old = proj; proj.name = r.name.toStdString(); proj.style = r.style.toStdString(); emu::dress (proj, r.machines); resolveD50 (proj); matchVolumes (old); currentRiddim = i; pristine = true; publish(); return; }
    currentRiddim = i; machineSounds(); pristine = true;
}

//============================================================================== los riddims, con los presets de tus maquinas
namespace
{
    // sonido del riddim -> presets que lo sustituyen, por orden de preferencia: "principio del nombre de la maquina|preset"
    struct Swap { const char* from; std::vector<const char*> to; };
    const std::vector<Swap>& swaps()
    {
        static const std::vector<Swap> v {
            { "Lately Bass", { "YAMAHA DX100|SyntheBass", "ENSONIQ ASR-10|MOOG POP 1" } }, { "Lately Oscuro", { "YAMAHA DX100|Mono Bass", "ENSONIQ ASR-10|MOOG POP 1" } }, { "Solid Bass", { "YAMAHA DX100|Solid Bass" } }, { "Bajo de Goma", { "YAMAHA DX100|RubberBand" } }, { "Sub FM", { "YAMAHA DX100|Mono Bass" } },
            { "Slap 90", { "ROLAND U-110|Slap Bass" } }, { "Sub U-110", { "ROLAND U-110|Synth Bass" } }, { "Bajo Synth Proteus", { "ENSONIQ ASR-10|MOOG POP 1", "E-MU PROTEUS/1|MiniMoogBass" } }, { "Bajo Acustico", { "ENSONIQ ASR-10|BLUES BASS" } },
            { "Bajo CS Resonante", { "YAMAHA CS01|CS01 Rod Out Heavy Bass" } }, { "Bajo Casio 85", { "YAMAHA CS01|CS01 Jammys Rubber Sub" } }, { "Bajo Yard Gordo", { "YAMAHA CS01|CS01 Poco Heavy Square" } }, { "Sub Pulso", { "YAMAHA CS01|CS01 Bajo Redondo" } }, { "Sub Seno", { "YAMAHA CS01|CS01 Dem Bow Deep Sub" } },
            { "Clavi Skank", { "ENSONIQ ASR-10|JM CLAV", "YAMAHA DX100|Clav 1" } }, { "Organ Bubble", { "ENSONIQ ASR-10|BLUES ORGAN", "YAMAHA DX100|Club Organ" } }, { "Organo FM", { "YAMAHA DX100|Jazz Organ" } }, { "Stab Analogico", { "ENSONIQ ASR-10|OB-8*" } }, { "Metales FM", { "YAMAHA DX100|Hard Brass" } },
            { "U-110 Mute Guitar", { "ROLAND U-110|Mute Sw EG" } }, { "Guitarra Picada", { "YAMAHA DX100|Folk Guit" } }, { "Proteus Brass Section", { "E-MU PROTEUS/1|SectionHorns" } }, { "Brass Staccato", { "E-MU PROTEUS/1|BigCityBrass" } },
            { "Lead Sierra Filtrada", { "YAMAHA CS01|CS01 Solo de Sierra" } }, { "Lead Cuadrada", { "YAMAHA DX100|Mono Lead" } }, { "Lead Triangulo", { "YAMAHA CS01|CS01 Flauta de Bolsillo" } }, { "Quack CS", { "YAMAHA CS01|CS01 Son Bow Duck Quack" } }, { "Quack Duck", { "YAMAHA CS01|CS01 Duck Sub Bass" } },
            { "Agogo FM", { "YAMAHA DX100|HeiferBell" } }, { "FM Marimba", { "YAMAHA DX100|Hamarimba" } }, { "FM Tubular Bell", { "YAMAHA DX100|Tube Bells" } }, { "Metallic Spring", { "YAMAHA DX100|BellsBells" } }, { "Piano Electrico FM", { "YAMAHA DX100|IvoryEbony" } },
            { "D-50 Fantasia", { "ROLAND D-50|Cristal Digital" } }, { "D-50 Native Dance", { "ROLAND D-50|Maquina Loop" } }, { "Cuerdas Proteus", { "ENSONIQ ASR-10|HIGH STRINGS", "E-MU PROTEUS/1|Hall Strings" } }, { "Pad PWM", { "YAMAHA CS01|CS01 PWM Ancho" } } };
        return v;
    }
    // la MPC60 y la SP-1200 no traian sonidos en ROM: samplean las EPROM de la DX/DMX, con el color de cada una
    const std::map<std::string, const char*>& drumSwaps()
    {
        static const std::map<std::string, const char*> v {
            { "MPC60/Kick", "DMX/DX Kick" }, { "MPC60/Snare", "DMX/DX Snare" }, { "MPC60/Clap", "DMX/DX Clap" }, { "MPC60/Hat Abierto", "DMX/DX Hat Abierto" }, { "MPC60/Hat Cerrado", "HR16/Hat Cerrado" }, { "MPC60/Conga", "DMX/DX Conga" }, { "MPC60/Shaker", "DMX/DX Shaker" }, { "MPC60/Cencerro", "DMX/DX Cencerro" }, { "MPC60/Pandereta", "DMX/DX Pandereta" }, { "MPC60/Rim", "DMX/DX Rim" },
            { "SP1200/Kick", "DMX/Punch Kick" }, { "SP1200/Snare", "DMX/DX Fat Snare" }, { "SP1200/Clap", "HR16/Clap" }, { "SP1200/Hat Abierto", "HR16/Hat Abierto" }, { "SP1200/Hat Cerrado", "HR16/Hat Cerrado" }, { "SP1200/Conga", "DMX/Conga antigua" }, { "SP1200/Pandereta", "DMX/DX Pandereta" }, { "SP1200/Rim", "DMX/DX Rim" }, { "SP1200/Shaker", "DMX/Shaker 1A" }, { "SP1200/Tom Bajo", "DMX/Tom B" } };
        return v;
    }
    struct Heard { float rms = 0, hz = 0, peak = 0; };
    Heard listen (const Patch& q, int note, const std::shared_ptr<const SampleBank>& bank)
    {
        constexpr int R = 22050; Project p; p.ch[0] = q; auto& c = p.ch[0]; c.volume = 0.7f; c.pan = 0.5f; c.delaySend = c.reverbSend = 0; c.mute = c.solo = false; p.fx.drive = 0;
        const auto k = compile (p, bank); Workstation w; w.prepare (R); w.setProject (k.get()); std::vector<float> l (R), r (R), dry (R), dryR (R); StemOut so; so.ch[0][0] = dry.data(); so.ch[0][1] = dryR.data(); w.noteOn (0, note, 105); w.render (l.data(), r.data(), R, &so);
        Heard h; double e = 0; for (int i = 0; i < R * 6 / 10; ++i) e += dry[(size_t) i] * dry[(size_t) i]; h.rms = (float) std::sqrt (e / (R * 0.6)); for (float x : dry) h.peak = juce::jmax (h.peak, std::abs (x)); if (h.rms < 1e-5f) return h;
        // altura: primer maximo de la autocorrelacion que llega al 90 % del mayor
        const int a = R / 5, n = 2600, hi = R / 26; std::vector<double> ac ((size_t) hi + 1, 0.0); double best = 0;
        for (int lag = 12; lag <= hi; ++lag) { double x = 0, y = 1e-12, z = 1e-12; for (int i = 0; i < n; ++i) { const double u = dry[(size_t) (a + i)], v = dry[(size_t) (a + i + lag)]; x += u * v; y += u * u; z += v * v; } ac[(size_t) lag] = x / std::sqrt (y * z); best = std::max (best, ac[(size_t) lag]); }
        if (best > 0.6) for (int lag = 13; lag < hi; ++lag) if (ac[(size_t) lag] > best * 0.9 && ac[(size_t) lag] >= ac[(size_t) lag - 1] && ac[(size_t) lag] >= ac[(size_t) lag + 1]) { h.hz = (float) R / (float) lag; break; }
        return h;
    }
}
void KingstonProcessor::machineSounds()      // cambia el sonido de cada canal por el de la maquina, a la misma octava y al mismo volumen
{
    if (romPresets.empty()) return; int changed = 0;
    std::map<std::string, const Patch*> by; for (auto& r : romPresets) by.emplace (r.machine.substr (0, r.machine.find (" (")) + "|" + r.patch.name, &r.patch);
    for (size_t i = 0; i < kChannels; ++i)
    {
        auto& c = proj.ch[i]; auto old = c; Patch q; bool drum = false;
        if (c.engine == Engine::Rompler && ! c.rom.empty()) { Project probe; probe.ch[0] = c; resolveD50 (probe); }
        if (c.engine == Engine::Rompler && ! c.rom.empty() && bank->find (c.rom)) { q = c; q.source = c.rom; q.rom.clear(); if (q.source2.rfind ("REAL/", 0) == 0) q.source2.clear(); old.rom.clear(); drum = c.oneShot; }      // el sonido de tu libreria que el riddim pide
        else
        if (const auto d = drumSwaps().find (c.source); c.engine == Engine::Rompler && d != drumSwaps().end()) { if (! bank->find (d->second)) continue; q = c; q.source = d->second; q.rom.clear(); q.color = c.source[0] == 'M' ? Color::MPC60 : Color::SP1200; drum = true; }
        else
        {
            const Patch* to = nullptr; for (auto& s : swaps()) if (c.name == s.from) for (auto* t : s.to) if (const auto f = by.find (t); f != by.end()) { to = f->second; break; }
            if (to == nullptr) continue; q = *to; q.pan = old.pan; q.delaySend = old.delaySend; q.reverbSend = old.reverbSend; q.mute = old.mute; q.solo = old.solo; q.shift = old.shift; q.choke = old.choke; q.padNote = old.padNote; q.oneShot = false; q.touch = old.touch; if (q.insert == 0) { q.insert = old.insert; q.insRate = old.insRate; q.insDepth = old.insDepth; q.insMix = old.insMix; } if (old.mono) q.mono = true;
        }
        // la nota que mas toca
        std::map<int, int> count; int note = c.padNote, top = 0; for (auto& p : proj.pats) for (auto& n : p.notes[i]) if (++count[n.note] > top) { top = count[n.note]; note = n.note; }
        Project probe; probe.ch[0] = q; resolveD50 (probe);
        const auto a = listen (old, note, bank); auto b = listen (q, note, bank); if (b.rms < 1e-5f) continue;
        if (! drum && ! AkaiLibrary::isAkai (q.source) && a.hz > 0 && b.hz > 0) if (const int oct = juce::roundToInt (std::log2 (a.hz / b.hz)); oct != 0) { q.k[kTune] = juce::jlimit (0.0f, 1.0f, q.k[kTune] + (float) oct * 0.25f); b = listen (q, note, bank); }
        q.volume = juce::jlimit (0.12f, 1.0f, old.volume * std::sqrt (juce::jlimit (0.1f, 10.0f, drum ? a.peak / juce::jmax (1e-5f, b.peak) : a.rms / juce::jmax (1e-5f, b.rms)))); c = q; ++changed;
    }
    if (changed) publish();
}
// el sonido nuevo de cada canal, a la misma octava y al mismo volumen que el que tenia
void KingstonProcessor::matchVolumes (const Project& was)
{
    for (size_t i = 0; i < kChannels; ++i)
    {
        auto& c = proj.ch[i]; const auto& old = was.ch[i]; if (c.source == old.source) continue; auto before = old; before.rom.clear();
        std::map<int, int> count; int note = c.padNote, top = 0; for (auto& p : proj.pats) for (auto& n : p.notes[i]) if (++count[n.note] > top) { top = count[n.note]; note = n.note; } if (top == 0) continue;
        const auto a = listen (before, note, bank); auto b = listen (c, note, bank); if (b.rms < 1e-5f) { c = old; continue; }      // esa nota no la tiene: se queda la grabacion
        if (i >= 8 && a.hz > 0 && b.hz > 0) if (const int oct = juce::jlimit (-2, 2, juce::roundToInt (std::log2 (a.hz / b.hz))); oct != 0) { c.k[kTune] = juce::jlimit (0.0f, 1.0f, c.k[kTune] + (float) oct * 0.25f); b = listen (c, note, bank); }
        c.volume = juce::jlimit (0.1f, 1.0f, old.volume * std::sqrt (juce::jlimit (0.1f, 10.0f, i < 8 ? a.peak / juce::jmax (1e-5f, b.peak) : a.rms / juce::jmax (1e-5f, b.rms))));
    }
}
// los riddims de siempre se quedan; al final de la lista, una version mas de cada uno con las maquinas
void KingstonProcessor::addEmu()
{
    if (! emu::ready()) return; if (! emuAdded) { emuAdded = true; const auto n = riddims.size(); for (size_t i = 0; i < n; ++i) { auto r = riddims[i]; r.name << " (maquinas)"; r.style << " - maquinas emuladas"; r.machines = (int) i; riddims.push_back (std::move (r)); } updateHostDisplay (ChangeDetails().withProgramChanged (true)); }
    romPresets.erase (std::remove_if (romPresets.begin(), romPresets.end(), [] (auto& r) { return r.machine.rfind ("EMULADAS", 0) == 0; }), romPresets.end()); for (auto& s : emu::sounds()) romPresets.push_back ({ std::string ("EMULADAS  ") + romwaves::kIds[s.machine], emu::patch (s) });
}
void KingstonProcessor::newProject()
{
    pushUndo ({});
    auto keep = proj; proj.name = "Riddim nuevo"; proj.style = {}; proj.pats.assign (1, Pattern {}); proj.song.clear();
    send ({ Cmd::Pattern, 0 }); setSongMode (false); publish();
}
bool KingstonProcessor::readJson (const juce::String& text, juce::String& error)
{
    Json j; std::string err; Project p;
    if (! Json::parse (text.toStdString(), j, err) || ! projectFromJson (j, p, err)) { error = "No es un proyecto valido: " + juce::String (err); return false; }
    std::map<std::string, Sample> samples;
    if (auto* s = j.get ("samples"))
        for (auto& [name, v] : s->o)
        {
            Sample q; q.user = true;
            if (auto* zs = v.get ("zones")) for (auto& z : zs->a)
            {
                juce::MemoryOutputStream raw; if (! juce::Base64::convertFromBase64 (raw, juce::String (z.str ("data")))) continue;
                Zone o; o.rate = (float) juce::jlimit (1000.0, 384000.0, z.num ("rate", 44100)); o.root = (float) z.num ("root", 60); o.loop = z.num ("loop", 0) != 0;
                const auto* d = static_cast<const uint8_t*> (raw.getData()); o.data.resize (raw.getDataSize() / 2);
                for (size_t i = 0; i < o.data.size(); ++i) o.data[i] = (float) (int16_t) (d[i * 2] | d[i * 2 + 1] << 8) / 32768.0f;
                o.loopStart = juce::jlimit (0, juce::jmax (0, (int) o.data.size() - 1), (int) z.num ("loopStart", 0));
                if (! o.data.empty()) q.zones.push_back (std::move (o));
            }
            if (! q.zones.empty()) samples[name] = std::move (q);
        }
    pushUndo ({});
    proj = std::move (p);
    if (! samples.empty()) { auto b = std::make_shared<SampleBank> (*bank); for (auto& [n, s] : samples) { userSamples[n] = s; b->add (n, s); } bank = b; }
    pending.clear(); openNotes.clear(); uiPattern = 0;
    send ({ Cmd::Pattern, 0 });
    if (songOn) send ({ Cmd::Song, 1 });
    publish();
    return true;
}
juce::String KingstonProcessor::writeJson() const
{
    auto j = projectToJson (proj);
    auto all = Json::object();
    for (auto& [name, s] : userSamples)
    {
        bool used = false; for (auto& c : proj.ch) used = used || c.source == name || c.source2 == name || c.rom == name;
        if (! used) continue;
        auto zones = Json::array();
        for (auto& z : s.zones)
        {
            std::vector<uint8_t> d (z.data.size() * 2);
            for (size_t i = 0; i < z.data.size(); ++i) { const int v = juce::roundToInt (juce::jlimit (-1.0f, 1.0f, z.data[i]) * 32767.0f); d[i * 2] = (uint8_t) (v & 255); d[i * 2 + 1] = (uint8_t) (v >> 8 & 255); }
            auto o = Json::object(); o.set ("rate", (double) z.rate); o.set ("root", (double) z.root); if (z.loop) { o.set ("loop", true); o.set ("loopStart", z.loopStart); }
            o.set ("data", juce::Base64::toBase64 (d.data(), d.size()).toStdString()); zones.a.push_back (std::move (o));
        }
        auto o = Json::object(); o.set ("zones", zones); all.set (name, o);
    }
    if (! all.o.empty()) j.set ("samples", all);
    return juce::String (j.dump());
}
void KingstonProcessor::getStateInformation (juce::MemoryBlock& mb) { const auto t = writeJson(); mb.append (t.toRawUTF8(), t.getNumBytesAsUTF8()); }
void KingstonProcessor::setStateInformation (const void* d, int n)
{
    juce::String err; const auto text = juce::String::fromUTF8 (static_cast<const char*> (d), n);
    if (! readJson (text, err)) { say (err); return; }
    currentRiddim = -1; for (size_t i = 0; i < riddims.size(); ++i) if (riddims[i].name == juce::String (proj.name)) currentRiddim = (int) i;
}
void KingstonProcessor::loadPreset (const Patch& q, int c)
{
    edit ([&] (Project& p)
    {
        auto& d = p.ch[(size_t) c]; const auto old = d; d = q;
        d.volume = q.volume; d.pan = old.pan; d.mute = old.mute; d.solo = old.solo; d.padNote = old.padNote; d.shift = old.shift;
        d.delaySend = juce::jmax (q.delaySend, old.delaySend); d.reverbSend = old.reverbSend; if (d.choke == 0) d.choke = old.oneShot && q.oneShot ? old.choke : 0;
    });
}

//============================================================================== transporte y secuencias
void KingstonProcessor::send (Cmd c)
{
    const auto s = cmdFifo.write (1);
    if (s.blockSize1 > 0) cmds[(size_t) s.startIndex1] = c;
}
int KingstonProcessor::midiTrack (int m, const juce::String& name)
{
    for (int i = 0; i < kChannels; ++i) if (LiveRack::route (proj.ch[(size_t) i].source) == LiveRack::Out * 16 + m - 1) { select (i); return i; }
    for (int i = kChannels; --i >= 0;)
    {
        bool used = false; for (auto& q : proj.pats) used = used || ! q.notes[(size_t) i].empty(); if (used) continue;
        Patch q; q.name = name.toStdString(); q.source = LiveRack::outSource (m).toStdString(); loadPreset (q, i); select (i); return i;
    }
    return -1;
}
void KingstonProcessor::play() { if (playing()) { send ({ Cmd::Play, 0 }); return; } send ({ Cmd::Play, recOn && countInEnabled ? kTicksBar : 0 }); }
void KingstonProcessor::stop() { send ({ Cmd::Stop }); recOn = false; }
void KingstonProcessor::record (bool replace) { if (recording() && playing()) { replacing = replace; if (replace) clearChannel(); return; } if (playing()) stop(); replacing = replace; if (replace && ! project().pats[(size_t) editPattern()].notes[(size_t) selected()].empty()) clearChannel(); recOn = true; lastEditId = {}; play(); }
void KingstonProcessor::toggleRecord() { replacing = false; recOn = ! recOn; if (recOn) lastEditId = {}; }
void KingstonProcessor::choosePattern (int i)
{
    i = juce::jlimit (0, (int) proj.pats.size() - 1, i);
    if (songOn) setSongMode (false);
    if (playing()) send ({ Cmd::Queue, i }); else { send ({ Cmd::Pattern, i }); uiPattern = i; }
    ++rev;
}
void KingstonProcessor::setSongMode (bool on) { songOn = on && ! proj.song.empty(); send ({ Cmd::Song, songOn ? 1 : 0 }); ++rev; }
void KingstonProcessor::setTimingStep (int i) { stepIndex = allowedStep (proj.clock, i); if (repeatOn) setNoteRepeat (true); ++rev; }
void KingstonProcessor::correctRiddim (int i)
{
    setTimingStep (i); if (repeatOn || recOn) return;         // con NOTE REPEAT o grabando solo cambia el valor de lo que entra
    const int step = kTimingSteps[stepIndex];
    edit ([&] (Project& p) { for (auto& t : p.pats) for (auto& v : t.notes) for (auto& n : v) { if (n.raw < 0) n.raw = n.tick; n.tick = timingCorrect (n.raw, step, t.length()); } }, "correccion");
    static const char* const names[kNumSteps] = { "OFF", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/4", "1/4T", "1/64", "1/64T" };
    say (step <= 1 ? juce::String ("Correccion OFF: cada nota en su sitio original") : juce::String ("Riddim ajustado a ") + names[stepIndex] + " (OFF lo deja como estaba)");
}
void KingstonProcessor::setSwing (int d)
{
    edit ([d] (Project& q)
    {
        const auto& s = clocks()[(size_t) juce::jlimit (0, (int) clocks().size() - 1, q.clock)].swings; const float now = nearestSwing (q.clock, q.swing); int i = 0;
        while (i + 1 < (int) s.size() && (float) s[(size_t) i] < now) ++i;
        q.swing = (float) s[(size_t) juce::jlimit (0, (int) s.size() - 1, i + d)];
    }, "swing");
}
void KingstonProcessor::setPadNote (int c, int note)
{
    note = juce::jlimit (0, 127, note); const int d = note - proj.ch[(size_t) c].padNote; if (d == 0) return;
    const bool kit = proj.ch[(size_t) c].source.rfind ("REAL/Kit", 0) == 0;      // en un juego de percusion cada nota es otro instrumento: el pad elige, el riddim no se mueve
    edit ([=] (Project& p) { p.ch[(size_t) c].padNote = note; if (! kit) for (auto& t : p.pats) for (auto& n : t.notes[(size_t) c]) n.note = juce::jlimit (0, 127, n.note + d); }, "nota del pad" + juce::String (c));
}
void KingstonProcessor::setNoteRepeat (bool on)
{
    repeatOn = on;
    aRepeat = on ? kTimingSteps[stepIndex == 0 ? 3 : stepIndex] : 0;      // con la correccion en OFF repite a 1/16
    ++rev;
}
void KingstonProcessor::setErase (bool on) { eraseOn = on; aErase = on; if (! on) for (auto& e : eraseHeld) e = false; ++rev; }
void KingstonProcessor::tapTempo()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (! taps.empty() && now - taps.back() > 2000) taps.clear();
    taps.push_back (now); if (taps.size() > 6) taps.erase (taps.begin());
    if (taps.size() < 2) return;
    const double bpm = 60000.0 * (double) (taps.size() - 1) / (taps.back() - taps.front());
    edit ([&] (Project& p) { p.bpm = juce::jlimit (40.0, 250.0, std::round (bpm * 10) / 10); }, "bpm");
}
void KingstonProcessor::quantiseChannel()
{
    const int step = kTimingSteps[stepIndex], pt = editPattern(), c = selected();
    edit ([&] (Project& p) { auto& q = p.pats[(size_t) pt]; for (auto& n : q.notes[(size_t) c]) { if (n.raw < 0) n.raw = n.tick; n.tick = timingCorrect (n.raw, step, q.length()); } });
    say (step <= 1 ? "Canal " + juce::String (c + 1) + ": cada nota en su sitio original" : "Canal " + juce::String (c + 1) + " cuantizado");
}
void KingstonProcessor::clearChannel() { const int pt = editPattern(), c = selected(); edit ([&] (Project& p) { p.pats[(size_t) pt].notes[(size_t) c].clear(); }); }
void KingstonProcessor::clearPattern() { const int pt = editPattern(); edit ([&] (Project& p) { for (auto& n : p.pats[(size_t) pt].notes) n.clear(); }); }
int KingstonProcessor::insertNote (int c, Note n)
{
    const int pt = editPattern(); int at = 0;
    edit ([&] (Project& p)
    {
        auto& v = p.pats[(size_t) pt].notes[(size_t) c];
        for (size_t i = 0; i < v.size(); ++i) if (v[i].tick == n.tick && v[i].note == n.note) { v[i] = n; at = (int) i; return; }
        v.push_back (n); at = (int) v.size() - 1;
    });
    return at;
}
void KingstonProcessor::setPowered (bool on) { poweredOn = on; if (! on) { recorder.stopWav(); recOn = false; keyboard.allNotesOff (0); } ++rev; }

//============================================================================== tocar desde la pantalla
void KingstonProcessor::padDown (int pad, float v)
{
    if (! (onlyTrack.load() && recording()) && levels == Levels::Off && ! eraseOn) select (pad);
    send ({ Cmd::PadOn, pad, juce::jlimit (1, 127, (int) std::lround (v * 127)) });
}
void KingstonProcessor::padUp (int pad) { send ({ Cmd::PadOff, pad }); }
void KingstonProcessor::keyDown (int note, float v) { keyboard.noteOn (1, note, v); }
void KingstonProcessor::keyUp (int note) { keyboard.noteOff (1, note, 0); }

//============================================================================== hilo de mensajes: grabacion, borrado y mandos MIDI
// el tick que suena lleva el swing puesto: se busca el paso de la rejilla que cae mas cerca
int KingstonProcessor::straightTick (double played, int step, int length) const
{
    const int base = (int) played / step; int best = 0; double err = 1e9;
    for (int k = juce::jmax (0, base - 48 / step - 2); k <= base + 48 / step + 2; ++k) { const double e = std::abs (swungTick (k * step, proj) - played); if (e < err - 1e-9) { err = e; best = k * step; } }
    juce::ignoreUnused (length);
    return best;
}
void KingstonProcessor::drainRecording()
{
    const double now = uiTick.load(); const int pt = editPattern(), len = proj.pats[(size_t) pt].length(), step = kTimingSteps[stepIndex];
    if (now < lastTick - 1) ++laps;
    auto close = [&] (const Rec& on, double length)
    {
        int t = straightTick (on.tick, step, len), lap = laps - (on.tick > now + 1 ? 1 : 0);
        if (t >= len) { t -= len; ++lap; }
        pending.push_back ({ on.channel, { t % len, juce::jlimit (6, len, (int) std::lround (length)), on.note, on.vel }, pt, (double) swungTick (t, proj) + 3, lap });
    };
    const auto s = recFifo.read (recFifo.getNumReady());
    auto take = [&] (const Rec& r)
    {
        if (r.length > 0) { close (r, r.length); return; }
        if (r.vel > 0) { openNotes.push_back (r); return; }
        for (size_t i = 0; i < openNotes.size(); ++i)
            if (openNotes[i].channel == r.channel && openNotes[i].note == r.note)
            { double l = r.tick - openNotes[i].tick; if (l < 0) l += len; close (openNotes[i], l); openNotes.erase (openNotes.begin() + (long) i); return; }
    };
    for (int i = 0; i < s.blockSize1; ++i) take (recs[(size_t) (s.startIndex1 + i)]);
    for (int i = 0; i < s.blockSize2; ++i) take (recs[(size_t) (s.startIndex2 + i)]);
    // cada nota entra cuando la secuencia ya paso por su sitio: asi no suena dos veces
    std::vector<Pending> ready;
    for (size_t i = 0; i < pending.size();)
    {
        const auto& p = pending[i];
        if (! playing() || laps > p.laps || (laps == p.laps && now > p.after)) { ready.push_back (p); pending.erase (pending.begin() + (long) i); } else ++i;
    }
    if (! playing()) openNotes.clear();
    if (! ready.empty())
        edit ([&] (Project& p)
        {
            for (auto& r : ready)
            {
                if (r.pattern >= (int) p.pats.size()) continue;
                auto& v = p.pats[(size_t) r.pattern].notes[(size_t) r.channel]; bool found = false;
                for (auto& n : v) if (n.tick == r.n.tick && n.note == r.n.note) { n = r.n; found = true; }
                if (! found) v.push_back (r.n);
            }
        }, "rec");
}
void KingstonProcessor::drainErase()
{
    uint32_t mask = 0; for (size_t i = 0; i < kChannels; ++i) if (eraseHeld[i]) mask |= 1u << i;
    const uint32_t tapped = eraseTap.exchange (0); if (! playing()) mask = tapped;      // parada basta un toque
    engine.hush = playing() ? mask : 0;
    if (mask == 0) return;
    const int pt = editPattern(); const double now = uiTick.load(), last = lastTick; bool any = false;
    auto gone = [&] (const Note& n) { const double t = swungTick (n.tick, proj); return ! playing() || (now >= last ? t >= last - 1 && t <= now : t >= last - 1 || t <= now); };
    for (size_t i = 0; i < kChannels; ++i) if (mask >> i & 1) for (auto& n : proj.pats[(size_t) pt].notes[i]) any = any || gone (n);
    if (any) edit ([&] (Project& p) { for (size_t i = 0; i < kChannels; ++i) if (mask >> i & 1) { auto& v = p.pats[(size_t) pt].notes[i]; v.erase (std::remove_if (v.begin(), v.end(), gone), v.end()); } }, "erase");
}
void KingstonProcessor::timerCallback()
{
    aLevels = (int) levels; aFull = fullLevel; aMulti = multiChannelMidi; engine.metronome = metroOn || recOn.load();
    if (scanner != nullptr && scanner->done)
    {
        fmBanks = scanner->fm; romPresets.clear(); addLive(); if (pack != nullptr && scanner->akaiList.empty()) addPack(); romPresets.insert (romPresets.end(), scanner->presets.begin(), scanner->presets.end()); addKits(); d50 = scanner->d50; akai = scanner->akai; addCs01(); addD50Patches(); addAsr(); addEmu(); romPresets.insert (romPresets.end(), scanner->akaiList.begin(), scanner->akaiList.end()); if (asrBaker == nullptr) { asrBaker = std::make_unique<AsrBaker>(); asrBaker->startThread (juce::Thread::Priority::low); } romText = (pack != nullptr ? juce::String ((int) pack->entries().size()) + " sonidos tuyos incluidos. " : juce::String()) + scanner->text; auto b = scanner->bank; scanner.reset(); setBank (b); if (pristine && currentRiddim >= 0 && ! playing()) loadRiddim (currentRiddim);
    }
    if (asrBaker != nullptr) { asrText = asrBaker->now(); if (asrBaker->news.exchange (false)) { addAsr(); ++rev; publish(); }
        if (asrBaker->done.exchange (false)) { if (pristine && currentRiddim >= 0 && ! playing()) loadRiddim (currentRiddim); asrReady = true; }  }
    if (maker != nullptr) { asrText = maker->now(); if (maker->done.exchange (false)) { asrText = {}; applyRecreated(); maker.reset(); ++rev; } }
    if (scanner == nullptr && asrReady && emuBaker == nullptr) { emuBaker = std::make_unique<emu::Baker>(); if (! emu::ready() || emu::mayRenew()) emuBaker->startThread (juce::Thread::Priority::low); }      // cuando el ASR-10 termina, las demas
    if (emuBaker != nullptr) { if (emuBaker->isThreadRunning() || emuBaker->done) asrText = emuBaker->now(); if (emuBaker->done.exchange (false)) { asrText = {}; addEmu(); ++rev; say ("Riddims con las maquinas emuladas: estan al final de la lista"); } }
    rack.tempo (engine.bpmNow());
    if (exporter != nullptr && exporter->done) { say (exporter->result); exporter.reset(); }
    if (sampDone.exchange (false))
    {
        take.data.assign (sampBuf.begin(), sampBuf.begin() + sampPos.load()); take.rate = rate; take.start = 0; take.end = 1; take.name = "Muestra " + juce::Time::getCurrentTime().formatted ("%H%M%S"); ++rev;
    }
    drainRecording(); drainErase();
    lastTick = uiTick.load();
    if (const int cc = lastCc.exchange (-1); cc >= 0 && learnId.isNotEmpty())
    {
        for (auto it = ccMap.begin(); it != ccMap.end();) if (it->second == learnId) it = ccMap.erase (it); else ++it;
        ccMap[cc] = learnId; say ("CC " + juce::String (cc) + " mueve ahora ese mando"); learnId = {}; saveSettings();
    }
    for (int i = 0; i < 128; ++i)
        if (const int v = ccIn[(size_t) i].exchange (-1); v >= 0)
            if (auto it = ccMap.find (i); it != ccMap.end()) set (it->second, (float) v / 127.0f);
}

//============================================================================== hilo de audio
void KingstonProcessor::heard (void* u, int c, int note, int vel, double tick, int sample, Workstation::Source from)
{
    auto& p = *static_cast<KingstonProcessor*> (u);
    if (vel <= 0) { p.rack.note (p.liveRoute[(size_t) c].load(), note, 0, sample); return; }
    if (const auto* q = p.using_.load(); q != nullptr && p.liveRoute[(size_t) c].load() >= 0) { bool solo = false; for (auto& x : q->p.ch) solo = solo || x.solo; const auto& x = q->p.ch[(size_t) c]; if (! x.mute && (! solo || x.solo)) p.rack.note (p.liveRoute[(size_t) c].load(), note, vel, sample); }
    ++p.hits[(size_t) c];
    p.recorder.note (c < 8 ? 36 + c : note, vel, sample);       // la bateria, en las notas de sus pads
    if (from == Workstation::Source::Sequence || ! p.recOn.load() || ! p.engine.playing()) return; if (p.onlyTrack.load() && c != p.sel.load()) return;
    if (p.engine.countIn() > 12) return;                       // un golpe justo antes del 1 cuenta como el 1
    const auto s = p.recFifo.write (1);
    if (s.blockSize1 > 0) p.recs[(size_t) s.startIndex1] = { c, note, vel, from == Workstation::Source::Repeat ? (int) (p.engine.repeat() * 0.9) : 0, tick };
}
void KingstonProcessor::liveNote (int c, int note, int vel) { if (engine.repeat() > 0) engine.holdRepeat (c, note, vel); else engine.noteOn (c, note, vel); }
void KingstonProcessor::liveOff (int c, int note)
{
    engine.releaseRepeat (c, note); engine.noteOff (c, note);
    if (! recOn.load() || ! engine.playing()) return;
    const auto s = recFifo.write (1);
    if (s.blockSize1 > 0) recs[(size_t) s.startIndex1] = { c, note, 0, 0, engine.tick() };
}
void KingstonProcessor::padEvent (int pad, int vel)
{
    pad &= 15; const auto* c = using_.load(); if (c == nullptr) return;
    if (vel <= 0) { const auto q = padPlayed[(size_t) pad]; eraseHeld[(size_t) q[0]] = false; liveOff (q[0], q[1]); return; }
    const int lv = aLevels.load(), ch = lv ? sel.load() : pad; int note = c->p.ch[(size_t) ch].padNote;
    if (aErase.load()) { padPlayed[(size_t) pad] = { ch, note }; eraseHeld[(size_t) ch] = true; eraseTap |= 1u << ch; return; }
    if (lv == 1) vel = (pad + 1) * 8 - 1; else if (lv == 2) note = juce::jlimit (0, 127, note + pad);
    if (lv != 1 && aFull.load()) vel = 127;
    padPlayed[(size_t) pad] = { ch, note };
    liveNote (ch, note, vel);
}
void KingstonProcessor::run (const Cmd& c)
{
    switch (c.t)
    {
        case Cmd::NoteOn: liveNote (c.a, c.b, c.c); break;
        case Cmd::NoteOff: liveOff (c.a, c.b); break;
        case Cmd::Play: engine.stop(); engine.play (0, c.a); break;
        case Cmd::Stop: engine.stop(); engine.locate (0); break;
        case Cmd::Pattern: engine.setPattern (c.a); break;
        case Cmd::Queue: engine.queuePattern (c.a); break;
        case Cmd::Song: engine.setSongMode (c.a != 0); break;
        case Cmd::AllOff: engine.allNotesOff(); break;
        case Cmd::PadOn: padEvent (c.a, c.b); break;
        case Cmd::PadOff: padEvent (c.a, 0); break;
        default: break;
    }
}
void KingstonProcessor::handleMidi (const juce::MidiMessage& m, int)
{
    const int mc = m.getChannel(), n = m.getNoteNumber();
    const int ch = aMulti.load() ? juce::jlimit (0, 15, mc - 1) : sel.load();
    if (m.isNoteOn() || m.isNoteOff())
    {
        if (const int shown = machineShown.load(); mc == 10 && ! aMulti.load() && shown >= 0)
            for (int c = 0; c < kChannels; ++c) if (const int r = liveRoute[(size_t) c].load(); r >= 0 && r / 16 == shown)
            {
                int& at = keyChannel[(size_t) n]; auto& as = padNoteAs[(size_t) n]; if (at >= 0) { liveOff (at, as); at = -1; } if (m.isNoteOn()) { as = (uint8_t) rack.padNote (shown, n); at = c; liveNote (c, as, m.getVelocity()); } return;
            }
        if (mc == 10 && ! aMulti.load()) { if (n >= 36 && n < 52) padEvent (n - 36, m.isNoteOn() ? m.getVelocity() : 0); return; }
        int& at = keyChannel[(size_t) n];
        if (m.isNoteOn()) { if (at >= 0) liveOff (at, n); at = ch; liveNote (ch, n, m.getVelocity()); }
        else if (at >= 0) { if (sustain) { if (sustained.size() < sustained.capacity()) sustained.push_back ({ at, n }); } else liveOff (at, n); at = -1; }
    }
    else if (m.isPitchWheel()) bend = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8191.0f);
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc == 1) mod = (float) v / 127.0f;
        else if (cc == 64) { sustain = v >= 64; if (! sustain) { for (auto& [c, k] : sustained) if (keyChannel[(size_t) k] < 0) liveOff (c, k); sustained.clear(); } }
        else if (cc == 120 || cc == 123) engine.allNotesOff();
        else { ccIn[(size_t) cc] = v; lastCc = cc; }
    }
}
bool KingstonProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i) if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    for (auto& i : l.inputBuses) if (! i.isDisabled() && i != juce::AudioChannelSet::stereo() && i != juce::AudioChannelSet::mono()) return false;
    return true;
}
void KingstonProcessor::prepareToPlay (double sr, int block)
{
    rate = sr > 0 ? sr : 44100; rack.prepare (rate, juce::jmax (block, 2048));
    sampState = 0; sampBuf.assign ((size_t) (rate * kMaxSample), 0.0f); sampPos = 0;
    sustained.reserve (128);
    const auto* c = live.load(); using_ = c; engine.setProject (c);
    engine.prepare (rate);
    recorder.prepare (rate);
}

void KingstonProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    keyboard.processNextMidiBuffer (midi, 0, n, true);
    // sampler por la entrada
    const int st = sampState.load();
    auto sample = [&] (const float* a, const float* b)
    {
        float pk = 0; for (int i = 0; i < n; ++i) pk = juce::jmax (pk, std::abs (a[i]), std::abs (b[i]));
        sampLevel = juce::jmax (pk, sampLevel.load() * 0.93f);
        int s = sampState.load(); if (s == 0) return;
        if (s == 1) { if (pk < 0.02f) return; sampPos = 0; sampState = 2; }
        int at = sampPos.load(); const int room = juce::jmin (n, (int) sampBuf.size() - at);
        for (int i = 0; i < room; ++i) sampBuf[(size_t) (at + i)] = (a[i] + b[i]) * 0.5f;
        sampPos = at + room; if (room < n) { sampState = 0; sampDone = true; }
    };
    if (! sampOut.load() && getTotalNumInputChannels() > 0 && buffer.getNumChannels() > 0) sample (buffer.getReadPointer (0), buffer.getReadPointer (juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels()) - 1));
    juce::ignoreUnused (st);
    buffer.clear();
    if (! poweredOn.load())
    {
        if (wasOn) { engine.stop(); engine.reset(); wasOn = false; uiPlaying = false; for (auto& m : meters) m = 0.0f; peakL = peakR = 0.0f; }
        cmdFifo.reset(); midi.clear(); rack.outgoing.clear(); return;
    }
    wasOn = true;
    // proyecto vigente
    for (;;)
    {
        const auto* c = live.load(); taking = c;
        if (c != live.load()) continue;
        engine.setProject (c); using_ = c; break;
    }
    engine.setRepeat (aRepeat.load());
    {
        const auto s = cmdFifo.read (cmdFifo.getNumReady());
        for (int i = 0; i < s.blockSize1; ++i) run (cmds[(size_t) (s.startIndex1 + i)]);
        for (int i = 0; i < s.blockSize2; ++i) run (cmds[(size_t) (s.startIndex2 + i)]);
    }
    // sincronia con el DAW
    if (auto* ph = getPlayHead(); ph != nullptr && ! juce::JUCEApplicationBase::isStandaloneApp())
        if (const auto pos = ph->getPosition())
        {
            const bool on = pos->getIsPlaying(); hostDrives = on; engine.setTempo (on ? pos->getBpm().orFallback (0.0) : 0.0);      // parado el DAW manda el TEMPO de la Kingston
            const double ppq = pos->getPpqPosition().orFallback (0.0);
            if (on && (! hostWasPlaying || std::abs (ppq - hostNext) > 0.03)) { if (! engine.playing()) engine.play (0); engine.allNotesOff(); engine.locateAbsolute (ppq * kPpq); }
            else if (! on && hostWasPlaying) engine.stop();
            hostWasPlaying = on; hostNext = ppq + (double) n / rate * engine.bpmNow() / 60.0;
        }
    engine.siren = siren.load() || pSiren->get(); engine.delayThrow = delayThrow.load() || pThrow->get();
    const int selNow = sel.load();
    for (int i = 0; i < kChannels; ++i) { engine.setBend (i, i == selNow ? bend.load() * 2 : 0.0f); engine.setMod (i, i == selNow ? mod.load() : 0.0f); }

    auto main = getBusBuffer (buffer, false, 0);
    float *l = main.getWritePointer (0), *r = main.getWritePointer (juce::jmin (1, main.getNumChannels() - 1));
    StemOut so; bool any = false;
    for (int i = 0; i < kChannels && i + 1 < getBusCount (false); ++i)
        if (auto* b = getBus (false, i + 1); b != nullptr && b->isEnabled()) { auto x = getBusBuffer (buffer, false, i + 1); if (x.getNumChannels() >= 2) { so.ch[i][0] = x.getWritePointer (0); so.ch[i][1] = x.getWritePointer (1); any = true; } }
    // maquinas en vivo: tocan ahora lo que el secuenciador les mando en el bloque anterior, por el primer canal que las usa
    rack.transport (engine.playing() && engine.countIn() <= 0, engine.bpmNow(), n); rack.process (n);
    for (int i = 0; i < kChannels; ++i) engine.setExternal (i, nullptr, nullptr);
    for (int m = 0; m < LiveRack::Count; ++m) if (rack.on (m)) for (int i = 0; i < kChannels; ++i) if (const int q = liveRoute[(size_t) i].load(); q >= 0 && q / 16 == m) { engine.setExternal (i, rack.out (m, 0), rack.out (m, 1)); break; }
    int at = 0;
    auto render = [&] (int to)
    {
        if (to <= at) return;
        engine.render (l + at, r + at, to - at, any ? &so : nullptr);
        for (auto& c : so.ch) for (auto*& q : c) if (q) q += to - at;
        at = to;
    };
    for (const auto meta : midi) { render (juce::jlimit (at, n, meta.samplePosition)); handleMidi (meta.getMessage(), at); }
    render (n);
    midi.clear(); midi.swapWith (rack.outgoing);
    {
        const juce::SpinLock::ScopedTryLockType lk (pvLock);
        if (lk.isLocked() && ! pvData.empty())
            for (int i = 0; i < n; ++i) { const auto k = (size_t) pvPos; if (k + 1 >= pvData.size()) { pvData.clear(); break; } const float f = (float) (pvPos - (double) k), v = (pvData[k] + (pvData[k + 1] - pvData[k]) * f) * 0.6f; l[i] += v; r[i] += v; pvPos += pvRate / rate; }
    }
    if (sampOut.load()) sample (l, r);
    recorder.process (main);
    for (int i = 0; i < n; i += 96) { const int k = (scopeAt.load() + 1) & 127; scope[(size_t) k] = (l[i] + r[i]) * 0.5f; scopeAt = k; }
    for (int i = 0; i < kChannels; ++i) meters[(size_t) i] = engine.meter (i);
    const float d = std::exp (-(float) n / (float) (rate * 0.25));
    peakL = juce::jmax (main.getMagnitude (0, 0, n), peakL.load() * d); peakR = juce::jmax (main.getMagnitude (juce::jmin (1, main.getNumChannels() - 1), 0, n), peakR.load() * d);
    gainReduction = engine.gainReduction();
    uiPlaying = engine.playing(); uiCount = engine.countIn() > 0; uiTick = engine.tick(); uiPattern = engine.pattern(); uiQueued = engine.queuedPattern(); uiSongStep = engine.currentSongStep();
}

//============================================================================== sonidos del usuario
bool KingstonProcessor::isAudio (const juce::File& f) { return f.hasFileExtension ("wav;mp3;aif;aiff;flac;ogg"); }
bool KingstonProcessor::readAudio (const juce::File& f, std::vector<float>& mono, double& r, double maxSeconds) const
{
    auto& fm = const_cast<juce::AudioFormatManager&> (formats);
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr || rd->sampleRate <= 0 || rd->lengthInSamples <= 0) return false;
    const int len = (int) juce::jmin (rd->lengthInSamples, (juce::int64) (maxSeconds * rd->sampleRate)), chans = juce::jlimit (1, 2, (int) rd->numChannels);
    juce::AudioBuffer<float> b (chans, len); if (! rd->read (&b, 0, len, 0, true, chans > 1)) return false;
    mono.resize ((size_t) len);
    for (int i = 0; i < len; ++i) mono[(size_t) i] = chans > 1 ? (b.getSample (0, i) + b.getSample (1, i)) * 0.5f : b.getSample (0, i);
    r = rd->sampleRate; return true;
}
void KingstonProcessor::preview (const juce::File& f)
{
    std::vector<float> d; double r = 44100;
    if (isAudio (f)) { if (! readAudio (f, d, r, 12)) return; }
    else { SampleBank b; std::string note; addRomFile (b, "USER", f.getFileName().toStdString(), bytes (f, 64 << 20), note); if (b.names().empty()) return; auto s = b.find (b.names()[0]); d = s->zones[0].data; r = s->zones[0].rate; }
    const juce::SpinLock::ScopedLockType lk (pvLock); std::swap (pvData, d); pvRate = r; pvPos = 0;
}
juce::String KingstonProcessor::addUserSample (const juce::String& name, Sample s)
{
    juce::String full = "USER/" + (name.trim().isEmpty() ? juce::String ("Muestra") : name.trim().replaceCharacters ("/\\\"", "--'")).substring (0, 40), base = full;
    for (int i = 2; userSamples.count (full.toStdString()) > 0; ++i) full = base + " " + juce::String (i);
    s.user = true; userSamples[full.toStdString()] = s;
    auto b = std::make_shared<SampleBank> (*bank); b->add (full.toStdString(), std::move (s)); bank = b;
    return full;
}
bool KingstonProcessor::loadFile (const juce::File& f, int c, juce::String& msg)
{
    if (f.hasFileExtension ("json")) { const bool ok = readJson (f.loadFileAsString(), msg); if (ok) { currentRiddim = -1; msg = "Proyecto abierto: " + f.getFileName(); } return ok; }
    if (f.hasFileExtension ("mid;midi")) return importMidi (f, msg);
    if (f.hasFileExtension ("syx"))
    {
        auto v = parseFmSysex (bytes (f, 1 << 20)); if (v.empty()) { msg = f.getFileName() + " no es un banco de DX7, DX100 ni TX81Z"; return false; }
        edit ([&] (Project& p) { auto& q = p.ch[(size_t) c]; if (q.engine != Engine::FM) { q.engine = Engine::FM; q.engineDefaults(); q.oneShot = false; } q.fm = v[0]; q.name = v[0].name; });
        msg = juce::String ((int) v.size()) + " voces FM en la lista (la primera esta en el canal " + juce::String (c + 1) + ")"; fmBanks.insert (fmBanks.begin(), { f.getFileNameWithoutExtension(), std::move (v) }); return true;
    }
    Sample s;
    if (isAudio (f)) { Zone z; double r; if (! readAudio (f, z.data, r, kMaxSample)) { msg = "No pude leer " + f.getFileName(); return false; } z.rate = (float) r; s.zones.push_back (std::move (z)); }
    else
    {
        SampleBank b; std::string note; addRomFile (b, "USER", f.getFileName().toStdString(), bytes (f, 64 << 20), note);
        if (b.names().empty()) { msg = f.getFileName() + ": " + juce::String (note.empty() ? "formato desconocido" : note); return false; }
        s = *b.find (b.names()[0]);
    }
    const bool brief = (float) s.zones[0].data.size() / s.zones[0].rate < 2.5f || c < 8;
    const auto name = addUserSample (f.getFileNameWithoutExtension(), std::move (s));
    edit ([&] (Project& p)
    {
        auto& q = p.ch[(size_t) c]; const auto old = q; q = Patch(); q.name = f.getFileNameWithoutExtension().substring (0, 24).toStdString(); q.source = name.toStdString(); q.oneShot = brief; q.color = old.color;
        q.volume = old.volume; q.pan = old.pan; q.delaySend = old.delaySend; q.reverbSend = old.reverbSend; q.choke = old.choke; q.k[kRelease] = 0.2f;
    });
    msg = f.getFileName() + " en el canal " + juce::String (c + 1);
    return true;
}

//============================================================================== sampler
void KingstonProcessor::samplerStart()
{
    if (! sampleFromOutput && getTotalNumInputChannels() == 0) { say ("Aqui no hay entrada de audio: elige SALIDA para grabar lo que toca la Kingston, o carga un archivo"); return; }
    sampOut = sampleFromOutput; sampPos = 0; sampState = 1;
}
void KingstonProcessor::samplerStop() { const int s = sampState.exchange (0); if (s == 2 && sampPos.load() > 200) sampDone = true; }
float KingstonProcessor::samplerSeconds() const { return (float) (sampPos.load() / rate); }
void KingstonProcessor::editTake (TakeEdit e)
{
    auto& d = take.data; if (d.empty()) return;
    const auto a = (size_t) (take.start * (float) d.size()), b = juce::jmax (a + 1, (size_t) (take.end * (float) d.size()));
    float pk = 1e-6f; for (size_t i = a; i < b; ++i) pk = juce::jmax (pk, std::abs (d[i]));
    switch (e)
    {
        case TakeEdit::Trim: d = std::vector<float> (d.begin() + (long) a, d.begin() + (long) b); take.start = 0; take.end = 1; break;
        case TakeEdit::Normalise: for (size_t i = a; i < b; ++i) d[i] *= 0.98f / pk; break;
        case TakeEdit::Reverse: std::reverse (d.begin() + (long) a, d.begin() + (long) b); break;
        case TakeEdit::FadeOut: for (size_t i = a; i < b; ++i) d[i] *= 1 - (float) (i - a) / (float) (b - a); break;
        case TakeEdit::Louder: for (size_t i = a; i < b; ++i) d[i] = std::tanh (d[i] * 1.6f); break;
    }
    ++rev;
}
void KingstonProcessor::takeToChannel (int c, juce::String& msg)
{
    if (take.data.empty()) { msg = "Primero graba o carga una muestra"; return; }
    Sample s; Zone z; z.rate = (float) take.rate; const auto n = (float) take.data.size();
    z.data.assign (take.data.begin() + (long) (take.start * n), take.data.begin() + (long) juce::jmax (take.start * n + 1, take.end * n)); s.zones.push_back (std::move (z));
    const auto name = addUserSample (take.name, std::move (s));
    edit ([&] (Project& p) { auto& q = p.ch[(size_t) c]; const auto old = q; q = Patch(); q.name = take.name.substring (0, 24).toStdString(); q.source = name.toStdString(); q.oneShot = true; q.color = old.color; q.volume = old.volume; q.pan = old.pan; q.delaySend = old.delaySend; q.reverbSend = old.reverbSend; });
    msg = take.name + " en el canal " + juce::String (c + 1);
}
void KingstonProcessor::takeFromChannel (juce::String& msg)
{
    const auto& q = patch(); auto s = bank->find (q.source); if (! s) s = realSound (q.source); if (! s) s = modeledBank().find (q.source);
    if (q.engine != Engine::Rompler || ! s || s->zones.empty()) { msg = "Este canal no toca una muestra: usa SALIDA para grabarlo"; return; }
    const Zone* z = &s->zones[0]; for (auto& x : s->zones) if (std::abs (x.root - (float) q.padNote) < std::abs (z->root - (float) q.padNote)) z = &x;
    take.data = z->data; take.rate = z->rate; take.start = 0; take.end = 1; take.name = juce::String (q.name); ++rev; msg = "Editando " + take.name;
}
void KingstonProcessor::chopTake (int slices, juce::String& msg)
{
    auto& d = take.data; if (d.size() < 1000) { msg = "Primero graba o carga una muestra"; return; }
    const auto a = (size_t) (take.start * (float) d.size()), b = (size_t) (take.end * (float) d.size());
    std::vector<size_t> cut { a };
    if (slices > 0) for (int i = 1; i < slices; ++i) cut.push_back (a + (b - a) * (size_t) i / (size_t) slices);
    else
    {
        // por golpes: donde la energia salta sobre la media reciente
        const auto w = (size_t) (take.rate * 0.005); float slow = 0; size_t last = a;
        for (size_t i = a; i + w < b; i += w)
        {
            float e = 0; for (size_t k = i; k < i + w; ++k) e += d[k] * d[k]; e = std::sqrt (e / (float) w);
            if (e > 0.03f && e > slow * 1.8f && (float) (i - last) > take.rate * 0.07 && cut.size() < 16) { cut.push_back (i > 60 ? i - 60 : i); last = i; }
            slow += (e - slow) * 0.12f;
        }
    }
    Sample s;
    for (size_t i = 0; i < cut.size(); ++i)
    {
        Zone z; z.rate = (float) take.rate; z.root = 60.0f + (float) i; const size_t e = i + 1 < cut.size() ? cut[i + 1] : b; if (e <= cut[i] + 8) continue;
        z.data.assign (d.begin() + (long) cut[i], d.begin() + (long) e);
        const size_t f = juce::jmin (z.data.size() / 4, (size_t) (take.rate * 0.003)); for (size_t k = 0; k < f; ++k) z.data[z.data.size() - 1 - k] *= (float) k / (float) f;
        s.zones.push_back (std::move (z));
    }
    const int count = (int) s.zones.size(); const auto name = addUserSample (take.name + " trozos", std::move (s)); const int c = selected();
    edit ([&] (Project& p) { auto& q = p.ch[(size_t) c]; const auto old = q; q = Patch(); q.name = (take.name.substring (0, 16) + " trozos").toStdString(); q.source = name.toStdString(); q.oneShot = true; q.mono = true; q.padNote = 60; q.volume = old.volume; q.pan = old.pan; q.color = old.color; });
    levels = Levels::Pitch;
    msg = juce::String (count) + " trozos: los pads 1-" + juce::String (count) + " (16 LEVELS) y las teclas desde Do central tocan cada uno";
}
juce::Array<juce::File> KingstonProcessor::recordFolders()
{
    juce::Array<juce::File> out;
   #if JUCE_WINDOWS
    const auto local = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
   #else
    const auto local = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #endif
    auto jobs = local.getChildFile ("Retracker").getChildFile ("jobs").findChildFiles (juce::File::findDirectories, false); jobs.sort();
    for (int i = jobs.size(); --i >= 0;) { const auto o = jobs[i].getChildFile ("out"); if (o.getNumberOfChildFiles (juce::File::findFiles, "*_drums.wav") > 0) out.add (o); }
    return out;
}
juce::File KingstonProcessor::recreatedFolder() const { return xstudio::bridgeFolder ("Kingston").getChildFile ("Recreadas"); }
bool KingstonProcessor::recreate (const juce::File& song, juce::String& msg)
{
    if (recreating()) { msg = "Ya estoy recreando una cancion"; return false; } if (! song.exists()) { msg = "No encuentro ese archivo"; return false; }
    maker = std::make_unique<Recreator>(); maker->input = song; maker->library = recreatedFolder(); maker->pack = pack; maker->bank = bank; maker->folders.push_back (libraryFolder());
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory); for (const auto& base : { juce::File::getSpecialLocation (juce::File::userDesktopDirectory), home.getChildFile ("OneDrive").getChildFile ("Desktop"), juce::File::getSpecialLocation (juce::File::userMusicDirectory), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), home.getChildFile ("Downloads") }) if (base.isDirectory()) for (const auto& e : juce::RangedDirectoryIterator (base, false, "*", juce::File::findDirectories)) { const auto n = e.getFile().getFileName(); if ((n.containsIgnoreCase ("sample") || n.containsIgnoreCase ("drum") || n.containsIgnoreCase ("kit") || n.containsIgnoreCase ("sonido") || n.containsIgnoreCase ("librer") || n.containsIgnoreCase ("loops")) && std::find (maker->folders.begin(), maker->folders.end(), e.getFile()) == maker->folders.end()) maker->folders.push_back (e.getFile()); }
    maker->startThread (juce::Thread::Priority::low); msg = "Recreando " + song.getFileName() + ": puedes seguir tocando, aviso al terminar"; return true;
}
void KingstonProcessor::applyRecreated()
{
    auto& m = *maker; if (m.error.isNotEmpty()) { say ("Recrear: " + m.error); return; }
    // cada clase de golpe y cada instrumento en su canal, con el primero de su lista
    static constexpr int chan[kHitKinds] = { 0, 1, 3, 4, 5 }; static constexpr int home[7] = { 8, 10, 11, 12, 13, 14, 15 }; Project np; np.name = m.title.substring (0, 32).toStdString(); np.style = "Recreada de tu grabacion"; np.bpm = juce::jlimit (30.0, 300.0, m.map.bpm); np.swing = 50; np.clock = 0; np.fx = proj.fx; np.fx.drive = 0; for (auto& c : np.ch) { c = Patch(); c.volume = 0.6f; }
    float level[kChannels] {}; std::array<std::vector<Note>, kChannels> all; const double k = np.bpm / 60 * kPpq; int end = 1; auto tick = [&] (double t) { return juce::roundToInt ((t - m.map.start) * k); };
    auto use = [&] (Patch& q, const Recreator::Match& x, const juce::String& name) { if (x.file.existsAsFile()) q.source = addUserSample (x.file.getFileNameWithoutExtension(), x.sample).toStdString(); else q.source = x.source; q.name = name.substring (0, 40).toStdString(); };
    for (int h = 0; h < kHitKinds; ++h) { if (m.hits[h].empty()) continue; auto& q = np.ch[(size_t) chan[h]]; use (q, m.hits[h][0], juce::String (Recreator::kindName (h)) + ": " + m.hits[h][0].label); q.oneShot = true; q.k[kVelocity] = 0.6f; q.k[kRelease] = 0.3f; if (h == HitHat || h == HitOpen) q.choke = 1; level[chan[h]] = m.hitPeak[h]; }
    for (auto& h : m.map.hits) if (const int t = tick (h.time); t >= 0) { all[(size_t) chan[h.kind]].push_back ({ t, 20, 60, juce::jlimit (20, 127, juce::roundToInt (40 + 87 * h.level)) }); end = juce::jmax (end, t + 1); }
    for (size_t i = 0; i < m.tracks.size() && i < 7; ++i) { auto& t = m.tracks[i]; int c = t.bass ? 8 : -1; if (c < 0) { for (int x : home) if (x != 8 && all[(size_t) x].empty()) { c = x; break; } } if (c < 0 || ! all[(size_t) c].empty() || t.top.empty()) continue; auto& q = np.ch[(size_t) c]; use (q, t.top[0], t.name + ": " + t.top[0].label); q.oneShot = false; q.mono = ! t.chords; q.k[kSustain] = 1; q.k[kRelease] = 0.16f; if (! t.bass) q.reverbSend = 0.16f; level[c] = t.rms; for (auto& n : t.notes) if (const int a = tick (n.start); a >= 0) { all[(size_t) c].push_back ({ a, juce::jmax (6, tick (n.end) - a), n.note, juce::jlimit (30, 127, juce::roundToInt (45 + 82 * n.level)) }); end = juce::jmax (end, a + 1); } }
    np.pats.clear(); np.song.clear(); const int bars = juce::jmax (1, (end + kTicksBar - 1) / kTicksBar); int at = 0; while (at < bars && np.pats.size() < 99) { int n = juce::jmin (8, bars - at); for (auto& s : m.map.parts) if (s.bar > at && s.bar < at + n) n = s.bar - at; Pattern q; q.bars = n; q.name = "Compas " + std::to_string (at + 1); const int a = at * kTicksBar, z = a + n * kTicksBar; for (size_t c = 0; c < kChannels; ++c) { for (auto x : all[c]) if (x.tick >= a && x.tick < z) { x.tick -= a; q.notes[c].push_back (x); } std::stable_sort (q.notes[c].begin(), q.notes[c].end(), [] (const Note& x, const Note& y) { return x.tick < y.tick; }); } np.song.push_back ({ (int) np.pats.size(), 1 }); np.pats.push_back (std::move (q)); at += n; }
    stop(); edit ([&] (Project& p) { p = np; }); resolveD50 (proj);
    // la mezcla de la grabacion: cada canal al nivel que tenia su pista, y la octava que toca
    float need[kChannels] {}, top = 0; for (size_t c = 0; c < kChannels; ++c) { if (level[c] <= 0 || proj.ch[c].source.empty()) continue; auto& q = proj.ch[c]; std::map<int, int> count; int note = 60, most = 0; for (auto& n : all[c]) if (++count[n.note] > most) { most = count[n.note]; note = n.note; } auto h = listen (q, note, bank); if (c >= 8 && h.hz > 0) { const double want = 440 * std::exp2 ((note - 69) / 12.0); if (const int oct = juce::jlimit (-2, 2, juce::roundToInt (std::log2 (want / h.hz))); oct != 0) { q.k[kTune] = juce::jlimit (0.0f, 1.0f, q.k[kTune] + (float) oct * 0.25f); h = listen (q, note, bank); } } const float has = c < 8 ? h.peak : h.rms; if (has < 1e-5f) continue; need[c] = 0.7f * std::sqrt (level[c] / has); top = juce::jmax (top, need[c]); }
    for (size_t c = 0; c < kChannels; ++c) if (need[c] > 0) proj.ch[c].volume = juce::jlimit (0.08f, 1.0f, need[c] / top * 0.85f);
    send ({ Cmd::Pattern, 0 }); uiPattern = 0; currentRiddim = -1; pristine = false; setSongMode (true); publish();
    say (m.title + ": " + juce::String (m.map.bpm, 1) + " BPM, " + juce::String (m.map.bars) + " compases, " + juce::String ((int) m.map.hits.size()) + " golpes y " + juce::String ((int) m.tracks.size()) + " instrumentos. PLAY la toca. El informe, los MIDI y los sonidos estan en Documentos, XStudio, Kingston, Recreadas");
}
bool KingstonProcessor::loadRecord (const juce::File& dir, juce::String& msg)
{
    RecordStems st; juce::Array<juce::File> f; dir.findChildFiles (f, juce::File::findFiles, false, "*.wav;*.mp3;*.flac;*.aif"); f.sort(); juce::String title; double rate = 0;
    auto tag = [] (const juce::File& x) { return x.getFileNameWithoutExtension().fromLastOccurrenceOf ("_", false, false).toLowerCase(); };
    bool parts = false; for (auto& x : f) { const auto t = tag (x); parts = parts || t.contains ("guit") || t.contains ("piano") || t.contains ("key") || t.contains ("synth") || t.contains ("wind") || t.contains ("string"); }
    for (auto& x : f)
    {
        const auto t = tag (x); if (t.contains ("vocal") || t.contains ("voz") || t.contains ("original") || t.contains ("mix")) continue;
        const bool drums = t.contains ("drum") || t.contains ("bater"), bass = t.contains ("bass") || t.contains ("bajo"); if (! drums && ! bass && parts && t.contains ("other") && f.size() > 6) continue;
        std::vector<float> d; double r = 0; if (! readAudio (x, d, r, 600)) continue; if (rate == 0) rate = r;
        if (std::abs (r - rate) > 1) { std::vector<float> o ((size_t) ((double) d.size() * rate / r)); for (size_t i = 0; i < o.size(); ++i) { const double p = (double) i * r / rate; const auto k = (size_t) p; o[i] = k + 1 < d.size() ? d[k] + (d[k + 1] - d[k]) * (float) (p - (double) k) : 0; } d = std::move (o); }
        auto& to = drums ? st.drums : bass ? st.bass : st.other; if (to.size() < d.size()) to.resize (d.size()); for (size_t i = 0; i < d.size(); ++i) to[i] += d[i];
        if (drums) title = x.getFileNameWithoutExtension().upToLastOccurrenceOf ("_", false, false);
    }
    if (st.drums.empty()) { msg = "En " + dir.getFileName() + " no hay una pista de bateria (..._drums.wav). Separa antes la cancion en Retracker"; return false; }
    st.rate = rate; auto r = riddimFromRecord (st); if (! r.error.empty() || r.parts.empty()) { msg = r.error.empty() ? juce::String ("No encontre ocho compases limpios de bateria") : juce::String (r.error); return false; }
    if (title.isEmpty()) title = dir.getFileName(); title = title.substring (0, 32); static const char* const names[4] = { "Bombo", "Caja", "Tom y percusion", "Charles" }; static constexpr int chan[4] = { 0, 1, 5, 3 };
    std::string src[6]; for (int k = 0; k < 4; ++k) if (! r.drums[k].zones.empty()) src[k] = addUserSample (title + " " + names[k], std::move (r.drums[k])).toStdString();
    if (! r.bass.zones.empty()) src[4] = addUserSample (title + " Bajo", std::move (r.bass)).toStdString(); if (! r.other.zones.empty()) src[5] = addUserSample (title + " Instrumentos", std::move (r.other)).toStdString();
    int hits = 0;
    stop(); edit ([&] (Project& p)
    {
        p.name = title.toStdString(); p.style = "Desde tu grabacion"; p.bpm = juce::jlimit (30.0, 300.0, r.bpm); p.swing = 50; p.clock = 0; p.fx.drive = 0; for (auto& c : p.ch) c.mute = c.solo = false;
        auto put = [&] (int c, const std::string& s, const char* name, int note) { if (s.empty()) return; auto& q = p.ch[(size_t) c]; q = Patch(); q.name = name; q.source = s; q.oneShot = true; q.color = Color::Clean; q.padNote = note; q.volume = 0.7f; };
        for (int k = 0; k < 4; ++k) put (chan[k], src[k], names[k], 24); put (8, src[4], "Bajo de la grabacion", 60); put (10, src[5], "Instrumentos", 60);
        p.pats.clear(); auto pattern = [&] (const char* name, size_t part, bool bass, bool other)
        {
            Pattern q; q.name = name; q.bars = 8; const auto& a = r.parts[juce::jmin (part, r.parts.size() - 1)]; const int key = 60 + (int) juce::jmin (part, r.parts.size() - 1);
            for (auto& h : a.hits) if (! src[h.kind].empty()) { q.notes[(size_t) chan[h.kind]].push_back ({ h.step * 24, 22, 24 + h.zone, 127 }); ++hits; }
            if (bass && ! src[4].empty()) q.notes[8].push_back ({ 0, 8 * kTicksBar - 2, key, 127 }); if (other && ! src[5].empty()) q.notes[10].push_back ({ 0, 8 * kTicksBar - 2, key, 127 }); p.pats.push_back (std::move (q));
        };
        pattern ("Completo A", 0, true, true); pattern ("Completo B", 1, true, true); pattern ("Bajo y bateria", 0, true, false); pattern ("Solo bateria", 0, false, false); p.song = { { 3, 1 }, { 2, 1 }, { 0, 2 }, { 1, 2 }, { 2, 1 }, { 0, 1 } };
    }); send ({ Cmd::Pattern, 0 }); uiPattern = 0; setSongMode (false); currentRiddim = -1;
    msg = title + ": " + juce::String (r.bpm, 1) + " BPM, patron de bateria con " + juce::String (hits / 4) + " golpes por vuelta, bajo e instrumentos. PLAY lo toca; cambia el sonido de un canal y se queda el patron"; return true;
}
bool KingstonProcessor::loadSong (const juce::File& dir, bool audio, juce::String& msg)
{
    juce::Array<juce::File> f; dir.findChildFiles (f, juce::File::findFiles, false, audio ? "*.wav;*.mp3;*.flac;*.aif" : "*.mid;*.midi"); f.sort(); auto has = [] (const juce::File& x, const char* w) { return x.getFileNameWithoutExtension().containsIgnoreCase (w); };
    for (int i = f.size(); --i >= 0;) if (has (f[i], "original") || (audio && (has (f[i], "vocal") || has (f[i], "rest")) && f.size() > 6)) f.remove (i);
    if (f.isEmpty()) { msg = "En " + dir.getFileName() + " no hay " + (audio ? "pistas de audio" : "archivos .mid"); return false; }
    if (! audio)
    {
        juce::MidiFile all; bool tempo = false; int div = 0;
        for (auto& x : f)
        {
            if (has (x, "vocal")) continue; juce::FileInputStream in (x); juce::MidiFile m; if (! in.openedOk() || ! m.readFrom (in) || m.getTimeFormat() <= 0) continue; if (div == 0) { div = m.getTimeFormat(); all.setTicksPerQuarterNote (div); }
            const int program = has (x, "bass") || has (x, "bajo") ? 33 : has (x, "guit") ? 27 : has (x, "key") || has (x, "piano") ? 0 : has (x, "string") ? 48 : has (x, "wind") || has (x, "brass") ? 61 : has (x, "synth") ? 81 : has (x, "drum") || has (x, "bater") ? -10 : -1; const int channel = program == -10 ? 10 : juce::jlimit (1, 16, all.getNumTracks() + 1 >= 10 ? all.getNumTracks() + 2 : all.getNumTracks() + 1);
            for (int t = 0; t < m.getNumTracks(); ++t)
            {
                juce::MidiMessageSequence s; if (program >= 0) s.addEvent (juce::MidiMessage::programChange (channel, program), 0);
                for (auto* e : *m.getTrack (t)) { auto g = e->message; if (g.isProgramChange() && program != -1) continue; if (g.isTempoMetaEvent()) { if (tempo) continue; tempo = true; } else if (g.isMetaEvent()) continue; if (g.getChannel() > 0) g.setChannel (channel); g.setTimeStamp (g.getTimeStamp() * div / m.getTimeFormat()); s.addEvent (g); }
                if (s.getNumEvents() > 1) all.addTrack (s);
            }
        }
        juce::TemporaryFile tmp (".mid"); { juce::FileOutputStream o (tmp.getFile()); if (! o.openedOk() || ! all.writeTo (o)) { msg = "No pude juntar las pistas"; return false; } }
        const auto named = tmp.getFile().getSiblingFile (juce::File::createLegalFileName (f[0].getFileNameWithoutExtension().upToLastOccurrenceOf ("_", false, false)) + ".mid"); tmp.getFile().copyFileTo (named); const bool ok = importMidi (named, msg); named.deleteFile(); return ok;
    }
    // audio: cada pista entera en su canal, lanzada en el primer compas
    static constexpr int order[] = { 0, 8, 10, 12, 13, 14, 15, 11 }; int n = 0; double seconds = 0; std::vector<std::pair<int, std::string>> put; std::vector<juce::String> labels;
    for (auto& x : f)
    {
        if (n >= 8) break; Zone z; double r = 0; if (! readAudio (x, z.data, r, 480)) continue; z.rate = (float) r; z.root = 60; seconds = juce::jmax (seconds, (double) z.data.size() / r); Sample s; s.zones.push_back (std::move (z)); const auto label = x.getFileNameWithoutExtension().fromLastOccurrenceOf ("_", false, false);
        const int c = has (x, "drum") ? 0 : has (x, "bass") ? 8 : order[n == 0 || n == 1 ? n + 2 : n]; put.push_back ({ c, addUserSample (x.getFileNameWithoutExtension(), std::move (s)).toStdString() }); labels.push_back (label); ++n;
    }
    if (n == 0) { msg = "No pude leer las pistas"; return false; }
    double bpm = 0; for (auto& x : dir.findChildFiles (juce::File::findFiles, false, "*.mid")) { juce::FileInputStream in (x); juce::MidiFile m; if (! in.openedOk() || ! m.readFrom (in)) continue; juce::MidiMessageSequence t; m.findAllTempoEvents (t); if (t.getNumEvents() > 0) { bpm = 60.0 / t.getEventPointer (0)->message.getTempoSecondsPerQuarterNote(); break; } }
    stop(); edit ([&] (Project& p)
    {
        if (bpm > 30) p.bpm = juce::jlimit (30.0, 300.0, bpm); const int bars = juce::jlimit (1, 64, (int) std::ceil (seconds * p.bpm / 240)); Pattern q; q.name = "Pistas"; q.bars = bars; p.name = dir.getFileName().toStdString(); if (const auto t = f[0].getFileNameWithoutExtension().upToLastOccurrenceOf ("_", false, false); t.isNotEmpty()) p.name = t.substring (0, 32).toStdString(); p.style = "Pistas de audio";
        for (size_t i = 0; i < put.size(); ++i) { auto& c = p.ch[(size_t) put[i].first]; c = Patch(); c.name = labels[i].toStdString(); c.source = put[i].second; c.oneShot = true; c.padNote = 60; c.volume = 0.7f; q.notes[(size_t) put[i].first].push_back ({ 0, bars * kTicksBar - 4, 60, 127 }); }
        p.pats.assign (1, q); p.song.clear();
    }); send ({ Cmd::Pattern, 0 }); uiPattern = 0; setSongMode (false); currentRiddim = -1;
    msg = juce::String (n) + " pistas de audio, una por canal, " + juce::String (proj.bpm, 1) + " BPM. PLAY las toca; MUTE quita la que quieras para poner la tuya"; return true;
}
// un canal solo, seco y con su filtro: la maquina a la que vaya pone su propio color
std::vector<float> KingstonProcessor::channelSound (size_t i, double R)
{
    Project q; q.ch[0] = proj.ch[i]; auto& c = q.ch[0]; if (LiveRack::route (c.source) >= 0 && c.engine == Engine::Rompler) return {}; c.pan = 0.5f; c.delaySend = c.reverbSend = 0; c.mute = c.solo = false; c.volume = 0.8f; c.insert = 0; c.color = Color::Clean; q.fx.drive = 0;
    const auto k = compile (q, bank); Workstation w; w.prepare (R); w.setProject (k.get()); const int len = (int) (R * (c.oneShot ? 2.4 : 1.6)); std::vector<float> l ((size_t) len), r (l), a (l), b (l); StemOut so; so.ch[0][0] = a.data(); so.ch[0][1] = b.data(); w.noteOn (0, c.padNote, 110); w.render (l.data(), r.data(), len, &so);
    std::vector<float> x ((size_t) len); float pk = 0; for (size_t s = 0; s < x.size(); ++s) { x[s] = (a[s] + b[s]) * 0.5f; pk = juce::jmax (pk, std::abs (x[s])); } if (pk < 1e-4f) return {};
    size_t end = x.size(); while (end > 200 && std::abs (x[end - 1]) < pk * 0.004f) --end; x.resize (end); const size_t fade = juce::jmin<size_t> (end / 4, 400); for (size_t s = 0; s < fade; ++s) x[end - 1 - s] *= (float) s / (float) fade; for (auto& v : x) v *= 0.97f / pk; return x;
}
juce::File KingstonProcessor::exportMachine (int m, juce::String& msg)
{
    static const char* const folders[3] = { "ASR-10", "SP-12 y SP-1200", "MPC60 y MPC3000" }; static constexpr double rates[3] = { 44100, 27500, 44100 };
    const auto dir = xstudio::bridgeFolder ("Kingston").getChildFile ("Para las maquinas").getChildFile (juce::File::createLegalFileName (juce::String (proj.name)) + " - " + folders[m]); dir.createDirectory();
    const double R = rates[m]; int n = 0, pads = 0; resolveD50 (proj);
    for (size_t i = 0; i < kChannels; ++i)
    {
        auto x = channelSound (i, R); if (x.empty()) continue; if (m == 1) for (auto& v : x) v = std::round (v * 2047) / 2048; const auto& c = proj.ch[i];
        const auto name = juce::String (i + 1).paddedLeft ('0', 2) + " " + juce::String (c.name).retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -").trim().substring (0, 12); const auto f = dir.getChildFile (name + ".wav");
        f.deleteFile(); juce::WavAudioFormat wav; auto os = f.createOutputStream(); if (os == nullptr) continue; std::unique_ptr<juce::AudioFormatWriter> wr (wav.createWriterFor (os.get(), R, 1, 16, {}, 0)); if (wr == nullptr) continue; os.release(); const float* p[1] = { x.data() }; wr->writeFromFloatArrays (p, 1, (int) x.size()); wr.reset(); ++n;
        if (m == 2)      // .SND de la MPC3000: 38 bytes de cabecera y PCM de 16 bits
        {
            juce::MemoryBlock mb (38 + x.size() * 2, true); auto* h = static_cast<uint8_t*> (mb.getData()); auto put = [&] (int at, uint32_t v, int bytes) { for (int z = 0; z < bytes; ++z) h[at + z] = (uint8_t) (v >> (8 * z)); };
            h[0] = 1; h[1] = 2; for (int z = 0; z < 16; ++z) h[2 + z] = (uint8_t) (z < name.length() ? (char) name[z] : ' '); h[0x13] = 100; put (0x1a, (uint32_t) x.size() - 1, 4); put (0x1e, (uint32_t) x.size(), 4); put (0x22, 0x07d0, 2); put (0x24, 1, 2);
            for (size_t s = 0; s < x.size(); ++s) put (38 + (int) s * 2, (uint32_t) (uint16_t) (int16_t) std::lround (x[s] * 32767), 2); dir.getChildFile (name + ".SND").replaceWithData (mb.getData(), mb.getSize());
        }
        if (m == 1 && i < 8 && rack.sample ((int) i, f)) ++pads;
    }
    msg = juce::String (n) + " sonidos de " + juce::String (proj.name) + " para " + folders[m] + (pads ? "; " + juce::String (pads) + " ya estan en los pads de la SP-12 en vivo" : m == 0 ? ". En la sala XS-10: Crear disco con WAV/MP3" : m == 1 ? ". Arrastralos a los pads del XS-12 Turbo" : ". En MPC3000 Studio: Crear programa con WAV/MP3; los .SND van a un disco"); return dir;
}
bool KingstonProcessor::saveTake (const juce::File& f) const
{
    if (take.data.empty()) return false;
    f.deleteFile(); auto out = f.createOutputStream(); if (out == nullptr) return false;
    juce::WavAudioFormat wav; std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (out.get(), take.rate, 1, 16, {}, 0)); if (w == nullptr) return false;
    out.release(); const auto n = (float) take.data.size(); const auto a = (size_t) (take.start * n), b = (size_t) (take.end * n); const float* p = take.data.data() + a;
    return w->writeFromFloatArrays (&p, 1, (int) (b - a));
}

//============================================================================== MIDI de archivo
namespace
{
    // programa General MIDI -> preset de la Kingston
    const char* gmPreset (int g, bool brief)
    {
        static const char* const piano[8] = { "Piano de Cola Real", "Piano House Real", "Piano CP80 Real", "Piano House Real", "Wurlitzer Real", "Piano Electrico FM", "Clavi Skank", "Clavi Skank" };
        static const char* const chime[8] = { "FM Tubular Bell", "FM Tubular Bell", "FM Tubular Bell", "FM Marimba", "FM Marimba", "FM Marimba", "FM Tubular Bell", "Metallic Spring" };
        static const char* const bass[8] = { "Contrabajo Real", "Bajo Electrico Real", "Bajo Electrico Real", "Bajo Electrico Redondo", "Bajo Slap Real", "Bajo Slap Real", "Lately Bass", "Bajo Yard Gordo" };
        static const char* const brass[8] = { "Trompeta Real", "Trombon Real", "Trombon Real", "Trompeta con Sordina", "Metales Largos Reales", "Metales Largos Reales", "Metales Cortos Reales", "Metales Cortos Reales" };
        static const char* const reed[8] = { "Saxo Alto Real", "Saxo Alto Real", "Saxo Tenor Real", "Saxo Tenor Real", "Clarinete Real", "Clarinete Real", "Trombon Real", "Clarinete Real" };
        g = juce::jlimit (0, 127, g); const int k = g & 7;
        switch (g >> 3)
        {
            case 0: return piano[k]; case 1: return chime[k]; case 2: return k == 5 || k == 6 || k == 7 ? "Armonica Real" : "M1 Organ 2";
            case 3: return k == 4 ? "Guitarra Tapada Real" : k < 2 || ! brief ? "Guitarra Limpia Real" : "Guitarra Picada Real"; case 4: return bass[k];
            case 5: return k == 5 ? "Pizzicato Real" : k == 6 ? "Guitarra Limpia Real" : k == 7 ? "FM Marimba" : brief ? "Cuerdas Cortas Reales" : "Cuerdas Reales"; case 6: return k == 7 ? "Golpe de Orquesta Real" : k >= 4 ? "Pad PWM" : brief ? "Cuerdas Cortas Reales" : "Cuerdas Reales";
            case 7: return g >= 60 ? (brief ? "Metales Cortos Reales" : "Metales Largos Reales") : brass[k]; case 8: return reed[k]; case 9: return "Flauta Real"; case 10: return k == 0 ? "Lead Cuadrada" : k == 1 ? "Lead Sierra Filtrada" : "Lead Triangulo";
            case 11: return k == 0 ? "D-50 Fantasia" : "Pad PWM"; case 12: return "D-50 Native Dance"; case 13: return "Guitarra Picada Real"; case 14: return "FM Marimba"; default: return "Laser";
        }
    }
    // golpe General MIDI -> canal de la Kingston y su nota en los juegos de percusion (0 = la del pad)
    std::pair<int, int> gmDrum (int d)
    {
        switch (d)
        {
            case 35: case 36: return { 0, 0 }; case 38: case 40: return { 1, 0 }; case 39: return { 2, 0 }; case 42: case 44: return { 3, 0 }; case 46: return { 4, 0 };
            case 52: case 55: case 57: return { 6, 49 }; case 59: return { 6, 51 }; case 82: return { 5, 70 }; case 74: return { 5, 73 }; case 72: return { 5, 71 }; case 80: return { 5, 81 }; case 34: return { 6, 37 }; default: break;
        }
        if (d == 65 || d == 66) return { 6, d }; if (kitHas (false, d)) return { 6, d }; if (kitHas (true, d)) return { 5, d };
        return { 5, 75 };
    }
}
bool KingstonProcessor::importMidi (const juce::File& f, juce::String& msg)
{
    juce::FileInputStream in (f); juce::MidiFile mf;
    if (! in.openedOk() || ! mf.readFrom (in) || mf.getTimeFormat() <= 0) { msg = "No pude leer " + f.getFileName(); return false; }
    const double k = (double) kPpq / mf.getTimeFormat(); double bpm = 0, end = 0; bool tempos = false, own = false;      // own: lo exporto una Kingston, canal por canal
    struct Part { std::vector<Note> n; double sum = 0, len = 0; int program = -1, volume = -1, pan = -1; };
    std::map<int, Part> parts; std::array<std::vector<Note>, kChannels> out; int hits10 = 0;
    std::array<int, 17> program {}, volume {}, pan {}; program.fill (-1); volume.fill (-1); pan.fill (-1);
    for (int t = 0; t < mf.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence s (*mf.getTrack (t)); s.updateMatchedPairs();
        for (auto* e : s)
        {
            const auto& m = e->message; const auto mc = (size_t) m.getChannel();
            if (m.isTempoMetaEvent() && m.getTempoSecondsPerQuarterNote() > 0) { const double b = 60.0 / m.getTempoSecondsPerQuarterNote(); if (bpm == 0) bpm = b; else if (std::abs (b / bpm - 1) > 0.03) tempos = true; }
            if (m.isTextMetaEvent() && m.getTextFromTextMetaEvent() == "KINGSTON 90s") own = true;
            if (m.isProgramChange()) { if (program[mc] < 0) program[mc] = m.getProgramChangeNumber(); if (auto q = parts.find (t * 17 + (int) mc); q == parts.end()) parts[t * 17 + (int) mc].program = m.getProgramChangeNumber(); }
            if (m.isController() && m.getControllerNumber() == 7 && volume[mc] < 0 && m.getControllerValue() > 0) volume[mc] = m.getControllerValue();
            if (m.isController() && m.getControllerNumber() == 10 && pan[mc] < 0) pan[mc] = m.getControllerValue();
            if (! m.isNoteOn()) continue;
            Note n; n.tick = (int) std::lround (m.getTimeStamp() * k); n.note = m.getNoteNumber(); n.vel = m.getVelocity();
            n.length = juce::jmax (4, e->noteOffObject ? (int) std::lround ((e->noteOffObject->message.getTimeStamp() - m.getTimeStamp()) * k) : 24);
            end = juce::jmax (end, (double) n.tick + 1);
            if (mc == 10 && ! own) { const auto [c, kitNote] = gmDrum (n.note); n.note = kitNote ? kitNote : proj.ch[(size_t) c].padNote; out[(size_t) c].push_back (n); ++hits10; }
            else { auto& p = parts[t * 17 + (int) mc]; p.n.push_back (n); p.sum += n.note; p.len += n.length; }
        }
    }
    if (end <= 0) { msg = f.getFileName() + " no tiene notas"; return false; }
    for (auto it = parts.begin(); it != parts.end();) if (it->second.n.empty()) it = parts.erase (it); else { const auto mc = (size_t) (it->first % 17); if (it->second.program < 0) it->second.program = program[mc]; it->second.volume = volume[mc]; it->second.pan = pan[mc]; ++it; }
    bool programs = false; for (auto& [i, x] : parts) programs = programs || x.program >= 0;
    const auto title = f.getFileNameWithoutExtension(); if (bpm > 0) bpm = juce::jlimit (30.0, 300.0, std::round (bpm * 100) / 100);

    if (! own && (programs || hits10 > 0) && (int) parts.size() + (hits10 > 0) >= 3)      // una cancion entera: se monta con los sonidos de la Kingston y las notas tal como vienen
    {
        struct Voice { const Patch* patch; std::vector<Note> n; int volume, pan; bool chords; double weight; int role; };
        std::vector<Voice> voices; std::map<std::string, const Patch*> by; for (auto& q : presets) by.emplace (q.patch.name, &q.patch);
        Part* low = nullptr; for (auto& [i, x] : parts) if (x.program >= 32 && x.program < 40) low = &x;
        if (low == nullptr) for (auto& [i, x] : parts) if (x.sum / (double) x.n.size() < 50 && (low == nullptr || x.sum / (double) x.n.size() < low->sum / (double) low->n.size())) low = &x;
        for (auto& [i, x] : parts)
        {
            const bool brief = x.len / (double) x.n.size() < 60; int g = x.program; if (g < 0) g = &x == low ? 33 : 0; if (&x == low && (g < 32 || g > 39)) g = g >= 80 && g < 88 ? 38 : 33;
            const auto q = by.find (gmPreset (g, brief)); if (q == by.end()) continue;
            std::sort (x.n.begin(), x.n.end(), [] (const Note& a, const Note& b) { return a.tick < b.tick; }); int overlap = 0; for (size_t a = 1; a < x.n.size(); ++a) overlap += x.n[a].tick < x.n[a - 1].tick + 3;
            const bool bass = g >= 32 && g < 40, chords = overlap * 12 > (int) x.n.size();
            auto same = std::find_if (voices.begin(), voices.end(), [&] (const Voice& v) { return v.patch == q->second && std::abs (v.pan - x.pan) < 20; });
            if (same != voices.end()) { same->n.insert (same->n.end(), x.n.begin(), x.n.end()); same->chords = true; same->weight += (double) x.n.size(); same->volume = juce::jmax (same->volume, x.volume); }
            else voices.push_back ({ q->second, x.n, x.volume, x.pan, chords, (double) x.n.size() + (bass ? 1e6 : 0), bass ? 0 : g < 24 ? 1 : g < 32 ? 2 : g < 56 ? 5 : g < 80 ? 3 : g < 88 ? 4 : 5 });
        }
        std::sort (voices.begin(), voices.end(), [] (const Voice& a, const Voice& b) { return a.weight > b.weight; });
        const size_t room = out[7].empty() ? 9 : 8; int lost = 0; while (voices.size() > room) { voices.pop_back(); ++lost; }
        std::array<int, kChannels> from; from.fill (-1);      // cada voz en el canal de su papel si esta libre
        static constexpr int home[6] = { 8, 10, 14, 12, 13, 15 };
        for (int v = 0; v < (int) voices.size(); ++v) { int c = home[voices[(size_t) v].role]; if (from[(size_t) c] >= 0) { c = -1; for (int x : { 11, 14, 13, 12, 15, 10, 9, 8, 7 }) if (from[(size_t) x] < 0) { c = x; break; } } if (c >= 0) from[(size_t) c] = v; }
        Project np = proj; np.name = title.substring (0, 32).toStdString(); np.style = "Cover desde MIDI"; np.pats.clear(); np.song.clear(); np.swing = 50; np.swing8 = false; np.clock = 0; if (bpm > 0) np.bpm = bpm;
        for (auto [c, name] : { std::pair (5, "Kit de Percusion Real"), { 6, "Kit de Bateria Real" } }) if (const auto q = by.find (name); q != by.end()) { const float v = np.ch[(size_t) c].volume; const bool had = np.ch[(size_t) c].source == q->second->source; np.ch[(size_t) c] = *q->second; np.ch[(size_t) c].volume = had ? v : 0.6f; }
        for (size_t c = 7; c < kChannels; ++c)
        {
            auto& d = np.ch[c]; d.mute = d.solo = false; if (from[c] < 0) continue;
            auto& v = voices[(size_t) from[c]]; d = *v.patch; if (v.chords) d.mono = false; d.oneShot = false; out[c] = v.n;
            static constexpr float level[6] = { 1.0f, 0.86f, 0.8f, 0.92f, 0.92f, 0.72f }, wet[6] = { 0, 0.26f, 0.26f, 0.36f, 0.34f, 0.38f }, side[6] = { 0.5f, 0.42f, 0.28f, 0.6f, 0.54f, 0.7f };
            d.volume = juce::jlimit (0.15f, 0.95f, d.volume * level[v.role] * (v.volume < 0 ? 1.0f : juce::jlimit (0.55f, 1.2f, (float) v.volume / 100.0f))); d.reverbSend = wet[v.role]; d.delaySend = v.role == 3 || v.role == 4 ? 0.16f : 0.0f;
            d.pan = v.pan < 0 || v.role == 0 ? side[v.role] : juce::jlimit (0.12f, 0.88f, (float) v.pan / 127.0f); d.padNote = v.n.empty() ? 60 : v.n[0].note;
        }
        // compases vacios del principio fuera; el resto en secuencias de ocho, y las que se repiten se usan otra vez
        int first = 1 << 30; for (auto& v : out) for (auto& n : v) first = juce::jmin (first, n.tick); first = first / kTicksBar * kTicksBar;
        const int bars = (int) std::ceil ((end - first) / kTicksBar), block = juce::jmax (8, (bars + 199) / 200);
        for (int b = 0; b < bars; b += block)
        {
            Pattern q; q.bars = juce::jmin (block, bars - b); const int a = first + b * kTicksBar, z = a + q.length();
            for (size_t c = 0; c < kChannels; ++c) { for (auto n : out[c]) if (n.tick >= a && n.tick < z) { n.tick -= a; q.notes[c].push_back (n); } std::stable_sort (q.notes[c].begin(), q.notes[c].end(), [] (const Note& x, const Note& y) { return x.tick < y.tick || (x.tick == y.tick && x.note < y.note); }); }
            auto equal = [&] (const Pattern& o) { if (o.bars != q.bars) return false; for (size_t c = 0; c < kChannels; ++c) { const auto &x = o.notes[c], &y = q.notes[c]; if (x.size() != y.size()) return false; for (size_t i = 0; i < x.size(); ++i) if (x[i].tick != y[i].tick || x[i].note != y[i].note || x[i].vel != y[i].vel || x[i].length != y[i].length) return false; } return true; };
            const auto at = std::find_if (np.pats.begin(), np.pats.end(), equal); const int id = (int) (at - np.pats.begin()); if (at == np.pats.end()) { q.name = "Parte " + std::to_string (id + 1); np.pats.push_back (std::move (q)); }
            if (! np.song.empty() && np.song.back().pattern == id) ++np.song.back().repeats; else np.song.push_back ({ id, 1 });
        }
        stop(); edit ([&] (Project& p) { p = np; }); send ({ Cmd::Pattern, 0 }); uiPattern = 0; machineSounds(); currentRiddim = -1; setSongMode (true);
        msg = title + ": " + juce::String (bars) + " compases en " + juce::String (np.pats.size()) + " secuencias, " + juce::String ((int) voices.size()) + " instrumentos" + (hits10 ? " y bateria" : "") + (lost ? ", " + juce::String (lost) + " partes no caben" : juce::String()) + (tempos ? ". Cambia de tempo: usa el primero" : "") + ". PLAY toca la cancion";
        return true;
    }
    // unas pocas partes: una secuencia nueva en el riddim. Muchas partes en canales distintos: cada una en su pista. Si no, la mas grave es el bajo y las demas siguen el orden de la mezcla
    std::set<int> used; for (auto& [i, x] : parts) used.insert (i % 17 - 1);
    std::vector<Part*> list; for (auto& [i, x] : parts) list.push_back (&x);
    int lost = 0;
    if ((own || parts.size() > 8) && used.size() == parts.size()) for (auto& [i, x] : parts) { auto& v = out[(size_t) (i % 17 - 1)]; v.insert (v.end(), x.n.begin(), x.n.end()); }
    else
    {
        std::sort (list.begin(), list.end(), [] (Part* a, Part* b) { return a->sum / (double) a->n.size() < b->sum / (double) b->n.size(); });
        static constexpr int order[8] = { 8, 10, 11, 12, 13, 14, 15, 9 };
        for (size_t i = 0; i < list.size(); ++i) if (i < 8) out[(size_t) order[i]] = list[i]->n; else ++lost;
    }
    Pattern q; q.name = title.substring (0, 20).toStdString(); q.bars = juce::jlimit (1, 64, (int) std::ceil (end / kTicksBar)); q.notes = out;
    edit ([&] (Project& p) { if (bpm > 0) p.bpm = bpm; p.pats.push_back (q); });
    choosePattern ((int) proj.pats.size() - 1);
    msg = f.getFileName() + ": secuencia nueva de " + juce::String (q.bars) + " compases, " + juce::String ((int) list.size() - lost) + " partes" + (lost ? " (" + juce::String (lost) + " no caben)" : juce::String());
    return true;
}
bool KingstonProcessor::exportMidi (const juce::File& f, juce::String& msg) const
{
    juce::MidiFile mf; mf.setTicksPerQuarterNote (kPpq);
    std::vector<std::pair<int, int>> order;                      // secuencia, tick de inicio
    int at = 0;
    if (songOn && ! proj.song.empty()) for (auto& s : proj.song) for (int r = 0; r < juce::jmax (1, s.repeats); ++r) { const int p = juce::jlimit (0, (int) proj.pats.size() - 1, s.pattern); order.push_back ({ p, at }); at += proj.pats[(size_t) p].length(); }
    else order.push_back ({ editPattern(), 0 });
    juce::MidiMessageSequence meta; meta.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / proj.bpm)), 0); meta.addEvent (juce::MidiMessage::textMetaEvent (3, juce::String (proj.name)), 0); meta.addEvent (juce::MidiMessage::textMetaEvent (1, "KINGSTON 90s"), 0); mf.addTrack (meta);
    int count = 0;
    for (int c = 0; c < kChannels; ++c)
    {
        juce::MidiMessageSequence s; s.addEvent (juce::MidiMessage::textMetaEvent (3, juce::String (proj.ch[(size_t) c].name)), 0);
        for (auto& [p, start] : order) for (auto& n : proj.pats[(size_t) p].notes[(size_t) c])
        {
            const int a = start + swungTick (n.tick, proj), b = start + swungTick (n.tick + n.length, proj);
            s.addEvent (juce::MidiMessage::noteOn (c + 1, n.note, (juce::uint8) n.vel), a); s.addEvent (juce::MidiMessage::noteOff (c + 1, n.note), juce::jmax (a + 1, b)); ++count;
        }
        s.updateMatchedPairs(); if (s.getNumEvents() > 1) mf.addTrack (s);
    }
    f.deleteFile(); juce::FileOutputStream out (f);
    if (! out.openedOk() || ! mf.writeTo (out)) { msg = "No pude guardar " + f.getFullPathName(); return false; }
    msg = juce::String (count) + " notas en " + f.getFileName(); return true;
}
bool KingstonProcessor::exportStems (const StemJob& j)
{
    if (exporter != nullptr) return false;
    auto p = proj; for (auto& c : p.ch) c.solo = false;
    exporter = std::make_unique<Exporter>(); exporter->c = compile (p, bank); exporter->job = j; exporter->pattern = editPattern(); exporter->bpm = p.bpm;
    exporter->startThread(); return true;
}
float KingstonProcessor::exportProgress() const { return exporter ? exporter->progress.load() : -1.0f; }

juce::AudioProcessorEditor* KingstonProcessor::createEditor() { return makeKingstonEditor (*this); }

#if ! defined (KINGSTON_EMBEDDED)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KingstonProcessor(); }
#endif
