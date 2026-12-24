#include "core/FromRecord.h"
#include <algorithm>
#include <cmath>

namespace kingston
{
namespace
{
    constexpr double kTwoPi = 6.283185307179586;
    // energia de una banda cada hop muestras (pasabanda de cuarto orden)
    std::vector<float> band (const std::vector<float>& x, double rate, double lo, double hi, int hop)
    {
        std::vector<float> out (x.size() / (size_t) hop + 1, 0.0f); double z[4][2] {}; double c[4][5];
        for (int i = 0; i < 4; ++i)
        {
            const bool high = i < 2; const double w = kTwoPi * std::min (rate * 0.45, high ? lo : hi) / rate, q = i % 2 ? 1.307 : 0.541, a = std::sin (w) / (2 * q), k = std::cos (w), n = 1 + a;
            c[i][0] = (high ? (1 + k) / 2 : (1 - k) / 2) / n; c[i][1] = (high ? -(1 + k) : 1 - k) / n; c[i][2] = c[i][0]; c[i][3] = -2 * k / n; c[i][4] = (1 - a) / n;
        }
        double e = 0; for (size_t i = 0; i < x.size(); ++i) { double v = x[i]; for (int k = 0; k < 4; ++k) { const double y = c[k][0] * v + z[k][0]; z[k][0] = c[k][1] * v - c[k][3] * y + z[k][1]; z[k][1] = c[k][2] * v - c[k][4] * y; v = y; } e += v * v; if ((i + 1) % (size_t) hop == 0) { out[i / (size_t) hop] = (float) std::sqrt (e / hop); e = 0; } }
        return out;
    }
    float percentile (std::vector<float> v, double p) { if (v.empty()) return 0; const auto k = (size_t) ((double) (v.size() - 1) * p); std::nth_element (v.begin(), v.begin() + (long) k, v.end()); return v[k]; }
}
RecordRiddim riddimFromRecord (const RecordStems& s)
{
    RecordRiddim r; const double sr = s.rate; const int hop = 110; const double fr = sr / hop; const auto& d = s.drums; if (d.size() < (size_t) (sr * 25)) { r.error = "La pista de bateria es muy corta"; return r; }
    const double lows[5] = { 35, 170, 420, 1500, 7500 }, highs[5] = { 120, 420, 1100, 5000, 15500 }; std::vector<float> e[5]; for (int i = 0; i < 5; ++i) e[i] = band (d, sr, lows[i], highs[i], hop);
    // subida de energia de cada banda, y todas juntas
    const size_t n = e[0].size(); std::vector<float> on (n, 0.0f); for (auto& b : e) { const float p = percentile (b, 0.97) + 1e-9f; for (size_t i = 2; i < n; ++i) on[i] += std::max (0.0f, b[i] - b[i - 2]) / p; }
    float mean = 0; for (float v : on) mean += v; mean /= (float) n;
    auto comb = [&] (double bpm) { double t = 0; for (int k : { 1, 2, 4 }) { const double w = kTwoPi * bpm * k / 60 / fr; const double cs = std::cos (w), sn = std::sin (w); double c = 1, q = 0, a = 0, b = 0; for (size_t i = 0; i < n; ++i) { const double v = on[i] - mean; a += v * c; b += v * q; const double m = c * cs - q * sn; q = c * sn + q * cs; c = m; } t += std::sqrt (a * a + b * b); } return t; };
    double best = 0; for (double b = 70; b < 140; b += 0.1) if (const double v = comb (b); v > best) { best = v; r.bpm = b; } { const double c = r.bpm; for (double b = c - 0.1; b < c + 0.1; b += 0.005) if (const double v = comb (b); v > best) { best = v; r.bpm = b; } }
    const double st = 60 / r.bpm / 4, len = (double) d.size() / sr;
    auto at = [&] (const std::vector<float>& v, double sec) { const auto i = (long) (sec * fr); return i < 1 || i + 1 >= (long) v.size() ? 0.0f : std::max (v[(size_t) i], std::max (v[(size_t) i - 1], v[(size_t) i + 1])); };
    double phase = 0; best = -1; for (double p = 0; p < st; p += 0.0015) { double t = 0; for (double x = p; x < len; x += st) t += at (on, x); if (t > best) { best = t; phase = p; } }
    // fuerza de cada paso en cada banda: lo que sube desde justo antes
    const int steps = (int) ((len - phase) / st) - 2; std::vector<float> f[5];
    for (int b = 0; b < 5; ++b) { f[b].resize ((size_t) steps); for (int i = 0; i < steps; ++i) { const double t = phase + i * st; float hi = 0, before = 1e9f; for (int k = -2; k <= 12; ++k) hi = std::max (hi, at (e[b], t + k * hop / sr)); for (int k = -9; k <= -4; ++k) { const long q = (long) (t * fr) + k; if (q >= 0) before = std::min (before, e[b][(size_t) q]); } f[b][(size_t) i] = std::max (0.0f, hi - (before < 1e8f ? before : 0)); } const float p = percentile (f[b], 0.93) + 1e-9f; for (float& v : f[b]) v /= p; }
    // el 1: el bombo cae en las negras y la caja en el 2 y el 4
    int shift = 0; best = -1e9; for (int o = 0; o < 16; ++o) { double t = 0; int c = 0; for (int i = o; i + 16 <= steps; i += 16, ++c) t += f[0][(size_t) i] * 1.2 + f[0][(size_t) i + 8] + f[3][(size_t) i + 4] * 1.5 + f[3][(size_t) i + 12] * 1.5 - f[3][(size_t) i] - f[3][(size_t) i + 8]; t /= std::max (1, c); if (t > best + 1e-3) { best = t; shift = o; } }
    phase += shift * st; r.start = phase; const int bars = (steps - shift) / 16; if (bars < 10) { r.error = "No encuentro compases regulares en la bateria"; return r; }
    auto loud = [&] (const std::vector<float>& x, int bar) { const auto a = (size_t) ((phase + bar * 16 * st) * sr), b = std::min (x.size(), a + (size_t) (16 * st * sr)); double t = 0; for (size_t i = a; i < b; i += 4) t += x[i] * x[i]; return a >= b ? 0.0 : std::sqrt (t * 4 / (double) (b - a)); };
    std::vector<double> lb, lo, ld; for (int b = 0; b < bars; ++b) { lb.push_back (s.bass.empty() ? 1 : loud (s.bass, b)); lo.push_back (s.other.empty() ? 1 : loud (s.other, b)); ld.push_back (loud (d, b)); }
    auto top = [] (const std::vector<double>& v) { std::vector<double> q = v; std::sort (q.begin(), q.end()); return q[q.size() * 9 / 10] + 1e-9; }; const double tb = top (lb), to = top (lo), td = top (ld);
    // las dos partes de ocho compases con mas musica: bajo y bateria enteros, y los instrumentos lo mas presentes posible
    std::vector<std::pair<double, int>> rank; for (int b = 0; b + 8 <= bars; ++b) { double t = 0, low = 9; for (int k = 0; k < 8; ++k) { const auto q = (size_t) (b + k); t += std::min (1.0, lo[q] / to) + 0.7 * std::min (1.0, lb[q] / tb); low = std::min (low, std::min (lb[q] / tb, ld[q] / td)); } rank.push_back ({ t + 6 * std::min (0.5, low), b }); }
    std::sort (rank.rbegin(), rank.rend()); std::vector<int> chosen; for (auto& [v, b] : rank) { bool far = true; for (int c : chosen) far = far && std::abs (c - b) >= 8; if (far) chosen.push_back (b); if (chosen.size() == 2) break; }
    float pk = 1e-6f; int zones[4] {};
    for (int b0 : chosen)
    {
        RecordPart part; part.bar = b0; const int first = shift + b0 * 16; std::vector<int> hit;
        for (int i = 0; i < 128; ++i) { float m = 0; for (auto& q : f) m = std::max (m, q[(size_t) (first + i)]); if (i == 0 || m > 0.42f) hit.push_back (i); }
        for (size_t h = 0; h < hit.size(); ++h)
        {
            const int i = hit[h], next = h + 1 < hit.size() ? hit[h + 1] : 128; const auto q = (size_t) (first + i); RecordHit x; x.step = i;
            x.kind = f[3][q] > 0.62f && f[3][q] > f[1][q] * 0.7f ? 1 : f[0][q] > 0.55f ? 0 : f[1][q] > 0.5f || f[2][q] > 0.55f ? 2 : 3;
            const double t0 = phase + (b0 * 16 + i) * st - 0.006; const auto a = (size_t) std::max (0.0, t0 * sr), z = std::min (d.size(), (size_t) ((phase + (b0 * 16 + next) * st - 0.004) * sr)); if (z < a + 400) continue;
            Zone w; w.rate = (float) sr; w.data.assign (d.begin() + (long) a, d.begin() + (long) z); const size_t in = 60, out = std::min<size_t> (w.data.size() / 4, 180); for (size_t k = 0; k < in; ++k) w.data[k] *= (float) k / (float) in; for (size_t k = 0; k < out; ++k) w.data[w.data.size() - 1 - k] *= (float) k / (float) out;
            for (float v : w.data) pk = std::max (pk, std::abs (v)); x.zone = zones[x.kind]++; if (x.zone > 90) continue; w.root = w.key = (float) (24 + x.zone); r.drums[x.kind].zones.push_back (std::move (w)); part.hits.push_back (x);
        }
        for (auto [src, dst] : { std::pair (&s.bass, &r.bass), { &s.other, &r.other } })
        {
            const auto a = (size_t) ((phase + b0 * 16 * st) * sr), z = std::min (src->size(), a + (size_t) (128 * st * sr)); if (z < a + 1000) continue; Zone w; w.rate = (float) sr; w.root = w.key = (float) (60 + (int) r.parts.size()); w.data.assign (src->begin() + (long) a, src->begin() + (long) z);
            for (size_t k = 0; k < 220; ++k) { w.data[k] *= (float) k / 220.0f; w.data[w.data.size() - 1 - k] *= (float) k / 220.0f; } for (float v : w.data) pk = std::max (pk, std::abs (v)); dst->zones.push_back (std::move (w));
        }
        r.parts.push_back (std::move (part));
    }
    // el mismo factor para todo: la mezcla queda como en el disco
    r.drumPeak = pk; const float g = 0.9f / pk; for (auto* q : { &r.drums[0], &r.drums[1], &r.drums[2], &r.drums[3], &r.bass, &r.other }) { q->user = true; for (auto& w : q->zones) for (float& v : w.data) v *= g; }
    return r;
}
}
