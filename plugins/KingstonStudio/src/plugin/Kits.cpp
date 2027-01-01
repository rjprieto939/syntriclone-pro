#include "Kits.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <map>
#include <mutex>
#include <set>
#include "../core/RealSounds.h"
#include "../../../common/MachineFiles.h"
#include "../../../RomStudio/src/core/RiddimKit.h"
namespace kits
{
namespace { struct Store { std::mutex m; bool read = false; std::vector<Kit> kits; std::vector<int> best; std::map<juce::String, std::shared_ptr<const emu::Sample>> done; int chosen = -99; }; Store& store() { static Store s; return s; } juce::File choiceFile() { return xstudio::MachineFiles::privateFolder().getChildFile ("kit de los riddims.txt"); } }
const Pad* Kit::find (std::initializer_list<const char*> roles) const { for (const auto* r : roles) for (const auto& p : pads) if (p.role == r) return &p; return nullptr; }
juce::File folder() { if (const auto e = juce::SystemStats::getEnvironmentVariable ("XSTUDIO_KITS", {}); e.isNotEmpty()) return juce::File (e); return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("XStudio").getChildFile ("Kits XStudio"); }
void rescan() { auto& s = store(); const std::lock_guard<std::mutex> l (s.m); if (s.kits.empty()) s.read = false; }      // los que ya estan leidos no se mueven: hay quien los tiene en la mano
const std::vector<Kit>& all()
{
    auto& s = store(); const std::lock_guard<std::mutex> l (s.m); if (s.read) return s.kits; s.read = true; const auto dir = folder(); const auto j = juce::JSON::parse (dir.getChildFile ("kits.json")); const auto* k = j["kits"].getArray(); if (k == nullptr) return s.kits;
    for (const auto& x : *k)
    {
        Kit q; q.name = x["name"].toString().toStdString(); q.about = x["about"].toString().toStdString(); if (const auto* p = x["pads"].getArray()) for (const auto& y : *p) { Pad z; z.pad = y["pad"]; z.role = y["role"].toString().toStdString(); z.name = y["name"].toString().toStdString(); z.category = y["cat"].toString(); z.file = dir.getChildFile (y["file"].toString()); z.root = (float) (double) y["root"]; z.bpm = (float) (double) y["bpm"]; z.bars = (float) (double) y["bars"]; z.seconds = (float) (double) y["sec"]; z.gain = juce::jlimit (0.02f, 1.0f, (float) (double) y["gain"]); if (z.pad >= 0 && z.pad < 64 && z.file.existsAsFile()) q.pads.push_back (std::move (z)); }
        if (! q.pads.empty()) s.kits.push_back (std::move (q));
    }
    if (const auto* r = j["recommended"].getArray()) for (const auto& x : *r) { int at = -1; for (int i = 0; i < (int) s.kits.size(); ++i) if (juce::String (s.kits[(size_t) i].name) == x.toString()) at = i; s.best.push_back (at); } return s.kits;
}
juce::StringArray names() { juce::StringArray r; for (const auto& k : all()) r.add (juce::String (juce::CharPointer_UTF8 (k.name.c_str()))); return r; }
std::shared_ptr<const emu::Sample> load (const Pad& p)
{
    auto& s = store(); const auto path = p.file.getFullPathName(); { const std::lock_guard<std::mutex> l (s.m); if (const auto f = s.done.find (path); f != s.done.end()) return f->second; }
    juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatReader> r (w.createReaderFor (p.file.createInputStream().release(), true)); if (r == nullptr || r->lengthInSamples < 16 || r->lengthInSamples > (1 << 23)) return nullptr; juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true);
    auto o = std::make_shared<emu::Sample>(); o->name = p.name; o->rate = (int) r->sampleRate; o->l.resize ((size_t) b.getNumSamples()); for (int i = 0; i < b.getNumSamples(); ++i) { float v = 0; for (int c = 0; c < b.getNumChannels(); ++c) v += b.getSample (c, i); o->l[(size_t) i] = (int16_t) juce::jlimit (-32767, 32767, juce::roundToInt (v / (float) b.getNumChannels() * 32767)); } const std::lock_guard<std::mutex> l (s.m); return s.done[path] = o;
}
int recommended (int i) { if (all().empty()) return -1; const auto& b = store().best; return juce::isPositiveAndBelow (i, (int) b.size()) ? b[(size_t) i] : 0; }
int choice() { auto& s = store(); if (s.chosen == -99) { const auto t = choiceFile().loadFileAsString().trim(); const int k = names().indexOf (t); s.chosen = t == "recomendado" && ! all().empty() ? (int) Recommended : k >= 0 ? k : (int) Original; } return s.chosen; }
void choose (int k) { const auto n = names(); store().chosen = k == Recommended || juce::isPositiveAndBelow (k, n.size()) ? k : (int) Original; choiceFile().getParentDirectory().createDirectory(); choiceFile().replaceWithText (k == Recommended ? juce::String ("recomendado") : juce::isPositiveAndBelow (k, n.size()) ? n[k] : juce::String ("originales")); }
int kitFor (int riddim) { const int c = choice(); return c == Recommended ? recommended (riddim) : c; }
std::string tag (int k) { return juce::isPositiveAndBelow (k, (int) all().size()) ? " (kit " + all()[(size_t) k].name + ")" : std::string(); }
const Pad* match (const Kit& k, int channel, const std::string& source, float note, double seconds)
{
    const auto has = [&source] (const char* w) { return source.find (w) != std::string::npos; }; using C = std::initializer_list<const char*>; const auto one = [&k] (C r) { return k.find (r); };
    // el que puede dar esa nota: cerca de su altura y, a igualdad, el que mas dura
    const auto tuned = [&] (const char* role, float far) -> const Pad* { const Pad* best = nullptr; double low = 1e9; for (const auto& p : k.pads) if (p.role == role && p.root > 0 && std::abs (p.root - note) <= far) { const double lasts = p.seconds * std::exp2 ((p.root - note) / 12.0), cost = std::abs (p.root - note) + 24 * std::max (0.0, 1 - lasts / std::max (0.05, seconds)); if (cost < low) { low = cost; best = &p; } } return best; };
    if (channel == rid::Kick) return one ({ "kick" }); if (channel == rid::Snare) return has ("Timbal") ? one ({ "snare2", "snare" }) : one ({ "snare" }); if (channel == rid::Clap) return has ("Caja") ? one ({ "snare3", "snare2", "clap" }) : one ({ "clap" }); if (channel == rid::Hat) return one ({ "hat" }); if (channel == rid::OpenHat) return one ({ "ohat" });
    if (channel == rid::Shout) { if (! has ("Voz")) return nullptr; if (const auto* p = one ({ "shout" })) return p; for (const auto& p : k.pads) if (p.is ("voice") && p.seconds < 0.9f) return &p; return nullptr; }
    if (channel == rid::Bass) return tuned ("bass", 16);
    if (channel > rid::Bass) return has ("Piano") || has ("Wurli") ? tuned ("keys", 19) : has ("Guitarra Limpia") || has ("Guitarra Tapada") ? tuned ("guitar", 15) : nullptr;
    if (has ("Bombo")) return one ({ "kick" }); if (has ("Aro")) return one ({ "rim", "wood", "clave" }); if (has ("Rimshot")) return one ({ "snare2", "rim" }); if (has ("Caja China")) return one ({ "wood" }); if (has ("Caja") || has ("Flam")) return one ({ "snare2", "snare" }); if (has ("Tom Bajo")) return one ({ "toml", "tomm", "congal", "timbl" }); if (has ("Tom Alto")) return one ({ "tomh", "tomm", "congah", "timbh" });
    if (has ("Hat Abierto")) return one ({ "ohat" }); if (has ("Hat Real")) return one ({ "hat" }); if (has ("Platillo") && ! has ("Reves")) return one ({ "crash" }); if (has ("Ride")) return one ({ "ride" }); if (has ("Timbal Alto")) return one ({ "timbh", "tomh" }); if (has ("Timbal Bajo")) return one ({ "timbl", "toml" }); if (has ("Pandereta")) return one ({ "tamb" }); if (has ("Cencerro")) return one ({ "cowbell" });
    if (has ("Bongo Alto")) return one ({ "bongoh", "congah" }); if (has ("Bongo Bajo")) return one ({ "bongol", "congal" }); if (has ("Conga")) return one ({ "congah" }); if (has ("Tumba")) return one ({ "congal" }); if (has ("Agogo Alto")) return one ({ "agogoh" }); if (has ("Agogo Bajo")) return one ({ "agogol" }); if (has ("Cabasa")) return one ({ "shaker2", "shaker" }); if (has ("Shaker")) return one ({ "shaker" }); if (has ("Silbato")) return one ({ "whistle" }); if (has ("Guiro")) return one ({ "guiro" }); if (has ("Claves")) return one ({ "clave", "castan" });
    return nullptr;
}
void addMenus (juce::PopupMenu& q, bool samples, std::function<void (int)> load, std::function<void()> changed)
{
    const auto n = names(); if (n.isEmpty() || ! samples) return; const int now = choice(); juce::PopupMenu a, b; const auto pick = [changed] (int k) { choose (k); if (changed) changed(); };
    a.addItem ("Los originales de cada maquina", true, now == Original, [pick] { pick (Original); }); a.addItem ("Tus kits: el elegido para cada riddim", true, now == Recommended, [pick] { pick (Recommended); }); a.addSeparator(); for (int i = 0; i < n.size(); ++i) a.addItem ("Kit " + n[i], true, now == i, [pick, i] { pick (i); });
    q.addSubMenu ("SONIDOS DE LOS RIDDIMS:  " + (now == Original ? juce::String ("originales") : now == Recommended ? juce::String ("tus kits") : "kit " + n[now]), a); if (load) { for (int i = 0; i < n.size(); ++i) b.addItem (juce::String (i + 1).paddedLeft ('0', 2) + "  " + n[i] + "  -  " + juce::String (juce::CharPointer_UTF8 (all()[(size_t) i].about.c_str())), [load, i] { load (i); }); q.addSubMenu ("CARGAR UN KIT (solo los sonidos)", b); } q.addSeparator();
}
//------------------------------------------------------------------------------ Kingston
std::string source (const Kit& k, const Pad& p) { return "KIT/" + k.name + "/" + p.name; }
static kingston::Zone zone (const emu::Sample& s, float root) { kingston::Zone z; z.rate = (float) s.rate; z.root = root; z.data.resize (s.l.size()); for (size_t i = 0; i < s.l.size(); ++i) z.data[i] = (float) s.l[i] / 32767.0f; return z; }
bool sample (const std::string& src, kingston::Sample& out)
{
    if (src.rfind ("KIT/", 0) != 0) return false; const auto a = src.find ('/', 4); if (a == std::string::npos) return false; const auto kn = src.substr (4, a - 4), pn = src.substr (a + 1); const Kit* k = nullptr; for (const auto& x : all()) if (x.name == kn) k = &x; if (k == nullptr) return false; out.user = true;
    // los dos juegos por notas de los riddims, con los golpes del kit donde los tiene
    if (pn == "Kit Bateria" || pn == "Kit Percusion")
    {
        const auto own = kingston::realSound ("REAL/" + pn); std::set<int> mine; const auto loud = [] (const kingston::Zone& z) { const size_t w = (size_t) (z.rate * 0.08f); double e = 0, best = 1e-9; for (size_t i = 0; i < z.data.size(); ++i) { e += (double) z.data[i] * z.data[i]; if (i >= w) e -= (double) z.data[i - w] * z.data[i - w]; best = std::max (best, e / (double) w); } return std::sqrt (best); };
        for (const auto& h : kingston::kitHits (pn == "Kit Percusion")) if (const auto* p = match (*k, rid::Perc, std::string ("REAL/") + h.sound, 60, 0.5)) if (const auto s = load (*p)) { auto z = zone (*s, (float) h.note - h.tune); z.key = (float) h.note; if (own != nullptr) for (const auto& o : own->zones) if (juce::roundToInt (o.key) == h.note) { const float g = (float) (loud (o) / loud (z)); for (auto& v : z.data) v = juce::jlimit (-1.0f, 1.0f, v * g); break; } out.zones.push_back (std::move (z)); mine.insert (h.note); }
        if (own != nullptr) for (const auto& o : own->zones) if (mine.count (juce::roundToInt (o.key)) == 0) out.zones.push_back (o); return ! out.zones.empty();
    }
    for (const auto& p : k->pads) if (p.name == pn) if (const auto s = load (p)) { out.zones.push_back (zone (*s, p.root > 0 ? p.root : 60)); return true; } return false;
}
kingston::Patch patch (const Kit& k, const Pad& p)
{
    kingston::Patch q; q.name = p.name; q.source = source (k, p); q.engine = kingston::Engine::Rompler; q.k[kingston::kSustain] = 1; q.k[kingston::kRelease] = 0.3f; q.volume = juce::jlimit (0.15f, 1.0f, 0.85f * std::sqrt (p.gain)); q.oneShot = true; q.padNote = p.root > 0 ? juce::roundToInt (p.root) : 60; if (p.is ("bass")) { q.mono = true; q.oneShot = false; q.k[kingston::kRelease] = 0.15f; } if (p.is ("keys") || p.is ("guitar") || p.is ("sax")) q.oneShot = false; if (p.is ("hat") || p.is ("ohat")) q.choke = 1; if (p.is ("loop")) q.mono = true; return q;
}
void dress (kingston::Project& p, int kit)
{
    if (! juce::isPositiveAndBelow (kit, (int) all().size())) return; const auto& k = all()[(size_t) kit];
    for (int i = 0; i < kingston::kChannels; ++i)
    {
        auto& c = p.ch[(size_t) i]; if (c.engine != kingston::Engine::Rompler) continue; const auto put = [&c] (const std::string& s, const std::string& n) { c.source = s; c.source2.clear(); c.rom.clear(); c.name = n.substr (0, 40); c.k[kingston::kTune] = c.k[kingston::kFine] = 0.5f; };
        if (c.source == "REAL/Kit Bateria" || c.source == "REAL/Kit Percusion") { const auto n = c.source.substr (5); put ("KIT/" + k.name + "/" + n, (n == "Kit Bateria" ? "Redobles " : "Percusion ") + k.name); continue; }
        std::map<int, int> count; int note = c.padNote, top = 0; double len = 0, many = 0; for (const auto& q : p.pats) for (const auto& n : q.notes[(size_t) i]) { if (++count[n.note] > top) { top = count[n.note]; note = n.note; } len += n.length; ++many; } if (top == 0) continue; if (const auto* x = match (k, i, c.source, (float) note, many > 0 ? len / many * 60 / p.bpm / kingston::kPpq : 0.3)) put (source (k, *x), x->name);
    }
}
void project (kingston::Project& p, int kit)
{
    if (! juce::isPositiveAndBelow (kit, (int) all().size())) return; const auto& k = all()[(size_t) kit]; kingston::Project q; q.fx = p.fx; q.clock = p.clock; q.bpm = p.bpm; q.name = "Kit " + k.name; q.style = k.about; size_t i = 0; for (const auto& x : k.pads) if (x.pad < 16 && i < kingston::kChannels) q.ch[i++] = patch (k, x); p = std::move (q);
}
}
