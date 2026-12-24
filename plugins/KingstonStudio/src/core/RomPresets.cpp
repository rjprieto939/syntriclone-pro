#include "core/RomPresets.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>
#include <set>

namespace kingston
{
namespace
{
    using Bytes = std::vector<uint8_t>;
    size_t find (const Bytes& d, const char* s, size_t from = 0)
    {
        const size_t n = std::strlen (s); if (from >= d.size()) return std::string::npos;
        const auto it = std::search (d.begin() + (long) from, d.end(), s, s + n); return it == d.end() ? std::string::npos : (size_t) (it - d.begin());
    }
    std::string lower (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }
    std::string trim (std::string s) { while (! s.empty() && (s.back() == ' ' || s.back() == 0)) s.pop_back(); while (! s.empty() && s[0] == ' ') s.erase (0, 1); return s; }
    std::string text (const Bytes& d, size_t at, size_t n)
    {
        std::string s; for (size_t i = at; i < at + n && i < d.size(); ++i) { if (d[i] < 32 || d[i] > 126) return {}; s += (char) d[i]; } return trim (s);
    }
    bool has (const std::string& n, std::initializer_list<const char*> w) { for (auto* x : w) if (n.find (x) != std::string::npos) return true; return false; }
    // dos EPROM de 8 bits de un bus de 16
    Bytes weave (const Bytes& a, const Bytes& b) { Bytes o (a.size() * 2); for (size_t i = 0; i < a.size(); ++i) { o[i * 2] = a[i]; o[i * 2 + 1] = b[i]; } return o; }
    // la HR-16 lleva las 8 lineas bajas de direccion al reves
    Bytes unreverse (const Bytes& d)
    {
        Bytes o (d.size()); for (size_t i = 0; i < d.size(); ++i) { size_t r = 0; for (int k = 0; k < 8; ++k) r |= (i >> k & 1) << (7 - k); o[i] = d[(i & ~(size_t) 255) | r]; } return o;
    }
    void addZone (SampleBank& b, const std::string& name, std::vector<float> x, float rate)
    {
        Sample s; s.user = true; Zone z; z.rate = rate;
        while (x.size() > 64 && std::abs (x.back()) < 0.006f) x.pop_back();
        float m = 0; for (float v : x) m = std::max (m, std::abs (v)); if (m > 0) for (float& v : x) v *= 0.95f / m;
        for (size_t i = 0; i < 64 && i < x.size(); ++i) x[x.size() - 1 - i] *= (float) i / 64;
        z.data = std::move (x); s.zones.push_back (std::move (z)); b.add (name, std::move (s));
    }
    Patch drumPatch (const std::string& name, const std::string& source, Color c)
    { Patch p; p.name = name; p.source = source; p.oneShot = true; p.color = c; p.k[kRelease] = 0.3f; p.k[kVelocity] = 0.7f; if (has (lower (name), { "hat" })) p.choke = 1; return p; }
    Patch tonePatch (const std::string& name, const std::string& source)
    {
        Patch p; p.name = name; p.source = source; p.k[kRelease] = 0.22f; p.k[kSustain] = 1; p.volume = 0.62f;
        const auto n = lower (name); if (has (n, { "bass" })) p.mono = true; if (has (n, { "pad", "string", "choir", "voice" })) { p.k[kAttack] = 0.2f; p.k[kRelease] = 0.4f; }
        return p;
    }

    //---- DX100: 192 voces de 67 bytes = los 57 primeros del formato VMEM de 4 operadores + nombre
    bool dx100 (const Bytes& d, std::vector<RomPreset>& out)
    {
        const auto at = find (d, "IvoryEbony"); if (d.size() != 32768 || at == std::string::npos || at < 57) return false;
        for (size_t v = 0; v < 192; ++v)
        {
            const size_t p = at - 57 + v * 67; if (p + 67 > d.size()) break;
            Patch q; q.engine = Engine::FM; q.engineDefaults(); q.fm = fmFromDx100 (&d[p]); q.name = q.fm.name; q.k[kSustain] = 1; q.k[kRelease] = 0.3f; q.volume = 0.6f; q.mono = (d[p + 48] & 8) != 0;
            out.push_back ({ "YAMAHA DX100", q });
        }
        return true;
    }
    //---- TR-707: IC34 / IC35 en ocho huecos de 8 KB; los dobles van entrelazados. IC19 y IC22, platos de 6 bits
    void tr707 (const Bytes& d, const std::string& ic, SampleBank& b, std::vector<RomPreset>& out)
    {
        struct S { const char* ic; size_t at, n; int step, first; float rate; const char* name; const char* alias; };
        static const S t[] = { { "ic34", 0, 8192, 2, 0, 25000, "Bass Drum 1", "Kick" }, { "ic34", 0, 8192, 2, 1, 25000, "Bass Drum 2", nullptr }, { "ic34", 0x2000, 8192, 2, 0, 25000, "Snare Drum 1", "Snare" }, { "ic34", 0x2000, 8192, 2, 1, 25000, "Snare Drum 2", nullptr },
            { "ic34", 0x4000, 8192, 1, 0, 12500, "Low Tom", "Tom Bajo" }, { "ic34", 0x6000, 8192, 1, 0, 12500, "Mid Tom", nullptr }, { "ic35", 0, 8192, 1, 0, 12500, "Hi Tom", "Tom Alto" }, { "ic35", 0x2000, 8192, 1, 0, 25000, "Open Hi Hat", "Hat Abierto" },
            { "ic35", 0x4000, 8192, 2, 0, 25000, "Rimshot", "Rim" }, { "ic35", 0x4000, 8192, 2, 1, 25000, "Cowbell", "Cencerro" }, { "ic35", 0x6000, 8192, 2, 0, 25000, "Hand Clap", "Clap" }, { "ic35", 0x6000, 8192, 2, 1, 25000, "Tambourine", "Pandereta" },
            { "ic19", 0, 32768, 1, 0, 25000, "Crash Cymbal", "Platillo" }, { "ic22", 0, 32768, 1, 0, 25000, "Ride Cymbal", nullptr } };
        for (auto& s : t)
        {
            if (ic != s.ic) continue; std::vector<float> x;
            for (size_t i = s.at + (size_t) s.first; i < s.at + s.n; i += (size_t) s.step) x.push_back (((float) (s.n == 32768 ? d[i] & 0xfc : d[i]) - 128) / 128);
            const std::string full = std::string ("TR707/") + s.name; auto y = x;
            if (! std::strcmp (s.name, "Open Hi Hat"))      // el cerrado es el mismo sonido con el VCA corto
            { auto c = x; for (size_t i = 0; i < c.size(); ++i) c[i] *= std::exp (-(float) i / (0.035f * s.rate)); addZone (b, "TR707/Closed Hi Hat", c, s.rate); addZone (b, "TR707/Hat Cerrado", c, s.rate); out.push_back ({ "ROLAND TR-707", drumPatch ("Closed Hi Hat", "TR707/Closed Hi Hat", Color::Clean) }); }
            addZone (b, full, std::move (x), s.rate); if (s.alias) addZone (b, std::string ("TR707/") + s.alias, std::move (y), s.rate);
            out.push_back ({ "ROLAND TR-707", drumPatch (s.name, full, Color::Clean) });
        }
    }
    //---- HR-16 / HR-16B: nombres y direcciones (paginas de 16 bytes en 1 MB) en su sistema; sonidos de 8 bits con signo
    bool hr16 (const Bytes& raw, const std::vector<const RomFile*>& pcm, SampleBank& b, std::vector<RomPreset>& out)
    {
        const auto o = unreverse (raw); const bool isB = find (o, "MONSTER KICK") != std::string::npos; const auto names = isB ? find (o, "  MONSTER KICK") : find (o, " 22\" DEEP KICK");
        if (names == std::string::npos) return false;
        size_t table = isB ? names - 98 : 0;
        if (! isB) { const uint8_t k[6] = { 0x1a, 0xe3, 0x14, 0xc7, 0x07, 0xd2 }; const auto it = std::search (o.begin(), o.end(), k, k + 6); if (it == o.end()) return false; table = (size_t) (it - o.begin()); }
        std::vector<size_t> at (49); for (size_t i = 0; i < 49; ++i) at[i] = (size_t) (o[table + i * 2] << 8 | o[table + i * 2 + 1]) * 16;
        const size_t N = 1 << 20, shift = isB ? N - 20 : N - 4372;
        // de los pares de ROM de sonido, el que cuadra con la tabla (arranques tras silencio)
        const RomFile *best[2] = { nullptr, nullptr }; double top = 1.5;
        auto val = [&] (const RomFile* x, const RomFile* y, size_t a) { a &= N - 1; return (double) (int8_t) (a < N / 2 ? x->data[a] : y->data[a - N / 2]); };
        for (auto* x : pcm) for (auto* y : pcm)
        {
            if (x == y) continue; double m = 0;
            for (size_t a : at) { double p = 0, q = 0; for (size_t i = 1; i <= 100; ++i) { const double u = val (x, y, a + shift + N - i), v = val (x, y, a + shift + i); p += u * u; q += v * v; } m += std::log ((std::sqrt (q / 100) + 0.4) / (std::sqrt (p / 100) + 0.4)); }
            if (m / 49 > top) { top = m / 49; best[0] = x; best[1] = y; }
        }
        if (! best[0]) return false;
        std::vector<size_t> sorted = at; std::sort (sorted.begin(), sorted.end()); sorted.erase (std::unique (sorted.begin(), sorted.end()), sorted.end()); std::set<size_t> done;
        const char* const machine = isB ? "ALESIS HR-16B" : "ALESIS HR-16"; const std::string pre = isB ? "HR16B/" : "HR16/";
        static const std::pair<const char*, const char*> alias[] = { { "22\" POWER KICK", "Kick" }, { "AMBIENT WOOD SNR", "Snare" }, { "SIDE STICK SNARE", "Rim" }, { "HAND CLAPS", "Clap" }, { "CLOSED HI HAT A", "Hat Cerrado" }, { "OPEN HI HAT", "Hat Abierto" }, { "10\" POWER TOM", "Tom Alto" }, { "16\"PWR FLOOR TOM", "Tom Bajo" },
            { "TAMBOURINE", "Pandereta" }, { "SHAKER", "Shaker" }, { "MEDIUM COW BELL", "Cencerro" }, { "HIGH CONGA SLAP", "Conga" }, { "CRASH CYMBAL", "Platillo" } };
        for (size_t i = 0; i < 49; ++i)
        {
            if (! done.insert (at[i]).second) continue; const auto name = text (o, names + i * 16, 16); if (name.empty()) continue;
            auto next = std::upper_bound (sorted.begin(), sorted.end(), at[i]); const size_t end = next == sorted.end() ? N + sorted[0] : *next; std::vector<float> x;
            for (size_t a = at[i]; a < end && x.size() < 150000; ++a) x.push_back ((float) val (best[0], best[1], a + shift) / 128.0f);
            if (x.size() < 200) continue; if (! isB) for (auto& [n, al] : alias) if (name == n) addZone (b, std::string ("HR16/") + al, x, 47000);
            addZone (b, pre + name, std::move (x), 47000); out.push_back ({ machine, drumPatch (name, pre + name, Color::Clean) });
        }
        return true;
    }
    //---- SP-12: 12 bits a 27,5 kHz (4 ROM de bytes altos y 2 de medios bytes)
    void sp12 (const std::vector<const RomFile*>& ms, const std::vector<const RomFile*>& ls, SampleBank& b, std::vector<RomPreset>& out)
    {
        int count = 0;
        for (size_t bank = 0; bank < 2; ++bank)
        {
            std::vector<float> x (65536); for (size_t n = 0; n < x.size(); ++n) { const int lo = n & 1 ? ls[bank]->data[n >> 1] >> 4 : ls[bank]->data[n >> 1] & 15; x[n] = (float) ((ms[bank * 2 + (n >> 15)]->data[n & 0x7fff] << 4 | lo) - 2048) / 2048; }
            // cada sonido empieza en una pagina, despues de un tramo callado
            std::vector<size_t> cut { 0 }; auto rms = [&] (size_t a, size_t n) { double e = 0; for (size_t i = a; i < a + n && i < x.size(); ++i) e += x[i] * x[i]; return std::sqrt (e / (double) n); };
            for (size_t a = 256; a + 512 < x.size(); a += 256) if (rms (a, 256) > 0.02 && rms (a, 256) > 3.2 * (rms (a - 192, 192) + 0.0008) && a - cut.back() > 1500) cut.push_back (a);
            for (size_t i = 0; i < cut.size(); ++i)
            {
                std::vector<float> y (x.begin() + (long) cut[i], i + 1 < cut.size() ? x.begin() + (long) cut[i + 1] : x.end()); ++count; const std::string n = "SP-12 ROM " + std::string (count < 10 ? "0" : "") + std::to_string (count);
                addZone (b, "SP1200/" + n, std::move (y), 27500); out.push_back ({ "E-MU SP-12 - SP-1200", drumPatch (n, "SP1200/" + n, Color::Clean) });
            }
        }
    }
    //---- M1: nombres de sus multisonidos y percusiones; las ondas estan en otras ROM de 4 MB, asi que suena el modelo mas parecido
    bool m1 (const Bytes& d, std::vector<RomPreset>& out, std::set<std::string>& seen)
    {
        size_t at = 0; bool any = false;
        while ((at = find (d, "Piano     ", at)) != std::string::npos && text (d, at + 14, 10) != "E.Piano 1") ++at;
        if (at == std::string::npos) return false;
        for (size_t i = 0; i < 160; ++i) { const auto n = text (d, at + i * 14, 10); if (n.empty()) break; any = true; if (seen.insert (n).second) out.push_back ({ "KORG M1", tonePatch (n, modelFor (n)) }); }
        size_t dr = find (d, "Kick 1    "); for (size_t i = 0; dr != std::string::npos && i < 80; ++i) { const auto n = text (d, dr + i * 11, 10); if (n.empty()) break; if (seen.insert ("d" + n).second) out.push_back ({ "KORG M1 (bateria)", drumPatch (n, modelFor (n), Color::Clean) }); }
        return any;
    }
    //---- U-110: 99 tonos de 128 bytes
    bool u110 (const Bytes& d, std::vector<RomPreset>& out)
    {
        if (d.size() != 65536 || text (d, 0xe004, 10) != "Ac.Piano") return false;
        for (size_t a = 0xe004; a + 10 <= d.size(); a += 128)
        {
            const auto n = text (d, a, 10); if (n.empty()) break; auto p = tonePatch (n, modelFor (n)); const auto l = lower (n);
            if (has (l, { "double", "dtun", "detune", "dtn", "wide", "dbl" })) { p.source2 = p.source; p.k[kX1] = 0.5f + 0.12f / 24; p.k[kX2] = 0.9f; }
            if (has (l, { "oct" })) { p.source2 = p.source; p.k[kX1] = 1.0f; p.k[kX2] = 0.6f; }
            const auto cut = n.find_first_of ("+/>"); if (cut != std::string::npos) { p.source = modelFor (n.substr (0, cut)); p.source2 = modelFor (n.substr (cut + 1)); p.k[kX2] = 0.8f; }
            if (has (l, { "drum", "drm", "multi" })) p.source = "U110/Orch Hit";
            out.push_back ({ "ROLAND U-110", p });
        }
        return true;
    }
    //---- Proteus/1: 192 presets de 120 bytes, con sus dos instrumentos, afinacion, volumen, envolvente, coro y cambio de sonido al reves
    const char* const kProteus[70] = { "", "Piano", "Piano Pad", "Loose Piano", "Tight Piano", "Strings", "Long Strings", "Slow Strings", "Dark Strings", "Voices", "Slow Voices", "Dark Choir", "Synth Flute", "Soft Flute", "Alto Sax", "Tenor Sax", "Baritone Sax", "Dark Sax", "Soft Trumpet", "Dark Trumpet",
        "Hard Trumpet", "Dark Trumpet", "Horn Falls", "Trombone", "Trombone", "French Horn", "Brass", "Brass", "Brass", "Trombone Sax", "Guitar Mute", "Electric Guitar", "Acoustic Guitar", "Rock Bass", "Stone Bass", "Flint Bass", "Slap Bass", "Slap Pop Bass", "Harmonics", "Rock Bass", "Stone Bass", "Nose Bass", "Bass Synth",
        "Bass Synth", "Synth Pad", "Medium Pad", "Long Pad", "Dark Pad", "Perc Organ", "Marimba", "Vibraphone", "Kicks", "Snares", "Toms", "Cymbals", "Drums", "Kicks", "Snares", "Toms", "Cymbals", "Latin Drums", "Latin Perc", "Agogo Bell", "Woodblock", "Conga", "Timbale", "Ride Cymbal", "Perc Metal", "Perc Metal", "Metal" };
    std::string proteusWave (int n) { return n < 70 ? modelFor (kProteus[n]) : n < 77 ? "MODELO/Onda Seno" : n < 95 ? "MODELO/Onda Hueca" : n < 110 ? "MODELO/Onda Digital" : "MODELO/Onda Sierra"; }
    bool proteus (const Bytes& d, std::vector<RomPreset>& out)
    {
        const auto at = find (d, "Stereo Piano"); if (at == std::string::npos || find (d, "Factory Presets") == std::string::npos) return false;
        for (size_t v = 0; v < 192; ++v)
        {
            const size_t r = at + v * 120; if (r + 120 > d.size()) break; const auto name = text (d, r, 12); if (name.empty() || name[0] == '-') continue;
            struct Layer { int wave, coarse, fine, vol, pan, a, h, dec, s, rel; bool env, solo; } L[2];
            for (size_t k = 0; k < 2; ++k) { const auto* q = &d[r + 28 + k * 16]; L[k] = { q[0] << 8 | q[1], (int8_t) q[3], (int8_t) q[4], q[5], (int8_t) q[6], q[10], q[11], q[12], q[13], q[14], (q[15] & 0x80) != 0, false }; }
            if (L[0].wave == 0 && L[1].wave == 0) continue; if (L[0].wave == 0) std::swap (L[0], L[1]);
            Patch p; p.name = name; p.source = proteusWave (L[0].wave); p.volume = 0.62f; p.k[kTune] = 0.5f + (float) std::clamp (L[0].coarse, -24, 24) / 48; p.k[kFine] = std::clamp (0.5f + (float) L[0].fine / 128, 0.0f, 1.0f);
            if (L[1].wave > 0 && L[1].vol > 0) { p.source2 = proteusWave (L[1].wave); p.k[kX1] = std::clamp (0.5f + ((float) (L[1].coarse - L[0].coarse) + (float) (L[1].fine - L[0].fine) / 64) / 24, 0.0f, 1.0f); p.k[kX2] = std::min (1.0f, (float) L[1].vol / (float) std::max (1, L[0].vol)); }
            // tiempos 0-99 del Proteus en la escala cubica de la Kingston
            auto time = [] (int t) { return std::clamp (std::cbrt (0.004f * std::pow (1.075f, (float) t) / 6), 0.0f, 0.95f); };
            if (L[0].env) { p.k[kAttack] = L[0].a ? time (L[0].a) : 0; p.k[kDecay] = time (L[0].dec + L[0].h / 2); p.k[kSustain] = (float) std::min (99, L[0].s) / 99; p.k[kRelease] = time (L[0].rel); }
            else { p.k[kSustain] = 1; p.k[kRelease] = 0.25f; }
            const auto l = lower (name); p.mono = has (l, { "bass", "solo" }) && ! has (l, { "pad", "/" });
            if (has (l, { "drum", "kick", "snare", "cymbal", "tom " })) { p.oneShot = true; p.color = Color::Clean; }
            out.push_back ({ "E-MU PROTEUS/1", p });
        }
        return true;
    }
    std::string romTag (const std::string& file)      // ic19, ic22, ic34, ic35 en el nombre
    { const auto n = lower (file); for (auto* t : { "ic19", "ic22", "ic34", "ic35" }) if (n.find (t) != std::string::npos) return t; return {}; }
    std::string sp12Tag (const std::string& file) { const auto n = lower (file); for (auto* t : { "sp12ms1", "sp12ms2", "sp12ms3", "sp12ms4", "sp12ls12", "sp12ls34" }) if (n.find (t) != std::string::npos) return t; return {}; }
}

std::string modelFor (const std::string& name)
{
    const auto n = lower (name); const std::string M = "MODELO/";
    struct R { std::initializer_list<const char*> w; const char* to; };
    static const R rules[] = {
        { { "vib" }, "MODELO/Vibrafono" }, { { "marimba", "mallet", "bamboo" }, "MODELO/Marimba" }, { { "karimba", "kalimba", "music box", "toy p" }, "MODELO/Kalimba" }, { { "solostring", "cello", "violin", "viola" }, "MODELO/Cello" }, { { "string", " str" }, "PROTEUS/Strings" },
        { { "closed hh", "closed hat" }, "MPC60/Hat Cerrado" }, { { "open hh", "open hat" }, "MPC60/Hat Abierto" }, { { "kick" }, "MPC60/Kick" }, { { "side stick", "rim" }, "MPC60/Rim" }, { { "snare", "rap" }, "MPC60/Snare" }, { { "crash", "ride", "cymbal", "cymbell" }, "MPC60/Platillo" }, { { "tom" }, "MPC60/Tom Bajo" },
        { { "timbal", "conga", "latin drum" }, "MPC60/Conga" }, { { "cowbell", "agogo" }, "MPC60/Cencerro" }, { { "clap", "whip" }, "MPC60/Clap" }, { { "tambourin", "latin perc" }, "MPC60/Pandereta" }, { { "shaker", "cabasa" }, "MPC60/Shaker" }, { { "drum" }, "MPC60/Kick" }, { { "snap", "metronome", "clicker", "stick hit", "pole", "block" }, "MPC60/Rim" },
        { { "slap", "thumb", "basthum" }, "U110/Slap Bass" }, { { "synthbass", "synth bass", "bass synth", "dwgs bass", "nose bass" }, "PROTEUS/Synth Bass" }, { { "a.bass", "ac.bass", "fretless", "fless", "acoustic bass", "round bass" }, "PROTEUS/Acoustic Bass" }, { { "bass", "stick" }, "U110/Slap Bass" },
        { { "e.piano", "e.p", "elec p", "electric piano", "hard e", "soft e" }, "MODELO/Piano Electrico" }, { { "piano pad", "pianopad" }, "MODELO/Colchon Piano" }, { { "piano", "honk", "a.p" }, "M1/Piano 16" }, { { "clav" }, "MODELO/Clavinet" }, { { "harpsi" }, "MODELO/Clavecin" }, { { "pipe org", "pipeorg" }, "MODELO/Organo de Tubos" }, { { "org", "accordion", "harmonica" }, "M1/Organ 2" },
        { { "mute g", "mute sw", "guitar mute", "mute tp" }, "U110/Mute Guitar" }, { { "distort", "dist " }, "MODELO/Guitarra Distorsion" }, { { "sitar", "koto", "banjo", "shamisen", "mandolin" }, "MODELO/Koto" }, { { "harp" }, "MODELO/Arpa" }, { { "guit", " a.g", "a.g", " eg", "12str" }, "U110/Clean Guitar" }, { { "harmonics" }, "MODELO/Arpa" },
        { { "vib" }, "MODELO/Vibrafono" }, { { "marimba", "mallet", "bamboo" }, "MODELO/Marimba" }, { { "karimba", "kalimba", "music box", "toy p" }, "MODELO/Kalimba" }, { { "tubular", "bell", "gamelan", "wind", "ring" }, "MODELO/Campana" }, { { "steel" }, "MODELO/Tambor de Acero" }, { { "metal", "flexa", "wire", "hammer", "pot cover", "clang", "waterphone" }, "MODELO/Metal" },
        { { "pan flute", "shakuhachi", "bottle", "breath" }, "MODELO/Flauta de Pan" }, { { "flute" }, "MODELO/Flauta" }, { { "clarin" }, "MODELO/Clarinete" }, { { "reed", "oboe", "bassoon" }, "MODELO/Oboe" }, { { "sax" }, "MODELO/Saxo" }, { { "french", "horn", "tuba", "flugel" }, "MODELO/Trompa" }, { { "trombone", "trb" }, "MODELO/Trombon" }, { { "trump", "tp" }, "MODELO/Trompeta" }, { { "brass", "brs" }, "M1/Brass 1" },
        { { "choir", "chr", "voice", "vocoder", "vox", "choriana" }, "REAL/Coro Humano" }, { { "solostring", "cello", "violin", "viola" }, "MODELO/Cello" }, { { "string", "str", "orch" }, "PROTEUS/Strings" }, { { "timpani" }, "MODELO/Timbal" }, { { "fantas" }, "D50/Fantasia" }, { { "lore", "rhythm", "wavesweep", "wvsweep", "zawinul", "spect", "spct", "pad", "analog" }, "MODELO/Colchon" },
        { { "sine", "tri" }, "MODELO/Onda Seno" }, { { "square" }, "MODELO/Onda Cuadrada" }, { { "pulse" }, "MODELO/Onda Pulso" }, { { "saw", "prosync" }, "MODELO/Onda Sierra" }, { { "noise" }, "MODELO/Ruido" }, { { "pick", "pluck", "drop", "pop" }, "MODELO/Kalimba" } };
    for (auto& r : rules) if (has (n, r.w)) return r.to;
    return M + "Onda Digital";
}

//---- tarjetas de sonido de la DX y la DMX: las de serie, las EPROM adicionales y los platillos nuevos
namespace
{
    struct Card { const char* group; const char* name; std::vector<const char*> roms; int from = 0, size = 0; bool longer = false; };
    const std::vector<Card>& cards()
    {
        static const char* const A = "OBERHEIM DX - DMX (de serie)"; static const char* const B = "OBERHEIM DX - DMX (EPROM adicionales)"; static const char* const C = "OBERHEIM DX - DMX (platillos nuevos)";
        static const std::vector<Card> v {
            { A, "DX Kick", { "kick64" } }, { A, "DX Snare", { "regsnar" } }, { A, "DX Fat Snare", { "fatsnare" } }, { A, "DX Clap", { "dxshake" }, 0, 4096 }, { A, "DX Hat Abierto", { "dxhats" } }, { A, "DX Rim", { "tambrim" }, 0, 4096 }, { A, "DX Pandereta", { "tambrim" }, 4096, 4096 },
            { A, "DX Shaker", { "dxshake" }, 4096, 4096 }, { A, "DX Tom", { "dxtom" } }, { A, "DX Conga", { "conga" } }, { A, "DX Timbal", { "timbale" } }, { A, "DX Cencerro", { "cowbell" } },
            { B, "Beat Kick", { "beatkick" } }, { B, "Punch Kick", { "punch" } }, { B, "Electric Kick 3", { "elkick3" } }, { B, "Beat Snare", { "beatsnar" } }, { B, "Electric Snare", { "elecsnar" } }, { B, "Electric Snare 3", { "elsnar3" } }, { B, "Electric Tom 3", { "eltom3" } },
            { B, "Tom A", { "dxtoma" } }, { B, "Tom B", { "dxtomb" } }, { B, "Clap corto", { "clikclap" }, 0, 2048 }, { B, "Click", { "clikclap" }, 2048, 2048 }, { B, "Claves", { "cowbclav" }, 0, 2048 }, { B, "Cencerro 2", { "cowbclav" }, 2048, 2048 }, { B, "Claves 915", { "clave915" } },
            { B, "Shaker 1A", { "shake1" }, 0, 2048 }, { B, "Shaker 1B", { "shake1" }, 2048, 2048 }, { B, "Conga antigua", { "olcnga" } }, { B, "Bones", { "bones" } }, { B, "Scratch", { "scratch" } }, { B, "Disparo", { "shot" } }, { B, "Hat largo", { "longhat0", "longhat1" }, 0, 0, true }, { B, "Ruido largo", { "lnoise0", "lnoise1" }, 0, 0, true },
            { C, "Crash", { "dxcr1f0", "dxcr1f1", "dxcr1f2", "dxcr1f3" }, 0, 0, true }, { C, "Ride", { "perid50", "perid51", "perid52", "perid53" }, 0, 0, true },
            // juego original de la DMX de 1981, si alguien lo tiene
            { "OBERHEIM DMX (1981)", "DMX Kick", { "21kick" } }, { "OBERHEIM DMX (1981)", "DMX Snare", { "snare6" } }, { "OBERHEIM DMX (1981)", "DMX Hat", { "hat1a" } }, { "OBERHEIM DMX (1981)", "DMX Tom", { "stom5" } }, { "OBERHEIM DMX (1981)", "DMX Tom 2", { "sfltom2" } }, { "OBERHEIM DMX (1981)", "DMX Rim", { "stik" } }, { "OBERHEIM DMX (1981)", "DMX Shaker", { "shake6" } },
            { "OBERHEIM DMX (1981)", "DMX Crash", { "crash1", "crash2", "crash3", "crash4" }, 0, 0, true }, { "OBERHEIM DMX (1981)", "DMX Ride", { "ride2a1", "ride2a2", "ride2a3", "ride2a4" }, 0, 0, true } };
        return v;
    }
    void dmxCards (const std::vector<RomFile>& files, SampleBank& bank, std::vector<RomPreset>& out)
    {
        std::map<std::string, const RomFile*> by; for (auto& f : files) if (f.data.size() <= 8192) { auto n = f.name; if (const auto p = n.find_last_of ('.'); p != std::string::npos) n.resize (p); by.emplace (SampleBank::key (n), &f); }
        for (auto& c : cards())
        {
            Bytes d; bool all = true; for (auto* r : c.roms) { const auto i = by.find (r); if (i == by.end()) { all = false; break; } d.insert (d.end(), i->second->data.begin(), i->second->data.end()); }
            if (! all || (size_t) (c.from + c.size) > d.size()) continue;
            if (c.size) d = Bytes (d.begin() + c.from, d.begin() + c.from + c.size);
            std::string note; if (c.roms.size() == 1) addRomFile (bank, "DMX", by[c.roms[0]]->name, by[c.roms[0]]->data, note);      // y los nombres del kit clasico
            // AM6070: 8 bits comprimidos; las tarjetas de platillos leen sus cuatro ROM seguidas
            static constexpr int chord[8] = { 0, 33, 99, 231, 495, 1023, 2079, 4191 }; std::vector<float> x (d.size()); float pk = 1e-4f;
            for (size_t i = 0; i < d.size(); ++i) { const int k = d[i] >> 4 & 7; const float v = (float) (chord[k] + (d[i] & 15) * (2 << k)) / 8031; x[i] = d[i] & 0x80 ? v : -v; pk = std::max (pk, v); }
            for (auto& v : x) v *= 0.95f / pk; const std::string full = std::string ("DMX/") + c.name; addZone (bank, full, std::move (x), 27000); auto p = drumPatch (c.name, full, Color::Clean); out.push_back ({ c.group, p });
        }
    }
}

bool isMachineRom (const RomFile& f)
{
    const auto& d = f.data; if (! romTag (f.name).empty() && d.size() == 32768) return true; if (! sp12Tag (f.name).empty()) return true;
    if (d.size() == 32768 && (find (d, "IvoryEbony") != std::string::npos || find (d, "ELAKDDCS") != std::string::npos)) return true;
    if (d.size() == 32768 || d.size() == 65536 || d.size() == 16384 || d.size() == 8192) return true;       // sistemas: nunca son un sonido suelto
    if (d.size() == 524288) { const auto n = lower (f.name); return n.find ("hr16") != std::string::npos || n.find ("u15") != std::string::npos || n.find ("u16") != std::string::npos; }
    return false;
}

void readMachineRoms (const std::vector<RomFile>& files, SampleBank& bank, std::vector<RomPreset>& out)
{
    std::vector<const RomFile*> half, sound; std::vector<const RomFile*> ms (4), ls (2); std::set<std::string> m1Seen, once; bool haveU110 = false, haveProteus = false;
    for (auto& f : files) if (f.data.size() == 524288) sound.push_back (&f);
    for (auto& f : files)
    {
        const auto& d = f.data;
        if (const auto t = sp12Tag (f.name); ! t.empty() && d.size() == 32768) { if (t[4] == 'm') ms[(size_t) (t[6] - '1')] = &f; else ls[t == "sp12ls12" ? 0 : 1] = &f; continue; }
        if (d.size() == 32768)
        {
            if (once.count ("dx100") == 0 && dx100 (d, out)) { once.insert ("dx100"); continue; }
            if (const auto t = romTag (f.name); ! t.empty() && lower (f.name).find ("os rom") == std::string::npos) { if (once.insert (t).second) tr707 (d, t, bank, out); continue; }
            hr16 (d, sound, bank, out);
        }
        if (d.size() == 65536) { if (! haveU110 && u110 (d, out)) haveU110 = true; else half.push_back (&f); }
    }
    if (ms[0] && ms[1] && ms[2] && ms[3] && ls[0] && ls[1]) sp12 (ms, ls, bank, out);
    if (half.size() <= 24)
        for (auto* a : half) for (auto* b : half)
        {
            if (a == b) continue;
            const auto w = weave (a->data, b->data); if (! haveProteus && proteus (w, out)) { haveProteus = true; continue; }
            m1 (w, out, m1Seen);
        }
    dmxCards (files, bank, out);
    std::stable_sort (out.begin(), out.end(), [] (const RomPreset& a, const RomPreset& b) { return a.machine < b.machine; });
}
}
