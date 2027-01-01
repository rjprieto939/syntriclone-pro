#include "plugin/RomWaves.h"
#include <map>
#include "../../../RomStudio/src/plugin/RomProcessors.h"
#include "../../../RomStudio/src/plugin/Emulators.h"
#include "../../../RomStudio/src/plugin/HybridProcessor.h"
#include "../core/RealSounds.h"
#include "../core/RomPresets.h"
#if ! defined (ROMWAVES_FOLDER)
 #include "KingstonReal.h"
#endif

namespace romwaves
{
// el Proteus/1 toca con sus ondas o, si faltan, con las grabaciones y modelos de la Kingston puestos en su sitio
static bool bankSound (std::shared_ptr<const kingston::Sample> s, float key, float note, bool tone, std::vector<float>& out);
bool proteusSound (const std::string& name, float key, float note, bool tone, std::vector<float>& out)
{
    using namespace kingston; auto s = name.rfind ("REAL/", 0) == 0 ? realSound (name) : modeledBank().find (name); if (! s) s = modeledBank().find (modelFor (name.substr (name.find ('/') + 1))); return bankSound (s, key, note, tone, out);
}
static bool bankSound (std::shared_ptr<const kingston::Sample> s, float key, float note, bool tone, std::vector<float>& out)
{
    using namespace kingston; if (! s || s->zones.empty()) return false;
    const Zone* z = &s->zones[0]; for (auto& x : s->zones) if (std::abs (x.root - key) + (x.velHi < 90 ? 6 : 0) < std::abs (z->root - key) + (z->velHi < 90 ? 6 : 0)) z = &x; const auto& d = z->data; const double n = (double) d.size(); if (n < 16) return false;
    // lectura con filtro: al subir de velocidad no se dobla el agudo
    const double step = z->rate / 39062.5 * std::exp2 ((tone ? (double) note - z->root : (double) note) / 12), cut = std::min (1.0, 0.95 / step); const int half = (int) std::ceil (8 / cut); const double loop = z->loop && z->loopStart >= 0 && z->loopStart < (int) d.size() - 32 ? n - z->loopStart : 0;
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double at = (double) i * step; if (loop <= 0 && at >= n) { out[i] = 0; continue; } const long c = (long) at; double y = 0, sum = 0;
        for (long k = c - half + 1; k <= c + half; ++k) { const double u = (double) k - at, a = juce::MathConstants<double>::pi * u * cut, g = (std::abs (a) < 1e-9 ? 1 : std::sin (a) / a) * (0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * u / (half + 1))); sum += g; double q = (double) k; if (loop > 0 && q >= n) q = z->loopStart + std::fmod (q - z->loopStart, loop); if (q >= 0 && q < n) y += g * d[(size_t) q]; }
        out[i] = (float) (y / sum);
    }
    return true;
}
// los multisonidos y golpes de la M1: el piano original si el usuario lo tiene; lo demas, la grabacion o el modelo mas cercano
static std::string m1Source (const std::string& n)
{
    static const std::map<std::string, const char*> drums { { "Kick 1", "REAL/Bombo Real" }, { "Kick 2", "REAL/Bombo Yard Duro" }, { "Kick 3", "REAL/Bombo Yard Largo" }, { "Snare 1", "REAL/Caja Real" }, { "Snare 2", "REAL/Caja Yard Timbal" }, { "Snare 3", "REAL/Rimshot Real" }, { "Snare 4", "REAL/Caja Yard Alta" }, { "Side Stick", "REAL/Aro Real" }, { "Tom 1", "REAL/Tom Alto Real" }, { "Tom 2", "REAL/Tom Bajo Real" }, { "Closed HH1", "REAL/Hat Real" }, { "Open HH1", "REAL/Hat Abierto Real" }, { "Closed HH2", "REAL/Hat Yard" }, { "Open HH2", "REAL/Hat Yard Abierto" }, { "Crash", "REAL/Platillo Real" }, { "Conga 1", "REAL/Conga Abierta" }, { "Conga 2", "REAL/Tumba" }, { "Timbales 1", "REAL/Timbal Alto" }, { "Timbales 2", "REAL/Timbal Bajo" }, { "Cowbell", "REAL/Cencerro Real" }, { "Claps", "REAL/Palmas Yard" }, { "Tambourine", "REAL/Pandereta Real" }, { "E.Tom", "MPC60/Tom Bajo" }, { "Ride", "REAL/Ride Real" }, { "Rap", "MPC60/Snare" }, { "Whip", "REAL/Palmas Yard" }, { "Shaker", "REAL/Shaker Real" }, { "FlexaTone", "REAL/Vibraslap" }, { "Metronome1", "REAL/Caja China" }, { "Metronome2", "REAL/Claves Reales" } };
    if (const auto it = drums.find (n); it != drums.end()) return it->second; return kingston::m1WaveFor (n);
}
rom90::ProteusSource m1Sounds (std::shared_ptr<const kingston::Sample> piano)
{
    if (piano && piano->zones.size() < 2) piano = nullptr; M1Processor::variant() = piano ? 1 : 0;
    return [piano] (const std::string& name, float key, float note, bool tone, std::vector<float>& out) { const auto n = name.substr (3); if (n == "Piano" && piano) return bankSound (piano, key, note, tone, out); return proteusSound (m1Source (n), key, note, tone, out); };
}

// las grabaciones: dentro del programa (Kingston y XStudio) o, en las maquinas sueltas, en la carpeta "Sonidos reales" que viene al lado
bool recordings()
{
    if (! kingston::realNames().empty()) return true; kingston::RealSource r;
   #if defined (ROMWAVES_FOLDER)
    juce::Array<juce::File> places; auto d = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory(); for (int i = 0; i < 5; ++i, d = d.getParentDirectory()) { places.add (d); places.add (d.getChildFile ("Plugins")); }
    if (const auto e = juce::SystemStats::getEnvironmentVariable ("KINGSTON_REALES", {}); e.isNotEmpty()) places.insert (0, juce::File (e));
    for (const auto& p : places) for (const auto& f : { p.getChildFile ("Sonidos reales"), p })
    {
        const auto all = f.findChildFiles (juce::File::findFiles, false, "*.k9r"); if (all.isEmpty()) continue; for (auto& x : all) r.names.push_back (x.getFileNameWithoutExtension().toStdString());
        r.read = [f] (const std::string& n) { juce::MemoryBlock b; f.getChildFile (juce::String (juce::CharPointer_UTF8 (n.c_str())) + ".k9r").loadFileAsData (b); const auto* q = static_cast<const uint8_t*> (b.getData()); return std::vector<uint8_t> (q, q + b.getSize()); };
        kingston::setRealSource (std::move (r)); return true;
    }
    return false;
   #else
    for (int i = 0; i < KingstonReal::namedResourceListSize; ++i) r.names.push_back (juce::String (juce::CharPointer_UTF8 (KingstonReal::originalFilenames[i])).upToLastOccurrenceOf (".", false, false).toStdString());
    r.read = [] (const std::string& n) { for (int i = 0; i < KingstonReal::namedResourceListSize; ++i) if (n + ".k9r" == KingstonReal::originalFilenames[i]) { int size = 0; const auto* d = KingstonReal::getNamedResource (KingstonReal::namedResourceList[i], size); return std::vector<uint8_t> (d, d + size); } return std::vector<uint8_t>(); };
    kingston::setRealSource (std::move (r)); return true;
   #endif
}
// el piano de la M1 que tenga el usuario en un .sf2 (con "M1" en el nombre, o en su carpeta de la Korg M1)
std::shared_ptr<const kingston::Sample> m1Piano()
{
    using MF = xstudio::MachineFiles; const auto keep = MF::privateFolder(); juce::Array<juce::File> all; keep.findChildFiles (all, juce::File::findFiles, false, "*M1*.sf2");
    if (all.isEmpty()) for (const auto& r : MF::roots()) { r.findChildFiles (all, juce::File::findFiles, false, "*M1*.sf2"); for (const auto& e : juce::RangedDirectoryIterator (r, false, "*", juce::File::findDirectories)) if (e.getFile().getFileName().toLowerCase().removeCharacters (" -_").contains ("korgm1")) e.getFile().findChildFiles (all, juce::File::findFiles, true, "*.sf2"); }
    for (const auto& f : all)
    {
        juce::MemoryBlock b; if (f.getSize() > (64 << 20) || ! f.loadFileAsData (b)) continue; const auto* q = static_cast<const uint8_t*> (b.getData()); auto v = kingston::readSf2 ({ q, q + b.getSize() });
        for (auto& i : v) if (i.transpose == 0 && juce::String (i.name).containsIgnoreCase ("piano")) { if (f.getParentDirectory() != keep) { keep.createDirectory(); f.copyFileTo (keep.getChildFile (f.getFileName().containsIgnoreCase ("M1") ? f.getFileName() : "M1 " + f.getFileName())); } return std::make_shared<const kingston::Sample> (std::move (i.sample)); }
    }
    return {};
}
void exportMpc60Kit() { if (! recordings()) return; if (! ProteusProcessor::sounds()) ProteusProcessor::sounds() = proteusSound; Mpc60Processor::exportKit(); }
const char* const kIds[kMachines] = { "M1", "TR-707", "HR-16", "MPC60", "PROTEUS", "U-110", "DX100", "PLANET PHATT", "TRITON", "EMULATOR III", "EMULATOR II", "MPC HYBRID" };
std::unique_ptr<RomProcessor> make (int machine, const juce::String& memory)
{
    RomProcessor::memoryTag() = memory;      // su propia memoria: la de la Kingston es otra maquina
    if (machine == M1 || machine == Mpc60 || machine == Proteus || machine == U110 || machine == Hybrid) { static juce::CriticalSection once; const juce::ScopedLock l (once); if (recordings()) { if (machine == M1) { if (! M1Processor::sounds()) M1Processor::sounds() = m1Sounds (m1Piano()); } else if (! ProteusProcessor::sounds()) ProteusProcessor::sounds() = proteusSound; } }
    std::unique_ptr<RomProcessor> p;
    switch (machine) { case M1: p = std::make_unique<M1Processor>(); break; case Tr707: p = std::make_unique<Tr707Processor>(); break; case Hr16: p = std::make_unique<Hr16Processor>(); break; case Mpc60: p = std::make_unique<Mpc60Processor>(); break; case Proteus: p = std::make_unique<ProteusProcessor>(); break; case U110: p = std::make_unique<U110Processor>(); break; case Phatt: p = std::make_unique<PhattProcessor>(); break; case Triton: p = std::make_unique<TritonProcessor>(); break; case Emulator3: p = std::make_unique<Emulator3Processor>(); break; case Emulator2: p = std::make_unique<Emulator2Processor>(); break; case Hybrid: p = std::make_unique<HybridProcessor>(); break; default: p = std::make_unique<Dx100Processor>(); }
    RomProcessor::memoryTag() = {}; return p;
}
}
