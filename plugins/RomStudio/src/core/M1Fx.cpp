#include "M1Fx.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace rom90
{
namespace { constexpr float kTwoPi = 6.2831853f; enum Kind { Off, Reverb, Early, Delay, Cross, Chorus, Flanger, Phaser, Tremolo, Eq, Dist, Exciter, Ensemble, Rotary, DelayPlus }; float db (int v) { return std::pow (10.0f, float (std::clamp (v, -12, 12)) / 20); } }
M1Fx::M1Fx (float sr) : rate (sr) { for (auto& u : unit) u.prepare (sr); last.fill (0xff); }
void M1Fx::Unit::prepare (float sr)
{
    for (auto& l : in) l.size (int (sr * 0.6f)); er.size (int (sr * 0.35f)); static constexpr float ms[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.0f, 59.9f, 67.7f, 73.1f }; for (int i = 0; i < 8; ++i) comb[i].size (int (sr * ms[i] / 1000)); for (int c = 0; c < 2; ++c) { all[c][0].size (int (sr * (0.0050f + 0.0004f * float (c)))); all[c][1].size (int (sr * (0.0017f + 0.0002f * float (c)))); }
}
void M1Fx::Unit::set (int t, int l, int r, const uint8_t* q, float sr)
{
    wet[0] = float (std::min (l, 100)) / 100; wet[1] = float (std::min (r, 100)) / 100; for (int c = 0; c < 2; ++c) dry[c] = 1 - wet[c]; if (t == type && std::memcmp (p, q, 8) == 0) return; const bool other = t != type; type = t; std::memcpy (p, q, 8); auto s = [q] (int i) { return int (int8_t (q[i])); };
    if (other) { for (auto& x : in) std::fill (x.d.begin(), x.d.end(), 0.0f); for (auto& x : comb) std::fill (x.d.begin(), x.d.end(), 0.0f); std::fill (er.d.begin(), er.d.end(), 0.0f); std::fill (std::begin (damp), std::end (damp), 0.0f); lp[0] = lp[1] = hold[0] = hold[1] = 0; }
    static constexpr int kinds[34] = { Off, Reverb, Reverb, Reverb, Reverb, Reverb, Reverb, Early, Early, Early, Delay, Cross, Chorus, Chorus, Flanger, Flanger, Phaser, Phaser, Tremolo, Tremolo, Eq, Dist, Dist, Exciter, Ensemble, Rotary, DelayPlus, DelayPlus, DelayPlus, DelayPlus, DelayPlus, DelayPlus, DelayPlus, DelayPlus }; kind = t >= 0 && t < 33 ? kinds[t + 1] : Off; gLo = kind == DelayPlus ? 1 : db (s (6)); gHi = kind == DelayPlus ? 1 : db (s (7));
    auto room = [&] (float seconds, int dampPercent) { for (int i = 0; i < 8; ++i) fb[i] = std::pow (10.0f, -3 * (float (comb[i].d.size()) / sr) / std::max (0.15f, seconds)); dampK = 0.12f + 0.6f * float (std::clamp (dampPercent, 0, 100)) / 100; }; auto lfo = [&] (int v) { step = 0.03f * std::pow (1000.0f, float (std::clamp (v, 0, 99)) / 99) / sr; };
    switch (kind)
    {
        case Reverb: room ((t >= 3 && t <= 5 ? 0.1f : 0.2f) + float (q[0]) * (t >= 3 && t <= 5 ? 0.05f : 0.1f), q[2]); pre = std::min (0.3f, float (q[3]) / 1000) * sr; early = float (std::min<int> (q[4], 99)) / 99 * 0.5f; rev = 1; break;
        case Early: pre = float (q[1]) / 1000 * sr; early = 1; rev = 0.35f + float (std::min<int> (q[0], 99)) / 99 * 0.6f; break;
        case Delay: case Cross: time[0] = float (std::clamp (q[0] | q[1] << 8, 1, 500)) / 1000 * sr; time[1] = float (std::clamp (q[4] | q[5] << 8, 1, 500)) / 1000 * sr; feedback = float (std::clamp (s (2), -99, 99)) / 100; dampK = float (std::min<int> (q[3], 99)) / 110; break;
        case Chorus: depth = float (std::min<int> (q[0], 99)) / 99 * 0.0032f * sr; lfo (q[1]); time[0] = (0.004f + float (std::min<int> (q[4], 200)) / 1000 * 0.5f) * sr; time[1] = time[0] * (t == 11 ? 1.0f : 1.3f); second = t == 11 ? 1 : 0; break;
        case Flanger: depth = float (std::min<int> (q[0], 99)) / 99 * 0.0028f * sr; lfo (q[1]); feedback = float (std::clamp (s (3), -95, 95)) / 100; time[0] = time[1] = (0.0006f + float (std::min<int> (q[4], 50)) / 1000) * sr; second = 1; break;
        case Phaser: depth = float (std::min<int> (q[0], 99)) / 99; lfo (q[1]); feedback = float (std::clamp (s (3), -90, 90)) / 100; second = 1; break; case Tremolo: depth = float (std::min<int> (q[0], 99)) / 99; lfo (q[1]); second = t == 18 ? 1 : 0; break;
        case Dist: drive = 2 + float (std::min<int> (q[2], 111)) * (t == 21 ? 0.5f : 0.22f); rev = 0.25f + float (std::min<int> (q[3], 99)) / 40; break; case Exciter: drive = float (std::clamp (s (0), -99, 99)) / 99; dampK = 0.25f + 0.05f * float (std::min<int> (q[1], 10)); break;
        case Ensemble: depth = float (std::min<int> (q[0], 99)) / 99 * 0.0035f * sr; step = 0.6f / sr; time[0] = 0.012f * sr; break; case Rotary: depth = 0.3f + float (std::min<int> (q[0], 99)) / 140; step = (q[2] >= 3 ? 6.2f : 0.9f) / sr; time[0] = 0.003f * sr; break;
        case DelayPlus: time[0] = time[1] = float (std::clamp (q[0] | q[1] << 8, 1, 500)) / 1000 * sr; feedback = float (std::clamp (s (2), -99, 99)) / 100; dampK = float (std::min<int> (q[3], 99)) / 110; second = t; drive = 1; if (t <= 26) { room (0.2f + float (q[5]) * 0.1f, q[7]); pre = float (std::min<int> (q[6], 150)) / 1000 * sr; early = 0.2f; rev = 1; drive = float (std::min<int> (q[4], 100)) / 50; } else if (t == 27) { pre = 0; early = 1; rev = 0.7f; } else { depth = float (std::min<int> (q[4], 99)) / 99; lfo (q[5]); } break;
        default: break;
    }
}
void M1Fx::Unit::reverb (float x, float* o)
{
    er.push (x); static constexpr float tl[6] = { 0.011f, 0.019f, 0.031f, 0.043f, 0.059f, 0.079f }, tr[6] = { 0.013f, 0.023f, 0.029f, 0.047f, 0.061f, 0.083f }; const float sr = 31250; float e[2] = { 0, 0 }; for (int i = 0; i < 6; ++i) { const float g = (i & 1 ? -0.32f : 0.36f) * (1 - 0.11f * float (i)), k = kind == Early ? 0.6f + rev * 2.2f : 1; e[0] += g * er.tap (int (std::min (pre + tl[i] * k * sr, sr * 0.34f))); e[1] += g * er.tap (int (std::min (pre + tr[i] * k * sr, sr * 0.34f))); }
    float w[2] = { 0, 0 }; if (kind != Early && ! (kind == DelayPlus && second == 27))
    {
        const float d = er.tap (int (std::min (pre + 0.008f * sr, sr * 0.34f))); for (int i = 0; i < 8; ++i) { const float y = comb[i].d[size_t (comb[i].at)]; damp[i] += (y - damp[i]) * (1 - dampK); comb[i].push (d * 0.30f + damp[i] * fb[i]); w[i & 1] += y * (i & 2 ? -0.5f : 0.5f); }
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 2; ++k) { auto& l = all[c][k]; const float y = l.d[size_t (l.at)], v = w[c] + y * 0.62f; l.push (v); w[c] = y - v * 0.62f; }
    }
    for (int c = 0; c < 2; ++c) o[c] = e[c] * early + w[c] * (kind == Early ? 0.0f : 1.05f);
}
void M1Fx::Unit::modulate (int k, const float* i, float* o, float sr)
{
    phase += step; if (phase >= 1) phase -= 1; const float a = std::sin (kTwoPi * phase), b = second ? std::sin (kTwoPi * (phase + 0.25f)) : -a;
    if (k == Tremolo) { o[0] = i[0] * (1 - depth * (0.5f + 0.5f * a)); o[1] = i[1] * (1 - depth * (0.5f + 0.5f * (second ? a : -a))); return; }
    if (k == Phaser) { for (int c = 0; c < 2; ++c) { const float f = 350 * std::pow (12.0f, (0.5f + 0.5f * (c ? b : a)) * depth), g = (std::tan (3.14159265f * std::min (f, sr * 0.4f) / sr) - 1) / (std::tan (3.14159265f * std::min (f, sr * 0.4f) / sr) + 1); float x = i[c] + hold[c] * feedback; for (int n = 0; n < 6; ++n) { const float y = g * x + ap[c][n]; ap[c][n] = x - g * y; x = y; } hold[c] = x; o[c] = (i[c] + x) * 0.6f; } return; }
    for (int c = 0; c < 2; ++c) { const float t = time[c] + depth * (1 + (c ? b : a)) + 1; const float y = in[c].tap (std::min (t, sr * 0.55f)); in[c].push (k == Flanger ? i[c] + y * feedback : i[c]); o[c] = k == Flanger ? (i[c] + y) * 0.6f : y; }
}
void M1Fx::Unit::run (float& l, float& r, float sr)
{
    if (kind == Off || (wet[0] <= 0 && wet[1] <= 0)) return; const float i[2] = { l, r }; float o[2] = { 0, 0 };
    switch (kind)
    {
        case Reverb: case Early: reverb ((l + r) * 0.5f, o); break;
        case Delay: case Cross: case DelayPlus:
        {
            for (int c = 0; c < 2; ++c) o[c] = in[c].tap (int (time[c]) - 1); float y[2]; for (int c = 0; c < 2; ++c) { lp[c] += (o[c] - lp[c]) * (1 - dampK); y[c] = lp[c]; } for (int c = 0; c < 2; ++c) in[c].push (i[c] + y[kind == Cross ? 1 - c : c] * feedback);
            if (kind == DelayPlus) { float w[2] = { 0, 0 }; if (second <= 27) reverb ((l + r) * 0.5f + (o[0] + o[1]) * 0.25f, w); else if (second != 28) { const float x[2] = { i[0] + o[0], i[1] + o[1] }; const int k = second <= 30 ? Tremolo : second == 31 ? Phaser : Tremolo; const int keep = second; second = 1; modulate (k, x, w, sr); second = keep; } for (int c = 0; c < 2; ++c) o[c] = o[c] * 0.7f + w[c] * 0.8f * drive; } break;
        }
        case Chorus: modulate (Chorus, i, o, sr); break; case Flanger: modulate (Flanger, i, o, sr); break; case Phaser: modulate (Phaser, i, o, sr); break; case Tremolo: modulate (Tremolo, i, o, sr); break;
        case Eq: o[0] = l; o[1] = r; break; case Dist: { const float x = (l + r) * 0.5f; hold[0] += (std::tanh (x * drive * 3) - hold[0]) * 0.45f; o[0] = o[1] = hold[0] * rev * 0.55f; break; }
        case Exciter: for (int c = 0; c < 2; ++c) { lp[c] += (i[c] - lp[c]) * dampK; const float h = i[c] - lp[c]; o[c] = i[c] + drive * std::tanh (h * 3) * 0.6f; } break;
        case Ensemble: { phase += step; if (phase >= 1) phase -= 1; in[0].push (l); in[1].push (r); for (int c = 0; c < 2; ++c) for (int k = 0; k < 3; ++k) o[c] += 0.42f * in[(c + k) & 1].tap (time[0] + float (k) * 0.004f * sr + depth * (1 + 0.7f * std::sin (kTwoPi * (phase + float (k) / 3 + 0.25f * float (c))) + 0.3f * std::sin (kTwoPi * (phase * 9 + float (k) / 3)))); break; }
        case Rotary: { phase += step; if (phase >= 1) phase -= 1; const float x = (l + r) * 0.5f, a = std::sin (kTwoPi * phase); in[0].push (x); lp[0] += (x - lp[0]) * 0.15f; for (int c = 0; c < 2; ++c) { const float s = c ? -a : a; o[c] = in[0].tap (time[0] + 0.0007f * sr * (1 + s)) * (1 - depth * 0.45f * (1 - s)) - lp[0] * 0.2f; } break; }
        default: break;
    }
    for (int c = 0; c < 2; ++c) { eqLo[c] += (o[c] - eqLo[c]) * 0.07f; eqHi[c] += (o[c] - eqHi[c]) * 0.55f; const float low = eqLo[c], high = o[c] - eqHi[c]; o[c] += low * (gLo - 1) + high * (gHi - 1); }
    l = i[0] * dry[0] + o[0] * wet[0]; r = i[1] * dry[1] + o[1] * wet[1];
}
void M1Fx::set (const uint8_t* q)
{
    if (std::equal (last.begin(), last.end(), q)) return; std::copy_n (q, 25, last.begin()); const bool one = (q[8] & 3) != 0, two = (q[8] & 12) != 0; unit[0].set (q[0], one ? q[2] : 0, one ? q[3] : 0, q + 9, rate); unit[1].set (q[1], two ? q[4] : 0, two ? q[5] : 0, q + 17, rate); serial = (q[8] & 0x10) != 0; auto pan = [] (int v) { return v > 0 ? 1.0f : 1.0f; }; outC = pan (q[6]); outD = pan (q[7]);
}
void M1Fx::process (float* ab, const float* cd)
{
    float l = ab[0], r = ab[1], c = cd[0] * outC, d = cd[1] * outD; unit[0].run (l, r, rate); if (serial) { l += c; r += d; unit[1].run (l, r, rate); } else { unit[1].run (c, d, rate); l += c; r += d; } ab[0] = l; ab[1] = r;
}
}
