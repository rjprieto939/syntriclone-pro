#include <map>
#include "RiddimKit.h"
#include "E2Bank.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
namespace rid
{
//============================================================================== lectura (el .json de la Kingston)
namespace
{
struct J { char t = 0; double n = 0; std::string s; std::vector<J> a; std::vector<std::pair<std::string, J>> o; const J& operator[] (const char* k) const { static const J none; for (const auto& [q, v] : o) if (q == k) return v; return none; } };
struct Reader
{
    const char* p; const char* e; void ws() { while (p < e && (unsigned char) *p <= 32) ++p; }
    std::string text() { std::string s; ++p; while (p < e && *p != '"') { if (*p == '\\' && p + 1 < e) { ++p; if (*p == 'u') { p += 5; s += '?'; continue; } s += *p == 'n' ? '\n' : *p; ++p; } else s += *p++; } if (p < e) ++p; return s; }
    J value (int depth = 0)
    {
        J v; ws(); if (p >= e || depth > 20) return v; if (*p == '{') { v.t = 'o'; ++p; for (ws(); p < e && *p != '}'; ws()) { if (*p == ',') { ++p; continue; } if (*p != '"') { p = e; break; } auto k = text(); ws(); if (p < e && *p == ':') ++p; v.o.emplace_back (std::move (k), value (depth + 1)); } if (p < e) ++p; }
        else if (*p == '[') { v.t = 'a'; ++p; for (ws(); p < e && *p != ']'; ws()) { if (*p == ',') { ++p; continue; } const char* was = p; v.a.push_back (value (depth + 1)); if (p == was) { p = e; break; } } if (p < e) ++p; } else if (*p == '"') { v.t = 's'; v.s = text(); } else if (*p == 't' || *p == 'f' || *p == 'n') { v.t = 'b'; v.n = *p == 't'; while (p < e && *p >= 'a' && *p <= 'z') ++p; } else { char* q; v.t = 'n'; v.n = std::strtod (p, &q); p = q; } return v;
    }
};
}
bool read (const std::string& t, Score& s)
{
    Reader r { t.data(), t.data() + t.size() }; const J j = r.value(); if (j.t != 'o') return false; s = {}; s.name = j["name"].s; s.style = j["style"].s; s.bpm = j["bpm"].n; if (s.bpm < 30) return false; s.swing = j["swing"].t == 'n' ? (float) j["swing"].n : 50; s.swing8 = j["swing8"].n != 0; const auto& c = j["channels"].a;
    for (size_t i = 0; i < c.size() && i < kChannels; ++i) { s.source[i] = c[i]["source"].s; s.label[i] = c[i]["name"].s; s.gain[i] = c[i]["volume"].t == 'n' ? (float) c[i]["volume"].n : 0.7f; }
    for (const auto& q : j["patterns"].a) { Part p; p.name = q["name"].s; p.bars = std::clamp ((int) q["bars"].n, 1, 32); for (const auto& [k, l] : q["notes"].o) { const int ch = std::atoi (k.c_str()) - 1; if (ch < 0 || ch >= kChannels) continue; for (const auto& n : l.a) if (n.a.size() >= 4) p.n[(size_t) ch].push_back ({ (int) n.a[0].n * 2, (int) n.a[1].n * 2, (int) n.a[2].n, (int) n.a[3].n }); std::stable_sort (p.n[(size_t) ch].begin(), p.n[(size_t) ch].end(), [] (const Note& a, const Note& b) { return a.tick < b.tick; }); } s.parts.push_back (std::move (p)); }
    for (const auto& q : j["song"].a) if (q.a.size() >= 2) s.song.push_back ({ (int) q.a[0].n, std::max (1, (int) q.a[1].n) }); return ! s.parts.empty();
}
int swung (const Score& s, int tick) { const int step = s.swing8 ? 96 : 48, pair = step * 2, in = ((tick % pair) + pair) % pair; const double mid = pair * std::clamp (s.swing, 50.0f, 75.0f) / 100.0; const double at = in < step ? in * mid / step : mid + (in - step) * (pair - mid) / step; return tick - in + (int) std::lround (at); }
// el paso mas grueso que no saca ningun golpe de su sitio (los humanizados estan a uno o dos tics)
int grid (const Score&, const Part& p, int c, int ppq) { for (int q : { ppq, ppq / 2, ppq / 3, ppq / 4, ppq / 6, ppq / 8, ppq / 12 }) { if (q < 1) continue; const double step = (double) q * kBeat / ppq; bool ok = true; for (const auto& n : p.n[(size_t) c]) { const double r = n.tick / step; if (std::abs (r - std::round (r)) * step > 5) { ok = false; break; } } if (ok) return q; } return 0; }
int place (const Score& s, int tick, int ppq, int q) { if (q > 0) { const double step = (double) q * kBeat / ppq; tick = (int) std::lround (std::round (tick / step) * step); } return (int) std::lround (swung (s, tick) * (double) ppq / kBeat); }
double longest (const Score& s, int c) { int m = 0; for (const auto& p : s.parts) for (const auto& n : p.n[(size_t) c]) m = std::max (m, n.len); return m * 60.0 / s.bpm / kBeat; }
std::pair<int, int> range (const Score& s, int c) { int a = 128, b = -1; for (const auto& p : s.parts) for (const auto& n : p.n[(size_t) c]) { a = std::min (a, n.note); b = std::max (b, n.note); } return { a, b }; }
emu::Sample fit (const emu::Sample& s, int rate, double seconds, float gain, double semi)
{
    emu::Sample o; o.name = s.name; o.rate = rate; const double step = s.rate * std::exp2 (semi / 12) / rate, cut = std::min (1.0, 0.95 / step); const int half = (int) std::ceil (10 / cut); const size_t n = s.l.size(); if (n < 8) return o; const size_t all = (size_t) ((double) n / step), want = std::max<size_t> (16, (size_t) (seconds * rate)); size_t m = std::min (all, want);
    std::vector<float> x (n); for (size_t i = 0; i < n; ++i) x[i] = s.stereo && i < s.r.size() ? 0.5f * (float) (s.l[i] + s.r[i]) : (float) s.l[i]; o.l.resize (m); const bool plain = std::abs (step - 1) < 1e-9;
    for (size_t i = 0; i < m; ++i) { double y; if (plain) y = x[i]; else { const double at = (double) i * step; const long c = (long) at; double sum = 0; y = 0; for (long k = std::max (0L, c - half + 1); k <= c + half; ++k) { const double u = (double) k - at, a = 3.14159265358979 * u * cut, g = (std::abs (a) < 1e-9 ? 1 : std::sin (a) / a) * (0.5 + 0.5 * std::cos (3.14159265358979 * u / (half + 1))); sum += g; if (k < (long) n) y += g * x[(size_t) k]; } y /= sum; } o.l[i] = (int16_t) std::clamp (y * gain, -32767.0, 32767.0); }
    if (s.loop && s.loopEnd > s.loopStart + 8) { const double a = s.loopStart / step, b = s.loopEnd / step; if (b < (double) m - 1) { o.loop = true; o.loopStart = (int) std::lround (a); o.loopEnd = (int) std::lround (b); } }
    if (! o.loop && m > 64) { const size_t f = std::min<size_t> (m / 4, (size_t) (rate * 0.012)); for (size_t i = 0; i < f; ++i) o.l[m - 1 - i] = (int16_t) (o.l[m - 1 - i] * (double) i / (double) f); } return o;
}
double pitchOf (const emu::Sample& s, double root)
{
    const size_t n = s.l.size(); if (n < 400) return root; const double sr = s.rate; const size_t from = n / 10, len = std::min<size_t> (n - from, (size_t) (sr * 0.45)); std::vector<double> x (len); for (size_t i = 0; i < len; ++i) x[i] = s.l[from + i] * (0.5 - 0.5 * std::cos (6.283185307 * (double) i / (double) len));
    const auto power = [&] (double f) { if (f >= sr * 0.48) return 0.0; const double w = 2 * std::cos (6.283185307 * f / sr); double a = 0, b = 0; for (double v : x) { const double c = v + w * a - b; b = a; a = c; } return std::sqrt (std::max (0.0, a * a + b * b - w * a * b)); };
    double best = -1, at = root; for (int o = -2; o <= 1; ++o) for (double c = -0.6; c <= 0.601; c += 0.1) { const double f = 440 * std::exp2 ((root - 69 + c) / 12 + o); if (f < 25) continue; double h[9] {}, sum = 0; for (int k = 1; k <= 8; ++k) { h[k] = power (f * k); sum += h[k] / std::pow (k, 0.3); } const double odd = h[1] + h[3] + h[5], even = h[2] + h[4] + h[6], q = sum * (odd > 0.12 * even ? 1 : 0.3); if (q > best * 1.02) { best = q; at = root + c + 12 * o; } }
    double fine = at, top = 0; for (double c = -0.12; c <= 0.121; c += 0.01) { double q = 0; for (int k = 1; k <= 4; ++k) q += power (440 * std::exp2 ((at + c - 69) / 12) * k) / k; if (q > top) { top = q; fine = at + c; } } return fine;
}
void sustain (Score& s, const Kit& k)
{
    for (int c = 0; c < kChannels; ++c) for (auto& p : s.parts) { auto& n = p.n[(size_t) c]; for (size_t i = 0; i < n.size(); ++i) { const Voice* v = nullptr; for (const auto& x : k.v[(size_t) c]) if (n[i].note >= x.lo && n[i].note <= x.hi) v = &x; if (v == nullptr || ! v->fixed) continue; int len = std::max (n[i].len, (int) std::ceil ((double) v->s.l.size() / v->s.rate * s.bpm / 60 * kBeat)); for (size_t j = i + 1; j < n.size(); ++j) if (n[j].note == n[i].note && n[j].tick > n[i].tick) { len = std::min (len, n[j].tick - n[i].tick); break; } n[i].len = std::max (6, len); } }
}
//============================================================================== Emulator III
namespace
{
void p16 (std::vector<uint8_t>& v, size_t at, uint32_t x) { v[at] = (uint8_t) x; v[at + 1] = (uint8_t) (x >> 8); } void p32 (std::vector<uint8_t>& v, size_t at, uint32_t x) { p16 (v, at, x); p16 (v, at + 2, x >> 16); }
void name16 (std::vector<uint8_t>& v, size_t at, const std::string& s) { for (size_t i = 0; i < 16; ++i) v[at + i] = i < s.size() && s[i] >= 32 && s[i] < 127 ? (uint8_t) s[i] : (uint8_t) 32; }
}
Emu3Song emu3Song (const Score& s, const std::array<int, 16>& preset, const std::array<uint8_t, 16>& level, const std::array<int, kChannels>& trackOf)
{
    using Page = std::vector<uint8_t>; std::vector<Page> pages; Emu3Song o; const auto header = [&] (const std::string& n) { Page p (128, 0); name16 (p, 8, n); p[0x1d] = 1; p16 (p, 0x1e, (uint32_t) std::lround (s.bpm * 100)); for (size_t i = 0; i < 16; ++i) p[0x42 + i] = level[i]; pages.push_back (p); return pages.size(); };
    const auto chain = [&] (size_t head, const std::vector<std::array<uint8_t, 7>>& ev) { size_t before = head; for (size_t i = 0; i < ev.size();) { Page p (128, 0); const size_t n = std::min<size_t> (17, ev.size() - i); p16 (p, 2, (uint32_t) before); p[4] = 8; p[5] = (uint8_t) (8 + n * 7); p[6] = 1; for (size_t k = 0; k < n; ++k) std::copy (ev[i + k].begin(), ev[i + k].end(), p.begin() + 8 + (std::ptrdiff_t) (k * 7)); pages.push_back (p); p16 (pages[before - 1], 0, (uint32_t) pages.size()); before = pages.size(); i += n; } };
    for (size_t q = 0; q < s.parts.size() && q < 99; ++q)
    {
        const auto& part = s.parts[q]; const int total = part.bars * 384; struct E { int at; uint8_t key, track, vel; int len; }; std::vector<E> e;
        for (int c = 0; c < kChannels; ++c) { const int t = trackOf[(size_t) c]; if (t < 0) continue; const int g = grid (s, part, c, 96); for (const auto& n : part.n[(size_t) c]) { const int at = std::clamp (place (s, n.tick, 96, g), 0, total - 1), len = std::clamp ((int) std::lround (n.len / 2.0), 2, total - at); e.push_back ({ at, (uint8_t) std::clamp (n.note - 21, 0, 87), (uint8_t) t, (uint8_t) std::clamp (n.vel, 1, 127), len }); } }
        std::stable_sort (e.begin(), e.end(), [] (const E& a, const E& b) { return a.at < b.at; }); std::vector<std::array<uint8_t, 7>> ev { { 0, 0, 0xf1, 0, 0, 0, 0 } }; int last = 0; for (const auto& x : e) { const int d = x.at - last; last = x.at; ev.push_back ({ (uint8_t) d, (uint8_t) (d >> 8), x.key, x.track, x.vel, (uint8_t) x.len, (uint8_t) (x.len >> 8) }); } ev.push_back ({ (uint8_t) (total - last), (uint8_t) ((total - last) >> 8), 0xf2, 0, 0, 0, 0 });
        const size_t h = header (part.name); o.segment[q] = (uint32_t) h; auto& p = pages[h - 1]; p32 (p, 0x20, (uint32_t) part.bars); p32 (p, 0x28, (uint32_t) total); p[0x2c] = 4; p[0x2d] = 1; for (size_t i = 0; i < 16; ++i) p[0x30 + i] = preset[i] < 0 ? 0xff : (uint8_t) preset[i]; chain (h, ev);
    }
    if (! s.song.empty()) { std::vector<std::array<uint8_t, 7>> ev; for (auto [part, times] : s.song) if (part >= 0 && part < (int) s.parts.size()) ev.push_back ({ 0, (uint8_t) part, (uint8_t) std::clamp (times - 1, 0, 99), 0, 0, 0, 0 }); const uint32_t n = (uint32_t) ev.size(); ev.push_back ({ 6, 0, 0, 0, 0, 0, 0 }); const size_t h = header (s.name); o.song[0] = (uint32_t) h; p32 (pages[h - 1], 0x20, n); chain (h, ev); }
    o.pages = (uint32_t) pages.size(); for (size_t i = pages.size(); i-- > 0;) o.bytes.insert (o.bytes.end(), pages[i].begin(), pages[i].end()); return o;
}
std::vector<uint8_t> emu3Bank (const std::string& name, const std::vector<emu::Preset>& presets, const std::vector<emu::Sample>& samples, const Emu3Song& q, int number)
{
    std::vector<uint8_t> d (0x74a, 0); std::memcpy (&d[0], "EMULATOR THREE", 14); d[14] = d[15] = 32; name16 (d, 16, name); p32 (d, 0x20, (uint32_t) number); p32 (d, 0x24, 1); p32 (d, 0x28, 1); p32 (d, 0x2c, 5); name16 (d, 0x4c, name); p32 (d, 0x5c, 0); p32 (d, 0x60, 1);
    constexpr uint32_t zero = 0x1a6fe; for (size_t i = 0; i < 100; ++i)
    {
        p32 (d, 0x6c + i * 4, zero + (uint32_t) (d.size() - 0x74a)); if (i >= presets.size()) continue; const auto& p = presets[i]; const size_t at = d.size(); d.resize (at + 142 + p.pairs.size() * 4 + p.zones.size() * 48, 0); name16 (d, at, p.name);
        static constexpr uint8_t mid[38] = { 1, 0, 0, 2, 0, 0, 0, 0, 0, 1, 8, 0, 0x79, 1, 0x20, 1, 0x21, 0xff, 0xff, 0xff, 0x78, 0, 0, 0x0b, 0, 0, 5, 2, 2, 0, 0, 0, 0xff, 0, 0, 0, 0, 0 }; std::copy (mid, mid + 38, d.begin() + (std::ptrdiff_t) at + 16); d[at + 44] = (uint8_t) p.bend; d[at + 53] = (uint8_t) p.pairs.size(); std::copy (p.map.begin(), p.map.end(), d.begin() + (std::ptrdiff_t) at + 54); size_t a = at + 142; for (const auto& r : p.pairs) { d[a] = r.opt1; d[a + 1] = r.opt2; d[a + 2] = r.pri; d[a + 3] = r.sec; a += 4; }
        const auto env = [&d] (size_t k, const emu::Env& e) { d[k] = e.a; d[k + 1] = e.h; d[k + 2] = e.d; d[k + 3] = e.s; d[k + 4] = e.r; }; for (const auto& z : p.zones) { uint8_t* b = &d[a]; b[0] = (uint8_t) (z.root - 21); b[1] = (uint8_t) z.sample; b[3] = 0x0f; env (a + 4, z.vca); b[9] = 0x41; b[12] = z.cutoff; b[13] = z.q; b[14] = (uint8_t) z.vcfAmount; env (a + 15, z.vcf); env (a + 20, z.aux); b[28] = (uint8_t) z.velLevel; b[32] = (uint8_t) z.velCutoff; b[40] = (uint8_t) z.level; b[41] = (uint8_t) z.tune; b[42] = (uint8_t) z.track; b[43] = z.delay; b[44] = (uint8_t) z.pan; b[45] = z.type; b[46] = z.rt; b[47] = z.flags; a += 48; }
    }
    const uint32_t end = zero + (uint32_t) (d.size() - 0x74a); p32 (d, 0x6c + 400, end); for (size_t i = 100; i-- > presets.size();) p32 (d, 0x6c + i * 4, end); d.push_back (0); const size_t base = d.size();
    for (size_t i = 0; i < 99; ++i)
    {
        if (i >= samples.size() || samples[i].l.empty()) continue; const auto& s = samples[i]; const size_t at = d.size(); p32 (d, 0x204 + i * 4, 0x400000 + (uint32_t) (at - base)); const uint32_t n = (uint32_t) s.l.size(), last = 92 + n * 2 + 2; d.resize (at + 92 + 4 + n * 2, 0); name16 (d, at, s.name); p32 (d, at + 20, 92); p32 (d, at + 24, 92); p32 (d, at + 28, last); p32 (d, at + 32, last); const uint32_t ls = 96 + (uint32_t) (s.loop ? s.loopStart : 0) * 2, le = s.loop ? 96 + (uint32_t) s.loopEnd * 2 : last - 4; p32 (d, at + 36, ls); p32 (d, at + 40, ls); p32 (d, at + 44, le); p32 (d, at + 48, le); p32 (d, at + 52, (uint32_t) s.rate); p16 (d, at + 58, 0xff38u | (s.loop ? 1u : 0u)); for (size_t k = 0; k < n; ++k) p16 (d, at + 96 + k * 2, (uint16_t) s.l[k]);
    }
    const uint32_t bytes = (uint32_t) (d.size() - base), seq = (uint32_t) q.bytes.size(); const auto up = [] (uint32_t x) { return (x + 511) / 512; }; p32 (d, 0x30, (uint32_t) base - 0x4c); p32 (d, 0x34, bytes); p32 (d, 0x38, seq); p32 (d, 0x3c, up ((uint32_t) base)); p32 (d, 0x40, up (bytes)); p32 (d, 0x44, up (seq)); p32 (d, 0x48, up ((uint32_t) base) + up (bytes) + up (seq)); p32 (d, 0x390, 0x400000 + bytes); p32 (d, 0x394, 0xbfd800 - seq);
    for (size_t i = 0; i < 100; ++i) { p32 (d, 0x398 + i * 4, q.segment[i]); p32 (d, 0x528 + i * 4, q.song[i]); } p32 (d, 0x6b8, q.pages); static constexpr uint8_t tail[42] = { 0, 0, 0xff, 0xff, 0, 0, 0, 0xfe, 0xff, 0xff, 0x28, 0, 2, 0, 5, 0, 0x55, 0x6e, 0, 0, 0, 0x80, 0xff, 0xff, 0, 0, 0, 0xfe, 0xff, 0xff, 0x28, 0, 2, 0, 5, 0, 0x55, 0x6e, 0, 0, 0, 0x80 }; std::copy (tail, tail + 42, d.begin() + 0x6e0); d.insert (d.end(), q.bytes.begin(), q.bytes.end()); return d;
}
// disco EMU3 con un solo banco (la misma geometria que deja FORMAT DISK en uno de 64 MB; se devuelve solo la parte escrita)
std::vector<uint8_t> emu3Disk (const std::vector<uint8_t>& bank, const std::string& name, int number)
{
    constexpr uint32_t cluster = 65536, total = 1021, first = 86; const uint32_t count = (uint32_t) ((bank.size() + cluster - 1) / cluster); std::vector<uint8_t> d ((size_t) first * 512 + (size_t) (count + 1) * cluster, 0); std::memcpy (&d[0], "EMU3", 4); p32 (d, 4, 0x1ff00); p32 (d, 8, 6); p32 (d, 12, 1); p32 (d, 16, 7); p32 (d, 20, 79); p32 (d, 24, 2); p32 (d, 28, 4); p32 (d, 32, first); p32 (d, 36, total); d[40] = d[41] = 1; d[42] = d[43] = 0xff; d[44] = 1; d[50] = 2; d[51] = 13;
    uint32_t sum = 0; for (size_t i = 0; i < 510; i += 2) sum += (uint32_t) (d[i] | d[i + 1] << 8); p16 (d, 510, sum); d[512] = 8; for (size_t i = 516; i < 1024; ++i) d[i] = 0x80; const size_t list = 2 * 512; p16 (d, list, 0x8000); p16 (d, list + 2, 0x7fff); for (uint32_t i = 0; i < count; ++i) p16 (d, list + (i + 2) * 2, i + 1 < count ? i + 3 : 0x7fff); p16 (d, list + 1022 * 2, 0x8000); p16 (d, list + 1023 * 2, 0x8000);
    size_t r = 6 * 512; name16 (d, r, "Riddims XStudio"); d[r + 17] = 0x40; p16 (d, r + 18, 7); for (size_t k = 1; k < 7; ++k) p16 (d, r + 18 + k * 2, 0xffff); r = 7 * 512; name16 (d, r, "E3 Main Code"); d[r + 17] = 109; d[r + 18] = 1; d[r + 20] = 1; d[r + 22] = 128; d[r + 25] = 2; d[r + 26] = 128;
    r += 32; name16 (d, r, name); d[r + 17] = (uint8_t) number; p16 (d, r + 18, 2); p16 (d, r + 20, count); const uint32_t rest = (uint32_t) (bank.size() - (size_t) (count - 1) * cluster), blocks = (rest + 511) / 512; p16 (d, r + 22, blocks); p16 (d, r + 24, rest % 512); d[r + 26] = 0x81; std::copy (bank.begin(), bank.end(), d.begin() + first * 512 + cluster); return d;
}
std::vector<uint8_t> emu3Riddim (const Score& s, const Kit& k)
{
    // cada canal, tan fuerte como en el riddim: nivel de pista (lineal); dentro del canal, en la muestra
    std::array<float, kChannels> gain {}; float top = 0.0001f; for (int c = 0; c < kChannels; ++c) { for (const auto& x : k.v[(size_t) c]) gain[(size_t) c] = std::max (gain[(size_t) c], x.gain); gain[(size_t) c] *= s.gain[(size_t) c]; if (range (s, c).second >= 0) top = std::max (top, gain[(size_t) c]); }
    std::vector<emu::Preset> presets; std::vector<emu::Sample> samples; std::array<int, 16> preset; preset.fill (-1); std::array<uint8_t, 16> level; level.fill (127); std::array<int, kChannels> track; track.fill (-1); int next = 0;
    for (int c = 0; c < kChannels; ++c)
    {
        const auto& v = k.v[(size_t) c]; if (v.empty() || range (s, c).second < 0) continue; emu::Preset p; static const char* const names[kChannels] = { "Bombo", "Caja", "Palmas", "Hat", "Hat Abierto", "Percusion", "Redobles", "Grito", "Bajo", "Skank", "Skank 2", "Organo", "Metales", "Lead", "Color", "Cuerdas" }; p.name = names[c]; p.bend = 2; p.map.fill (0xff);
        for (const auto& x : v)
        {
            if (samples.size() >= 98) break; samples.push_back (x.s); { float m = 0.0001f; for (const auto& y : v) m = std::max (m, y.gain); if (x.gain < m * 0.98f) for (auto& q : samples.back().l) q = (int16_t) ((float) q * x.gain / m); } emu::Zone z; z.sample = (int) samples.size(); z.root = std::clamp (x.root, 21, 108); z.vca = { 0, 0, 0, 127, (uint8_t) (x.fixed ? 60 : c == Bass ? 10 : c == Strings ? 34 : 16) }; z.velLevel = 82; z.level = 127; z.track = 0x40; z.pan = 0x40; z.flags = 1; if (x.fixed && c != Shout) z.flags = 1; const uint8_t n = (uint8_t) p.zones.size(); p.zones.push_back (z); p.pairs.push_back ({ 0, 0, n, 255 }); for (int m = std::max (x.lo, 21); m <= std::min (x.hi, 108); ++m) p.map[(size_t) (m - 21)] = n;
        }
        level[(size_t) next] = (uint8_t) std::clamp ((int) std::lround (127 * gain[(size_t) c] / top), 6, 127); preset[(size_t) next] = (int) presets.size(); track[(size_t) c] = next++; presets.push_back (std::move (p));
    }
    return emu3Bank (s.name, presets, samples, emu3Song (s, preset, level, track), 1);
}
//============================================================================== Emulator II
std::vector<uint8_t> emu2Riddim (const std::vector<uint8_t>& system, const Score& s, const Kit& k, std::vector<std::string>& names)
{
    // ocho pistas: bateria, bajo, skank, organo, metales, lead o color, voz de apoyo y cuerdas
    static constexpr int group[kChannels] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 2, 3, 4, 5, 6, 7 }; static const char* const title[8] = { "Bateria", "Bajo", "Skank", "Organo", "Metales", "Lead", "Color", "Cuerdas" };
    float top = 0.0001f; for (int c = 0; c < kChannels; ++c) if (range (s, c).second >= 0) for (const auto& x : k.v[(size_t) c]) top = std::max (top, x.gain * s.gain[(size_t) c]); top *= 2.2f;      // ocho canales en una sola salida: que no sature
    emu::Bank b; b.samples.emplace_back(); e2::Bank2 which; which.name = s.name; std::array<int, 8> track; track.fill (-1); std::array<int, 8> preset {}; std::array<std::map<int, int>, kChannels> drumKey; int t = 0, nextKey = 36; names.clear();
    for (int g = 0; g < 8; ++g)
    {
        emu::Preset p; p.name = title[g]; p.map.fill (0xff); const auto add = [&] (const Voice& x, int root, int lo, int hi, float gain, int c) { if (b.samples.size() >= 70) return; b.samples.push_back (x.s); emu::Zone z; z.sample = (int) b.samples.size() - 1; z.root = root; z.cutoff = 255; z.track = 0; z.pan = 0; z.level = (int8_t) std::clamp ((int) std::lround (127 * std::sqrt (gain / top)), 8, 127); z.velLevel = 82; z.vca = { 0, 0, 0, 127, (uint8_t) (x.fixed ? 40 : c == Strings ? 34 : 12) }; const uint8_t n = (uint8_t) p.zones.size(); p.zones.push_back (z); p.pairs.push_back ({ 0, 0, n, 255 }); for (int m = std::max (lo, 36); m <= std::min (hi, 96); ++m) p.map[(size_t) (m - 21)] = n; };
        for (int c = 0; c < kChannels; ++c) { if (group[c] != g || range (s, c).second < 0 || (c == Skank2 && range (s, Skank).second >= 0 && s.source[Skank] == s.source[Skank2])) continue; for (const auto& x : k.v[(size_t) c]) { const float gain = x.gain * s.gain[(size_t) c]; if (g == 0) { const int key = nextKey++; add (x, key, key, key, gain, c); for (int n = x.lo; n <= x.hi && n < 128; ++n) drumKey[(size_t) c][n] = key; } else { const int up = c == Bass ? 24 : 0; add (x, x.root + up, x.lo + up, x.hi + up, gain, c); } } }
        if (p.zones.empty()) continue; names.push_back (p.name); b.presets.push_back (std::move (p)); which.presets.push_back ((int) b.presets.size() - 1); track[(size_t) g] = t; preset[(size_t) t++] = (int) b.presets.size();
    }
    const auto part = [&] (const Part& p, e2::Sequence& q, int from) { for (int c = 0; c < kChannels; ++c) { const int g = group[c]; if (track[(size_t) g] < 0) continue; const int step = grid (s, p, c, 24); int last = -1, chord = 0; for (const auto& n : p.n[(size_t) c]) { int key = n.note + (c == Bass ? 24 : 0); if (g == 0) { const auto it = drumKey[(size_t) c].find (n.note); if (it == drumKey[(size_t) c].end()) continue; key = it->second; } const int at = place (s, n.tick, 24, step); chord = at == last ? chord + 1 : 1; last = at; if (g > 1 && chord > 3) continue; if (c == Skank2 && std::any_of (p.n[Skank].begin(), p.n[Skank].end(), [&n] (const Note& o) { return o.note == n.note && std::abs (o.tick - n.tick) < 12; })) continue; q.notes.push_back ({ from + at, std::max (1, (int) std::lround (n.len / 8.0)), key - 36, n.vel, track[(size_t) g] }); } } };
    std::vector<e2::Sequence> all; for (const auto& p : s.parts) { e2::Sequence q; q.name = p.name; q.bars = p.bars; q.bpm = s.bpm; q.preset = preset; part (p, q, 0); all.push_back (std::move (q)); }
    e2::Sequence song; song.name = "CANCION"; song.bars = 0; song.bpm = s.bpm; song.preset = preset; for (auto [i, times] : s.song) for (int r = 0; r < times && i >= 0 && i < (int) s.parts.size(); ++r) { part (s.parts[(size_t) i], song, song.bars * 96); song.bars += s.parts[(size_t) i].bars; } if (song.bars > 0) all.push_back (std::move (song)); return e2::makeDisk (system, b, which, all);
}
const char* channelName (int c) { static const char* const n[kChannels] = { "Bombo", "Caja", "Palmas", "Hat", "Hat abierto", "Percusion", "Redobles", "Grito", "Bajo", "Skank", "Skank", "Organo", "Metales", "Lead", "Color", "Cuerdas" }; return n[std::clamp (c, 0, kChannels - 1)]; }
Chopped chop (const Score& s, const Kit& k, int rate, int most, double seconds)
{
    struct Use { int channel = 0; std::vector<int> keys; int count = 0, len = 0, index = -1; std::vector<int> late; }; std::vector<Use> uses; struct Raw { int tick, use, vel, len; }; std::vector<std::vector<Raw>> raw (s.parts.size());
    const auto voiceOf = [&k] (int c, int note) -> const Voice* { const Voice* v = nullptr; for (const auto& x : k.v[(size_t) c]) if (note >= x.lo && note <= x.hi) v = &x; return v; };
    for (size_t p = 0; p < s.parts.size(); ++p) for (int c = 0; c < kChannels; ++c)
    {
        const auto& n = s.parts[p].n[(size_t) c]; const bool drum = c < Bass; if (c == Skank2 && ! s.parts[p].n[Skank].empty() && s.source[Skank] == s.source[Skank2]) continue;
        for (size_t i = 0; i < n.size();) { Use u; u.channel = c; size_t j = i; int vel = 0; for (; j < n.size() && n[j].tick - n[i].tick < (drum ? 1 : 14); ++j) { if (voiceOf (c, n[j].note) != nullptr && std::find (u.keys.begin(), u.keys.end(), drum && c < Perc ? 60 : n[j].note) == u.keys.end()) { u.keys.push_back (drum && c < Perc ? 60 : n[j].note); u.late.push_back (n[j].tick - n[i].tick); } vel = std::max (vel, n[j].vel); u.len = std::max (u.len, n[j].len); if (drum) { ++j; break; } } const size_t from = i; i = j; if (u.keys.empty()) continue;
            std::vector<int> a = u.keys; std::sort (a.begin(), a.end()); size_t at = 0; for (; at < uses.size(); ++at) { auto b = uses[at].keys; std::sort (b.begin(), b.end()); if (uses[at].channel == c && a == b) break; } if (at == uses.size()) uses.push_back (u); ++uses[at].count; uses[at].len = std::max (uses[at].len, u.len); raw[p].push_back ({ n[from].tick, (int) at, vel, u.len }); }
    }
    // los que caben: la bateria, el bajo y los acordes mas usados
    std::vector<int> order ((size_t) uses.size()); for (size_t i = 0; i < order.size(); ++i) order[i] = (int) i; const auto rank = [&uses] (int i) { const auto& u = uses[(size_t) i]; return u.channel < Perc ? 0 : u.channel == Bass ? 1 : 2; }; std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return rank (a) != rank (b) ? rank (a) < rank (b) : uses[(size_t) a].count > uses[(size_t) b].count; }); if ((int) order.size() > most) order.resize ((size_t) most); std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { const auto &x = uses[(size_t) a], &y = uses[(size_t) b]; return x.channel != y.channel ? x.channel < y.channel : x.keys < y.keys; });
    Chopped o; double drums = 0, tones = 0; std::vector<double> length; for (int i : order) { const auto& u = uses[(size_t) i]; double t; if (u.channel < Bass) { const auto* v = voiceOf (u.channel, u.keys[0]); t = std::min (1.2, (double) v->s.l.size() / v->s.rate); drums += t; } else { t = std::min (3.0, u.len * 60.0 / s.bpm / kBeat + 0.06); tones += t; } length.push_back (t); }
    const double cutD = std::min (1.0, seconds * 0.55 / std::max (0.01, drums)), cutT = std::min (1.0, (seconds - drums * cutD) / std::max (0.01, tones)); for (size_t q = 0; q < order.size(); ++q)
    {
        auto& u = uses[(size_t) order[q]]; Chop c; c.channel = u.channel; c.key = u.keys[0]; c.drum = u.channel < Bass; const double t = std::max (0.06, length[q] * (c.drum ? cutD : cutT)); std::vector<double> mix ((size_t) (t * rate) + 8);
        for (size_t i = 0; i < u.keys.size(); ++i)
        {
            const auto* v = voiceOf (u.channel, u.keys[i]); emu::Sample a = v->s; const double semi = v->fixed ? 0 : u.keys[i] - v->root; const size_t need = (size_t) (t * a.rate * std::exp2 (semi / 12)) + 64; if (a.loop && a.loopEnd > a.loopStart + 8 && a.loopEnd < (int) a.l.size()) { a.l.resize ((size_t) a.loopEnd + 1); while (a.l.size() < need) a.l.push_back (a.l[a.l.size() - (size_t) (a.loopEnd - a.loopStart + 1)]); a.loop = false; }
            const auto f = fit (a, rate, t, 1, semi); const size_t late = (size_t) (u.late[i] * 60.0 / s.bpm / kBeat * rate); for (size_t n = 0; n < f.l.size() && n + late < mix.size(); ++n) mix[n + late] += f.l[n] * (double) v->gain;
        }
        double top = 1; for (double x : mix) top = std::max (top, std::abs (x)); c.gain = (float) (top / 31000 * s.gain[(size_t) u.channel]); c.s.rate = rate; c.s.l.resize (mix.size()); const size_t fade = std::min (mix.size() / 4, (size_t) (rate * 0.02)); for (size_t n = 0; n < mix.size(); ++n) c.s.l[n] = (int16_t) std::lround (mix[n] / top * 31000 * (n + fade >= mix.size() ? (double) (mix.size() - 1 - n) / (double) fade : 1));
        static const char* const tone[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; c.name = channelName (u.channel); if (! c.drum) c.name += std::string (" ") + tone[c.key % 12] + std::to_string (c.key / 12 - 1); else if (u.channel == Perc || u.channel == Rolls) c.name += " " + std::to_string (c.key); if (c.name.size() > 15) c.name.resize (15); c.s.name = c.name; u.index = (int) o.chops.size(); o.chops.push_back (std::move (c));
    }
    for (auto& u : uses) if (u.index < 0) { size_t best = 0; for (const auto& x : uses) if (x.index >= 0 && x.channel == u.channel && u.channel >= Bass) { size_t same = 0; for (int n : u.keys) for (int m : x.keys) same += (n - m) % 12 == 0 ? 1 : 0; if (same > best) { best = same; u.index = x.index; } } }
    o.parts.resize (s.parts.size()); for (size_t p = 0; p < raw.size(); ++p) for (const auto& r : raw[p]) if (const int i = uses[(size_t) r.use].index; i >= 0) o.parts[p].push_back ({ r.tick, i, r.vel, r.len }); return o;
}
std::vector<uint8_t> smf (const std::string& name, double bpm, int bars, const std::vector<SmfTrack>& tracks, int ppq)
{
    std::vector<uint8_t> o; const auto be = [] (std::vector<uint8_t>& v, uint32_t x, int n) { while (n-- > 0) v.push_back ((uint8_t) (x >> (n * 8))); }; struct E { int at, order; std::vector<uint8_t> d; };
    const auto chunk = [&] (std::vector<E> e) { std::stable_sort (e.begin(), e.end(), [] (const E& a, const E& b) { return a.at != b.at ? a.at < b.at : a.order < b.order; }); std::vector<uint8_t> t; int now = 0; const auto delta = [&] (int at) { uint32_t x = (uint32_t) (at - now); now = at; uint8_t b[5]; int n = 0; do { b[n++] = (uint8_t) (x & 127); x >>= 7; } while (x != 0); while (n-- > 0) t.push_back ((uint8_t) (b[n] | (n > 0 ? 128 : 0))); }; for (const auto& x : e) { delta (x.at); t.insert (t.end(), x.d.begin(), x.d.end()); } delta (std::max (now, bars * ppq * 4)); t.insert (t.end(), { 0xff, 0x2f, 0 }); o.insert (o.end(), { 'M', 'T', 'r', 'k' }); be (o, (uint32_t) t.size(), 4); o.insert (o.end(), t.begin(), t.end()); };
    const auto text = [] (int type, const std::string& s) { std::vector<uint8_t> d { 0xff, (uint8_t) type, (uint8_t) std::min<size_t> (s.size(), 100) }; d.insert (d.end(), s.begin(), s.begin() + (std::ptrdiff_t) std::min<size_t> (s.size(), 100)); return d; }; o.insert (o.end(), { 'M', 'T', 'h', 'd' }); be (o, 6, 4); be (o, 1, 2); be (o, (uint32_t) tracks.size() + 1, 2); be (o, (uint32_t) ppq, 2);
    const uint32_t us = (uint32_t) std::lround (60e6 / bpm); chunk ({ { 0, 0, text (3, name) }, { 0, 1, { 0xff, 0x51, 3, (uint8_t) (us >> 16), (uint8_t) (us >> 8), (uint8_t) us } }, { 0, 2, { 0xff, 0x58, 4, 4, 2, 24, 8 } } });
    for (const auto& t : tracks) { std::vector<E> e { { 0, 0, text (3, t.name) } }; const uint8_t c = (uint8_t) (t.channel & 15); if (t.msb >= 0) e.push_back ({ 0, 1, { (uint8_t) (0xb0 | c), 0, (uint8_t) t.msb } }); if (t.lsb >= 0) e.push_back ({ 0, 2, { (uint8_t) (0xb0 | c), 32, (uint8_t) t.lsb } }); e.push_back ({ 0, 3, { (uint8_t) (0xc0 | c), (uint8_t) t.program } }); e.push_back ({ 0, 4, { (uint8_t) (0xb0 | c), 7, (uint8_t) t.volume } }); e.push_back ({ 0, 5, { (uint8_t) (0xb0 | c), 10, (uint8_t) t.pan } });
        for (const auto& n : t.notes) { const int end = std::min (bars * ppq * 4, n.tick + std::max (1, n.len)); if (n.tick >= bars * ppq * 4) continue; e.push_back ({ n.tick, 10, { (uint8_t) (0x90 | c), (uint8_t) std::clamp (n.note, 0, 127), (uint8_t) std::clamp (n.vel, 1, 127) } }); e.push_back ({ end, 6, { (uint8_t) (0x80 | c), (uint8_t) std::clamp (n.note, 0, 127), 64 } }); } chunk (std::move (e)); }
    return o;
}
//============================================================================== M1
// el bit bajo de la velocidad es el noveno de la posicion en el compas
bool m1Write (std::vector<uint8_t>& ram, const std::vector<M1Song>& songs)
{
    constexpr size_t song = 0x4630, table = 0x4ab8, data = 0x50d0, most = 4400 * 4; if (ram.size() < 0x10000) return false; using Bytes = std::vector<uint8_t>; std::vector<uint32_t> at; std::map<Bytes, int> uses; std::vector<std::vector<Bytes>> bars (80);
    for (size_t n = 0; n < std::min<size_t> (10, songs.size()); ++n) for (size_t t = 0; t < 8; ++t)
    {
        if (songs[n].track[t].empty()) continue; auto v = songs[n].track[t]; std::stable_sort (v.begin(), v.end(), [] (const Note& a, const Note& b) { return a.tick < b.tick; }); size_t k = 0;
        for (int b = 0; b < std::min (250, songs[n].bars); ++b) { Bytes e; for (; k < v.size() && v[k].tick < (b + 1) * 192; ++k) { const int len = std::clamp (v[k].len, 1, 511); e.insert (e.end(), { (uint8_t) std::max (0, v[k].tick - b * 192), (uint8_t) (0x80 | (std::clamp (v[k].vel, 2, 127) & 0x7e)), (uint8_t) len, (uint8_t) (std::clamp (v[k].note, 0, 127) * 2 | (len >> 8)) }); } if (! e.empty()) ++uses[e]; bars[n * 8 + t].push_back (std::move (e)); }
    }
    // los compases repetidos, primero los que mas memoria ahorran
    std::vector<std::pair<int, const Bytes*>> best; for (const auto& [e, n] : uses) if (const int saved = (n - 1) * (int) e.size() - 8; saved > 0) best.push_back ({ saved, &e }); std::stable_sort (best.begin(), best.end(), [] (const auto& a, const auto& b) { return a.first > b.first; }); if (best.size() > 100) best.resize (100); std::map<Bytes, int> pattern; for (size_t i = 0; i < best.size(); ++i) pattern[*best[i].second] = (int) i;
    Bytes d; for (const auto& t : bars) { at.push_back ((uint32_t) d.size()); if (t.empty()) continue; for (size_t b = 0; b < t.size(); ++b) { const auto it = pattern.find (t[b]); d.insert (d.end(), { (uint8_t) b, 0x60, (uint8_t) (it == pattern.end() ? 0 : it->second), (uint8_t) (it == pattern.end() ? 0 : 0xc0) }); if (it == pattern.end()) d.insert (d.end(), t[b].begin(), t[b].end()); } d.insert (d.end(), { 0xc0, 0x70, 0, 0 }); }
    for (size_t i = 0; i < 101; ++i) { at.push_back ((uint32_t) d.size()); if (i < best.size()) { d.insert (d.end(), { 0, 0x60, 0, 0 }); d.insert (d.end(), best[i].second->begin(), best[i].second->end()); d.insert (d.end(), { 0xc0, 0x70, 0, 0 }); } } if (d.size() > most) return false;
    for (size_t i = 0; i < 181; ++i) p16 (ram, table + i * 2, at[i]); for (size_t i = 0; i < 8; ++i) p16 (ram, 0x4620 + i * 2, at[i + 1]); std::fill (ram.begin() + data, ram.begin() + data + most, (uint8_t) 0); std::copy (d.begin(), d.end(), ram.begin() + data); for (size_t i = 0; i < 100; ++i) { ram[0x49f0 + i * 2] = 4; ram[0x49f1 + i * 2] = 1; }
    for (size_t n = 0; n < 10; ++n) { const M1Song none; const auto& s = n < songs.size() ? songs[n] : none; uint8_t* p = &ram[song + n * 0x60]; for (size_t t = 0; t < 8; ++t) { p[t] = (uint8_t) t; p[8 + t] = 3; } p[0x10] = 4; p[0x11] = (uint8_t) std::clamp ((int) std::lround (s.bpm), 40, 208); p[0x12] = 0; p[0x13] = s.next < 0 ? 0x14 : (uint8_t) s.next; std::string name = n < songs.size() ? s.name : "New Song"; name.resize (10, ' '); std::memcpy (p + 0x14, name.data(), 10); std::copy (s.fx.begin(), s.fx.end(), p + 0x1f); for (size_t t = 0; t < 8; ++t) { p[0x38 + t * 5] = (uint8_t) s.program[t]; p[0x39 + t * 5] = (uint8_t) (n < songs.size() ? s.volume[t] : 99); p[0x3a + t * 5] = p[0x3b + t * 5] = 0; p[0x3c + t * 5] = (uint8_t) s.pan[t]; } } return true;
}
//============================================================================== MPC60
std::vector<uint8_t> mpc60All (const std::vector<Mpc60Seq>& seqs, const std::vector<std::pair<int, int>>& song)
{
    std::vector<uint8_t> d { 3, 1, 0, 0, 0, 0 }; const auto name = [&d] (const std::string& n) { for (size_t i = 0; i < 16; ++i) d.push_back (i < n.size() && n[i] >= 32 && n[i] < 127 ? (uint8_t) n[i] : (uint8_t) 32); }; const auto num = [&d] (uint32_t x, int bytes) { for (int i = 0; i < bytes; ++i) d.push_back ((uint8_t) (x >> (i * 8))); }; int id = 0;
    for (const auto& q : seqs)
    {
        std::vector<Hit> h = q.hits; std::stable_sort (h.begin(), h.end(), [] (const Hit& a, const Hit& b) { return a.at != b.at ? a.at < b.at : a.track < b.track; }); std::vector<uint8_t> e { 0xff }; int now = 0; const auto go = [&] (int to) { if (to > now) { const int n = to - now; e.push_back (0x88); e.push_back ((uint8_t) (n & 127)); e.push_back ((uint8_t) (n >> 7)); now = to; } }; size_t k = 0;
        for (int bar = 0; bar < q.bars; ++bar) { go (bar * 384); e.insert (e.end(), { 0xa8, (uint8_t) (bar + 1), (uint8_t) ((bar + 1) >> 8), 4, 4 }); for (; k < h.size() && h[k].at < (bar + 1) * 384; ++k) { go (h[k].at); const int n = std::clamp (h[k].len, 1, 16000); e.insert (e.end(), { 0x98, (uint8_t) (h[k].track + 1), (uint8_t) h[k].sound, (uint8_t) std::clamp (h[k].vel, 1, 127), (uint8_t) std::clamp (h[k].variation, 0, 127), (uint8_t) (n & 127), (uint8_t) (n >> 7) }); } } go (q.bars * 384);
        d.push_back ((uint8_t) ++id); num ((uint32_t) e.size(), 3); num (1, 3); name (q.name); d.push_back (3); d.push_back (1); d.push_back (0); num ((uint32_t) q.bars, 2); num ((uint32_t) q.bars * 384, 4); num ((uint32_t) std::lround (q.bpm * 10), 2); num (0, 5); d.insert (d.end(), q.level.begin(), q.level.end()); d.insert (d.end(), q.pan.begin(), q.pan.end()); for (int i = 0; i < 32; ++i) d.push_back (0x66); for (int i = 0; i < 32; ++i) { d.push_back (0); d.push_back (32); }
        d.push_back ((uint8_t) q.tracks.size()); d.push_back (1); d.push_back ((uint8_t) (q.tracks.size() + 2)); for (size_t t = 0; t < q.tracks.size(); ++t) { d.push_back ((uint8_t) (t + 1)); d.push_back ((uint8_t) (t + 1)); d.push_back (6); d.push_back (0); d.push_back (0x80); name (q.tracks[t]); } d.push_back (0xff); d.insert (d.end(), 46, 0); d.push_back (0x10); d.insert (d.end(), e.begin(), e.end());
    }
    d.push_back (0xff);
    const uint32_t n = (uint32_t) d.size() - 6; for (size_t i = 0; i < 4; ++i) d[2 + i] = (uint8_t) (n >> (i * 8)); if (! song.empty()) { d.push_back ((uint8_t) song.size()); d.insert (d.end(), { 1, 0, 1 }); for (auto [a, b] : song) { d.push_back ((uint8_t) (a + 1)); d.push_back ((uint8_t) b); } } d.push_back (0); return d;
}
std::vector<uint8_t> mpc3000All (const std::vector<Mpc60Seq>& seqs, const std::vector<std::pair<int, int>>& song, const std::array<int, 64>& level)
{
    std::vector<uint8_t> d { 4, 3, 0, 0, 0, 0 }; const auto name = [&d] (const std::string& n) { for (size_t i = 0; i < 16; ++i) d.push_back (i < n.size() && n[i] >= 32 && n[i] < 127 ? (uint8_t) n[i] : (uint8_t) 32); }; const auto num = [&d] (uint32_t x, int bytes) { for (int i = 0; i < bytes; ++i) d.push_back ((uint8_t) (x >> (i * 8))); }; int id = 0;
    for (const auto& q : seqs)
    {
        auto h = q.hits; std::stable_sort (h.begin(), h.end(), [] (const Hit& a, const Hit& b) { return a.at != b.at ? a.at < b.at : a.track < b.track; }); std::vector<uint8_t> e { 0xff }; int now = 0; const auto go = [&] (int to) { if (to > now) { const int n = to - now; e.insert (e.end(), { 0x88, (uint8_t) (n & 127), (uint8_t) (n >> 7) }); now = to; } }; size_t k = 0;
        for (int bar = 0; bar < q.bars; ++bar) { go (bar * 384); e.insert (e.end(), { 0xa8, (uint8_t) (bar + 1), (uint8_t) ((bar + 1) >> 8), 4, 4 }); for (; k < h.size() && h[k].at < (bar + 1) * 384; ++k) { go (h[k].at); const int n = std::clamp (h[k].len, 1, 16000); e.insert (e.end(), { 0x98, (uint8_t) (h[k].track + 1), (uint8_t) h[k].sound, (uint8_t) std::clamp (h[k].vel, 1, 127), 0x40, (uint8_t) (n & 127), (uint8_t) (n >> 7) }); } } go (q.bars * 384);
        d.push_back ((uint8_t) ++id); num ((uint32_t) e.size(), 4); num (1, 4); name (q.name); d.insert (d.end(), { 0, 9, 1, 0 }); num ((uint32_t) q.bars, 2); num ((uint32_t) q.bars * 384, 4); num ((uint32_t) std::lround (q.bpm * 10), 2); num (0, 5); d.pop_back(); d.push_back (0); for (int i = 0; i < 64; ++i) d.insert (d.end(), { (uint8_t) std::clamp (level[(size_t) i], 0, 100), 0x32, 0, 9 });
        static constexpr uint8_t fx[14] { 0, 0, 0x32, 0, 0, 0x32, 0x32, 0x32, 0x64, 0, 0xc8, 0, 0x2c, 1 }; d.insert (d.end(), fx, fx + 14); d.insert (d.end(), 22, 0);
        d.push_back ((uint8_t) q.tracks.size()); d.push_back (1); d.push_back ((uint8_t) (q.tracks.size() + 2)); for (size_t t = 0; t < q.tracks.size(); ++t) { d.push_back ((uint8_t) (t + 1)); d.push_back ((uint8_t) (t + 1)); d.insert (d.end(), { 6, 0xff, 0xff }); name (q.tracks[t]); d.insert (d.end(), { 0x64, 0, 0 }); }
        d.push_back (0xff); d.insert (d.end(), 23, 0); d.push_back (0xff); d.insert (d.end(), 28, 0); d.push_back (0x10); d.insert (d.end(), e.begin(), e.end());
    }
    d.push_back (0xff); const uint32_t n = (uint32_t) d.size() - 6; for (size_t i = 0; i < 4; ++i) d[2 + i] = (uint8_t) (n >> (i * 8)); if (! song.empty()) { d.push_back ((uint8_t) song.size()); d.insert (d.end(), { 1, 0, 1 }); name ("RIDDIM"); num (0, 5); for (auto [a, b] : song) { d.push_back ((uint8_t) (a + 1)); d.push_back ((uint8_t) b); } } d.push_back (0); return d;
}
}
