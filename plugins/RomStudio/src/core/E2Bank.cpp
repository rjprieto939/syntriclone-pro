#include "E2Bank.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
namespace e2
{
using emu::Bank; using emu::Preset; using emu::Zone;
static constexpr uint32_t kTop = 0x7c000; static constexpr int kVoices = 80;
static uint8_t toMu (int16_t s) { const float a = std::min (1.0f, std::abs ((float) s) / 32767); const int m = std::min (127, (int) std::lround (std::log1p (255 * a) / std::log (256.0f) * 127)); return (uint8_t) (s < 0 ? m : 0x80 | m); }
struct Use { int zone = 0, lo = 0, hi = 0; bool sec = false; };      // teclas 0-60 (la 0 es la nota 36)
static std::vector<Use> uses (const Preset& p, const Bank& b)
{
    std::vector<Use> r; for (int side = 0; side < 2; ++side) { int cur = -1, from = 0; for (int k = 0; k <= 61; ++k) { int z = -1; if (k < 61) { const int m = p.map[(size_t) (k + 36 - 21)]; if (m < (int) p.pairs.size()) { const auto& q = p.pairs[(size_t) m]; const int i = side == 0 ? q.pri : q.sec; if (i < (int) p.zones.size()) { const int s = p.zones[(size_t) i].sample; if (s > 0 && s < (int) b.samples.size() && b.samples[(size_t) s].l.size() > 16) z = i; } } } if (z != cur) { if (cur >= 0) r.push_back ({ cur, from, k - 1, side == 1 }); cur = z; from = k; } } } return r;
}
static size_t cost (const Preset& p, const Bank& b, std::set<int>& have) { size_t n = 0; for (const auto& u : uses (p, b)) { const int s = p.zones[(size_t) u.zone].sample; if (have.insert (s).second) n += b.samples[(size_t) s].l.size() + 16; } return n; }
std::vector<Bank2> plan (const Bank& b)
{
    std::vector<Bank2> out; std::set<int> have; size_t used = 0, voices = 0; Bank2 cur; const size_t room = kTop - 0x9b00;
    const auto close = [&] { if (! cur.presets.empty()) { cur.name = b.presets[(size_t) cur.presets[0]].name; out.push_back (cur); } cur = {}; have.clear(); used = voices = 0; };
    for (size_t i = 0; i < b.presets.size(); ++i) { const auto& p = b.presets[i]; const auto u = uses (p, b); if (u.empty()) continue; auto t = have; const size_t c = cost (p, b, t) + u.size() * 0x100 + 0x200; if (! cur.presets.empty() && (used + c > room || voices + u.size() > (size_t) kVoices || cur.presets.size() >= 60)) { close(); t = {}; const size_t c2 = cost (p, b, t) + u.size() * 0x100 + 0x200; cur.presets.push_back ((int) i); have = t; used = c2; voices = u.size(); continue; } cur.presets.push_back ((int) i); have = t; used += c; voices += u.size(); }
    close(); return out;
}
static void put24 (uint8_t* p, uint32_t v) { p[0] = (uint8_t) v; p[1] = (uint8_t) (v >> 8); p[2] = (uint8_t) (v >> 16); }
// periodo (10 ms) y paso para recorrer 'span' unidades en 'sec' segundos
static void pace (float sec, float span, uint8_t& period, uint8_t& step) { const float t = std::max (1.0f, sec * 100); if (span <= 0.5f) { period = 255; step = 0; return; } float best = 1e9f; period = 1; step = 255; for (int n = 1; n < 100; ++n) { const float s = span * (float) n / t; const int d = std::clamp ((int) std::lround (s), 1, 127); const float e = std::abs (std::log ((span / (float) d * (float) n) / t)) + (float) n * 0.004f; if (e < best) { best = e; period = (uint8_t) n; step = (uint8_t) d; } } }
static float hz3 (float cutoff) { return 2494.0f * std::pow (2.0f, (cutoff * 39.75f - (float) 6268 / 1.0f + 0) / 1440.0f + 0.0f); }
static void voice (uint8_t* v, uint32_t self, const Preset& pre, const Zone& z, const emu::Sample& s, uint32_t at, uint32_t len, int orig)
{
    static const uint8_t base[] = { 0x01, 0x60, 0x00, 0x80, 0x00, 0xff, 0xa5, 0x00, 0x00, 0x04, 0x90, 0x00, 0x00, 0x1c, 0x00, 0x1c, 0x00, 0x1c, 0x00, 0x7f }; std::memset (v, 0, 0x100); std::memcpy (v + 0x1c, base, sizeof base); v[0x23] = (uint8_t) (self >> 8); v[0x27] = (uint8_t) (self >> 8);
    const bool loop = s.loop && (z.flags & 0x20) == 0 && s.loopEnd > s.loopStart; const uint32_t ls = loop ? (uint32_t) s.loopStart : len, ll = loop ? (uint32_t) (s.loopEnd - s.loopStart + 1) : 1, first = loop ? ls + ll : len; int o = 0; v[o++] = 4; const auto reg = [&] (int r, uint32_t x) { v[o++] = (uint8_t) r; put24 (v + o, x); o += 3; };
    reg (3, at - 1); reg (2, 0x400000 | ((0x100000 - first) & 0xfffff)); reg (1, at + ls - 1 + (loop ? 0u : 0u)); reg (0, 0x400000 | ((0x100000 - ll) & 0xfffff)); v[o++] = 1; reg (0, (loop ? 0x400000u : 0u) | ((0x100000 - ll) & 0xfffff));
    v[0x1a] = (uint8_t) z.tune; v[0x1f] = (uint8_t) std::clamp ((int) z.track * 2, 0, 255);
    // filtro: el codigo de la II son 24 pasos por octava desde ~21 kHz
    const float freq = 26.0f * std::pow (2848.0f, (float) z.cutoff / 255), code = 255 - 24 * std::log2 (21000.0f / std::max (30.0f, freq)) - 2 * (60 - 36 - 5) * (float) z.track / 64, env = (float) z.vcfAmount / 127 * 24 * 8; (void) hz3;
    for (int i = 0; i < 16; ++i) { const float vel = 1 - (float) i / 15; v[0x30 + i] = (uint8_t) std::clamp ((int) std::lround (code + (float) z.velCutoff / 127 * (vel - 0.5f) * 96), 0, 255); const float lev = std::max (0.03f, (float) z.level / 127) * std::clamp (1 - std::max (0.0f, (float) z.velLevel / 127) * (1 - vel), 0.05f, 1.0f); v[0x40 + i] = (uint8_t) std::clamp ((int) std::lround (255 + 20 * std::log10 (lev * lev) / 0.39f), 0, 255); v[0xf0 + i] = 0x0f; }
    const int q = std::clamp ((int) (z.q & 127) * 160 / 127, 0, 160); v[0x24] = 0; v[0x1e] = (uint8_t) q;
    const auto seg = [&] (int a, uint8_t period, int delta, int value, int limit, int next) { v[a] = period; v[a + 1] = period; v[a + 2] = (uint8_t) delta; v[a + 3] = (uint8_t) value; v[a + 4] = (uint8_t) limit; const uint32_t n = next < 0 ? 0x0ff3u : self + (uint32_t) next; v[a + 5] = (uint8_t) n; v[a + 6] = (uint8_t) (n >> 8); };
    uint8_t n = 255, d = 0; const int peak = std::clamp ((int) std::lround (std::abs (env)), 0, 250), sus = std::min ((int) z.vcf.s, 127) * peak / 127; v[0x25] = (uint8_t) peak; { uint8_t ap = 0, ad = 0; if (peak > 0 && z.vcf.a > 8) { pace (emu::longTime (z.vcf.a), (float) peak, ap, ad); } for (int i = 0; i < 16; ++i) { v[0x50 + i] = ap; v[0x60 + i] = ad; } }
    if (peak > sus) { pace (emu::longTime (z.vcf.d) * 0.5f + emu::shortTime (z.vcf.h), (float) (peak - sus), n, d); seg (0x90, n, -d, peak, sus, 0x97); } else seg (0x90, 255, 0, peak, 0, 0x97); seg (0x97, 255, 0, sus, 0xf3, -1); v[0x9b] = 0; if (sus > 0) { pace (emu::longTime (z.vcf.r) * 0.5f, (float) std::max (1, sus), n, d); seg (0x9e, n, -d, 0, 0, -1); } else seg (0x9e, 255, 0, 0, 0, -1);
    const int vs = std::clamp ((int) (255 + 20 * std::log10 (std::max (0.02f, (float) std::min ((int) z.vca.s, 127) / 127) * std::max (0.02f, (float) std::min ((int) z.vca.s, 127) / 127)) / 0.39f), 7, 255); { uint8_t ap = 0, ad = 0; if (z.vca.a > 8) pace (emu::longTime (z.vca.a) * 0.6f, 255, ap, ad); for (int i = 0; i < 16; ++i) { v[0x70 + i] = ap; v[0x80 + i] = ad; } }
    if (vs < 255) { pace (emu::longTime (z.vca.d) * 0.6f + emu::shortTime (z.vca.h), (float) (255 - vs), n, d); seg (0xa5, n, -d, 255, vs, 0xac); } else seg (0xa5, 255, 0, 255, 7, 0xac); seg (0xac, 255, 0, vs, 0, -1); pace (std::max (0.06f, emu::longTime (z.vca.r)) * 0.7f, 248, n, d); seg (0xb3, n, -d, 7, 0, -1);
    std::string name = s.name; name.resize (12, ' '); std::memcpy (v + 0xba, name.data(), 12); v[0xc6] = (uint8_t) (0x20 | (loop ? 4 : 0)); put24 (v + 0xc7, at); put24 (v + 0xca, len); put24 (v + 0xcd, at + ls); put24 (v + 0xd0, ll); put24 (v + 0xd3, at); put24 (v + 0xd6, len); (void) orig; (void) pre;
}
// los sucesos: tiempo desde el anterior, velocidad (0 = la mas fuerte) con la pista en el nibble alto, y tecla (bit 7 = pulsa); f0 00 = nada (para esperas largas y el final)
static std::vector<uint8_t> events (const Sequence& q)
{
    struct X { int at; bool on; int key, vel, track; }; std::vector<X> x; const int total = q.bars * 96; for (const auto& n : q.notes) { const int a = std::clamp (n.at, 0, total - 1), z = std::clamp (n.at + std::max (1, n.len), a + 1, total); x.push_back ({ a, true, n.key, n.vel, n.track }); x.push_back ({ z, false, n.key, 0, n.track }); }
    std::stable_sort (x.begin(), x.end(), [] (const X& a, const X& b) { return a.at != b.at ? a.at < b.at : ! a.on && b.on; }); std::vector<uint8_t> o; int now = 0; const auto wait = [&] (int to) { while (to - now > 254) { o.push_back (255); o.push_back (0xf0); o.push_back (0); now += 255; } o.push_back ((uint8_t) (to - now)); now = to; };
    for (const auto& e : x) { wait (e.at); o.push_back ((uint8_t) (e.track << 4 | (e.on ? std::clamp ((127 - e.vel) / 8, 0, 15) : 0))); o.push_back ((uint8_t) (std::clamp (e.key, 0, 60) | (e.on ? 0x80 : 0))); } wait (total); o.push_back (0xf0); o.push_back (0); return o;
}
std::vector<uint8_t> makeDisk (const std::vector<uint8_t>& system, const Bank& b, const Bank2& which, const std::vector<Sequence>& seqs)
{
    std::vector<uint8_t> tail; std::vector<size_t> heads; for (const auto& q : seqs) { const auto e = events (q); const size_t data = tail.size(); tail.insert (tail.end(), e.begin(), e.end()); heads.push_back (tail.size()); std::vector<uint8_t> h (42, 0); std::string n = q.name; n.resize (12, ' '); std::memcpy (h.data(), n.data(), 12); for (size_t i = 0; i < 8; ++i) h[12 + i] = (uint8_t) q.preset[i]; put24 (h.data() + 20, (uint32_t) data); h[23] = (uint8_t) e.size(); h[24] = (uint8_t) (e.size() >> 8); h[26] = 4; h[27] = 24; h[28] = (uint8_t) (q.bars >> 8); h[29] = (uint8_t) q.bars; h[30] = (uint8_t) std::clamp ((int) std::lround (q.bpm) - 40, 0, 255); tail.insert (tail.end(), h.begin(), h.end()); }
    const uint32_t kTop = seqs.empty() ? e2::kTop : 0x80000u - (uint32_t) tail.size();
    std::vector<uint8_t> d = system; d.resize (160 * 0xe00); std::vector<uint8_t> mem (0x80000); uint8_t* m = mem.data(); m[0x8800] = 1; std::fill (m + 0x882a, m + 0x88b2, 0xff); m[0x88b4] = 0x7a; m[0x88b5] = 0x01; std::memset (m + 0x897b, 32, 12); std::string bank = which.name; bank.resize (12, ' '); std::memcpy (m + 0x897b, bank.data(), 12); m[0x8987] = 0x16; m[0x8988] = 0x88;
    // preset actual vacio (la maquina lo rellena al elegir uno)
    static const uint8_t head[] = { 0x01, 0x04, 0, 0, 0, 0, 0x02, 0x03, 0x89 }; std::memset (m + 0x9600, 32, 12); for (int k = 0; k < 61; ++k) m[0x9686 + k] = m[0x973d + k] = (uint8_t) k, m[0x9831 + k] = 0x0f; m[0x9831] = 0x0f;
    std::memcpy (m + 0x98ab, head, 9); std::memcpy (m + 0x98b4, "NULL PRESET ", 12); m[0x98c1] = 0x0b; m[0x98cc] = 0x50; m[0x98cd] = 0x04;
    std::map<std::pair<int, int>, int> known; struct V { int preset, zone, sample; }; std::vector<V> voices; std::vector<std::vector<Use>> map; std::vector<std::vector<int>> ids;
    for (int p : which.presets) { map.push_back (uses (b.presets[(size_t) p], b)); ids.emplace_back(); for (const auto& u : map.back()) { const auto key = std::make_pair (p, u.zone); auto it = known.find (key); if (it == known.end()) { if (voices.size() >= 98) { ids.back().push_back (0); continue; } voices.push_back ({ p, u.zone, b.presets[(size_t) p].zones[(size_t) u.zone].sample }); it = known.emplace (key, (int) voices.size()).first; } ids.back().push_back (it->second); } }
    uint32_t at = 0x9b00 + (uint32_t) voices.size() * 0x100; m[0x98ce] = 0;
    for (size_t i = 0; i < voices.size(); ++i) m[0x98cf + i] = (uint8_t) (0x9b + i);
    for (size_t i = 0; i < which.presets.size(); ++i)
    {
        const auto& p = b.presets[(size_t) which.presets[i]]; const uint32_t start = at; m[0x9932 + i * 2] = (uint8_t) at; m[0x9933 + i * 2] = (uint8_t) (at >> 8); at += 2; std::memcpy (m + at, head, 9); at += 9; std::string name = p.name; name.resize (12, ' '); std::memcpy (m + at, name.data(), 12); at += 12; m[at] = 0; m[at + 1] = 0x0b; at += 2 + 10; m[at++] = 0x50; m[at++] = 0x04;
        struct Side { int voice = 0, key = 0; }; std::array<std::array<Side, 61>, 2> keys; for (int s = 0; s < 2; ++s) for (int k = 0; k < 61; ++k) keys[(size_t) s][(size_t) k] = { 0, k }; for (size_t j = 0; j < map[i].size(); ++j) { const auto& u = map[i][j]; const auto& z = p.zones[(size_t) u.zone]; for (int k = u.lo; k <= u.hi; ++k) { int t = k + 36 - z.root + 0x10; if (ids[i][j] == 0) continue; while (t > 0x1c) t -= 12; while (t < 4) t += 12; if ((z.flags & 2) != 0) t = 0x10; keys[u.sec ? 1 : 0][(size_t) k] = { ids[i][j], t }; } }
        std::array<Side, 2> last; int k = 0; while (k < 61) { int run = 1; bool change[2]; for (int s = 0; s < 2; ++s) { const auto& q = keys[(size_t) s]; change[s] = k == 0 || q[(size_t) k].voice != q[(size_t) (k - 1)].voice || q[(size_t) k].key != q[(size_t) (k - 1)].key + 1; } while (k + run < 61) { bool same = true; for (int s = 0; s < 2; ++s) { const auto& q = keys[(size_t) s]; same = same && q[(size_t) (k + run)].voice == q[(size_t) k].voice && q[(size_t) (k + run)].key == q[(size_t) k].key + run; } if (! same) break; ++run; }
            m[at++] = (uint8_t) (run | (change[0] ? 0x80 : 0) | (change[1] ? 0x40 : 0)); m[at++] = 0; if (change[0]) { const auto& q = keys[0][(size_t) k]; m[at++] = (uint8_t) q.voice; m[at++] = (uint8_t) q.key; m[at++] = q.voice ? 0x70 : 0; } if (change[1]) { const auto& q = keys[1][(size_t) k]; m[at++] = (uint8_t) q.voice; m[at++] = (uint8_t) q.key; m[at++] = q.voice ? 0x70 : 0; } k += run; }
        m[at++] = 0; m[at++] = 0x3d; m[at++] = 0; m[at++] = 0; m[start] = (uint8_t) (at - start); m[start + 1] = (uint8_t) ((at - start) >> 8);
    }
    m[0x9ac0] = (uint8_t) at; m[0x9ac1] = (uint8_t) (at >> 8); std::map<int, uint32_t> where; std::map<int, uint32_t> size;
    for (size_t i = 0; i < voices.size(); ++i) { const auto& s = b.samples[(size_t) voices[i].sample]; if (where.count (voices[i].sample) == 0) { const uint32_t room = kTop > at + 16 ? kTop - at - 16 : 0, n = std::min ((uint32_t) s.l.size(), room); where[voices[i].sample] = at; size[voices[i].sample] = n; for (uint32_t k = 0; k < n; ++k) m[at + k] = toMu (s.l[k]); at += n; m[at] = m[at + 1] = m[at + 2] = 0; at += 4; }
        auto t = emu::Sample {}; t.name = s.name; t.loop = s.loop && (uint32_t) s.loopEnd < size[voices[i].sample]; t.loopStart = s.loopStart; t.loopEnd = s.loopEnd; const auto& p = b.presets[(size_t) voices[i].preset]; const uint32_t self = 0x9b00 + (uint32_t) i * 0x100; voice (m + self, self, p, p.zones[(size_t) voices[i].zone], t, where[voices[i].sample], std::max (2u, size[voices[i].sample]), 0); }
    put24 (m + 0x9ac2, at); m[0x9ac7] = 0x08;
    if (! tail.empty()) { for (size_t i = 0; i < heads.size() && i < 99; ++i) { const uint32_t h = kTop + (uint32_t) heads[i], data = kTop + (uint32_t) (tail[heads[i] + 20] | tail[heads[i] + 21] << 8 | tail[heads[i] + 22] << 16); put24 (&tail[heads[i] + 20], data); m[0x99f8 + i * 2] = (uint8_t) h; m[0x99f9 + i * 2] = (uint8_t) (h >> 8); } std::copy (tail.begin(), tail.end(), m + kTop); put24 (m + 0x9ac5, kTop); }
    for (uint32_t a = 0x8800, t = 21; (a < at + 0xe00 || ! tail.empty()) && t < 160; a += 0xe00, ++t) for (uint32_t k = 0; k < 0xe00 && a + k < 0x80000; ++k) d[t * 0xe00 + k] = m[a + k]; return d;
}
}
