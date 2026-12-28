#include "EmuBank.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <cstring>
namespace emu
{
static uint32_t u32 (const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }
static uint32_t u16 (const uint8_t* p) { return (uint32_t) (p[0] | p[1] << 8); }
static std::string text (const uint8_t* p) { std::string s; for (int i = 0; i < 16 && p[i] != 0; ++i) s += p[i] >= 32 && p[i] < 127 ? (char) p[i] : ' '; while (! s.empty() && s.back() == ' ') s.pop_back(); return s; }
bool Disk::open (Read r)
{
    read = std::move (r); list.clear(); uint8_t h[512]; if (! read (0, h, 512) || std::memcmp (h, "EMU3", 4) != 0) return false;
    const uint32_t rootBlock = u32 (h + 8), rootCount = u32 (h + 12), listBlock = u32 (h + 24), listCount = u32 (h + 28), total = u32 (h + 36); first = u32 (h + 32); cluster = (uint64_t) 512 << (h[0x28] >= 1 ? 8 : 0);
    if (rootCount == 0 || rootCount > 64 || listCount == 0 || listCount > 1024 || total == 0) return false;
    // cada grupo es una potencia de dos de 32 KB: la mayor que cabe en el disco
    { const uint64_t blocks = u32 (h + 4); uint64_t c = 64; while (c * 2 * total <= blocks + c && c < 65536) c *= 2; cluster = c * 512; }
    std::vector<uint8_t> chain ((size_t) listCount * 512), root ((size_t) rootCount * 512), dir (512); if (! read ((uint64_t) listBlock * 512, chain.data(), chain.size()) || ! read ((uint64_t) rootBlock * 512, root.data(), root.size())) return false;
    for (size_t f = 0; f + 32 <= root.size(); f += 32)
    {
        if (root[f] == 0 || root[f + 17] == 0) continue;
        for (int k = 0; k < 7; ++k)
        {
            const uint32_t block = u16 (&root[f + 18 + (size_t) k * 2]); if (block == 0xffff || block == 0) continue; if (! read ((uint64_t) block * 512, dir.data(), 512)) continue;
            for (size_t e = 0; e < 512; e += 32)
            {
                const uint8_t* p = &dir[e]; const uint32_t start = u16 (p + 18), count = u16 (p + 20), blocks = u16 (p + 22), rest = u16 (p + 24); if (p[0] < 32 || p[17] >= 100 || start == 0 || start > total || count == 0) continue;
                Entry n; n.name = text (p); n.number = p[17]; n.bytes = (uint64_t) (count - 1) * cluster + (blocks > 0 ? (uint64_t) (blocks - 1) * 512 + rest : 0); if (blocks > 0 && rest == 0) n.bytes += 512;
                for (uint32_t c = start; n.clusters.size() < count && c > 0 && c <= total;) { n.clusters.push_back (c); if ((size_t) c * 2 + 2 > chain.size()) break; c = u16 (&chain[(size_t) c * 2]); if (c >= 0x7fff) break; }
                while (n.clusters.size() < count) n.clusters.push_back (n.clusters.back() + 1);      // discos sin lista: van seguidos
                list.push_back (std::move (n));
            }
        }
    }
    return ! list.empty();
}
bool Disk::load (const Entry& e, std::vector<uint8_t>& out) const
{
    out.assign ((size_t) e.bytes, 0); size_t at = 0; for (uint32_t c : e.clusters) { const size_t n = std::min ((size_t) cluster, out.size() - at); if (n == 0) break; if (! read ((uint64_t) first * 512 + (uint64_t) (c - 1) * cluster, &out[at], n)) { out.resize (at); return at > 0x1000; } at += n; } return true;
}
static Env env (const uint8_t* p) { return { p[0], p[1], p[2], p[3], p[4] }; }
bool parse (const std::vector<uint8_t>& d, Bank& b)
{
    b = {}; if (d.size() < 0x2c00) return false; const bool x = std::memcmp (&d[0], "EMULATOR 3X", 11) == 0 || std::memcmp (&d[0], "EMU SI-32", 9) == 0; if (! x && std::memcmp (&d[0], "EMULATOR THREE", 14) != 0) return false; b.format = text (&d[0]); b.name = text (&d[16]);
    const size_t pTable = x ? 0x17ca : 0x6c, sTable = x ? 0x1bd2 : 0x204, base = x ? 0x2b72 : 0x74a; const int pMax = x ? 256 : 100, sMax = x ? 999 : 99; const uint32_t zero = x ? 0 : 0x1a6fe;
    for (int i = 0; i < pMax; ++i)
    {
        const uint32_t o = u32 (&d[pTable + (size_t) i * 4]), next = u32 (&d[pTable + (size_t) i * 4 + 4]); if (o == next || o < zero) continue; const size_t at = base + (o - zero); if (at + 142 > d.size()) continue; const uint8_t* p = &d[at]; Preset q; q.name = text (p);
        for (size_t k = 0; k < 12; ++k) q.controls[k] = (int8_t) p[16 + k]; q.bend = p[44]; q.priLow = p[45]; q.priHigh = p[46]; q.secLow = p[47]; q.secHigh = p[48]; q.link = (int) u16 (p + 49); const size_t pairs = p[53]; std::copy (p + 54, p + 142, q.map.begin());
        size_t a = at + 142; if (a + pairs * 4 > d.size()) continue; int top = -1; for (size_t k = 0; k < pairs; ++k, a += 4) { Preset::Pair r { d[a], d[a + 1], d[a + 2], d[a + 3] }; for (int z : { r.pri, r.sec }) if (z != 255) top = std::max (top, z); q.pairs.push_back (r); }
        for (int k = 0; k <= top && a + 48 <= d.size(); ++k, a += 48)
        {
            const uint8_t* z = &d[a]; const auto s = [z] (int n) { return (int8_t) z[n]; }; Zone o2; o2.root = z[0] + 21; o2.sample = (int) (x ? u16 (z + 1) & 0x3fff : z[1]); o2.vca = env (z + 4); o2.lfoRate = z[9]; o2.lfoDelay = z[10]; o2.lfoVar = z[11]; o2.cutoff = z[12]; o2.q = z[13]; o2.vcfAmount = s (14); o2.vcf = env (z + 15); o2.aux = env (z + 20); o2.auxAmount = s (25); o2.auxDest = s (26);
            o2.velAux = s (27); o2.velLevel = s (28); o2.velAttack = s (29); o2.velPitch = s (30); o2.velPan = s (31); o2.velCutoff = s (32); o2.velQ = s (33); o2.velVcfAttack = s (34); o2.velStart = s (35); o2.lfoPitch = s (36); o2.lfoVca = s (37); o2.lfoCutoff = s (38); o2.lfoPan = s (39); o2.level = s (40); o2.tune = s (41); o2.track = s (42); o2.delay = z[43]; o2.pan = s (44); o2.type = z[45]; o2.rt = z[46]; o2.flags = z[47]; q.zones.push_back (o2);
        }
        b.presets.push_back (std::move (q));
    }
    const uint32_t s0 = 0x400000; const size_t samplesAt = base + u32 (&d[pTable + (size_t) pMax * 4]) - zero + (x ? 0 : 1); b.samples.resize (1);
    for (int i = 0; i < sMax; ++i)
    {
        const uint32_t o = u32 (&d[sTable + (size_t) i * 4]); b.samples.emplace_back(); if (o < s0) continue; const size_t at = samplesAt + (o - s0); if (at + 92 > d.size()) continue; const uint8_t* p = &d[at]; Sample& s = b.samples.back(); s.name = text (p); const uint32_t sl = u32 (p + 20), sr = u32 (p + 24), el = u32 (p + 28), er = u32 (p + 32), opt = u16 (p + 58); s.rate = (int) u32 (p + 52); s.loop = (opt & 1) != 0; s.loopRelease = (opt & 8) != 0; const bool L = (opt & 0x20) != 0, R = (opt & 0x40) != 0;
        const auto take = [&] (uint32_t from, uint32_t to, std::vector<int16_t>& v) { if (to < from || at + from >= d.size()) return; const size_t n = std::min<size_t> ((to - from) / 2 + 1, (d.size() - at - from) / 2); v.resize (n); for (size_t k = 0; k < n; ++k) v[k] = (int16_t) u16 (&d[at + from + k * 2]); };
        const bool left = L || ! R; take (left ? sl : sr, left ? el : er, s.l); if (L && R) { take (sr, er, s.r); s.stereo = ! s.r.empty(); } const uint32_t ref = left ? sl : sr; s.loopStart = (int) (u32 (p + (left ? 36 : 40)) - ref) / 2; s.loopEnd = (int) (u32 (p + (left ? 44 : 48)) - ref) / 2; if (s.loopStart < 0 || s.loopEnd <= s.loopStart || s.loopEnd >= (int) s.l.size()) { s.loop = s.loop && s.loopStart >= 0 && s.loopStart < (int) s.l.size() - 8; s.loopEnd = (int) s.l.size() - 1; }
    }
    while (b.samples.size() > 1 && b.samples.back().l.empty()) b.samples.pop_back(); return ! b.presets.empty() || b.samples.size() > 1;
}
//--- tiempos de sus envolventes y paso al formato de la II
float cutoffHz (float v) { return 26.0f * std::pow (2848.0f, std::clamp (v, 0.0f, 1.0f)); }
float lfoHz (float v) { return 0.08f + 1.59f * (std::exp (0.0198f * std::clamp (v, 0.0f, 127.0f)) - 1); }
static float curve (float v, const float (*t)[2], int n) { v = std::clamp (v, 0.0f, 127.0f); if (v <= t[0][0]) return v * 0.0104f; for (int i = 1; i < n; ++i) if (v <= t[i][0]) { const float f = (v - t[i - 1][0]) / (t[i][0] - t[i - 1][0]); return t[i - 1][1] * std::pow (t[i][1] / t[i - 1][1], f); } return t[n - 1][1]; }
float longTime (float v) { static const float t[][2] = { { 24, 0.25f }, { 36, 0.52f }, { 50, 1.17f }, { 64, 2.6f }, { 80, 6.3f }, { 100, 19.7f }, { 115, 56 }, { 127, 164 } }; return curve (v, t, 8); }
float shortTime (float v) { static const float t[][2] = { { 26, 0.26f }, { 44, 0.69f }, { 63, 1.63f }, { 81, 3.44f }, { 99, 7.13f }, { 127, 21.7f } }; return curve (v, t, 6); }
Bank vintage (const Bank& b)
{
    Bank o; o.name = b.name; o.format = "EMULATOR II"; o.presets = b.presets; o.samples.reserve (b.samples.size()); constexpr double kII = 27777.0;
    for (const auto& s : b.samples)
    {
        Sample d; d.name = s.name; d.loop = s.loop; d.loopRelease = s.loopRelease; if (s.l.empty()) { o.samples.push_back (std::move (d)); continue; } const double r = s.rate > 27777 ? kII / s.rate : 1.0; d.rate = (int) std::lround (s.rate * r); const size_t n = (size_t) ((double) s.l.size() * r); d.l.resize (n);
        // paso bajo (seno cardinal con ventana) y despues 8 bits con ley mu, la del DAC 6072
        const int half = r < 1 ? 16 : 0; for (size_t i = 0; i < n; ++i)
        {
            float y; if (half == 0) y = s.stereo ? 0.5f * (float) (s.l[i] + s.r[std::min (i, s.r.size() - 1)]) : (float) s.l[i]; else { const double c = (double) i / r; const int p = (int) c; double a = 0, w = 0; for (int j = p - half + 1; j <= p + half; ++j) { const double t = ((double) j - c) * r * 0.94, h = 0.5 + 0.5 * std::cos (3.14159265 * ((double) j - c) / (half + 1)), q = std::abs (t) < 1e-6 ? 1.0 : std::sin (3.14159265 * t) / (3.14159265 * t); w += q * h; if (j < 0 || j >= (int) s.l.size()) continue; a += q * h * (s.stereo ? 0.5 * (s.l[(size_t) j] + s.r[std::min ((size_t) j, s.r.size() - 1)]) : (double) s.l[(size_t) j]); } y = (float) (a / w); }
            const float a = std::min (1.0f, std::abs (y) / 32767), m = std::round (std::log1p (255 * a) / std::log (256.0f) * 127) / 127, e = (std::pow (256.0f, m) - 1) / 255; d.l[i] = (int16_t) std::lround ((y < 0 ? -e : e) * 32767);
        }
        d.loopStart = (int) std::lround (s.loopStart * r); const double len = (s.loopEnd + 1 - s.loopStart) * r; const int whole = std::max (1, (int) std::lround (len)); d.loopEnd = std::min ((int) n - 1, d.loopStart + whole - 1); o.samples.push_back (std::move (d));
    }
    return o;
}
}
