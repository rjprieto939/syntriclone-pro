#include "core/Listen.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>

namespace kingston
{
namespace
{
constexpr double kPi = 3.14159265358979323846; using Cx = std::complex<float>;
void fft (std::vector<Cx>& a)
{
    const size_t n = a.size(); for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1) { const float t = (float) (-2 * kPi / (double) len); const Cx w (std::cos (t), std::sin (t)); for (size_t i = 0; i < n; i += len) { Cx k (1, 0); for (size_t j = 0; j < len / 2; ++j) { const Cx u = a[i + j], v = a[i + j + len / 2] * k; a[i + j] = u + v; a[i + j + len / 2] = u - v; k *= w; } } }
}
// potencia por bin de un trozo, con ventana
void power (const float* x, size_t have, size_t n, std::vector<float>& out) { std::vector<Cx> a (n); for (size_t i = 0; i < n && i < have; ++i) a[i] = x[i] * (0.5f - 0.5f * (float) std::cos (2 * kPi * (double) i / (double) n)); fft (a); out.resize (n / 2); for (size_t i = 0; i < n / 2; ++i) out[i] = std::norm (a[i]); }
double melHz (double m) { return 700 * (std::pow (10, m / 2595) - 1); } double hzMel (double h) { return 2595 * std::log10 (1 + h / 700); }
void bands24 (const std::vector<float>& p, double rate, float* out)
{
    const double lo = hzMel (35), hi = hzMel (15000), binHz = rate / 2 / (double) p.size();
    for (int b = 0; b < 24; ++b) { const double a = melHz (lo + (hi - lo) * b / 24), z = melHz (lo + (hi - lo) * (b + 1) / 24); const auto i0 = (size_t) std::max (1.0, a / binHz), i1 = std::max (i0 + 1, (size_t) (z / binHz)); double e = 0; for (size_t i = i0; i < i1 && i < p.size(); ++i) e += p[i]; out[b] = (float) e; }
}
Mono decimate (const Mono& x, double rate, double want, double& got)
{
    const int k = std::max (1, (int) std::floor (rate / want)); got = rate / k; if (k == 1) return x; const int half = 8 * k; std::vector<float> h ((size_t) half * 2 + 1); float s = 0; for (int i = -half; i <= half; ++i) { const double t = i * kPi / (k * 1.15); const float v = (float) ((i == 0 ? 1 : std::sin (t) / t) * (0.5 + 0.5 * std::cos (kPi * i / (half + 1)))); h[(size_t) (i + half)] = v; s += v; } for (auto& v : h) v /= s;
    Mono o (x.size() / (size_t) k); for (size_t i = 0; i < o.size(); ++i) { const long c = (long) i * k; double y = 0; for (int j = -half; j <= half; ++j) if (const long q = c + j; q >= 0 && q < (long) x.size()) y += h[(size_t) (j + half)] * x[(size_t) q]; o[i] = (float) y; } return o;
}
float at90 (std::vector<float> v, double p) { if (v.empty()) return 0; const auto k = (size_t) ((double) (v.size() - 1) * p); std::nth_element (v.begin(), v.begin() + (long) k, v.end()); return v[k]; }
}
//------------------------------------------------------------------------------ golpes
SongMap mapSong (const Mono& d, const Mono& bass, const Mono& other, const Mono& voice, double sr, double bpm, double start)
{
    SongMap m; m.bpm = bpm; const double st = 60 / bpm / 4; while (start - 16 * st > -0.02) start -= 16 * st; m.start = start; const size_t hop = (size_t) std::max (64.0, sr / 344), win = 1024; const size_t frames = d.size() > win ? (d.size() - win) / hop : 0; if (frames < 400) { m.error = "La bateria es muy corta"; return m; }
    // energia de cinco zonas, trama a trama
    const double lows[5] = { 35, 160, 450, 1800, 7000 }, highs[5] = { 110, 400, 1400, 5500, 15000 }; std::vector<float> e[5], p; for (auto& v : e) v.resize (frames); const double binHz = sr / (double) win;
    for (size_t f = 0; f < frames; ++f) { power (d.data() + f * hop, win, win, p); for (int b = 0; b < 5; ++b) { double t = 0; for (size_t i = (size_t) std::max (1.0, lows[b] / binHz); i <= (size_t) (highs[b] / binHz) && i < p.size(); ++i) t += p[i]; e[b][f] = (float) std::sqrt (t); } }
    std::vector<float> up[5]; float ref[5]; for (int b = 0; b < 5; ++b) { up[b].assign (frames, 0); for (size_t f = 3; f < frames; ++f) up[b][f] = std::max (0.0f, e[b][f] - std::min (e[b][f - 3], e[b][f - 2])); ref[b] = at90 (up[b], 0.985) + 1e-9f; }
    // un ataque: maximo local de la suma de subidas
    std::vector<float> on (frames, 0); for (size_t f = 0; f < frames; ++f) for (int b = 0; b < 5; ++b) on[f] += std::min (1.5f, up[b][f] / ref[b]);
    const double fr = sr / (double) hop, lag = ((double) win * 0.5) / sr; const int gap = (int) (fr * 0.045); long last = -1000; struct On { long f; double t; float r[5]; float late; }; std::vector<On> ons;
    for (long f = 4; f + 6 < (long) frames; ++f)
    {
        bool top = on[(size_t) f] > 0.3f; for (long k = std::max (0L, f - gap); top && k <= std::min ((long) frames - 1, f + gap); ++k) top = on[(size_t) k] < on[(size_t) f] || k == f || (on[(size_t) k] == on[(size_t) f] && k > f); if (! top || f - last < gap) continue; last = f;
        On q; q.f = f; q.t = (double) f / fr + lag - 0.008; for (int b = 0; b < 5; ++b) { float hi = 0, before = 1e9f; for (long k = f - 1; k <= f + 5; ++k) hi = std::max (hi, e[b][(size_t) k]); for (long k = std::max (0L, f - 6); k <= f - 3; ++k) before = std::min (before, e[b][(size_t) k]); q.r[b] = std::max (0.0f, hi - before); }
        float late = 0; const long a = f + (long) (fr * 0.09), z = std::min ((long) frames, a + (long) (fr * 0.05)); for (long k = a; k < z; ++k) late += e[4][(size_t) k] / (float) (z - a); float now = 1e-9f; for (long k = f; k < f + 6; ++k) now = std::max (now, e[4][(size_t) k]); q.late = late / now; ons.push_back (q);
    }
    // cada zona se mide contra sus propios golpes fuertes; un golpe es lo que mas sube
    for (int b = 0; b < 5; ++b) { std::vector<float> v; for (auto& q : ons) v.push_back (q.r[b]); const float k = at90 (v, 0.93) + 1e-9f; for (auto& q : ons) q.r[b] /= k; }
    for (auto& q : ons)
    {
        const auto& r = q.r; auto add = [&] (int kind, float level) { m.hits.push_back ({ q.t, kind, std::clamp (level, 0.15f, 1.0f) }); }; const float body = std::max (r[1], r[2]);
        const bool snare = r[3] > 0.4f && body > 0.3f, kick = r[0] > 0.45f && r[0] > (snare ? 0.75f : 0.55f) * r[1]; if (kick) add (HitKick, r[0]); if (snare) add (HitSnare, std::max (r[3], r[2])); if (! snare && ! kick && body > 0.45f && r[4] < 0.6f) add (HitTom, body);
        if (r[4] > 0.15f && ! (snare && r[4] < r[3] * 1.1f)) add (q.late > 0.4f ? HitOpen : HitHat, r[4]);
    }
    // el 1: donde cambian la armonia y el bajo, y donde arranca la bateria
    {
        std::vector<std::array<float, 12>> ch; std::vector<float> low; double r = 0; Mono mix = other; if (mix.size() < bass.size()) mix.resize (bass.size()); for (size_t i = 0; i < bass.size(); ++i) mix[i] += bass[i]; const auto y = mix.empty() ? Mono {} : decimate (mix, sr, 5512, r); const int steps = r > 0 ? (int) (((double) y.size() / r - m.start - 16 * st) / st) : 0; const size_t n = 2048; std::vector<float> q;
        for (int i = 0; i < steps + 16; ++i) { std::array<float, 12> c {}; float lo = 0; const double t = m.start + (i - 16) * st; if (r > 0 && t >= 0) { const auto a0 = (size_t) (t * r), len = (size_t) (st * 2 * r); if (a0 + len < y.size()) { power (y.data() + a0, std::min (len, n), n, q); double s = 1e-9; for (size_t k = (size_t) (55 * n / r); k < (size_t) (1500 * n / r); ++k) { const double w = std::sqrt (q[k]), nn = 69 + 12 * std::log2 ((double) k * r / (double) n / 440); c[(size_t) (((int) std::lround (nn)) % 12 + 12) % 12] += (float) w; s += w; if ((double) k * r / (double) n < 130) lo += (float) w; } for (float& v : c) v /= (float) s; } } ch.push_back (c); low.push_back (lo); }
        std::array<double, 16> score {}; auto rank = [&] (std::array<double, 16> v, double w) { double hi = -1e18, mean = 0; for (double x : v) { hi = std::max (hi, x); mean += x / 16; } for (size_t i = 0; i < 16; ++i) score[i] += w * (v[i] - mean) / (hi - mean + 1e-12); };
        std::array<double, 16> change {}, bas {}, hit {}; for (size_t i = 4; i + 4 < ch.size(); ++i) { double a = 0; for (size_t k = 0; k < 12; ++k) { const double p0 = ch[i - 2][k] + ch[i - 4][k], p1 = ch[i][k] + ch[i + 2][k]; a += (p1 - p0) * (p1 - p0); } change[i % 16] += a; bas[i % 16] += std::max (0.0f, low[i] - low[i - 1]); } double all = 1e-9; for (auto& h : m.hits) if (h.kind == HitKick) { const long i = std::lround ((h.time - m.start) / st) + 16; if (i >= 0) hit[(size_t) (i % 16)] += h.level; all += h.level; }
        // y la forma del ritmo: el compas gira hasta parecerse a uno conocido
        std::array<double, 16> kc {}, sn {}, form {}; for (auto& h : m.hits) if (h.kind == HitKick || h.kind == HitSnare) { const long i = std::lround ((h.time - m.start) / st) + 16; if (i >= 0) (h.kind == HitKick ? kc : sn)[(size_t) (i % 16)] += h.level; } auto unit = [] (std::array<double, 16>& v) { double t = 1e-9; for (double x : v) t += x * x; for (double& x : v) x /= std::sqrt (t); }; unit (kc); unit (sn);
        static const std::array<double, 16> kicks[6] = { { 1,0,0,.8,0,0,.8,0, 1,0,0,.8,0,0,.8 }, { 1,0,0,0,0,0,0,0, .7,0,.3 }, { 1,0,0,0,.5,0,0,0, .9,0,0,0,.5 }, { 1,0,0,.7,0,0,.7,0, .4,0,0,.3 }, { 1,0,0,0,0,0,.3,0, 1,0,0,0,0,0,.3 }, { 1,0,0,.6,0,0,0,0, .4,0,.6 } }, snares[6] = { { 0,0,0,0,0,0,.7,0, 0,0,0,0,.7,0,.7 }, { 0,0,0,0,1,0,0,0, 0,0,0,0,1 }, { 0,0,0,1,0,0,1,0, 0,0,0,1,0,0,1 }, { 0,0,0,0,0,0,.6,0, 0,0,0,0,1 }, { 0,0,0,.8,0,0,1,0, 0,0,0,.6,0,0,1 }, { 0,0,0,0,1,0,0,.3, 0,.3,0,0,1 } };
        for (int t = 0; t < 6; ++t) { auto a = kicks[t], b = snares[t]; unit (a); unit (b); for (size_t o = 0; o < 16; ++o) { double v = 0; for (size_t i = 0; i < 16; ++i) v += a[i] * kc[(i + o) % 16] + b[i] * sn[(i + o) % 16]; form[o] = std::max (form[o], v); } }
        if (! ch.empty()) { rank (change, 0.8); rank (bas, 0.4); } rank (hit, 0.4); rank (form, 1.2); if (! ons.empty()) { std::array<double, 16> first {}; const long i = std::lround ((ons[0].t - m.start) / st) + 16; if (i >= 0) first[(size_t) (i % 16)] = 1; rank (first, 0.5); }
        const int o = (int) (std::max_element (score.begin(), score.end()) - score.begin()); m.start += (o > 8 ? o - 16 : o) * st; while (m.start - 16 * st > -0.03) m.start -= 16 * st; while (m.start < -0.03) m.start += 16 * st;
    }
    // la rejilla fina: los golpes en su sitio dicen donde empieza el compas y cuanto swing hay
    std::vector<double> even, odd; for (auto& h : m.hits) { const double q = (h.time - m.start) / st; const long i = std::lround (q); const double off = (q - (double) i) * st; if (std::abs (off) < 0.035) (i & 1 ? odd : even).push_back (off); }
    auto median = [] (std::vector<double> v) { if (v.empty()) return 0.0; std::nth_element (v.begin(), v.begin() + (long) (v.size() / 2), v.end()); return v[v.size() / 2]; }; const double base = median (even); m.start += base; { std::vector<double> late; for (auto& h : m.hits) { const double q = (h.time - m.start) / st; const long i = std::lround (q - 0.15); if (i & 1) late.push_back ((q - (double) i) * st); } if (late.size() > 12) m.swing = (float) std::clamp (50 + 50 * median (late) / st, 48.0, 75.0); } if (m.swing < 51.5f) m.swing = 50;
    m.bars = (int) std::ceil (((double) d.size() / sr - m.start) / (16 * st) - 0.1);
    // tonalidad: perfil de notas contra las 24 escalas
    {
        std::array<double, 12> ch {}; for (auto* x : { &bass, &other }) { if (x->empty()) continue; double r = 0; const auto y = decimate (*x, sr, 11025, r); const size_t n = 8192; std::vector<float> q; std::array<double, 12> one {}; for (size_t a = 0; a + n < y.size(); a += n) { power (y.data() + a, n, n, q); std::array<double, 12> c {}; double t = 1e-12; for (size_t i = (size_t) (50 * n / r); i < (size_t) (2000 * n / r); ++i) { const double k = 69 + 12 * std::log2 ((double) i * r / (double) n / 440); const double w = std::sqrt (q[i]); c[(size_t) (((int) std::lround (k)) % 12 + 12) % 12] += w; t += w; } for (size_t i = 0; i < 12; ++i) one[i] += c[i] / t; } double s = 1e-12; for (double v : one) s += v; for (size_t i = 0; i < 12; ++i) ch[i] += one[i] / s * (x == &bass ? 0.6 : 1.0); }
        static constexpr double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 }, mn[12] = { 6.33, 2.68, 3.52, 5.38, 2.6, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 }; double best = -2, second = -2;
        for (int t = 0; t < 24; ++t) { const double* q = t < 12 ? maj : mn; double a = 0, b = 0, c = 0, mx = 0, my = 0; for (int i = 0; i < 12; ++i) { mx += q[i] / 12; my += ch[(size_t) i] / 12; } for (int i = 0; i < 12; ++i) { const double x = q[i] - mx, y = ch[(size_t) ((i + t) % 12)] - my; a += x * y; b += x * x; c += y * y; } const double k = a / std::sqrt (b * c + 1e-18); if (k > best) { second = best; best = k; m.tonic = t % 12; m.minor = t >= 12; } else second = std::max (second, k); } m.keySure = (float) std::max (0.0, best - second);
    }
    // partes: que suena en cada compas, en bloques de al menos cuatro
    auto loud = [&] (const Mono& x) { std::vector<double> v; for (int b = 0; b < m.bars; ++b) { const auto a = (size_t) std::max (0.0, (m.start + b * 16 * st) * sr), z = std::min (x.size(), a + (size_t) (16 * st * sr)); double t = 0; for (size_t i = a; i < z; i += 7) t += x[i] * x[i]; v.push_back (z > a ? std::sqrt (t * 7 / (double) (z - a)) : 0); } auto q = v; std::sort (q.begin(), q.end()); const double top = q.empty() ? 1 : q[q.size() * 85 / 100] + 1e-9; for (double& y : v) y /= top; return v; };
    const auto ld = loud (d), lb = loud (bass), lo = loud (other), lv = loud (voice); std::vector<int> state; for (int b = 0; b < m.bars; ++b) { const auto i = (size_t) b; state.push_back ((ld[i] > 0.3) | (! bass.empty() && lb[i] > 0.3) << 1 | (! other.empty() && lo[i] > 0.3) << 2 | (! voice.empty() && lv[i] > 0.3) << 3); }
    for (int b = 0; b < m.bars; b += 4) { int n[4] {}, k = std::min (4, m.bars - b); for (int i = 0; i < k; ++i) for (int j = 0; j < 4; ++j) n[j] += state[(size_t) (b + i)] >> j & 1; int s = 0; for (int j = 0; j < 4; ++j) if (n[j] * 2 >= k) s |= 1 << j; static const char* const w[4] = { "bateria", "bajo", "instrumentos", "voz" }; std::string name; for (int j = 0; j < 4; ++j) if (s >> j & 1) name += (name.empty() ? "" : " + ") + std::string (w[j]); if (name.empty()) name = "silencio"; if (! m.parts.empty() && m.parts.back().name == name) m.parts.back().bars += k; else m.parts.push_back ({ b, k, name }); }
    return m;
}
//------------------------------------------------------------------------------ notas
double pitchOf (const float* x, size_t n, double sr, double lo, double hi)      // YIN
{
    const int a = std::max (2, (int) (sr / hi)), z = (int) (sr / lo) + 2; if ((int) n < z * 2) return 0; const int w = (int) n - z; std::vector<double> d ((size_t) z + 1, 1); double run = 0, e = 0; for (int i = 0; i < w; ++i) e += x[i] * x[i]; if (e / w < 1e-9) return 0;
    for (int t = 1; t <= z; ++t) { double s = 0; for (int i = 0; i < w; ++i) { const double q = x[i] - x[i + t]; s += q * q; } run += s; d[(size_t) t] = run > 0 ? s * t / run : 1; }
    int at = 0; for (int t = a; t < z; ++t) if (d[(size_t) t] < 0.16) { while (t + 1 < z && d[(size_t) t + 1] < d[(size_t) t]) ++t; at = t; break; } if (at == 0) { for (int t = a; t < z; ++t) if (at == 0 || d[(size_t) t] < d[(size_t) at]) at = t; if (d[(size_t) at] > 0.35) return 0; }
    const double y0 = d[(size_t) at - 1], y1 = d[(size_t) at], y2 = d[(size_t) at + 1], q = y0 - 2 * y1 + y2; return sr / (at + (std::abs (q) > 1e-12 ? 0.5 * (y0 - y2) / q : 0));
}
std::vector<SongNote> hearBass (const Mono& in, double rate)
{
    double sr = 0; const auto x = decimate (in, rate, 2400, sr); const auto hop = (size_t) (sr * 0.01), win = (size_t) (sr * 0.085); const double dt = (double) hop / sr; std::vector<float> hz, rms; for (size_t a = 0; a + win < x.size(); a += hop) { double e = 0; for (size_t i = 0; i < win / 2; ++i) e += x[a + i] * x[a + i]; rms.push_back ((float) std::sqrt (e / (double) (win / 2))); hz.push_back (0); }
    const float gate = at90 (rms, 0.9) * 0.12f; for (size_t f = 0; f < hz.size(); ++f) if (rms[f] > gate) hz[f] = (float) pitchOf (x.data() + f * hop, win, sr, 28, 330);
    std::vector<SongNote> out; const float top = at90 (rms, 0.97) + 1e-9f; int cur = -1; size_t from = 0; int miss = 0; float lv = 0;
    auto shut = [&] (size_t f) { if (cur >= 0 && f - from >= 5) out.push_back ({ (double) from * dt + 0.012, (double) f * dt + 0.012, cur, std::clamp (lv / top, 0.2f, 1.0f) }); cur = -1; miss = 0; lv = 0; };
    std::vector<int> nt (hz.size(), -1); for (size_t f = 0; f < hz.size(); ++f) if (hz[f] > 0) nt[f] = (int) std::lround (69 + 12 * std::log2 (hz[f] / 440)); auto smooth = nt; for (size_t f = 2; f + 2 < nt.size(); ++f) { std::array<int, 5> q { nt[f - 2], nt[f - 1], nt[f], nt[f + 1], nt[f + 2] }; std::sort (q.begin(), q.end()); smooth[f] = q[2]; }
    for (size_t f = 0; f < smooth.size(); ++f)
    {
        const int n = smooth[f]; const bool again = cur >= 0 && n == cur && f - from > 8 && f >= 4 && rms[f] > rms[f - 4] * 1.6f && rms[f] > gate * 2; if (n == cur && ! again) { miss = 0; lv = std::max (lv, rms[f]); continue; }
        if (cur >= 0 && ! again && ++miss < 3) continue; const size_t s = again ? f : f >= (size_t) std::max (0, miss - 1) ? f - (size_t) std::max (0, miss - 1) : f; shut (s); if (n >= 0) { cur = n; from = s; lv = rms[f]; }
    }
    shut (smooth.size()); return out;
}
std::vector<SongNote> hearChords (const Mono& in, double rate)
{
    double sr = 0; const auto x = decimate (in, rate, 11025, sr); const size_t n = 4096, hop = (size_t) (sr * 0.023); constexpr int lo = 45, hi = 93; std::vector<std::array<float, hi - lo>> sal; std::vector<float> p; std::vector<float> loud;
    for (size_t a = 0; a + n < x.size(); a += hop)
    {
        power (x.data() + a, n, n, p); double e = 0; for (float& v : p) { e += v; v = std::sqrt (v); } loud.push_back ((float) std::sqrt (e)); std::array<float, hi - lo> s {}; auto amp = [&] (double h) { const double b = h * (double) n / sr; const auto i = (size_t) b; if (i + 2 >= p.size() || i < 1) return 0.0f; return std::max ({ p[i], p[i + 1], p[i - 1] * 0.7f }); };
        // de la mas fuerte a la mas floja, quitando sus armonicos cada vez
        for (int voice = 0; voice < 4; ++voice)
        {
            int best = -1; float bv = 0; for (int k = lo; k < hi; ++k) { const double f0 = 440 * std::pow (2, (k - 69) / 12.0); const float a1 = amp (f0); float v = 0; for (int h = 1; h <= 6; ++h) v += amp (f0 * h) / (float) h; if (a1 < v * 0.16f) v *= 0.35f; if (v > bv) { bv = v; best = k; } } if (best < 0) break; s[(size_t) (best - lo)] = std::max (s[(size_t) (best - lo)], bv);
            const double f0 = 440 * std::pow (2, (best - 69) / 12.0); for (int h = 1; h <= 10; ++h) { const auto i = (long) (f0 * h * (double) n / sr); for (long q = i - 2; q <= i + 3; ++q) if (q > 0 && q < (long) p.size()) p[(size_t) q] *= 0.08f; }
        }
        sal.push_back (s);
    }
    std::vector<float> all; for (auto& s : sal) { float t = 0; for (float v : s) t = std::max (t, v); all.push_back (t); } const float top = at90 (all, 0.95) + 1e-9f; std::vector<SongNote> out; const double dt = (double) hop / sr, mid = (double) n * 0.5 / sr;
    for (int k = 0; k < hi - lo; ++k) { long from = -1; int miss = 0; float lv = 0; for (long f = 0; f <= (long) sal.size(); ++f) { const float v = f < (long) sal.size() ? sal[(size_t) f][(size_t) k] : 0; const bool on = v > top * (from >= 0 ? 0.13f : 0.24f) && f < (long) all.size() && v > all[(size_t) f] * 0.28f; if (on) { if (from < 0) { from = f; lv = 0; } miss = 0; lv = std::max (lv, v); } else if (from >= 0 && ++miss > 2) { const long z = f - miss + 1; if (z - from >= 4) out.push_back ({ std::max (0.0, (double) from * dt + mid * 1.35), (double) z * dt + mid * 0.75, lo + k, std::clamp (lv / top, 0.2f, 1.0f) }); from = -1; miss = 0; } } }
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return a.start < b.start; }); return out;
}
//------------------------------------------------------------------------------ huellas
HitPrint printHit (const float* x, size_t n, double rate)
{
    HitPrint h; if (n < 400) return h; for (size_t i = 0; i < n; ++i) h.peak = std::max (h.peak, std::abs (x[i])); if (h.peak < 1e-4f) return h; size_t a = 0; while (a < n && std::abs (x[a]) < h.peak * 0.08f) ++a;
    static constexpr double cut[5] = { 0, 0.018, 0.055, 0.13, 0.28 }; std::vector<float> p; float total = 1e-12f; for (int s = 0; s < 4; ++s) { const auto i0 = a + (size_t) (cut[s] * rate), i1 = std::min (n, a + (size_t) (cut[s + 1] * rate)); if (i1 <= i0 + 32) continue; std::vector<float> w (x + i0, x + i1); size_t N = 1024; while (N < w.size()) N *= 2; N = std::min<size_t> (N, 16384); power (w.data(), std::min (w.size(), N), N, p); float b[24]; bands24 (p, rate, b); for (int k = 0; k < 24; ++k) { h.v[(size_t) (s * 24 + k)] = b[k]; total += b[k]; } }
    for (float& v : h.v) v = std::max (-6.0f, std::log10 (v / total + 1e-9f)); double e = 0, l = 0; const auto m = std::min (n, a + (size_t) (0.06 * rate)), z = std::min (n, a + (size_t) (0.28 * rate)); for (size_t i = a; i < m; ++i) e += x[i] * x[i]; for (size_t i = m; i < z; ++i) l += x[i] * x[i]; h.decay = (float) (l / (e + l + 1e-12)); h.good = true; return h;
}
float distance (const HitPrint& a, const HitPrint& b) { static constexpr float w[4] = { 1, 1, 0.7f, 0.45f }; double t = 0, s = 0; for (size_t i = 0; i < 96; ++i) { const double q = w[i / 24] * std::pow (10, std::max (a.v[i], b.v[i]) * 0.25); t += q * (a.v[i] - b.v[i]) * (a.v[i] - b.v[i]); s += q; } return (float) std::sqrt (t / s) + 0.9f * std::abs (a.decay - b.decay); }
TonePrint printTone (const float* x, size_t n, double rate, double hz)
{
    TonePrint t; if (hz <= 20 || n < (size_t) (0.12 * rate)) return t; const auto a = (size_t) (0.025 * rate); const size_t N = 16384; std::vector<float> p; const auto len = std::min<size_t> (n - a, (size_t) (0.25 * rate)); power (x + a, std::min (len, N), N, p); double s = 1e-15; for (int h = 0; h < 14; ++h) { const double c = hz * (h + 1) * (double) N / rate, wide = std::max (3.0, c * 0.03 / 2); double e = 0; for (auto i = (size_t) std::max (1.0, c - wide); i <= (size_t) (c + wide) && i < p.size(); ++i) e += p[i]; t.harm[(size_t) h] = (float) e; s += e; }
    for (float& v : t.harm) v = std::max (-6.0f, std::log10 (v / (float) s + 1e-9f)); double e1 = 0, e2 = 0; const auto q = (size_t) (0.08 * rate); for (size_t i = a; i < a + q && i < n; ++i) e1 += x[i] * x[i]; const size_t b = std::min (n - 1, a + (size_t) (0.25 * rate)), b2 = std::min (n, b + q); for (size_t i = b; i < b2; ++i) e2 += x[i] * x[i]; t.fall = (float) (10 * std::log10 ((e2 / (double) std::max<size_t> (1, b2 - b) + 1e-12) / (e1 / (double) q + 1e-12))); t.rms = (float) std::sqrt (e1 / (double) q); t.good = true; return t;
}
float distance (const TonePrint& a, const TonePrint& b) { double t = 0, s = 0; for (size_t i = 0; i < 14; ++i) { const double w = std::pow (10, std::max (a.harm[i], b.harm[i]) * 0.3); t += w * (a.harm[i] - b.harm[i]) * (a.harm[i] - b.harm[i]); s += w; } return (float) std::sqrt (t / s) + std::min (1.0f, std::abs (std::clamp (a.fall, -30.0f, 3.0f) - std::clamp (b.fall, -30.0f, 3.0f)) * 0.03f); }
BandPrint printBands (const float* x, size_t n, double rate) { BandPrint b; const size_t N = 4096; if (n < N) return b; std::vector<float> p; std::array<double, 24> s {}; double total = 1e-15; for (size_t a = 0; a + N <= n; a += std::max<size_t> (N, n / 200)) { power (x + a, N, N, p); float v[24]; bands24 (p, rate, v); for (size_t i = 0; i < 24; ++i) { s[i] += v[i]; total += v[i]; } } for (size_t i = 0; i < 24; ++i) b.v[i] = (float) std::max (-6.0, std::log10 (s[i] / total + 1e-9)); b.good = true; return b; }
float distance (const BandPrint& a, const BandPrint& b) { double t = 0, s = 0; for (size_t i = 0; i < 24; ++i) { const double w = std::pow (10, std::max (a.v[i], b.v[i]) * 0.3); t += w * (a.v[i] - b.v[i]) * (a.v[i] - b.v[i]); s += w; } return (float) std::sqrt (t / s); }
Mono songHitRef (const Mono& d, double sr, const SongMap& m, int kind, HitPrint& print, float& peak)
{
    // golpes solos (nada mas en ese instante) y con sitio despues; la huella, la media de los doce mas tipicos
    struct C { double t, room; float level; HitPrint p; }; std::vector<C> c; for (size_t i = 0; i < m.hits.size(); ++i) { auto& h = m.hits[i]; if (h.kind != kind) continue; bool alone = true; double next = 9; for (size_t j = i > 4 ? i - 4 : 0; j < std::min (m.hits.size(), i + 6); ++j) if (j != i) { const double q = m.hits[j].time - h.time; if (std::abs (q) < 0.02) alone = false; else if (q > 0) next = std::min (next, q); } if (alone || m.hits.size() < 60) c.push_back ({ h.time, next, h.level, {} }); }
    if (c.empty()) for (auto& h : m.hits) if (h.kind == kind) c.push_back ({ h.time, 0.1, h.level, {} }); if (c.empty()) return {}; std::sort (c.begin(), c.end(), [] (auto& a, auto& b) { return std::min (a.room, 0.28) * a.level > std::min (b.room, 0.28) * b.level; }); if (c.size() > 40) c.resize (40);
    auto cut = [&] (const C& q) { const auto a = (size_t) std::max (0.0, (q.t - 0.012) * sr), z = std::min (d.size(), a + (size_t) (std::clamp (q.room, 0.09, 0.3) * sr)); Mono v (z > a ? z - a : 0); for (size_t i = 0; i < v.size(); ++i) v[i] = d[a + i]; const size_t f = std::min<size_t> (v.size(), 400); for (size_t i = 0; i < f; ++i) v[v.size() - 1 - i] *= (float) i / (float) f; return v; };
    for (auto& q : c) { const auto v = cut (q); q.p = printHit (v.data(), v.size(), sr); } c.erase (std::remove_if (c.begin(), c.end(), [] (auto& q) { return ! q.p.good; }), c.end()); if (c.empty()) return {};
    size_t best = 0; float bs = 1e9f; std::vector<std::pair<float, size_t>> near; for (size_t i = 0; i < c.size(); ++i) { std::vector<float> q; for (size_t j = 0; j < c.size(); ++j) if (j != i) q.push_back (distance (c[i].p, c[j].p)); const float v = q.empty() ? 0 : at90 (q, 0.5); if (v < bs) { bs = v; best = i; } } for (size_t j = 0; j < c.size(); ++j) near.push_back ({ distance (c[best].p, c[j].p), j }); std::sort (near.begin(), near.end()); near.resize (std::min<size_t> (12, near.size()));
    print = {}; std::vector<float> pk; for (auto& [v, j] : near) { for (size_t i = 0; i < 96; ++i) print.v[i] += c[j].p.v[i] / (float) near.size(); print.decay += c[j].p.decay / (float) near.size(); pk.push_back (c[j].p.peak); } print.good = true; peak = at90 (pk, 0.5); print.peak = peak; return cut (c[best]);
}
}
