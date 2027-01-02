// Herramientas de onda y archivos de la MPC HYBRID
#include "HybridMachine.h"
#include "Mpc60Disk.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace hybrid
{
namespace
{
std::vector<float> mono (const Sound& s) { auto x = s.l; for (size_t i = 0; i < x.size() && i < s.r.size(); ++i) x[i] = 0.5f * (x[i] + s.r[i]); return x; }
uint32_t g32 (const uint8_t* p) { return uint32_t (p[0]) | uint32_t (p[1]) << 8 | uint32_t (p[2]) << 16 | uint32_t (p[3]) << 24; } uint32_t g16 (const uint8_t* p) { return uint32_t (p[0]) | uint32_t (p[1]) << 8; }
std::string text (const uint8_t* p, size_t n) { std::string s; for (size_t i = 0; i < n && p[i] != 0; ++i) s += p[i] >= 32 && p[i] < 127 ? (char) p[i] : ' '; while (! s.empty() && s.back() == ' ') s.pop_back(); return s; }
std::string upper (std::string s) { for (auto& c : s) c = (char) std::toupper ((unsigned char) c); return s; }
void finishSound (Sound& s) { s.end = (int) s.l.size(); }
// pads A01-D16 de fabrica de la MPC3000 y la 2000XL: que nota toca cada uno
constexpr uint8_t kPadNotes[64] = { 37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53, 54, 69, 81, 80, 65, 66, 76, 77, 56, 62, 63, 64, 73, 74, 71, 39, 52, 57, 58, 59, 60, 61, 67, 68, 70, 72, 75, 78, 79, 35, 41, 50, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98 };
std::vector<float> unpack12 (const uint8_t* p, size_t bytes, size_t count)      // dos muestras de 12 bits en tres bytes, ya sin el realce
{
    std::vector<float> x; x.reserve (count); for (size_t i = 0; i + 2 < bytes && x.size() < count; i += 3) { const int a = p[i] << 4 | (p[i + 1] & 15), b = p[i + 2] << 4 | (p[i + 1] >> 4); for (int v : { a, b }) x.push_back ((float) (v > 2047 ? v - 4096 : v) / 2048.0f); }
    constexpr float a = (float) 0x9e227 / (1 << 20), b0 = (float) 0x5b708 / (1 << 20), b1 = (float) 0x645d / (1 << 20), k = 19.0f / 16; float z = 0; for (auto& v : x) { const float t = v + z * a; v = std::clamp ((t * b0 + z * b1) * k, -1.0f, 1.0f); z = t; } return x;
}
}
std::vector<int> transients (const Sound& s, int most, float sens)
{
    const auto x = mono (s); const int hop = 128; std::vector<float> e; float prev = 0; for (size_t i = 0; i + hop <= x.size(); i += hop) { float a = 0; for (int k = 0; k < hop; ++k) { const float d = x[i + (size_t) k] - prev; prev = x[i + (size_t) k]; a += d * d; } e.push_back (std::log (1e-7f + a)); }
    std::vector<std::pair<float, int>> peaks; for (size_t i = 1; i < e.size(); ++i) { float before = 0; int n = 0; for (size_t k = i >= 6 ? i - 6 : 0; k < i; ++k) { before += e[k]; ++n; } const float rise = e[i] - before / (float) std::max (1, n); if (rise > 1.2f + (1 - sens) * 3 && e[i] > -9) peaks.push_back ({ rise, (int) i * hop }); }
    std::sort (peaks.rbegin(), peaks.rend()); std::vector<int> out { s.start }; const int gap = (int) (s.rate * 0.05); for (auto [r, at] : peaks) { (void) r; if ((int) out.size() >= most) break; bool ok = at > s.start + gap && at < (s.end > 0 ? s.end : (int) x.size()) - gap; for (int o : out) ok = ok && std::abs (o - at) > gap; if (! ok) continue;
        int p = at; for (int q = std::max (0, at - hop); q < std::min ((int) x.size(), at + hop); ++q) if (std::abs (x[(size_t) q]) < std::abs (x[(size_t) p]) && q <= at) p = q; out.push_back (p); } std::sort (out.begin(), out.end()); return out;
}
std::vector<int> equalSlices (const Sound& s, int n) { std::vector<int> v; const int a = s.start, b = s.end > 0 ? s.end : (int) s.l.size(); for (int i = 0; i < n; ++i) v.push_back (a + (int) ((int64_t) (b - a) * i / n)); return v; }
std::shared_ptr<Sound> trimmed (const Sound& s, int a, int b)
{
    auto o = std::make_shared<Sound>(); o->name = s.name; o->category = s.category; o->rate = s.rate; o->root = s.root; o->bpm = s.bpm; const int n = (int) s.l.size(); a = std::clamp (a, 0, std::max (0, n - 4)); b = std::clamp (b, a + 4, n); o->l.assign (s.l.begin() + a, s.l.begin() + b); if (! s.r.empty()) o->r.assign (s.r.begin() + a, s.r.begin() + std::min (b, (int) s.r.size())); if (s.loop >= a && s.loop < b) o->loop = s.loop - a; for (int x : s.slices) if (x >= a && x < b) o->slices.push_back (x - a); finishSound (*o); return o;
}
std::shared_ptr<Sound> edited (const Sound& s, const std::string& what, float amount)
{
    if (what == "recortar") return trimmed (s, s.start, s.end > 0 ? s.end : (int) s.l.size()); auto o = std::make_shared<Sound> (s); o->as = {}; const size_t n = o->l.size(); const auto both = [&] (auto&& f) { f (o->l); if (! o->r.empty()) f (o->r); };
    if (what == "normalizar") { float pk = 1e-6f; both ([&] (std::vector<float>& x) { for (float v : x) pk = std::max (pk, std::abs (v)); }); both ([&] (std::vector<float>& x) { for (float& v : x) v *= 0.98f / pk; }); }
    else if (what == "invertir") { both ([] (std::vector<float>& x) { std::reverse (x.begin(), x.end()); }); o->start = (int) n - (s.end > 0 ? s.end : (int) n); o->end = (int) n - s.start; o->loop = -1; for (int& x : o->slices) x = (int) n - x; std::sort (o->slices.begin(), o->slices.end()); }
    else if (what == "fundido") { const size_t e = s.end > 0 ? (size_t) s.end : n, f = std::min (e, (size_t) (s.rate * 0.05)); both ([&] (std::vector<float>& x) { for (size_t i = 0; i < f; ++i) x[e - 1 - i] *= (float) i / (float) f; for (size_t i = e; i < n; ++i) x[i] = 0; }); }
    else if (what == "mono") { o->l = mono (s); o->r.clear(); }
    else if (what == "estirar" && amount > 0.2f && amount < 5)
    {
        // por trozos solapados que buscan el mejor encaje, sin cambiar el tono
        const int w = (int) (s.rate * 0.045), h = w / 2, seek = w / 4; const auto m = mono (s); const size_t total = (size_t) ((double) n * amount); std::vector<float> l (total + (size_t) w), r (s.r.empty() ? 0 : total + (size_t) w); int prev = 0; for (size_t at = 0; at < total; at += (size_t) h)
        {
            int want = (int) ((double) at / amount); if (at > 0) { const int natural = prev + h; float best = -1e9f; int pick = want; for (int d = -seek; d <= seek; d += 4) { const int c = want + d; if (c < 0 || c + h >= (int) n || natural + h >= (int) n) continue; float dot = 0, e = 1e-6f; for (int i = 0; i < h; i += 4) { dot += m[(size_t) (c + i)] * m[(size_t) (natural + i)]; e += m[(size_t) (c + i)] * m[(size_t) (c + i)]; } dot /= std::sqrt (e); if (dot > best) { best = dot; pick = c; } } want = pick; }
            for (int i = 0; i < w; ++i) { const size_t q = (size_t) (want + i); if (q >= n) break; const float g = at == 0 && i < h ? 1.0f : 0.5f - 0.5f * std::cos (2 * 3.14159265f * (float) i / (float) w); l[at + (size_t) i] += s.l[q] * g; if (! r.empty()) r[at + (size_t) i] += s.r[q] * g; } prev = want;
        } l.resize (total); if (! r.empty()) r.resize (total); o->l = std::move (l); o->r = std::move (r); o->start = (int) (s.start * amount); o->end = s.end > 0 ? std::min ((int) total, (int) (s.end * amount)) : (int) total; if (s.loop >= 0) o->loop = (int) (s.loop * amount); for (int& x : o->slices) x = (int) (x * amount); if (s.bpm > 0) o->bpm = s.bpm / amount;
    }
    return o;
}
//------------------------------------------------------------------------------ Akai
Loaded readAkai (const std::string& file, const std::vector<uint8_t>& d, const std::function<std::shared_ptr<Sound> (const std::string&)>& find)
{
    Loaded o; if (d.size() < 32) { o.error = "Archivo vacio"; return o; } const auto pcm = [&] (size_t at, size_t n) { std::vector<float> x; x.reserve (n); for (size_t i = 0; i < n && at + i * 2 + 1 < d.size(); ++i) x.push_back ((float) (int16_t) g16 (&d[at + i * 2]) / 32768.0f); return x; }; const auto base = file.substr (0, file.rfind ('.'));
    const auto add = [&] (std::shared_ptr<Sound> s) { if (s->name.empty()) s->name = base; finishSound (*s); o.sounds.push_back (std::move (s)); };
    if (d[0] == 1 && d[1] == 4 && d.size() > 42)      // MPC2000 / 2000XL
    {
        auto s = std::make_shared<Sound>(); s->name = text (&d[2], 16); const bool st = d[21] != 0; const size_t n = g32 (&d[30]); const uint32_t start = g32 (&d[22]), loopEnd = g32 (&d[26]), loopLen = g32 (&d[34]); const size_t have = (d.size() - 42) / 2 / (st ? 2 : 1), m = std::min (n == 0 ? have : n, have); s->rate = g16 (&d[40]) > 4000 ? g16 (&d[40]) : 44100; s->l = pcm (42, m); if (st) s->r = pcm (42 + m * 2, m); add (s); if (start < m) s->start = (int) start; if (loopEnd > 0 && loopEnd <= m) s->end = (int) loopEnd; if (d[38] != 0 && loopLen > 0 && loopLen <= loopEnd) s->loop = (int) (loopEnd - loopLen); return o;
    }
    if (d[0] == 1 && (d[1] == 2 || d[1] == 1 || d[1] == 3) && d.size() > 38)      // MPC3000: 16 bits
    {
        auto s = std::make_shared<Sound>(); s->name = text (&d[2], 16); const size_t n = g32 (&d[34]), have = (d.size() - 38) / 2; if (n > 0 && n <= have * 2) { const bool st = n * 2 <= have && d[21] == 1; s->l = pcm (38, std::min (n, have)); if (st) s->r = pcm (38 + n * 2, n); } else s->l = pcm (38, have); add (s); return o;
    }
    if (d[0] == 1 && d.size() > 31) { auto s = std::make_shared<Sound>(); s->name = text (&d[2], 16); const size_t n = std::min<size_t> (g32 (&d[19]), (d.size() - 31) / 3 * 2); s->rate = 40000; s->l = unpack12 (&d[31], d.size() - 31, n); add (s); return o; }      // MPC60: 12 bits a 40 kHz
    if (d[0] == 2 && d.size() > 0xc00)      // MPC60: juego completo (.SET): 34 sonidos y su mezclador
    {
        const size_t total = (size_t) d[2] | (size_t) d[3] << 8 | (size_t) d[4] << 16; const auto all = unpack12 (&d[0xc00], d.size() - 0xc00, total); auto pr = std::make_shared<Program>(); pr->name = base; std::array<std::shared_ptr<Sound>, 34> by; for (size_t i = 0; i < 34; ++i) { const size_t e = 5 + i * 59; const auto n = text (&d[e], 16); const size_t at = g32 (&d[e + 18]), len = g32 (&d[e + 22]); if (n.empty() || len < 32 || at + len > all.size()) continue; auto s = std::make_shared<Sound>(); s->name = n; s->rate = 40000; s->l.assign (all.begin() + (long) at, all.begin() + (long) (at + len)); add (s); by[i] = s; }
        int pad = 0; for (int k = 0; k < 34; ++k) { const uint8_t slot = d[(size_t) (0x7db + k)]; if (slot >= 34 || by[slot] == nullptr || pad >= kPads) continue; Pad p; Zone z; z.s = by[slot]; p.name = z.s->name; p.zones = { z }; const size_t ev = (size_t) std::max (0, k < 2 ? 0 : k - 2); if (ev < 32) { p.p[PLevel] = std::min (100.0f, (float) d[0x7fe + ev] / 127 * 100); p.p[PPan] = ((float) d[0x81e + ev] - 64) / 64 * 50; } pr->pad[(size_t) pad++] = std::move (p); } o.program = pr; return o;
    }
    // programas: la lista de nombres y que pad toca cada uno
    std::vector<std::string> names; std::vector<int> soundOfNote (128, -1); std::array<uint8_t, 64> notes; std::copy (std::begin (kPadNotes), std::end (kPadNotes), notes.begin()); std::string title = base; std::array<float, 128> level; level.fill (80); std::array<float, 128> pan {}; bool ok = false;
    if (d.size() >= 0x1200 && ! (d[0] == 7 && d[1] == 4) && upper (file).find (".PGM") != std::string::npos && g16 (&d[0]) != 0x0407)      // MPC3000
    {
        for (int i = 0; i < 128; ++i) names.push_back (text (&d[(size_t) (2 + i * 17)], 16)); title = text (&d[0xa82], 16); for (int k = 0; k < 64; ++k) { const uint8_t x = d[(size_t) (0xac0 + k * 24)]; if (x < 128) soundOfNote[(size_t) (35 + k)] = x; level[(size_t) (35 + k)] = (float) std::min<int> (100, d[(size_t) (0x10c0 + k * 4)]); pan[(size_t) (35 + k)] = (float) d[(size_t) (0x10c0 + k * 4 + 1)] - 50; } for (int i = 0; i < 64; ++i) if (d[(size_t) (0x11c0 + i)] >= 35 && d[(size_t) (0x11c0 + i)] <= 98) notes[(size_t) i] = d[(size_t) (0x11c0 + i)]; ok = true;
    }
    else if (d[0] == 7 && d[1] == 4)      // MPC2000 / 2000XL: los 64 asientos de nota se reconocen por sus limites de fuerza de serie (44 y 88)
    {
        const int n = (int) g16 (&d[2]); size_t at = 4; for (int i = 0; i < n && at + 17 <= d.size(); ++i, at += 17) names.push_back (text (&d[at], 16)); size_t best = 0; int score = 0; for (size_t q = at; q + 64 * 25 <= d.size(); ++q) { int s = 0; for (size_t k = 0; k < 64; ++k) { const uint8_t* e = &d[q + k * 25]; if (e[0] != 255 && e[0] >= n) { s = -1; break; } s += e[2] == 44 && e[4] == 88; } if (s > score) { score = s; best = q; } } if (score > 8) { for (size_t k = 0; k < 64; ++k) { const uint8_t x = d[best + k * 25]; if (x != 255) soundOfNote[35 + k] = x; } ok = true; }
        for (size_t q = at; q + 64 <= d.size(); ++q) { std::array<bool, 128> seen {}; bool good = true; for (size_t k = 0; k < 64 && good; ++k) { const uint8_t x = d[q + k]; good = x >= 35 && x <= 98 && ! seen[x]; if (good) seen[x] = true; } if (good) { std::copy (&d[q], &d[q] + 64, notes.begin()); break; } }
        if (! ok) { for (int i = 0; i < n && i < 64; ++i) soundOfNote[(size_t) notes[(size_t) i]] = i; ok = n > 0; }
    }
    if (! ok) { o.error = "No reconozco " + file; return o; } auto pr = std::make_shared<Program>(); pr->name = title.empty() ? base : title; std::vector<std::shared_ptr<Sound>> got (names.size());
    for (size_t i = 0; i < names.size(); ++i) { if (names[i].empty()) continue; bool used = false; for (int x : soundOfNote) used = used || x == (int) i; if (! used) continue; if (find) got[i] = find (names[i]); if (got[i] == nullptr) o.wanted.push_back (names[i]); else o.sounds.push_back (got[i]); }
    for (size_t i = 0; i < 64; ++i) { const int x = soundOfNote[notes[i]]; if (x < 0 || x >= (int) got.size() || got[(size_t) x] == nullptr) continue; Pad p; Zone z; z.s = got[(size_t) x]; p.name = z.s->name; p.zones = { z }; p.p[PLevel] = std::min (100.0f, level[notes[i]] * 0.8f); if (d[0] == 7 && d[1] == 4) p.p[PLevel] = 80; p.p[PPan] = pan[notes[i]]; pr->pad[i] = std::move (p); } o.program = pr; return o;
}
std::vector<uint8_t> writeSnd (const Sound& s)
{
    const size_t n = s.l.size(); const bool st = ! s.r.empty(); std::vector<uint8_t> o (42 + n * (st ? 4 : 2)); o[0] = 1; o[1] = 4; for (size_t i = 0; i < 16; ++i) o[2 + i] = (uint8_t) (i < s.name.size() ? s.name[i] : ' '); o[19] = 100; o[21] = st; const auto put = [&] (size_t at, uint32_t v, int b) { for (int i = 0; i < b; ++i) o[at + (size_t) i] = (uint8_t) (v >> (8 * i)); }; const uint32_t e = s.end > 0 ? (uint32_t) s.end : (uint32_t) n; put (22, (uint32_t) s.start, 4); put (26, e, 4); put (30, (uint32_t) n, 4); put (34, s.loop >= 0 ? e - (uint32_t) s.loop : 0, 4); o[38] = s.loop >= 0; o[39] = 4; put (40, (uint32_t) s.rate, 2); size_t at = 42; for (const auto* c : { &s.l, &s.r }) for (float v : *c) { put (at, (uint16_t) (int16_t) std::clamp<long> (std::lround (v * 32767), -32768, 32767), 2); at += 2; } return o;
}
//------------------------------------------------------------------------------ disquetes
std::vector<uint8_t> hfeToImg (const std::vector<uint8_t>& h)
{
    // HFE v1: pistas MFM con las dos caras entrelazadas en bloques de 256 bytes; se buscan los sectores por su marca
    if (h.size() < 1024 || std::memcmp (h.data(), "HXCPICFE", 8) != 0) return {}; const int tracks = h[9], sides = h[10]; const size_t lut = (size_t) g16 (&h[18]) * 512; struct Sec { int c, hd, r; std::vector<uint8_t> d; }; std::vector<Sec> all; int most = 0, size = 512;
    for (int t = 0; t < tracks; ++t)
    {
        if (lut + (size_t) t * 4 + 4 > h.size()) break; const size_t off = (size_t) g16 (&h[lut + (size_t) t * 4]) * 512, len = g16 (&h[lut + (size_t) t * 4 + 2]);
        for (int s = 0; s < std::max (1, sides); ++s)
        {
            std::vector<uint8_t> bits; for (size_t b = 0; b * 512 < len; ++b) { const size_t at = off + b * 512 + (size_t) s * 256, n = std::min<size_t> (256, (len - b * 512 + 1) / 2); for (size_t i = 0; i < n && at + i < h.size(); ++i) for (int k = 0; k < 8; ++k) bits.push_back (h[at + i] >> k & 1); } const size_t n = bits.size(); if (n < 2000) continue;
            const auto byte = [&] (size_t p) { int v = 0; for (int k = 0; k < 8; ++k) v = v << 1 | bits[(p + (size_t) k * 2 + 1) % n]; return (uint8_t) v; }; uint32_t w = 0; Sec cur { -1, 0, 0, {} }; for (size_t i = 0; i < n + 4000 * 8; ++i) { w = (w << 1 | bits[i % n]) & 0xffff; if (w != 0x4489) continue; size_t p = i + 1; while (true) { uint32_t z = 0; for (int k = 0; k < 16; ++k) z = z << 1 | bits[(p + (size_t) k) % n]; if (z != 0x4489) break; p += 16; } const uint8_t mark = byte (p); if (mark == 0xfe) { cur = { byte (p + 16), byte (p + 32), byte (p + 48), {} }; size = 128 << (byte (p + 64) & 3); } else if ((mark == 0xfb || mark == 0xf8) && cur.c >= 0) { for (int k = 0; k < size; ++k) cur.d.push_back (byte (p + 16 + (size_t) k * 16)); bool twin = false; for (auto& x : all) twin = twin || (x.c == cur.c && x.hd == cur.hd && x.r == cur.r); if (! twin) { most = std::max (most, cur.r); all.push_back (cur); } cur.c = -1; } i = p; w = 0; }
        }
    }
    if (all.empty() || most <= 0) return {}; int cyl = 0; for (auto& x : all) cyl = std::max (cyl, x.c + 1); std::vector<uint8_t> o ((size_t) cyl * (size_t) std::max (1, sides) * (size_t) most * (size_t) size); for (auto& x : all) { const size_t at = ((size_t) x.c * (size_t) std::max (1, sides) + (size_t) x.hd) * (size_t) most * (size_t) size + (size_t) (x.r - 1) * (size_t) size; if (x.r >= 1 && at + x.d.size() <= o.size()) std::copy (x.d.begin(), x.d.end(), o.begin() + (long) at); } return o;
}
std::vector<DiskFile> readDisk (std::vector<uint8_t> d)
{
    if (d.size() > 8 && std::memcmp (d.data(), "HXCPICFE", 8) == 0) d = hfeToImg (d); std::vector<DiskFile> out; if (d.size() < 16384) return out; const size_t bps = g16 (&d[11]), spc = d[13], res = g16 (&d[14]), nf = d[16], root = g16 (&d[17]), spf = g16 (&d[22]); if (bps != 512 || spc == 0 || spc > 64 || nf == 0 || nf > 2 || root == 0 || root > 1024 || spf == 0) return out;
    const size_t fat = res * 512, dir = (res + nf * spf) * 512, data = dir + root * 32, cs = spc * 512; for (size_t e = 0; e < root; ++e)
    {
        const size_t p = dir + e * 32; if (p + 32 > d.size() || d[p] == 0) break; if (d[p] == 0xe5 || (d[p + 11] & 0x18) != 0) continue; DiskFile f; std::string n = text (&d[p], 8), x = text (&d[p + 8], 3); if (d[p + 12] >= 32 && d[p + 12] < 127) { std::string more = text (&d[p + 12], 8); if (n.size() == 8) n += more; } f.name = n + "." + x; size_t left = g32 (&d[p + 28]); uint32_t c = g16 (&d[p + 26]); if (left > d.size()) continue; for (int guard = 0; c >= 2 && c < 0xff0 && left > 0 && guard < 20000; ++guard) { const size_t at = data + (size_t) (c - 2) * cs, n2 = std::min (left, cs); if (at + n2 > d.size()) break; f.data.insert (f.data.end(), d.begin() + (long) at, d.begin() + (long) (at + n2)); left -= n2; const size_t q = fat + c * 3 / 2; if (q + 1 >= d.size()) break; const uint32_t v = g16 (&d[q]); c = c & 1 ? v >> 4 : v & 0xfff; } if (f.data.size() > 16) out.push_back (std::move (f));
    } return out;
}
//------------------------------------------------------------------------------ estado
namespace
{
struct Out { std::vector<uint8_t> b; void raw (const void* p, size_t n) { const auto* q = static_cast<const uint8_t*> (p); b.insert (b.end(), q, q + n); } void i (int v) { raw (&v, 4); } void f (float v) { raw (&v, 4); } void s (const std::string& t) { i ((int) t.size()); raw (t.data(), t.size()); } void wave (const std::vector<float>& x) { i ((int) x.size()); for (float v : x) { const auto k = (int16_t) std::clamp<long> (std::lround (v * 32767), -32768, 32767); raw (&k, 2); } } };
struct In { const std::vector<uint8_t>& b; size_t p = 0; bool ok = true; bool raw (void* q, size_t n) { if (p + n > b.size()) { ok = false; std::memset (q, 0, n); return false; } std::memcpy (q, &b[p], n); p += n; return true; } int i() { int v = 0; raw (&v, 4); return v; } int i (int lo, int hi) { return std::clamp (i(), lo, hi); } float f() { float v = 0; raw (&v, 4); return std::isfinite (v) ? v : 0; } std::string s() { const int n = i(); if (n < 0 || p + (size_t) n > b.size()) { ok = false; return {}; } std::string t ((const char*) &b[p], (size_t) n); p += (size_t) n; return t; } std::vector<float> wave() { const int n = i(); if (n < 0 || p + (size_t) n * 2 > b.size()) { ok = false; return {}; } std::vector<float> x ((size_t) n); for (auto& v : x) { int16_t k = 0; raw (&k, 2); v = (float) k / 32767; } return x; } };
constexpr int kMagic = 0x31594248;      // "HBY1"
}
std::vector<uint8_t> save (const Machine& m)
{
    Out o; o.i (kMagic); o.i (1); std::vector<const Sound*> all; const auto id = [&] (const Sound* s) { for (size_t i = 0; i < all.size(); ++i) if (all[i] == s) return (int) i; all.push_back (s); return (int) all.size() - 1; }; for (auto& p : m.program.pad) for (auto& z : p.zones) if (z.s != nullptr) id (z.s.get());
    o.i ((int) all.size()); for (auto* s : all) { o.s (s->name); o.s (s->category); o.f ((float) s->rate); o.f (s->root); o.f (s->bpm); o.i (s->start); o.i (s->end); o.i (s->loop); o.i ((int) s->slices.size()); for (int x : s->slices) o.i (x); o.wave (s->l); o.wave (s->r); }
    o.s (m.program.name); for (auto& p : m.program.pad) { o.s (p.name); o.i ((int) p.p.size()); for (float v : p.p) o.f (v); o.i ((p.mute ? 1 : 0) | (p.solo ? 2 : 0)); o.i (p.note); o.i ((int) p.zones.size()); for (auto& z : p.zones) { o.i (z.s ? id (z.s.get()) : -1); o.f (z.root); o.f (z.gain); o.f (z.pan); for (int v : { z.lo, z.hi, z.vlo, z.vhi, z.start, z.end, z.loop }) o.i (v); } }
    for (auto& q : m.seq) { const bool any = ! q.empty() || ! q.name.empty(); o.i (any); if (! any) continue; o.s (q.name); o.i (q.bars); o.i (q.num); o.i (q.den); o.f ((float) q.bpm); o.i (q.loop); for (auto& t : q.track) { const bool has = ! t.ev.empty() || ! t.name.empty() || t.slot >= 0 || t.mute || t.solo || t.level != 1 || t.pan != 0; o.i (has); if (! has) continue; o.s (t.name); o.i ((t.mute ? 1 : 0) | (t.solo ? 2 : 0)); o.f (t.level); o.f (t.pan); o.i (t.slot); o.i ((int) t.ev.size()); for (auto& e : t.ev) { o.i (e.tick); o.i (e.len); const uint8_t x[6] = { e.pad, e.vel, (uint8_t) e.key, e.var, e.val, 0 }; o.raw (x, 6); } } }
    for (auto& s : m.song) { o.s (s.name); o.i ((int) s.step.size()); for (auto [a, b] : s.step) { o.i (a); o.i (b); } }
    for (int v : { m.seqNow, m.songNow, m.trackNow, m.padNow, m.bank, m.engine, m.sequencer, m.timing, m.shiftLate, m.fader, m.faderPad, (int) m.songMode, (int) m.metronome, (int) m.metroPlay, (int) m.fxSeries, (int) m.comp.on, m.levelsType, (int) m.faderAfter }) o.i (v); for (float v : { m.swing, m.faderValue, m.master, m.comp.threshold, m.comp.ratio, m.comp.attack, m.comp.release, m.comp.makeup, m.metroLevel }) o.f (v); for (int i = 0; i < kSlots; ++i) { o.f (m.slotLevel[(size_t) i]); o.f (m.slotPan[(size_t) i]); o.f (m.slotFx1[(size_t) i]); o.f (m.slotFx2[(size_t) i]); }
    for (auto& f : m.fx) { o.s (fxAlgos()[(size_t) f.algo()].name); o.i (f.variation()); o.i ((f.on ? 1 : 0) | (f.insert ? 2 : 0)); o.i ((int) f.values().size()); for (int v : f.values()) o.i (v); } o.i (0x3151); for (auto& e : m.eq) { o.i (e.on); for (float v : { e.low, e.lowHz, e.mid, e.midHz, e.midQ, e.high, e.highHz }) o.f (v); }
    // la presion de las teclas (Poly-Key)
    o.i (0x3152); int n = 0; for (auto& q : m.seq) for (auto& t : q.track) n += ! t.touch.empty(); o.i (n); for (size_t a = 0; a < m.seq.size(); ++a) for (size_t b = 0; b < m.seq[a].track.size(); ++b) { const auto& l = m.seq[a].track[b].touch; if (l.empty()) continue; o.i ((int) a); o.i ((int) b); o.i ((int) l.size()); for (auto& x : l) { o.i (x.tick); const uint8_t y[4] = { x.pad, (uint8_t) x.key, x.val, 0 }; o.raw (y, 4); } } o.i (0x3153); return o.b;      // 0x3153: niveles con la ley de cada maquina
}
bool load (Machine& m, const std::vector<uint8_t>& b)
{
    In in { b }; if (in.i() != kMagic || in.i() != 1) return false; std::vector<std::shared_ptr<Sound>> all; const int n = in.i(); if (n < 0 || n > 4096) return false; for (int i = 0; i < n && in.ok; ++i) { auto s = std::make_shared<Sound>(); s->name = in.s(); s->category = in.s(); s->rate = std::clamp (in.f(), 4000.0f, 192000.0f); s->root = in.f(); s->bpm = in.f(); s->start = in.i(); s->end = in.i(); s->loop = in.i(); const int k = in.i(); for (int q = 0; q < k && in.ok; ++q) s->slices.push_back (in.i()); s->l = in.wave(); s->r = in.wave(); if (s->r.size() != s->l.size()) s->r.clear(); all.push_back (s); } if (! in.ok) return false;
    Program pr; pr.name = in.s(); for (auto& p : pr.pad) { p.name = in.s(); const int k = in.i(); for (int q = 0; q < k && in.ok; ++q) { const float v = in.f(); if (q < kPadParams) p.p[(size_t) q] = std::clamp (v, padParam (q).lo, padParam (q).hi); } const int fl = in.i(); p.mute = fl & 1; p.solo = fl & 2; p.note = in.i (0, 127); const int zn = in.i(); for (int q = 0; q < zn && in.ok; ++q) { Zone z; const int s = in.i(); if (s >= 0 && s < n) z.s = all[(size_t) s]; z.root = in.f(); z.gain = in.f(); z.pan = in.f(); z.lo = in.i(); z.hi = in.i(); z.vlo = in.i(); z.vhi = in.i(); z.start = in.i(); z.end = in.i(); z.loop = in.i(); if (z.s) p.zones.push_back (z); } }
    auto seq = std::make_unique<std::array<Sequence, kSequences>>(); for (auto& q : *seq) { if (in.i() == 0) continue; q.name = in.s(); q.bars = in.i (1, 999); q.num = in.i (1, 32); q.den = in.i (1, 32); q.bpm = std::clamp (in.f(), 20.0f, 300.0f); q.loop = in.i() != 0; for (auto& t : q.track) { if (! in.ok) return false; if (in.i() == 0) continue; t.name = in.s(); const int fl = in.i(); t.mute = fl & 1; t.solo = fl & 2; t.level = in.f(); t.pan = in.f(); t.slot = in.i (-1, kSlots - 1); const int k = in.i(); for (int e = 0; e < k && in.ok; ++e) { Event x; x.tick = in.i(); x.len = in.i(); uint8_t y[6]; in.raw (y, 6); x.pad = y[0]; x.vel = y[1]; x.key = (int8_t) y[2]; x.var = y[3]; x.val = y[4]; if (x.tick >= 0 && x.tick < q.ticks()) t.ev.push_back (x); } } } if (! in.ok) return false;
    std::array<Song, 20> song; for (auto& s : song) { s.name = in.s(); const int k = in.i(); for (int q = 0; q < k && in.ok; ++q) { const int a = in.i (0, kSequences - 1), r = in.i (1, 99); s.step.push_back ({ a, r }); } } if (! in.ok) return false;
    m.stop(); m.silence(); for (auto& p : m.program.pad) for (auto& z : p.zones) m.keep (z.s); m.reset(); m.seq = std::move (*seq); m.song = std::move (song); m.seqNow = in.i (0, kSequences - 1); m.songNow = in.i (0, 19); m.trackNow = in.i (0, kTracks - 1); m.padNow = in.i (0, kPads - 1); m.bank = in.i (0, 3); m.engine = in.i (0, kEngines - 1); m.sequencer = in.i (0, kSeqs - 1); m.timing = in.i (0, (int) timings (m.sequencer).size() - 1); m.shiftLate = in.i (-48, 48); m.fader = in.i (1, FaderTarget::kTargets - 1); m.faderPad = in.i (-1, kPads - 1); m.songMode = in.i(); m.metronome = in.i(); m.metroPlay = in.i(); m.fxSeries = in.i(); m.comp.on = in.i(); m.levelsType = in.i (0, 4); m.faderAfter = in.i();
    m.swing = std::clamp (in.f(), 50.0f, 75.0f); m.faderValue = in.f(); m.master = std::clamp (in.f(), 0.0f, 1.0f); m.comp.threshold = in.f(); m.comp.ratio = std::max (1.0f, in.f()); m.comp.attack = in.f(); m.comp.release = in.f(); m.comp.makeup = in.f(); m.metroLevel = in.f(); for (int i = 0; i < kSlots; ++i) { m.slotLevel[(size_t) i] = in.f(); m.slotPan[(size_t) i] = in.f(); m.slotFx1[(size_t) i] = in.f(); m.slotFx2[(size_t) i] = in.f(); }
    for (auto& f : m.fx) { const int a = fxByName (in.s()), v = in.i(), fl = in.i(), k = in.i(); std::vector<int> x; for (int q = 0; q < k && in.ok; ++q) x.push_back (in.i()); f.restore (a, v, x); f.on = fl & 1; f.insert = fl & 2; } if (in.ok && in.p + 4 < b.size() && in.i() == 0x3151) for (auto& e : m.eq) { e.on = in.i() != 0; const float v[7] = { in.f(), in.f(), in.f(), in.f(), in.f(), in.f(), in.f() }; const auto db = [] (float x) { return std::clamp (x, -15.0f, 15.0f); }; e.low = db (v[0]); e.lowHz = std::clamp (v[1], 30.0f, 600.0f); e.mid = db (v[2]); e.midHz = std::clamp (v[3], 150.0f, 8000.0f); e.midQ = std::clamp (v[4], 0.3f, 6.0f); e.high = db (v[5]); e.highHz = std::clamp (v[6], 1500.0f, 16000.0f); }
    if (in.ok && in.p + 8 <= b.size() && in.i() == 0x3152) { const int n2 = in.i (0, kSequences * kTracks); for (int i = 0; i < n2 && in.ok; ++i) { const int a = in.i (0, kSequences - 1), t = in.i (0, kTracks - 1), k = in.i (0, 1 << 22); auto& l = m.seq[(size_t) a].track[(size_t) t].touch; for (int q = 0; q < k && in.ok; ++q) { Touch x; x.tick = in.i(); uint8_t y[4]; in.raw (y, 4); x.pad = y[0]; x.key = (int8_t) y[1]; x.val = y[2]; if (in.ok && x.tick >= 0 && x.tick < m.seq[(size_t) a].ticks() && (l.empty() || l.back().tick <= x.tick)) l.push_back (x); } } }
    // los proyectos de antes tenian otra ley de nivel: se conserva lo que sonaba
    if (! (in.ok && in.p + 4 <= b.size() && in.i() == 0x3153)) for (auto& p : pr.pad) { const float l = p.p[PLevel], now = padLevel (m.engine, l); if (now > 0) for (auto& z : p.zones) z.gain *= l * l / 6400 / now; if (m.engine <= EngMpc2000 && p.p[PVelFilter] > 0) p.p[PCutoff] = std::max (0.0f, p.p[PCutoff] - p.p[PVelFilter]); }
    for (auto& p : pr.pad) for (auto& z : p.zones) { prepare (*z.s, m.engine); m.keep (z.s); } m.program = std::move (pr); return true;
}
}
