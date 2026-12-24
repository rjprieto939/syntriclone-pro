#include "U110Waves.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>

namespace rom90
{
namespace
{
struct Set { const char* id; std::vector<const char*> from; std::vector<int> roots; float seconds, loop; };       // loop: segundos de bucle (0 = suena una vez). Entre todas caben 65 s, como en la maquina
const std::vector<Set>& sets()
{
    static const std::vector<Set> s {
        { "piano", { "REAL/Piano de Cola" }, { 33, 45, 55, 64, 74, 86 }, 1.3f, 0.45f }, { "ep", { "MODELO/Piano Electrico" }, { 43, 60, 77 }, 1.0f, 0.3f }, { "dxep", { "D50/Fantasia" }, { 62, 81 }, 1.2f, 0.5f }, { "vib", { "MODELO/Vibrafono" }, { 60, 77 }, 0.9f, 0.3f }, { "bell", { "MODELO/Campana" }, { 64, 83 }, 1.3f, 0.5f },
        { "marimba", { "MODELO/Marimba" }, { 56, 74 }, 0.5f, 0 }, { "agtr", { "MODELO/Guitarra Acustica" }, { 43, 55, 68 }, 1.1f, 0.3f }, { "egtr", { "REAL/Guitarra Limpia" }, { 44, 56, 68 }, 1.1f, 0.3f }, { "mute", { "REAL/Guitarra Tapada" }, { 46, 60 }, 0.5f, 0 }, { "slap", { "U110/Slap Bass" }, { 29, 40, 52 }, 0.9f, 0.3f }, { "finger", { "REAL/Bajo Electrico" }, { 29, 38, 48 }, 1.0f, 0.3f },
        { "pick", { "REAL/Bajo Electrico Corto" }, { 34, 52 }, 0.8f, 0.3f }, { "abass", { "REAL/Contrabajo", "PROTEUS/Acoustic Bass" }, { 31, 43 }, 1.0f, 0.3f }, { "sbass", { "PROTEUS/Synth Bass" }, { 34, 52 }, 0.9f, 0.4f }, { "choir", { "REAL/Coro Humano" }, { 52, 63, 74 }, 1.3f, 0.7f }, { "strings", { "REAL/Cuerdas" }, { 43, 55, 67, 79 }, 1.3f, 0.7f }, { "organ", { "M1/Organ 2" }, { 45, 60, 76 }, 0.7f, 0.4f },
        { "softtp", { "REAL/Trompeta con Sordina", "MODELO/Trompeta" }, { 66, 84 }, 1.0f, 0.4f }, { "tp", { "REAL/Trompeta" }, { 61, 73 }, 1.1f, 0.4f }, { "trb", { "REAL/Trombon" }, { 43, 53 }, 1.1f, 0.4f }, { "alto", { "REAL/Saxo Alto" }, { 60, 72 }, 1.1f, 0.4f }, { "tenor", { "REAL/Saxo Tenor" }, { 48 }, 1.1f, 0.4f }, { "brass", { "PROTEUS/Brass Section", "M1/Brass 1" }, { 48, 63 }, 1.0f, 0.4f },
        { "flute", { "REAL/Flauta" }, { 67, 81 }, 1.1f, 0.5f }, { "shaku", { "MODELO/Flauta de Pan" }, { 67, 85 }, 1.2f, 0.5f } };
    return s;
}
// golpes: hasta que tecla llega cada uno (orden GM), con dos mitades de zonas como sus tonos de ritmo
struct Hit { int high; const char* from; float seconds; }; constexpr int kSplit = 46;
const std::vector<Hit>& hits()
{
    static const std::vector<Hit> h { { 35, "REAL/Bombo Yard Largo", 0.4f }, { 36, "REAL/Bombo Real", 0.4f }, { 37, "REAL/Aro Real", 0.15f }, { 38, "REAL/Caja Real", 0.4f }, { 39, "REAL/Palmas Yard", 0.3f }, { 40, "REAL/Caja Yard Timbal", 0.4f }, { 41, "REAL/Tom Bajo Real", 0.45f }, { 42, "REAL/Hat Real", 0.12f }, { 43, "REAL/Tom Bajo Real", 0 }, { 44, "REAL/Hat Yard", 0.12f }, { 45, "REAL/Tom Alto Real", 0.4f }, { 46, "REAL/Hat Abierto Real", 0.5f },
        { 47, "REAL/Tom Alto Real", 0 }, { 48, "REAL/Tom Alto Real", 0 }, { 49, "REAL/Platillo Real", 1.0f }, { 50, "REAL/Tom Alto Real", 0 }, { 51, "REAL/Ride Real", 0.7f }, { 54, "REAL/Triangulo", 0.4f }, { 56, "REAL/Agogo Alto", 0.3f }, { 61, "REAL/Timbal Alto", 0.4f }, { 64, "REAL/Conga Abierta", 0.4f }, { 70, "REAL/Cabasa", 0.15f }, { 127, "REAL/Claves Reales", 0.12f } };
    return h;
}
enum { Single = 0, Dual, Detune, Mix, Switch }; enum { Hit4 = 0, Pluck, Bass, Hold, Pad, Short, Bell };                        // tipos de tono; formas de envolvente
struct Tone { const char* name; int type; const char* a; int octA; const char* b; int octB; int env; int split = 90; int fineB = 0; };
const Tone kTones[99] = {
    { "A.PIANO 1", 0, "piano", 0, 0, 0, Pluck }, { "A.PIANO 2", 0, "piano", 0, 0, 0, Pluck }, { "A.PIANO 3", 0, "piano", 0, 0, 0, Pluck }, { "A.PIANO 4", 2, "piano", 0, 0, 0, Pluck }, { "A.PIANO 5", 0, "piano", 0, 0, 0, Pluck }, { "A.PIANO 6", 2, "piano", 0, 0, 0, Pluck }, { "A.PIANO 7", 0, "piano", 0, 0, 0, Pluck }, { "A.PIANO 8", 2, "piano", 0, 0, 0, Pluck }, { "A.PIANO 9", 1, "piano", 0, "piano", 12, Pluck }, { "A.PIANO 10", 1, "piano", 0, "ep", 0, Pluck },
    { "E.PIANO 1", 0, "ep", 0, 0, 0, Pluck }, { "E.PIANO 2", 2, "ep", 0, 0, 0, Pluck }, { "E.PIANO 3", 1, "ep", 0, "dxep", 0, Pluck }, { "E.PIANO 4", 4, "ep", 0, "dxep", 0, Pluck }, { "E.PIANO 5", 2, "ep", 0, 0, 0, Pluck }, { "VIB 1", 0, "vib", 0, 0, 0, Bell }, { "VIB 2", 2, "vib", 0, 0, 0, Bell }, { "VIB 3", 1, "vib", 0, "bell", 0, Bell }, { "BELL 1", 0, "bell", 0, 0, 0, Bell }, { "BELL 2", 2, "bell", 0, 0, 0, Bell }, { "BELL 3", 1, "bell", 0, "vib", 12, Bell }, { "BELL 4", 1, "bell", 0, "bell", 12, Bell },
    { "MARIMBA", 0, "marimba", 0, 0, 0, Hit4 }, { "A.GUITAR 1", 0, "agtr", 0, 0, 0, Pluck }, { "A.GUITAR 2", 2, "agtr", 0, 0, 0, Pluck }, { "A.GUITAR 3", 1, "agtr", 0, "agtr", 0, Pluck, 90, 6 }, { "A.GUITAR 4", 1, "agtr", 0, "agtr", 12, Pluck, 90, 6 }, { "A.GUITAR 5", 1, "agtr", 0, "agtr", 12, Pluck }, { "E.GUITAR 1", 4, "mute", 0, "egtr", 0, Pluck }, { "E.GUITAR 2", 0, "mute", 0, 0, 0, Hit4 }, { "E.GUITAR 3", 0, "egtr", 0, 0, 0, Pluck }, { "E.GUITAR 4", 2, "egtr", 0, 0, 0, Pluck },
    { "SLAP 1", 0, "slap", 0, 0, 0, Bass }, { "SLAP 2", 2, "slap", 0, 0, 0, Bass }, { "SLAP 3", 0, "slap", 0, 0, 0, Bass }, { "SLAP 4", 2, "slap", 0, 0, 0, Bass }, { "SLAP 5", 4, "finger", 0, "slap", 0, Bass, 80 }, { "SLAP 6", 2, "slap", 0, 0, 0, Bass }, { "SLAP 7", 1, "slap", 0, "finger", 0, Bass }, { "SLAP 8", 2, "slap", 0, 0, 0, Bass }, { "SLAP 9", 1, "slap", 0, "slap", 12, Bass }, { "SLAP 10", 1, "slap", 0, "pick", 0, Bass }, { "SLAP 11", 4, "slap", 0, "slap", 12, Bass, 100 }, { "SLAP 12", 4, "finger", 0, "slap", 0, Bass, 100 },
    { "FINGERED 1", 0, "finger", 0, 0, 0, Bass }, { "FINGERED 2", 2, "finger", 0, 0, 0, Bass }, { "PICKED 1", 0, "pick", 0, 0, 0, Bass }, { "PICKED 2", 2, "pick", 0, 0, 0, Bass }, { "FRETLESS 1", 0, "finger", 0, 0, 0, Hold }, { "FRETLESS 2", 2, "finger", 0, 0, 0, Hold }, { "AC.BASS", 0, "abass", 0, 0, 0, Bass }, { "SYN.BASS 1", 0, "sbass", 0, 0, 0, Bass }, { "SYN.BASS 2", 2, "sbass", 0, 0, 0, Bass }, { "SYN.BASS 3", 1, "sbass", 0, "sbass", 12, Bass },
    { "CHOIR 1", 0, "choir", 0, 0, 0, Pad }, { "CHOIR 2", 2, "choir", 0, 0, 0, Pad }, { "CHOIR 3", 1, "choir", 0, "choir", 12, Pad }, { "CHOIR 4", 1, "choir", 0, "strings", 0, Pad }, { "STRINGS 1", 0, "strings", 0, 0, 0, Pad }, { "STRINGS 2", 2, "strings", 0, 0, 0, Pad }, { "STRINGS 3", 1, "strings", 0, "strings", 0, Pad, 90, 6 }, { "STRINGS 4", 1, "strings", 0, "strings", 12, Pad },
    { "E.ORGAN 1", 0, "organ", 0, 0, 0, Hold }, { "E.ORGAN 2", 2, "organ", 0, 0, 0, Hold }, { "E.ORGAN 3", 1, "organ", 0, "organ", 12, Hold }, { "E.ORGAN 4", 1, "organ", 0, "organ", 12, Hold, 90, 3 }, { "E.ORGAN 5", 1, "organ", 0, "organ", -12, Hold }, { "E.ORGAN 6", 1, "organ", 0, "organ", 19, Hold }, { "E.ORGAN 7", 1, "organ", 0, "organ", 7, Hold }, { "E.ORGAN 8", 1, "organ", -12, "organ", 12, Hold }, { "E.ORGAN 9", 1, "organ", 12, "organ", 19, Hold }, { "E.ORGAN 10", 2, "organ", 12, 0, 0, Hold }, { "E.ORGAN 11", 1, "organ", 0, "organ", 24, Hold }, { "E.ORGAN 12", 4, "organ", 0, "organ", 12, Hold }, { "E.ORGAN 13", 1, "organ", 0, "organ", 0, Hold, 90, 8 },
    { "SOFT TP 1", 0, "softtp", 0, 0, 0, Hold }, { "SOFT TP 2", 2, "softtp", 0, 0, 0, Hold }, { "SOFT TP 3", 1, "softtp", 0, "trb", 0, Hold }, { "TP/TRB 1", 0, "tpt", 0, 0, 0, Hold }, { "TP/TRB 2", 2, "tpt", 0, 0, 0, Hold }, { "TP/TRB 3", 1, "tpt", 0, "tpt", 0, Hold, 90, 6 }, { "TP/TRB 4", 1, "tpt", 0, "brass", 0, Hold }, { "TP/TRB 5", 4, "tpt", 0, "brass", 0, Hold }, { "TP/TRB 6", 1, "tpt", 0, "tpt", -12, Hold }, { "SAX 1", 0, "sax", 0, 0, 0, Hold }, { "SAX 2", 2, "sax", 0, 0, 0, Hold }, { "SAX 3", 1, "sax", 0, "sax", 0, Hold, 90, 3 }, { "SAX 4", 2, "sax", 0, 0, 0, Hold }, { "SAX 5", 1, "sax", 0, "sax", -12, Hold },
    { "BRASS 1", 0, "brass", 0, 0, 0, Hold }, { "BRASS 2", 2, "brass", 0, 0, 0, Hold }, { "BRASS 3", 1, "brass", 0, "brass", 12, Hold }, { "BRASS 4", 1, "brass", 0, "tpt", 0, Hold }, { "BRASS 5", 1, "brass", 0, "sax", 0, Hold }, { "FLUTE 1", 0, "flute", 0, 0, 0, Hold }, { "FLUTE 2", 2, "flute", 0, 0, 0, Hold }, { "SHAKU 1", 0, "shaku", 0, 0, 0, Hold }, { "SHAKU 2", 2, "shaku", 0, 0, 0, Hold }, { "DRUMS", 0x80, 0, 0, 0, 0, Short } };
constexpr uint32_t kBank = 0x40000;                              // el chip no pasa de un banco de 256 KB a otro
}
const char* u110ToneName (int n) { return n >= 0 && n < 99 ? kTones[n].name : ""; }

bool makeU110Waves (const ProteusSource& source, std::vector<uint8_t>& wave, std::vector<int16_t>& pcm, const std::function<bool()>& cancelled)
{
    constexpr double rate = 31952; const float shift = float (12 * std::log2 (39062.5 / rate));     // a esta velocidad, la nota de referencia de una onda es la suya mas una
    wave.assign (1u << 22, 0xff); pcm.assign (1u << 22, 0); std::vector<std::array<uint8_t, 10>> table; static constexpr uint32_t banks[8] = { 0, 0x40000, 0x100000, 0x140000, 0x200000, 0x240000, 0x300000, 0x340000 }; uint32_t used[8] = { 0x4000, 0, 0, 0, 0, 0, 0, 0 };
    bool full = false; struct Where { uint32_t at = 0, len = 0, loop = 0; bool once = false; int root = 60; };
    auto place = [&] (std::vector<float>& x, uint32_t loop, bool once, int root)
    {
        const auto len = uint32_t (x.size() & ~size_t (3)); Where w; w.len = len; w.loop = loop; w.once = once; w.root = root; for (int b = 0; b < 8; ++b) if (used[b] + len + 16 < kBank) { w.at = banks[b] + used[b]; used[b] += len + 16; float m = 1e-6f; for (float s : x) m = std::max (m, std::abs (s)); for (uint32_t i = 0; i < len + 8; ++i) { const uint32_t j = i < len ? i : (loop ? i - loop : len - 1); pcm[w.at + i] = int16_t (std::lround (x[j] / m * 11000)); } return w; } full = true; w.len = 0; return w;
    };
    auto entry = [&] (const Where& w, int octave, int fine) { std::array<uint8_t, 10> e {}; e[0] = uint8_t (w.at); e[1] = uint8_t (w.at >> 8); e[2] = uint8_t ((w.at >> 16 & 7) | (w.at >> 20) << 4 | (w.once ? 0x40 : 0)); e[3] = uint8_t (w.len); e[4] = uint8_t (w.len >> 8); e[5] = uint8_t (w.loop); e[6] = uint8_t (w.loop >> 8); e[7] = uint8_t (0x40 + fine); e[8] = uint8_t (w.root + 1 - octave); e[9] = 0x40; for (size_t i = 0; i < table.size(); ++i) if (table[i] == e) return int (i); table.push_back (e); return int (table.size()) - 1; };
    std::map<std::string, std::vector<Where>> made;
    // cuanto dura cada una: menos cuanto mas aguda, y lo justo para que quepan todas
    auto lasts = [] (float seconds, int root) { return double (seconds) * std::clamp (std::exp2 ((60 - root) / 30.0), 0.5, 1.0) * rate; }; double all = 0; for (auto& s : sets()) for (int r : s.roots) all += lasts (s.seconds, r); double hit = 0; for (auto& h : hits()) hit += h.seconds * rate; const double fit = std::min (1.0, (0.955 * 8 * kBank - hit) / all);
    for (auto& s : sets())
    {
        auto& zones = made[s.id]; for (int root : s.roots)
        {
            if (cancelled && cancelled()) return false; std::vector<float> x (std::min<size_t> (size_t (lasts (s.seconds, root) * fit) & ~size_t (3), 65532), 0.0f); bool ok = false; for (auto* f : s.from) if (source (f, float (root), float (root) + shift, true, x)) { ok = true; break; } if (! ok) continue;
            uint32_t loop = 0; const long N = long (x.size());
            if (s.loop > 0)
            {
                // el bucle: se busca cerca de lo pedido el largo que mejor casa la onda consigo misma, y se funde
                const long want = std::min (long (s.loop * rate), N * 2 / 3) & ~3L, W = std::min ({ N - want, want, 6000L }); long best = want; double top = -9; const long span = std::max (400L, long (3 * rate / (440 * std::exp2 ((root - 69) / 12.0)))); for (long L = std::max (64L, want - span) & ~3L; L <= std::min (want + span, N - W); L += 4) { double c = 0, p = 1e-9, q = 1e-9; for (long n = N - W; n < N; n += 3) { const double a = x[size_t (n)], b = x[size_t (n - L)]; c += a * b; p += a * a; q += b * b; } c /= std::sqrt (p * q); if (c > top) { top = c; best = L; } }
                loop = uint32_t (best); double p = 1e-9, q = 1e-9; for (long n = N - 1500; n < N; ++n) { p += x[size_t (n)] * x[size_t (n)]; q += x[size_t (n - best)] * x[size_t (n - best)]; } const double fall = std::sqrt (p / q); const long F = std::min (W, best); if (fall < 0.98) for (long n = N - best; n < N; ++n) x[size_t (n)] *= float (std::pow (fall, -double (n - (N - best)) / double (best)));       // sin escalon de volumen en cada vuelta
                auto y = x; for (long n = N - F; n < N; ++n) { const float g = float (n - (N - F)) / float (F); y[size_t (n)] = (1 - g) * x[size_t (n)] + g * x[size_t (n - best)]; } x = std::move (y);
            }
            else { for (long n = N - 1600; n < N; ++n) x[size_t (n)] *= std::max (0.0f, float (N - 80 - n) / 1520.0f); loop = 32; }
            auto w = place (x, loop, s.loop <= 0, root); if (w.len) zones.push_back (w);
        }
    }
    // trompeta con trombon abajo, y alto con tenor
    auto join = [&] (const char* to, const char* low, const char* high) { auto v = made[low]; const auto& h = made[high]; v.insert (v.end(), h.begin(), h.end()); made[to] = v; }; join ("tpt", "trb", "tp"); join ("sax", "tenor", "alto");
    std::map<std::string, Where> drums; for (auto& h : hits()) if (h.seconds > 0) { std::vector<float> x (size_t (h.seconds * rate) & ~size_t (3), 0.0f); if (cancelled && cancelled()) return false; if (! source (h.from, 60, shift, false, x)) continue; const long N = long (x.size()), T = std::min (N / 2, 900L); for (long n = N - T; n < N; ++n) x[size_t (n)] *= std::max (0.0f, float (N - 60 - n) / float (T)); drums[h.from] = place (x, 32, true, 60); }
    if (made["piano"].empty()) return false;
    //---- los tonos, de 80 bytes en 0x1000
    auto env = [&] (uint32_t a, int kind) { static const uint8_t e[7][9] = { { 127, 127, 120, 40, 1, 20, 127, 96, 0x30 }, { 127, 127, 118, 34, 1, 4, 127, 88, 0x30 }, { 127, 127, 120, 36, 1, 3, 127, 98, 0x20 }, { 127, 66, 122, 40, 122, 20, 127, 82, 0x00 }, { 125, 34, 125, 40, 125, 20, 127, 64, 0x00 }, { 127, 127, 127, 60, 127, 40, 127, 30, 0x00 }, { 127, 127, 118, 30, 1, 3, 127, 72, 0x20 } }; for (uint32_t i = 0; i < 9; ++i) wave[a + i] = e[kind][i]; };
    for (int t = 0; t < 128; ++t)
    {
        const uint32_t a = 0x1000u + uint32_t (t) * 80; for (uint32_t i = 0; i < 10; ++i) wave[a + i] = ' '; wave[a + 10] = 0; wave[a + 11] = 0; wave[a + 12] = 0x40; wave[a + 13] = 90; wave[a + 14] = 0; wave[a + 15] = 0; const Tone& q = kTones[t < 99 ? t : 0]; std::memcpy (&wave[a], q.name, std::min<size_t> (10, std::strlen (q.name))); wave[a + 10] = uint8_t (q.type); wave[a + 13] = uint8_t (q.split);
        if (q.type == 0x80)
        {
            // ritmo: la mitad baja llega hasta kSplit; la alta empieza en su segunda zona
            int lo = 0, hi = 1; wave[a + 0x30] = kSplit; for (auto& h : hits()) { const auto i = drums.find (h.from); if (i == drums.end() || ! i->second.len) continue; auto w = i->second; static const std::map<int, int> up { { 43, 3 }, { 47, 3 }, { 48, 5 }, { 50, 8 } }; const auto u = up.find (h.high); w.root = std::min (h.high, 75) - (u == up.end() ? 0 : u->second); const int n = entry (w, 0, 0); if (h.high <= kSplit) { if (lo < 12) { wave[a + 0x1b + uint32_t (lo)] = uint8_t (n); if (h.high < kSplit) wave[a + 0x10 + uint32_t (lo)] = uint8_t (h.high); ++lo; } } else if (hi < 12) { wave[a + 0x3b + uint32_t (hi)] = uint8_t (n); if (h.high < 127) wave[a + 0x30 + uint32_t (hi)] = uint8_t (h.high); ++hi; } } wave[a + 0x3b] = wave[a + 0x1b]; env (a + 0x27, q.env); env (a + 0x47, q.env); continue;
        }
        auto fill = [&] (uint32_t b, const char* id, int octave, int fine) { const auto& z = made[id]; for (size_t i = 0; i < z.size() && i < 12; ++i) { wave[b + 0x1b + uint32_t (i)] = uint8_t (entry (z[i], octave, fine)); if (i + 1 < z.size() && i < 11) wave[b + 0x10 + uint32_t (i)] = uint8_t (std::clamp ((z[i].root + z[i + 1].root) / 2 - octave, 1, 126)); } 
            // el sistema calla una onda a mas de 19 semitonos de su nota: por encima, la misma una octava mas abajo
            size_t n = std::min<size_t> (z.size(), 12); for (int down = 12; n > 0 && n < 12 && z.back().root - octave + down - 12 + 18 < 100; down += 12, ++n) { wave[b + 0x10 + uint32_t (n - 1)] = uint8_t (std::max (1, z.back().root - octave + down - 12 + 18)); wave[b + 0x1b + uint32_t (n)] = uint8_t (entry (z.back(), octave - down, fine)); }
            env (b + 0x27, q.env); };
        fill (a, q.a, q.octA, q.type == Dual && q.fineB ? -q.fineB : 0); if (q.b) fill (a + 0x20, q.b, q.octB, q.fineB); else for (uint32_t i = 0x30; i < 0x50; ++i) wave[a + i] = wave[a + i - 0x20];
    }
    // tono 125: el seno y la cuadrada de su programa de prueba (440 Hz). El 127 guarda las demos: sin ellas
    { std::vector<float> s (1308), c (1308); for (size_t i = 0; i < s.size(); ++i) { const double p = double (i) * 18 / 1308; s[i] = float (std::sin (2 * 3.14159265358979 * p)); c[i] = p - std::floor (p) < 0.5 ? 1.0f : -1.0f; } const auto ws = place (s, 1308 - 72 * 1, false, 69), wc = place (c, 1308 - 72 * 1, false, 69); wave[0x1000 + 125 * 80 + 0x1b] = uint8_t (entry (ws, 0, 0)); wave[0x1000 + 125 * 80 + 0x1c] = uint8_t (entry (wc, 0, 0)); } wave[0x37c0] = 0;
    // tono 126: el mapa de teclas de los tonos de ritmo (aqui, cada tecla en su sitio)
    { std::array<uint8_t, 10> e { 0x00, 0x39, 0, 128, 0, 0, 0, 0x40, 60, 0x40 }; for (uint32_t i = 0; i < 128; ++i) wave[0x3900 + i] = uint8_t (i); for (uint32_t i = 0; i < 8; ++i) wave[0x377b + i] = uint8_t (table.size()); table.push_back (e); }
    for (size_t i = 0; i < table.size() && i < 256; ++i) std::copy (table[i].begin(), table[i].end(), wave.begin() + long (0x100 + i * 10)); return table.size() <= 256 && ! full;
}
}
