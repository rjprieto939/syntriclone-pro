#include "core/Mixer.h"
#include <algorithm>

namespace desk
{
static float db (float d) { return std::pow (10.0f, d * 0.05f); }
static const std::pair<float, float> kScale[] { { 0, -90 }, { 0.055f, -60 }, { 0.103f, -50 }, { 0.154f, -40 }, { 0.268f, -30 }, { 0.378f, -20 }, { 0.5f, -10 }, { 0.625f, -5 }, { 0.749f, 0 }, { 0.88f, 5 }, { 1.0f, 10 } };
float faderGain (float p) { if (p <= 0.004f) return 0; for (size_t i = 1; i < std::size (kScale); ++i) if (p <= kScale[i].first) { const auto [x0, y0] = kScale[i - 1]; const auto [x1, y1] = kScale[i]; return db (y0 + (y1 - y0) * (p - x0) / (x1 - x0)); } return db (10); }
float faderPlace (float g) { if (g < 3.2e-5f) return 0; const float d = 20 * std::log10 (g); for (size_t i = 1; i < std::size (kScale); ++i) if (d <= kScale[i].second) { const auto [x0, y0] = kScale[i - 1]; const auto [x1, y1] = kScale[i]; return x0 + (x1 - x0) * (d - y0) / (y1 - y0); } return 1; }
float trimGain (float t) { return db (t < 0.5f ? -15 + 30 * t : (t - 0.5f) * 90); }
static float knobGain (float t, float top) { return t < 0.004f ? 0 : t < 0.5f ? 4 * t * t : db (top * (t - 0.5f) * 2); }      // infinito - U en el centro - +15 / +20

// corte de graves: C106, C105 y C104 de 0,22 uF; R104 5k1, R105 1k3 y R103 62k (18 dB por octava)
Filter Mixer::lowCut (double sr) { Netlist n; enum { a, b, c, o }; n.c (Netlist::in, a, 0.22e-6); n.r (a, Netlist::gnd, 5100); n.c (a, b, 0.22e-6); n.r (b, o, 1300); n.c (b, c, 0.22e-6); n.r (c, Netlist::gnd, 62000); n.opamp (c, o, o); return n.solve (o, sr); }
// medios: puente de Wien alrededor de U101A, con R121 doble de 500k y R120 de 10k
Filter Mixer::middle (double sr, double amount, double freq)
{
    Netlist n; enum { x, o, w, p, q, y, d }; const double f = 100 * std::pow (80.0, freq), rf = std::clamp (1 / (6.283185307179586 * f * std::sqrt (4.7e-9 * 2.2e-9)) - 6200, 1.0, 500000.0);
    n.r (Netlist::in, x, 10000); n.r (x, o, 10000); n.opamp (w, x, o); n.r (p, w, 5100); n.r (p, Netlist::gnd, 3900); n.opamp (p, q, w); n.r (w, q, 6200 + rf); n.c (w, q, 2.2e-9); n.r (q, d, 6200 + rf); n.c (d, y, 4.7e-9); n.pot (Netlist::in, y, o, 10000, 1 - amount);
    return n.solve (o, sr);
}
// agudos y graves: Baxandall alrededor de U105A (R119 y R118 de 50k, 6,8 nF y 33 nF)
Filter Mixer::ends (double sr, double high, double low)
{
    Netlist n; enum { h1, h2, h3, l1, l2, l3, m, k }; n.c (Netlist::in, h1, 6.8e-9); n.pot (h1, h3, h2, 50000, 1 - high); n.c (h2, k, 6.8e-9); n.r (h3, m, 3900); n.r (Netlist::in, l1, 5600); n.pot (l1, l3, l2, 50000, 1 - low); n.c (l1, l3, 33e-9); n.c (l3, l2, 33e-9); n.r (l2, k, 5600); n.r (l3, m, 10000); n.r (m, k, 1e6); n.opamp (Netlist::gnd, m, k); auto f = n.solve (k, sr); for (auto& v : f.b) v = -v; return f;
}
static float rail (float x) { if (std::abs (x) < kRail * 0.4f) return x; const float t = x / kRail, q = t * t * t; return x / std::pow (1 + q * q, 1.0f / 6); }

//============================================================ los cuatro efectos que van en los auxiliares
class Effects
{
public:
    void prepare (double rate) { sr = rate; delay.assign ((size_t) (rate * 1.35), 0); at = 0; cho.assign ((size_t) (rate * 0.05) + 8, 0); ca = 0; plate.prepare (rate, 1, 0.018); small.prepare (rate, 0.42, 0.006); lp = hp = 0; tail[0] = tail[1] = tail[2] = tail[3] = 0; fresh = true; }
    void run (int k, const float* in, bool fed, float* l, float* r, int n, const Setup& s)      // k: 0 eco, 1 placa, 2 chorus, 3 sala
    {
        std::fill_n (l, n, 0.0f); std::fill_n (r, n, 0.0f); if (fed) tail[k] = (int) (sr * (k == 0 ? 14 : k == 2 ? 0.1 : 9)); if (tail[k] <= 0) return; tail[k] -= n;
        if (k == 0)
        {
            const float a = one (900 * std::pow (9.0, s.echoTone)), b = one (130); if (fresh) { now = s.echoTime; fresh = false; } for (int i = 0; i < n; ++i)
            {
                now += (s.echoTime - now) * 0.00006f; wob += 0.9 / sr; wob -= std::floor (wob); const double w = std::clamp (now * sr * (1 + 0.0006 * std::sin (6.2832 * wob)), 32.0, (double) delay.size() - 4); const auto d = (size_t) w; const float f = (float) (w - (double) d); const size_t p = at + delay.size() - d; const float v = delay[p % delay.size()] * (1 - f) + delay[(p + delay.size() - 1) % delay.size()] * f;
                lp += (v - lp) * a; hp += (lp - hp) * b; const float o = lp - hp, x = in[i] + o * s.echoRepeat * 1.12f; delay[at] = x / (1 + std::abs (x) * 0.35f) + 1e-18f; if (++at == delay.size()) at = 0; l[i] = r[i] = o;
            }
        }
        else if (k == 2) for (int i = 0; i < n; ++i)
        {
            cho[ca] = in[i]; ph += (0.1 + 3 * s.chorusRate * s.chorusRate) / sr; ph -= std::floor (ph); auto tap = [&] (double q) { const double w = sr * (0.011 + 0.0065 * s.chorusDepth * std::sin (6.2832 * (ph + q))); const auto d = (size_t) w; const float f = (float) (w - (double) d); const size_t p = ca + cho.size() - d; return cho[p % cho.size()] * (1 - f) + cho[(p - 1) % cho.size()] * f; }; l[i] = 0.7f * (tap (0) + tap (0.33)); r[i] = 0.7f * (tap (0.5) + tap (0.83)); if (++ca == cho.size()) ca = 0;
        }
        else (k == 1 ? plate : small).run (in, l, r, n, k == 1 ? 0.5 + 5.5 * s.plateTime * s.plateTime : 0.2 + 1.3 * s.roomTime, k == 1 ? s.plateTone : 0.45f);
    }
private:
    float one (double f) const { return (float) (1 - std::exp (-6.283185 * f / sr)); }
    struct Tank
    {
        std::array<std::vector<float>, 8> line; std::array<size_t, 8> pos {}; std::array<float, 8> damp {}; std::vector<float> pre, ap[2]; size_t pp = 0, ax[2] {}; double sr = 48000;
        void prepare (double rate, double size, double wait) { sr = rate; static const double ms[8] { 29.7, 37.1, 41.1, 43.7, 53.3, 61.7, 71.9, 79.3 }; for (size_t i = 0; i < 8; ++i) { line[i].assign ((size_t) (rate * ms[i] * size / 1000), 0); pos[i] = 0; damp[i] = 0; } pre.assign ((size_t) (rate * wait) + 1, 0); ap[0].assign ((size_t) (rate * 0.0051), 0); ap[1].assign ((size_t) (rate * 0.0127), 0); pp = ax[0] = ax[1] = 0; }
        void run (const float* in, float* l, float* r, int n, double secs, float tone)
        {
            std::array<float, 8> fb; for (size_t k = 0; k < 8; ++k) fb[k] = (float) std::pow (0.001, (double) line[k].size() / sr / secs); const float d = 0.25f + 0.65f * tone; for (int i = 0; i < n; ++i)
            {
                float x = pre[pp]; pre[pp] = in[i]; if (++pp == pre.size()) pp = 0; for (int q = 0; q < 2; ++q) { auto& b = ap[q]; const float y = b[ax[q]], v = x + 0.6f * y; b[ax[q]] = v; x = y - 0.6f * v; if (++ax[q] == b.size()) ax[q] = 0; }      // difusion de entrada
                std::array<float, 8> o; float sum = 0; for (size_t k = 0; k < 8; ++k) { damp[k] += (line[k][pos[k]] - damp[k]) * d; o[k] = damp[k] * fb[k]; sum += o[k]; } sum *= 0.25f; for (size_t k = 0; k < 8; ++k) { line[k][pos[k]] = o[k] - sum + x * (k & 1 ? -0.35f : 0.35f) + 1e-18f; if (++pos[k] == line[k].size()) pos[k] = 0; } l[i] = o[0] + o[2] - o[4] + o[6]; r[i] = o[1] - o[3] + o[5] + o[7];
            }
        }
    };
    double sr = 48000, wob = 0, ph = 0, now = 0.375; bool fresh = true; std::vector<float> delay, cho; size_t at = 0, ca = 0; float lp = 0, hp = 0; int tail[4] {}; Tank plate, small;
};

//============================================================
Mixer::Mixer() : fx (std::make_unique<Effects>()) { for (auto& m : meters) m = -60; for (auto& l : levels) l = -60; }
Mixer::~Mixer() = default;
void Mixer::prepare (double rate, int block)
{
    sr = rate; for (auto& b : bus) b.assign ((size_t) block, 0); const auto cut = lowCut (rate); for (auto& c : ch) { c = {}; c.cut.take (cut); } fx->prepare (rate); fresh = true; vuL = vuR = 0; for (auto& l : levels) l = -60;
}
void Mixer::set (const Setup& n) { s = n; bool any = s.auxSolo[0] || s.auxSolo[1] || s.retSolo; for (auto& c : s.ch) any = any || c.solo; solo = any; }

void Mixer::process (const float* const* in, float* const* direct, const Outs& out, const float* tapeL, const float* tapeR, int n)
{
    enum { mL, mR, s1, s2, s3, s4, a1, a2, a3, a4, a5, a6, soL, soR, t1, t2, t3, roomL }; const auto N = (size_t) n; for (auto& b : bus) std::fill_n (b.begin(), n, 0.0f); const float inv = 1 / (float) n; bool fed[6] {}; const float glide = fresh ? 1.0f : (float) (1 - std::exp (-n / (sr * 0.02)));
    for (size_t c = 0; c < kChannels; ++c)
    {
        auto& x = ch[c]; const auto& k = s.ch[c]; float* o = direct[c];
        // los mandos llegan suaves al circuito; el filtro se vuelve a resolver solo si algo cambio
        auto near = [glide] (float& v, float to) { if (v < 0) v = to; if (v == to) return false; v += (to - v) * glide; if (std::abs (v - to) < 0.0008f) v = to; return true; }; const bool m1 = x.middle < 0, e1 = x.high < 0; bool m = near (x.middle, k.mid); m = near (x.freq, k.freq) || m || m1; bool e = near (x.high, k.high); e = near (x.low, k.low) || e || e1; if (m) x.mid.take (middle (sr, x.middle, x.freq)); if (e) x.ends.take (ends (sr, x.high, x.low));
        const float gT = trimGain (k.gain), fT = k.mute ? 0 : faderGain (k.fader), p = std::clamp (k.pan, 0.0f, 1.0f), lT = std::pow (std::cos (p * 1.570796f), 1.329f), rT = std::pow (std::sin (p * 1.570796f), 1.329f);      // -4 dB en el centro
        if (in[c] == nullptr) { if (x.vu < 1e-5f) { if (! x.idle) { x.cut.z.fill (0); x.mid.z.fill (0); x.ends.z.fill (0); x.idle = true; } std::fill_n (o, n, 0.0f); x.g = gT; x.f = fT; x.l = lT; x.r = rT; levels[c] = -60; over[c] = false; for (size_t i = 0; i < 4; ++i) x.a[i] = knobGain (k.aux[i], 15); continue; } }
        if (x.idle) { x.g = gT; x.f = fT; x.l = lT; x.r = rT; for (size_t i = 0; i < 4; ++i) x.a[i] = knobGain (k.aux[i], 15); x.idle = false; }
        const float dg = (gT - x.g) * inv, df = (fT - x.f) * inv, dl = (lT - x.l) * inv, dr = (rT - x.r) * inv; std::array<float, 4> aT, da; for (size_t i = 0; i < 4; ++i) { aT[i] = knobGain (k.aux[i], 15); da[i] = (aT[i] - x.a[i]) * inv; } float g = x.g, f = x.f, l = x.l, r = x.r; auto a = x.a; float top = 0, hot = 0;
        float* const pfl = bus[t1].data(); const bool flat = x.middle == 0.5f && x.high == 0.5f && x.low == 0.5f;
        for (size_t i = 0; i < N; ++i)
        {
            g += dg; float v = in[c] != nullptr ? in[c][i] * g : 0.0f; v = rail (v + 0.0008f * v * v / kUnit); if (k.cut) v = (float) x.cut.run (v); top = std::max (top, std::abs (v)); hot = std::max (hot, std::abs (v)); double y = x.mid.run (v); y = x.ends.run (y); v = rail (flat ? v : (float) y); hot = std::max (hot, std::abs (v)); pfl[i] = v; f += df; const float w = rail (v * f); o[i] = w;
        }
        // auxiliares 1-2: antes o despues del fader; 3-4 o 5-6 segun SHIFT, siempre despues
        for (size_t q = 0; q < 4; ++q) { if (aT[q] == 0 && a[q] == 0) continue; const float* from = q < 2 && k.pre ? pfl : o; const size_t to = q < 2 ? a1 + q : (k.shift ? a5 : a3) + q - 2; float* b = bus[to].data(); float z = a[q]; for (size_t i = 0; i < N; ++i) { z += da[q]; b[i] += from[i] * z; } fed[to - a1] = true; }
        float *ml = bus[mL].data(), *mr = bus[mR].data(); for (size_t i = 0; i < N; ++i) { l += dl; r += dr; const float vl = o[i] * l, vr = o[i] * r; if (k.toMain) { ml[i] += vl; mr[i] += vr; } if (k.to12) { bus[s1][i] += vl; bus[s2][i] += vr; } if (k.to34) { bus[s3][i] += vl; bus[s4][i] += vr; } if (k.solo) { bus[soL][i] += s.afl ? vl : pfl[i]; bus[soR][i] += s.afl ? vr : pfl[i]; } }
        x.g = gT; x.f = fT; x.l = lT; x.r = rT; x.a = aT; x.vu = std::max (top, x.vu * (float) std::exp (-n / (sr * 0.35))); levels[c] = 20 * std::log10 (std::max (1e-3f, x.vu / kUnit)); if (hot > kRail * 0.62f) x.hot = (int) (sr * 0.15); else x.hot = std::max (0, x.hot - n); over[c] = x.hot > 0;
    }
    // maestros de aux 1-2 y efectos: aux 1 eco, 2 placa, 3 chorus, 4 sala; cada uno vuelve por su retorno
    for (size_t q = 0; q < 2; ++q) { const float g = knobGain (s.auxMaster[q], 10); for (auto& v : bus[a1 + q]) v *= g; if (s.auxSolo[q]) for (size_t i = 0; i < N; ++i) { bus[soL][i] += bus[a1 + q][i]; bus[soR][i] += bus[a1 + q][i]; } }
    for (int k : { 0, 2, 1, 3 })      // EFX TO MONITOR: el eco y el chorus pueden entrar tambien en la placa
    {
        float *l = bus[t1].data(), *r = bus[t2].data(); fx->run (k, bus[a1 + k].data(), fed[k], l, r, n, s); if (k == 0 || k == 2) if (const float e = knobGain (s.toMonitor[k / 2], 15); e > 0) { float* b = bus[a2].data(); for (size_t i = 0; i < N; ++i) b[i] += 0.5f * (l[i] + r[i]) * e; fed[1] = fed[1] || fed[k] || std::abs (l[0]) > 1e-6f; } const float g = knobGain (s.ret[k], 20); const size_t to = k == 2 && s.retToSubs ? (s.ret34 ? s3 : s1) : mL; const bool only = k == 3 && s.retRoomOnly;
        for (size_t i = 0; i < N; ++i) { l[i] *= g; r[i] *= g; if (! only) { bus[to][i] += l[i]; bus[to + 1][i] += r[i]; } else bus[roomL][i] += 0.5f * (l[i] + r[i]); if (s.retSolo) { bus[soL][i] += l[i]; bus[soR][i] += r[i]; } }
    }
    for (size_t k = 0; k < 4; ++k) { const float to = faderGain (s.sub[k]), d = (to - subG[k]) * inv; float g = fresh ? to : subG[k]; auto& b = bus[s1 + k]; for (size_t i = 0; i < N; ++i) { if (! fresh) g += d; b[i] = rail (b[i] * g); if (s.subL[k]) bus[mL][i] += b[i]; if (s.subR[k]) bus[mR][i] += b[i]; } subG[k] = to; if (out.sub[k] != nullptr) std::copy_n (b.begin(), n, out.sub[k]); }
    const float ti = knobGain (s.tapeIn, 15), to = faderGain (s.main), dm = fresh ? 0 : (to - mainG) * inv, room = knobGain (s.room, 10), so = knobGain (s.soloLevel, 10); float g = fresh ? to : mainG; const bool any = solo.load(); float pl = 0, pr = 0;
    for (size_t i = 0; i < N; ++i)
    {
        const float tl = tapeL != nullptr ? tapeL[i] * ti : 0, tr = tapeR != nullptr ? tapeR[i] * ti : 0; float l = bus[mL][i], r = bus[mR][i]; if (s.tapeToMain) { l += tl; r += tr; } g += dm; seed = seed * 1664525u + 1013904223u; const float hiss = (float) (int) seed * 4.6566e-10f * 5e-6f; l = rail (l * g + hiss); r = rail (r * g - hiss); out.main[0][i] = l; out.main[1][i] = r;
        float cl = bus[roomL][i], cr = cl; if (any) { cl = bus[soL][i] * so; cr = bus[soR][i] * so; } else { if (s.roomMain) { cl += l; cr += r; } if (s.room12) { cl += bus[s1][i]; cr += bus[s2][i]; } if (s.room34) { cl += bus[s3][i]; cr += bus[s4][i]; } if (s.roomTape) { cl += tl; cr += tr; } } pl = std::max (pl, std::abs (cl)); pr = std::max (pr, std::abs (cr)); if (out.room[0] != nullptr) { out.room[0][i] = rail (cl * room); out.room[1][i] = rail (cr * room); }
    }
    mainG = to; fresh = false; const float fall = (float) std::exp (-n / (sr * 0.3)); vuL = std::max (pl, vuL * fall); vuR = std::max (pr, vuR * fall); meters[0] = 20 * std::log10 (std::max (1e-3f, vuL / kUnit)); meters[1] = 20 * std::log10 (std::max (1e-3f, vuR / kUnit));
}
}
