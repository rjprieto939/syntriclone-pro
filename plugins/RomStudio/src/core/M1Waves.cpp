#include "M1Waves.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace rom90
{
namespace
{
constexpr size_t kData = 0xf75c0 - 0xe0000, kNames = 0xfdf3c - 0xe0000, kDrums = 0xfe508 - 0xe0000, kFirstDrum = kData + 0x5b9e, kLastDrum = kData + 0x5df8;
struct Zone { int entry, low, high, tune; }; struct Multi { std::string name; std::vector<Zone> zones; };
std::string text (const std::vector<uint8_t>& os, size_t a) { std::string s; for (size_t i = 0; i < 10; ++i) s += os[a + i] >= 32 && os[a + i] < 127 ? char (os[a + i]) : ' '; while (! s.empty() && s.back() == ' ') s.pop_back(); return s; }
std::vector<Multi> multis (const std::vector<uint8_t>& os)
{
    std::vector<Multi> v; if (os.size() != 0x20000 || text (os, kNames) != "Piano" || text (os, kDrums) != "Kick 1") return v;
    for (size_t i = 0; i < 100; ++i) { const size_t a = kNames + i * 14; Multi m; m.name = text (os, a); const size_t p = kData + (os[a - 4] | os[a - 3] << 8); int low = 0; for (size_t z = 0; z < os[a - 1]; ++z) { const auto* q = &os[p + z * 10]; m.zones.push_back ({ q[0] | q[1] << 8, low, q[2], q[4] | q[5] << 8 }); low = q[2] + 1; } v.push_back (std::move (m)); } return v;
}
uint32_t le (const uint8_t* p) { return uint32_t (p[0] | p[1] << 8 | p[2] << 16) | uint32_t (p[3]) << 24; }
// las 23 ondas de un ciclo: peso de cada armonico
float partial (int wave, int k)
{
    const float f = float (k); auto bump = [f] (float c, float w) { const float d = (f - c) / w; return std::exp (-d * d); }; auto one = [k] (std::initializer_list<std::pair<int, float>> l) { for (auto& p : l) if (p.first == k) return p.second; return 0.0f; };
    switch (wave)
    {
        case 0: return one ({ { 1, 1 }, { 2, 0.35f }, { 3, 0.12f }, { 14, 0.10f }, { 15, 0.05f } }); case 1: return one ({ { 1, 1 }, { 2, 0.5f }, { 4, 0.25f }, { 7, 0.18f }, { 10, 0.08f } }); case 2: return one ({ { 1, 1 }, { 3, 0.3f }, { 5, 0.12f }, { 11, 0.14f }, { 13, 0.06f } }); case 3: return 1 / (f * (1 + 0.12f * f)); case 4: return (0.35f / std::sqrt (f) + bump (7, 4)) * 0.6f;
        case 5: return one ({ { 1, 1 }, { 4, 0.45f }, { 10, 0.12f } }); case 6: return 1 / f * (0.5f + bump (3, 2)); case 7: return 1 / std::pow (f, 1.5f); case 8: return one ({ { 1, 0.6f }, { 3, 0.5f }, { 5, 0.4f }, { 8, 0.45f }, { 11, 0.3f }, { 14, 0.25f }, { 19, 0.2f } }); case 9: return one ({ { 1, 1 }, { 2, 0.8f }, { 3, 0.6f }, { 4, 0.4f }, { 6, 0.35f }, { 8, 0.4f } }); case 10: return one ({ { 1, 1 }, { 2, 0.7f }, { 4, 0.65f }, { 8, 0.5f }, { 12, 0.2f }, { 16, 0.3f }, { 24, 0.12f }, { 32, 0.12f } });
        case 11: return 0.5f / f + bump (3, 1.3f) * 0.6f + bump (9, 2) * 0.25f; case 12: return k & 1 ? 1 / f : 0; case 13: return 0.25f / f + 0.4f * bump (6, 2) + 0.3f * bump (15, 3); case 14: return 1 / f; case 15: return 0.2f / f + 0.5f * bump (10, 2) + (k == 1 ? 0.5f : 0.0f); case 16: return std::abs (std::sin (f * 0.7853982f)) / f * 1.4f; case 17: return std::abs (std::sin (f * 0.3141593f)) / f * 2;
        case 18: return one ({ { 1, 0.7f }, { 5, 0.5f }, { 9, 0.5f }, { 14, 0.4f }, { 20, 0.3f } }); case 19: return k & 1 ? 0.7f / std::sqrt (f) : 0.1f / f; case 20: return 0.4f / f + 0.35f * bump (17, 5) + 0.35f * bump (4, 1); case 21: return k & 1 ? 1 / (f * f) : 0; default: return k == 1 ? 1.0f : 0.0f;
    }
}
}
std::vector<std::string> m1Multisounds (const std::vector<uint8_t>& os) { std::vector<std::string> v; for (auto& m : multis (os)) v.push_back (m.name); return v; }
bool makeM1Waves (const std::vector<uint8_t>& os, const ProteusSource& source, std::vector<int16_t>& out, const std::function<bool()>& cancelled)
{
    const auto all = multis (os); if (all.empty()) return false; out.assign (1u << 21, 0);
    //--- DWGS: 23 ondas de 1020 muestras, cada una con 8 copias de 512 a 4 muestras por ciclo
    for (int w = 0; w < 23; ++w) { int at = w * 1020; for (int n = 512; n >= 4; n /= 2) { std::vector<float> x (size_t (n), 0.0f); for (int k = 1; k < n / 2 && k < 64; ++k) if (const float g = partial (w, k); g > 0.003f) for (int i = 0; i < n; ++i) x[size_t (i)] += g * std::sin (6.2831853f * float (k) * float (i) / float (n) + 0.4f * float (k * k % 7)); float m = 1e-6f; for (float v : x) m = std::max (m, std::abs (v)); for (int i = 0; i < n; ++i) out[size_t (at + i)] = int16_t (std::lround (x[size_t (i)] / m * 20000)); at += n; } }
    //--- quien usa cada muestra, y a que nota suena leida a su velocidad (31,25 kHz)
    struct Use { std::string name; float note = 60, key = 60; bool tone = true; }; std::map<int, Use> uses;
    for (auto& m : all) for (auto& z : m.zones)
    {
        const auto* e = &os[kData + size_t (z.entry)]; if (z.entry < 0x4ce8 || (! (le (e + 10) & 0x100000) && (le (e + 2) & 0xfffff) < 0x5ba6)) continue; const int coarse = z.tune >> 8; if (coarse >= 0xe0 && uses.count (z.entry)) continue; Use u; u.name = m.name; u.note = float (coarse) + 12 - float (int8_t (z.tune & 255)) / 96; if (coarse >= 0xe0) u.note = 72; u.key = float (std::clamp ((z.low + z.high) / 2, 30, 96)); if (z.low == 0) u.key = float (std::max (30, z.high - 8)); auto& o = uses[z.entry]; if (o.name.empty()) o = u;
    }
    for (size_t a = kFirstDrum, i = 0; a <= kLastDrum; a += 14, ++i) { Use u; u.name = text (os, kDrums + i * 11); u.tone = false; u.note = 0; uses[int (a - kData)] = u; }
    // algunas muestras son un trozo de otra (el golpe de un vibrafono, por ejemplo): manda la primera y las demas solo llenan lo que quede libre
    std::vector<bool> taken (out.size(), false); std::vector<std::pair<int, Use>> order (uses.begin(), uses.end()); std::stable_sort (order.begin(), order.end(), [&] (auto& a, auto& b) { return a.second.tone > b.second.tone; });
    for (auto& [entry, u] : order)
    {
        if (cancelled && cancelled()) return false; const auto* q = &os[kData + size_t (entry)]; const uint32_t bank = le (q + 10) & 0x100000, start = (le (q + 2) & 0xfffff) | bank, lp = le (q + 6), en = (le (q + 10) & 0xfffff) | bank; const bool loops = lp & 0x04000000; const uint32_t ls0 = (lp & 0xfffff) | bank, end = loops ? en : ls0; if (end <= start + 4) continue; { size_t busy = 0; for (uint32_t i = start; i <= end && i < out.size(); ++i) busy += taken[i]; if (busy * 10 > size_t (end - start) * 6) continue; }
        const size_t len = end - start + 6; std::vector<float> x (len, 0.0f); const long le1 = long (end) - long (start), ls = long (ls0) - long (start), L = le1 - ls + 1; float note = u.note;
        // el bucle de la original lleva ciclos enteros: con eso se afina fino
        if (u.tone && loops && ls >= 0 && L > 8) { const double f = 440 * std::exp2 ((double (note) - 69) / 12), c = std::round (double (L) * f / 31250); if (c >= 1 && c < 400) { const double n = 69 + 12 * std::log2 (c * 31250 / double (L) / 440); if (std::abs (n - note) < 0.6) note = float (n); } }
        if (! source ("M1/" + u.name, u.key, u.tone ? note + 3.8631f : 3.8631f, u.tone, x)) continue; x.resize (len);
        if (loops && ls > 0) { const long W = std::min ({ ls, L > 4000 ? L / 2 : L, 9000L }); auto y = x; for (long n = le1 - W + 1; n <= le1; ++n) if (n >= 0 && n < long (len)) { const float g = float (n - (le1 - W)) / float (W); y[size_t (n)] = (1 - g) * x[size_t (n)] + g * x[size_t (n - L)]; } x = std::move (y); for (long n = le1 + 1; n < long (len); ++n) x[size_t (n)] = x[size_t (n - L)]; }
        else { const size_t e = size_t (le1), f = std::min<size_t> (e / 4, 500); for (size_t s = 0; s < f; ++s) x[e - s] *= float (s) / float (f); for (size_t s = e + 1; s < len; ++s) x[s] = 0; }
        float m = 1e-6f; for (float s : x) m = std::max (m, std::abs (s)); for (size_t s = 0; s < len && start + s < out.size(); ++s) if (! taken[start + s]) { out[start + s] = int16_t (std::lround (x[s] / m * 24000)); if (s <= size_t (le1)) taken[start + s] = true; }
    }
    return true;
}
}
