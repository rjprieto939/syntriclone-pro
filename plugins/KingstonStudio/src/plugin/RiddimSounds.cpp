// Los riddims para las otras maquinas: que muestra de los discos del usuario se parece mas a cada sonido (medido: espectro, ataque y caida) y, si no hay ninguna, la grabacion del propio riddim
#include "plugin/RomWaves.h"
#include "RiddimPrograms.h"
#include "Kits.h"
#include <cmath>
#include <map>
#include "KingstonData.h"
#include "../../../RomStudio/src/core/RiddimKit.h"
#include "../core/D50Patches.h"
#include "../core/RealSounds.h"

namespace romwaves
{
namespace
{
struct Match { const char* bank; const char* sample; }; 
const std::map<std::string, Match>& matches()
{
    static const std::map<std::string, Match> m {
        { "DMX/Kick", { "Dance Club", "Kick w/Reverb +2" } }, { "DMX/Snare", { "Kyodai Bang", "Beal Snare 9" } }, { "DMX/Clap", { "Rock Party,Dudes", "Rick's Clap Trap" } }, { "DMX/Hat Cerrado", { "Dance Club", "Hi Hat 2" } }, { "DMX/Hat Abierto", { "Verb'd Out Drums", "Full Open Hat" } },
        { "REAL/Bombo Yard", { "Kyodai Bang", "Beal Kick 1" } }, { "REAL/Bombo Yard Duro", { "Rock Party,Dudes", "Ricky's Kicker" } }, { "REAL/Caja Yard Seca", { "Kyodai Bang", "Beal Snare 1" } }, { "REAL/Caja Yard Alta", { "Kyodai Bang", "Snare PS Rim 2" } }, { "REAL/Caja Yard Timbal", { "Kyodai Bang", "Beal Snare 7" } }, { "REAL/Hat Yard", { "Dance Club", "Hi Hat 3" } }, { "REAL/Hat Yard Abierto", { "Dance Club", "Hi Hat 1" } },
        { "REAL/Tom Bajo Real", { "Rock Party,Dudes", "Rick's 12\" Tom" } }, { "REAL/Tom Alto Real", { "Verb'd Out Drums", "Tom Tom 10\" Verb" } }, { "REAL/Aro Real", { "Kyodai Bang", "Beal Rimshot 1" } }, { "REAL/Platillo Real", { "Kyodai Bang", "Beal Crash 2" } }, { "REAL/Shaker Real", { "Dance Club", "Shaker 5" } }, { "REAL/Conga Abierta", { "VibesMarimbaPerc", "Hi Tumba Tone" } }, { "REAL/Tumba", { "VibesMarimbaPerc", "HiTumba BassTone" } }, { "REAL/Conga Tapada", { "VibesMarimbaPerc", "Hi Tumba Mute" } }, { "REAL/Cencerro Real", { "Latin Hand Perc", "Cha Cha Bell Op" } },
        { "REAL/Bajo Electrico", { "MultiBass Select", "Clean " } }, { "bajo grave", { "MultiBass Select", "Mello " } }, { "REAL/Bajo Electrico Corto", { "Rock Party,Dudes", "Evan's Bass" } }, { "REAL/Contrabajo", { "MultiBass Select", "Mello " } }, { "REAL/Guitarra Tapada", { "Rock Party,Dudes", "Cln Strat Mut" } }, { "REAL/Guitarra Limpia", { "Rock Party,Dudes", "Dave's Strat" } },
        { "M1/Organ 2", { "Pipe Organ 4Meg", "Manual " } }, { "REAL/Piano de Cola", { "9ft Grand Piano", "" } }, { "REAL/Piano Electrico CP80", { "Groupo Sinfonia", "G Piano 1" } }, { "REAL/Mellotron Cuerdas", { "Groupo Sinfonia", "Strings " } }, { "REAL/Cuerdas", { "Stereo Strings", "" } }, { "REAL/Mellotron Flauta", { "Flautas Bonita", "Breathy Flute" } }, { "REAL/Metales Cortos", { "4 Piece Horns 4M", "SF " } }, { "REAL/Metales Largos", { "Brass Bank", "Brass Sec" } }, { "REAL/Trompeta", { "Brass Bank", "Trumpet 1" } }, { "REAL/Trompeta con Sordina", { "Brass Bank", "Trumpet 1" } }, { "REAL/Trombon", { "Solo Trombone 4M", "VB " } }, { "REAL/Saxo Alto", { "Tenor Sax", "SG Sax" } }, { "REAL/Saxo Tenor", { "Tenor Sax", "SG Sax" } }, { "REAL/Clarinete", { "Groupo Sinfonia", "Solo Clarnet" } }, { "D50P/Marimba LA", { "VibesMarimbaPerc", "Marimba" } } };
    return m;
}
emu::Sample fromZone (const kingston::Zone& z, const std::string& name) { emu::Sample s; s.name = name; s.rate = (int) std::lround (z.rate); s.l.resize (z.data.size()); for (size_t i = 0; i < z.data.size(); ++i) s.l[i] = (int16_t) std::lround (std::clamp (z.data[i], -1.0f, 1.0f) * 32767); if (z.loop) { s.loop = true; s.loopStart = z.loopStart; s.loopEnd = (int) z.data.size() - 1; } return s; }
float peakOf (const emu::Sample& s) { int p = 1; for (auto x : s.l) p = std::max (p, std::abs ((int) x)); return (float) p / 32767; }
// lo fuerte que se oye: energia de los 80 ms mas fuertes
float loud (const emu::Sample& s) { const size_t w = std::max<size_t> (16, (size_t) (s.rate * 0.08)); double e = 0, best = 1e-6; for (size_t i = 0; i < s.l.size(); ++i) { const double v = s.l[i] / 32768.0; e += v * v; if (i >= w) { const double u = s.l[i - w] / 32768.0; e -= u * u; } best = std::max (best, e / (double) w); } return (float) std::sqrt (best); }
std::shared_ptr<const kingston::Sample> original (const std::string& source)
{
    if (kingston::D50Patches::isPatch (source)) { static const kingston::D50Patches d50; auto s = std::make_shared<kingston::Sample>(); return d50.render (source, *s) ? s : nullptr; } return source.rfind ("REAL/", 0) == 0 ? kingston::realSound (source) : kingston::modeledBank().find (source);
}
const kingston::Zone* nearest (const kingston::Sample& s, float note) { const kingston::Zone* z = s.zones.empty() ? nullptr : &s.zones[0]; for (auto& x : s.zones) if (std::abs (x.root - note) + (x.velHi < 90 ? 6 : 0) < std::abs (z->root - note) + (z->velHi < 90 ? 6 : 0)) z = &x; return z; }
}
static juce::StringArray& files() { static juce::StringArray f = [] { juce::StringArray r; for (int i = 0; i < KingstonData::namedResourceListSize; ++i) if (const juce::String n (KingstonData::originalFilenames[i]); n.endsWith (".json") && juce::CharacterFunctions::isDigit (n[0])) r.add (n); r.sort (false); return r; }(); return f; }
bool riddim (int i, rid::Score& s) { if (! juce::isPositiveAndBelow (i, files().size())) return false; for (int k = 0; k < KingstonData::namedResourceListSize; ++k) if (files()[i] == KingstonData::originalFilenames[k]) { int n = 0; const auto* d = KingstonData::getNamedResource (KingstonData::namedResourceList[k], n); if (! rid::read (std::string (d, (size_t) n), s)) return false; s.kit = kits::kitFor (i); return true; } return false; }
juce::StringArray riddimNames() { static const juce::StringArray all = [] { juce::StringArray r; for (int i = 0; i < files().size(); ++i) { rid::Score s; r.add (riddim (i, s) ? juce::String (juce::CharPointer_UTF8 (s.name.c_str())) : files()[i]); } return r; }(); return all; }
std::string drumSound (const rid::Score& s, int c, int note, float& gain) { const auto& src = s.source[(size_t) c]; gain = 1; const bool perc = src == "REAL/Kit Percusion"; if (! perc && src != "REAL/Kit Bateria") return src; const kingston::KitHit* h = nullptr; for (const auto& x : kingston::kitHits (perc)) if (h == nullptr || std::abs (x.note - note) < std::abs (h->note - note)) h = &x; if (h == nullptr) return src; gain = h->gain; return std::string ("REAL/") + h->sound; }
float soundLoudness (const std::string& source, float note) { recordings(); const auto x = original (source); const auto* z = x == nullptr ? nullptr : nearest (*x, note); return z == nullptr ? 0.1f : loud (fromZone (*z, "")); }
std::array<float, 16> riddimLoudness (const rid::Score& s)
{
    recordings(); std::array<float, 16> o {}; for (int c = 0; c < rid::kChannels; ++c) { const auto [a, b] = rid::range (s, c); if (b < 0) continue; auto src = s.source[(size_t) c]; float hit = 1; int note = (a + b) / 2; if (src == "REAL/Kit Bateria" || src == "REAL/Kit Percusion") { const kingston::KitHit* h = nullptr; for (const auto& x : kingston::kitHits (src == "REAL/Kit Percusion")) if (h == nullptr || std::abs (x.note - note) < std::abs (h->note - note)) h = &x; if (h == nullptr) continue; src = std::string ("REAL/") + h->sound; hit = h->gain; note = 60; } const auto x = original (src); const auto* z = x == nullptr ? nullptr : nearest (*x, (float) note); if (z != nullptr) o[(size_t) c] = loud (fromZone (*z, "")) * hit * s.gain[(size_t) c]; } return o;
}
rid::Kit riddimKit (const rid::Score& score, const EmuFinder& find, int rate, double maxSeconds, const std::function<bool (int)>& go)
{
    recordings(); rid::Kit kit; std::map<std::string, std::shared_ptr<emu::Bank>> banks; const auto bank = [&] (const char* n) -> const emu::Bank* { auto it = banks.find (n); if (it == banks.end()) { auto b = std::make_shared<emu::Bank>(); if (! find || ! find (n, *b)) b = nullptr; it = banks.emplace (n, b).first; } return it->second.get(); };
    const kits::Kit* user = juce::isPositiveAndBelow (score.kit, (int) kits::all().size()) ? &kits::all()[(size_t) score.kit] : nullptr;
    // una voz: la muestra de su disco si la hay; si no, la grabacion. want = la tecla que hace falta; ref = lo que sonaba en la Kingston
    const auto pick = [&] (const std::string& source, const std::string& key, double seconds, bool fixed, float note, float tune, float hit, std::vector<rid::Voice>& out, int lo, int hi, int channel)
    {
        const auto o = original (source); const auto* z = o == nullptr ? nullptr : nearest (*o, note); if (z == nullptr) return; const auto ref = fromZone (*z, source.substr (source.find ('/') + 1)); const float target = loud (ref) * hit; const auto it = matches().find (key); const emu::Bank* b = it == matches().end() ? nullptr : bank (it->second.bank); const emu::Sample* best = nullptr; double at = 0;
        if (b != nullptr) { double far = 1e9; std::vector<int> root (b->samples.size(), -1); for (const auto& p : b->presets) for (const auto& q : p.zones) if (q.sample > 0 && q.sample < (int) root.size() && root[(size_t) q.sample] < 0) root[(size_t) q.sample] = q.root; for (size_t i = 1; i < b->samples.size(); ++i) { const auto& s = b->samples[i]; if (s.l.size() < 64 || s.name.rfind (it->second.sample, 0) != 0) continue; if (fixed) { best = &s; break; } if (root[i] < 0) continue; const double t = rid::pitchOf (s, root[i]), d = std::abs (t - note); if (d < far && d < 16) { far = d; best = &s; at = t; } } }
        std::shared_ptr<const emu::Sample> own; if (user != nullptr) if (const auto* p = kits::match (*user, channel, source, note, seconds - 0.12)) if ((own = kits::load (*p)) != nullptr) { best = own.get(); at = p->root; }      // el del kit del usuario, si tiene uno para esto
        rid::Voice v; v.own = own != nullptr; v.fixed = fixed; v.lo = lo; v.hi = hi; double semi = tune; if (best != nullptr) { if (fixed) v.root = (int) std::lround (note); else { v.root = (int) std::lround (at); semi = v.root - at; } } else if (fixed) v.root = (int) std::lround (note); else { v.root = (int) std::lround (z->root); semi = v.root - (double) z->root; }
        const auto& s = best != nullptr ? *best : ref; v.s = rid::fit (s, std::min (rate, s.rate), std::min (maxSeconds, fixed ? std::min (seconds, 1.2) : seconds), 1.0f, semi); if (v.s.l.empty()) return; const float p = peakOf (v.s), l = loud (v.s); v.gain = target / l; const float up = 0.95f / p; for (auto& x : v.s.l) x = (int16_t) std::clamp ((float) x * up, -32767.0f, 32767.0f); v.gain /= up; out.push_back (std::move (v));
    };
    for (int c = 0; c < rid::kChannels; ++c)
    {
        if (go && ! go (c * 100 / rid::kChannels)) return {}; const auto [a, b] = rid::range (score, c); if (b < 0) continue; const auto& src = score.source[(size_t) c]; auto& out = kit.v[(size_t) c]; const double held = rid::longest (score, c) + 0.12;
        if (src == "REAL/Kit Bateria" || src == "REAL/Kit Percusion") { const bool perc = src == "REAL/Kit Percusion"; std::map<int, int> used; for (const auto& p : score.parts) for (const auto& n : p.n[(size_t) c]) ++used[n.note]; for (auto [n, times] : used) { juce::ignoreUnused (times); const kingston::KitHit* h = nullptr; for (const auto& x : kingston::kitHits (perc)) if (h == nullptr || std::abs (x.note - n) < std::abs (h->note - n)) h = &x; if (h != nullptr) { const std::string s = std::string ("REAL/") + h->sound; pick (s, s, 1.2, true, (float) n, h->tune, h->gain, out, n, n, c); } } continue; }
        if (c <= rid::OpenHat || c == rid::Shout) { pick (src, src, 2.2, true, 60, 0, 1, out, 0, 127, c); continue; }
        auto key = src; if (c == rid::Bass) for (const char* w : { "Sub", "Moog", "Oscuro", "Redondo", "Profundo" }) if (score.label[(size_t) c].find (w) != std::string::npos && src == "REAL/Bajo Electrico") key = "bajo grave";
        std::vector<rid::Voice> all; for (int n = a + 2; ; n += 5) { const int m = std::min (n, b); std::vector<rid::Voice> one; pick (src, key, held, false, (float) m, 0, 1, one, 0, 127, c); if (! one.empty() && (all.empty() || all.back().root != one[0].root)) all.push_back (std::move (one[0])); if (n >= b) break; }
        std::sort (all.begin(), all.end(), [] (const rid::Voice& x, const rid::Voice& y) { return x.root < y.root; }); for (size_t i = 0; i < all.size(); ++i) { if (i > 0 && all[i].root == all[i - 1].root) continue; if (! out.empty()) { out.back().hi = (out.back().root + all[i].root) / 2; all[i].lo = out.back().hi + 1; } out.push_back (std::move (all[i])); }
    }
    return kit;
}
}
