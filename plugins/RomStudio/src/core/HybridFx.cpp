#include "HybridFx.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace hybrid
{
namespace
{
constexpr float kRate = 44100, kPi = 3.14159265f;
float clamp1 (float x) { return std::clamp (x, 0.0f, 1.0f); }
struct Line
{
    std::vector<float> b; int w = 0; void size (int n) { int s = 1; while (s < n + 4) s *= 2; b.assign ((size_t) s, 0.0f); w = 0; } void clear() { std::fill (b.begin(), b.end(), 0.0f); }
    void put (float x) { b[(size_t) w] = x; w = (w + 1) & ((int) b.size() - 1); } float at (int n) const { return b[(size_t) ((w - 1 - n) & ((int) b.size() - 1))]; }
    float at (float n) const { const int i = (int) n; const float f = n - (float) i, a = at (i), c = at (i + 1); return a + (c - a) * f; }
};
struct Allpass { Line l; int n = 100; void size (int k) { n = k; l.size (k + 2); } float run (float x, float g) { const float d = l.at (n - 1), y = d - g * x; l.put (x + g * y); return y; } };
struct One { float z = 0; float lp (float x, float k) { z += k * (x - z); return z; } float hp (float x, float k) { z += k * (x - z); return x - z; } };
float pole (float hz) { return 1 - std::exp (-2 * kPi * std::min (hz, 20000.0f) / kRate); }
struct Svf      // paso bajo/banda resonante (TPT)
{
    float a = 0, b = 0; void run (float x, float hz, float q, float& lp, float& bp) { const float g = std::tan (kPi * std::min (hz, 20000.0f) / kRate), k = 1 / q, h = 1 / (1 + g * (g + k)), v1 = (a + g * (x - b)) * h, v2 = b + g * v1; a = 2 * v1 - a; b = 2 * v2 - b; lp = v2; bp = v1; }
};
struct Shelf { float c[5] { 1, 0, 0, 0, 0 }, z[2][2] {}; void bell (float hz, float q, float db, int type) { const float A = std::pow (10.0f, db / 40), w = 2 * kPi * std::min (hz, 20000.0f) / kRate, cs = std::cos (w), al = std::sin (w) / (2 * q); float b0, b1, b2, a0, a1, a2;
        if (type == 0) { b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A; } else { const float s = 2 * std::sqrt (A) * al, e = type < 0 ? 1.0f : -1.0f; b0 = A * ((A + 1) - e * (A - 1) * cs + s); b1 = e * 2 * A * ((A - 1) - e * (A + 1) * cs); b2 = A * ((A + 1) - e * (A - 1) * cs - s); a0 = (A + 1) + e * (A - 1) * cs + s; a1 = -e * 2 * ((A - 1) + e * (A + 1) * cs); a2 = (A + 1) + e * (A - 1) * cs - s; }
        c[0] = b0 / a0; c[1] = b1 / a0; c[2] = b2 / a0; c[3] = a1 / a0; c[4] = a2 / a0; }
    float run (float x, int ch) { const float y = c[0] * x + z[ch][0]; z[ch][0] = c[1] * x - c[3] * y + z[ch][1]; z[ch][1] = c[2] * x - c[4] * y; return y; } };
struct Lfo { float p = 0; float run (float hz) { p += hz / kRate; if (p >= 1) p -= 1; return p; } static float sine (float q) { return std::sin (2 * kPi * q); } static float tri (float q) { q -= std::floor (q); return q < 0.5f ? 4 * q - 1 : 3 - 4 * q; } };

// red de 8 retardos con difusion a la entrada, amortiguado arriba y abajo, y afinacion que se mueve (DETUNE)
struct Reverb
{
    Line pre, d[8]; Allpass in[2][4]; One damp[8], low[8], band[2]; Line early; Lfo lfo; float scale = 1; int len[8] {}; float fb[8] {};
    float rt = 1.5f, lowGain = 0, diff = 0.6f, dampK = 0.5f, bandK = 1, rate = 0.5f, depth = 0, earlyLevel = 0; int preLen = 0; bool reverse = false; float gate = 0, gateEnv = 0;
    void make (float size) { scale = size; static constexpr int n[8] = { 1557, 1949, 2339, 2741, 3163, 3511, 3889, 4297 }, a[2][4] = { { 142, 107, 379, 277 }, { 151, 113, 397, 263 } }; for (int i = 0; i < 8; ++i) { len[i] = (int) ((float) n[i] * size); d[i].size (len[i] + 64); } for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) in[c][i].size (a[c][i]); pre.size (44100); early.size (8000); }
    void update() { for (int i = 0; i < 8; ++i) fb[i] = std::pow (10.0f, -3 * (float) len[i] / kRate / std::max (0.05f, rt)); }
    void clear() { for (auto& x : d) x.clear(); pre.clear(); early.clear(); for (auto& c : in) for (auto& x : c) x.l.clear(); }
    void run (float l, float r, float& ol, float& orr)
    {
        pre.put ((l + r) * 0.5f); const float side = (l - r) * 0.25f; float x = band[0].lp (pre.at (preLen), bandK); early.put (x); float e1 = 0, e2 = 0; if (earlyLevel > 0) { e1 = early.at (397) * 0.8f + early.at (983) * 0.6f - early.at (1811) * 0.45f; e2 = early.at (503) * 0.8f - early.at (1201) * 0.6f + early.at (2203) * 0.45f; }
        float a = x + side, b = x - side; for (int i = 0; i < 4; ++i) { a = in[0][i].run (a, diff * (i < 2 ? 0.75f : 0.62f)); b = in[1][i].run (b, diff * (i < 2 ? 0.75f : 0.62f)); }
        const float q = lfo.run (rate); float y[8]; for (int i = 0; i < 8; ++i) { const float m = depth > 0 ? depth * (1 + Lfo::sine (q + (float) i * 0.125f)) : 0; y[i] = depth > 0 ? d[i].at ((float) (len[i] - 40) + m) : d[i].at (len[i] - 40); float h = damp[i].lp (y[i], dampK); const float lo = low[i].lp (h, 0.03f); h += lo * lowGain; y[i] = h * fb[i]; }
        // Hadamard de 8
        float t[8]; for (int i = 0; i < 4; ++i) { t[i] = y[i] + y[i + 4]; t[i + 4] = y[i] - y[i + 4]; } float u[8]; for (int g = 0; g < 8; g += 4) for (int i = 0; i < 2; ++i) { u[g + i] = t[g + i] + t[g + i + 2]; u[g + i + 2] = t[g + i] - t[g + i + 2]; } for (int g = 0; g < 8; g += 2) { t[g] = u[g] + u[g + 1]; t[g + 1] = u[g] - u[g + 1]; }
        for (int i = 0; i < 8; ++i) d[i].put (std::clamp (t[i] * 0.35355339f + (i & 1 ? b : a) * 0.5f, -4.0f, 4.0f) + 1e-20f);
        ol = (y[0] - y[2] + y[4] - y[6]) * 0.55f + e1 * earlyLevel; orr = (y[1] - y[3] + y[5] - y[7]) * 0.55f + e2 * earlyLevel;
        if (gate > 0) { const float in2 = std::max (std::abs (l), std::abs (r)); if (in2 > 0.02f) gateEnv = gate; else gateEnv -= 1 / kRate; const float g = gateEnv <= 0 ? 0.0f : reverse ? std::min (1.0f, 1.15f - gateEnv / gate) : 1.0f; hold.lp (g, 0.01f); ol *= hold.z; orr *= hold.z; }
    }
    One hold;
};
struct Mod      // chorus, flanger, phaser
{
    Line l, r; Lfo lfo; float fl = 0, fr = 0, z[2][8] {}, pan = 0; void make() { l.size (4096); r.size (4096); } void clear() { l.clear(); r.clear(); fl = fr = 0; std::memset (z, 0, sizeof (z)); }
    void sweep (float x, float y, float hz, float centre, float depth, float feed, float& a, float& b) { const float q = lfo.run (hz); l.put (x + fl * feed); r.put (y + fr * feed); fl = l.at (std::max (1.0f, centre + depth * Lfo::sine (q))); fr = r.at (std::max (1.0f, centre + depth * Lfo::sine (q + 0.25f))); a = fl; b = fr; }
    void phase (float x, float y, float hz, float centre, float width, float feed, int stages, float& a, float& b) { const float q = lfo.run (hz); float in[2] = { x, y }, out[2]; for (int c = 0; c < 2; ++c) { const float f = std::clamp (centre * std::pow (2.0f, width * Lfo::tri (q + (c ? 0.25f : 0))), 40.0f, 14000.0f), t = std::tan (kPi * f / kRate), k = (t - 1) / (t + 1); float s = in[c] + (c ? fr : fl) * feed; for (int i = 0; i < stages; ++i) { const float o = k * s + z[c][i]; z[c][i] = s - k * o; s = o; } (c ? fr : fl) = std::tanh (s); out[c] = s; } a = out[0]; b = out[1]; }
};
struct Shift      // cambio de tono con dos cabezales cruzados
{
    Line l, r; float p = 0; void make() { l.size (8192); r.size (8192); } void clear() { l.clear(); r.clear(); }
    void run (float x, float y, float cents, float& a, float& b) { l.put (x); r.put (y); const float w = 2048; p += (1 - std::pow (2.0f, cents / 1200)) / w; p -= std::floor (p); float q = p + 0.5f; q -= std::floor (q); const float g = std::sin (kPi * p), h = std::sin (kPi * q); a = l.at (1 + p * w) * g * g + l.at (1 + q * w) * h * h; b = r.at (1 + p * w) * g * g + r.at (1 + q * w) * h * h; }
};
struct Comp { float env = 0, g = 1; float run (float x, float th, float ratio) { const float a = std::abs (x); env = a > env ? env + 0.02f * (a - env) : env * 0.9997f; const float want = env > th ? std::pow (env / th, 1 / ratio - 1) : 1; g += 0.05f * (want - g); return g; } };
float drive (float x, float gain) { const float y = x * gain; return std::tanh (y + 0.18f * y * std::abs (y)); }
}

int FxAlgo::find (const char* n) const { for (size_t i = 0; i < params.size(); ++i) if (std::strcmp (params[i].name, n) == 0) return (int) i; return -1; }
int fxByName (const std::string& n) { const auto& a = fxAlgos(); for (size_t i = 0; i < a.size(); ++i) if (n == a[i].name) return (int) i; return 0; }
int fxAim (const FxAlgo& a, int i, const std::vector<int>& v) { if (i < 1 || i >= (int) a.params.size() || std::strcmp (a.params[(size_t) i].unit, "%") != 0 || a.rom == 0) return -1; int d = i; while (d >= 0 && std::strncmp (a.params[(size_t) d].name, "DST", 3) != 0) --d; if (d < 0 || d >= (int) v.size()) return -1; const int to = v[(size_t) d]; return to >= 0 && to < d ? to : -1; }
std::string fxText (const FxAlgo& a, int i, const std::vector<int>& v) { if (i < 0 || i >= (int) v.size()) return {}; const int to = fxAim (a, i, v); if (to < 0) return fxText (a, i, v[(size_t) i]); const auto& p = a.params[(size_t) to]; return fxText (a, to, p.lo + (int) std::lround ((double) v[(size_t) i] * (p.hi - p.lo) / 1000)); }
std::string fxText (const FxAlgo& a, int i, int x)
{
    if (i < 0 || i >= (int) a.params.size()) return {}; const auto& p = a.params[(size_t) i]; const std::string u = p.unit; char t[40];
    if (u.rfind ("=", 0) == 0) { size_t at = 1; for (int k = 0; k < x; ++k) { const size_t n = u.find ('|', at); if (n == std::string::npos) break; at = n + 1; } return u.substr (at, u.find ('|', at) - at); }
    if (u == "s/100") std::snprintf (t, sizeof (t), "%.2f s", x / 100.0); else if (u == "Hz/10") std::snprintf (t, sizeof (t), "%.1f Hz", x / 10.0); else if (u == "ct") std::snprintf (t, sizeof (t), "%+.2f", x / 100.0); else if (u == "pan") { if (x == 0) return "C"; std::snprintf (t, sizeof (t), "%d%c", std::abs (x), x < 0 ? 'L' : 'R'); } else if (u == "Hz" && x >= 1000) std::snprintf (t, sizeof (t), "%.1f kHz", x / 1000.0); else if (p.lo < 0) std::snprintf (t, sizeof (t), "%+d%s%s", x, u.empty() ? "" : " ", u.c_str()); else std::snprintf (t, sizeof (t), "%d%s%s", x, u.empty() ? "" : " ", u.c_str()); return t;
}

struct FxUnit::Dsp
{
    enum Kind { Rev, Delays, ChoRev, PhaRev, FlaRev, Roto, ChoRevDdl, CmpDist, DistCho, WahDist, Room, Three, DistRing, Bands, Modulation, Echo, XlRev };
    Kind kind = Rev; Reverb rev; Mod mod; Shift shift; Line dl, dr; Lfo lfo, lfo2; Comp comp; Svf f1, f2; One a1, a2, b1, b2, c1, c2, band1, band2, band3, band4; Shelf eq[4]; float fast = 0, x1 = 0, x2 = 0, horn = 0, hornAt = 0, drumAt = 0, env = 0; bool full = true; int age = 0, retune = 0;
    std::array<float, 48> p {}; std::array<int, 48> at {}; const FxAlgo* a = nullptr; std::vector<int>* vals = nullptr; float modSrc = 0;
    Dsp() { rev.make (1); mod.make(); shift.make(); dl.size (131072); dr.size (131072); }
    void clear() { rev.clear(); mod.clear(); shift.clear(); dl.clear(); dr.clear(); x1 = x2 = env = 0; f1 = f2 = {}; a1 = a2 = b1 = b2 = c1 = c2 = band1 = band2 = band3 = band4 = {}; for (auto& e : eq) std::memset (e.z, 0, sizeof (e.z)); }
    float get (const char* n, float otherwise = 0) const { const int i = a->find (n); return i < 0 ? otherwise : (float) (*vals)[(size_t) i]; }
    float n99 (const char* n, float otherwise = 0) const { return get (n, otherwise * 99) / 99; }
    // todos los valores que usa process, ya en sus unidades
    float mix1 = 0, mix2 = 0, mix3 = 0, rate = 1, amt = 0, feed = 0, wet = 1, t[6] {}, fbk[3] {}, vol[3] {}, pl[3] {}, pr[3] {}, gin = 1, gout = 1, th = 1, lpf = 20000, hpf = 10, q = 1, centre = 400, width = 1, fastHz = 7, slowHz = 1, inertia = 1, sys = 0, level = 1; int type = 0, fastOn = 0, target = 0; float modAmt = 0, modLo = 0, modHi = 0;
    void update()
    {
        const std::string n = a->name; kind = n == "DUAL DELAYS" || n == "44KHZ DELAYS" ? Delays : n == "CHORUS+REVRB" ? ChoRev : n == "PHASER+REVRB" ? PhaRev : n == "FLANGER+REV" ? FlaRev : n == "ROT.SPKR+REV" ? Roto : n == "CHOR+REV+DDL" ? ChoRevDdl : n == "CMP+DIST+REV" ? CmpDist : n == "DIST+CHO+REV" ? DistCho : n == "WAH+DIST+REV" ? WahDist : n == "SMALL ROOM" || n == "LARGE ROOM" ? Room : n == "DELAY x3" ? Three : n == "DIST / RING MOD" ? DistRing : n == "4-BAND FILTER" ? Bands : n == "MODULATION" ? Modulation : n == "ECHO" ? Echo : n == "REVERB" ? XlRev : Rev;
        full = n.rfind ("44KHZ", 0) == 0 || kind >= Three;      // la ASR trabaja a 30 kHz en los demas
        if (kind != Delays && kind != Three && kind < DistRing)
        {
            const float dec = kind == Room ? 0 : n99 ("DECAY"), size = n == "LARGE ROOM" ? 1.5f : n == "SMALL ROOM" ? 0.55f : n == "ROOM REVERB" ? 0.7f : kind == Rev ? 1.35f : 1.0f; if (size != rev.scale) { rev.make (size); rev.clear(); }
            rev.rt = kind == Room ? get ("DECAY") / 100 : (n == "ROOM REVERB" ? 0.15f : 0.35f) * std::pow (n == "ROOM REVERB" ? 20.0f : 45.0f, dec); rev.lowGain = std::clamp (get ("LF DECAY") / 99 * 0.35f, -0.5f, 0.12f); rev.diff = n99 ("DIFFUSION", kind == Room ? n99 ("DIFFUS 1", 0.6f) : 0.6f); rev.dampK = pole (18000 * std::pow (0.035f, n99 ("HF DAMPING"))); rev.bandK = pole (400 * std::pow (45.0f, n99 ("HF BANDWIDTH", 1))); rev.rate = 0.05f + n99 ("DETUNE RATE") * 3; rev.depth = n99 ("DETUNE AMT") * 30; rev.preLen = (int) (std::min (900.0f, get ("PRE-DELAY")) * 44.1f); rev.earlyLevel = n99 ("EARLY LEVEL", kind == Room ? 0.3f : kind == Rev ? 0.25f : 0.2f); rev.gate = 0; rev.update();
            mix1 = n99 ("BUS1 MIX"); mix2 = n99 ("BUS2 MIX"); mix3 = n99 ("BUS3 MIX");
        }
        switch (kind)
        {
            case Delays: mix1 = n99 ("BUS1 MIX"); mix2 = n99 ("BUS2 MIX"); mix3 = 0; fbk[0] = n99 ("BUS1 FEEDBACK"); fbk[1] = n99 ("BUS2 FEEDBACK"); t[0] = get ("BUS1 TIME L"); t[1] = get ("BUS1 TIME R"); t[2] = get ("BUS2 TIME L"); t[3] = get ("BUS2 TIME R"); break;
            case ChoRev: case ChoRevDdl: case DistCho: rate = 0.05f + n99 ("CHORUS RATE") * n99 ("CHORUS RATE") * 8; amt = n99 ("CHORUS AMT") * 260; wet = n99 ("CHORUS MIX"); feed = n99 ("CHORUS FEEDBACK") * 0.9f; t[0] = get ("DDL TIME L"); t[1] = get ("DDL TIME R"); fbk[0] = n99 ("DDL FEEDBACK"); mix3 = n99 (kind == ChoRevDdl ? "DDL MIX" : "BUS3 MIX"); if (kind == DistCho) { gin = 1 + std::pow (n99 ("DIST GAIN IN"), 2.0f) * 80; gout = n99 ("DIST GAIN OUT"); lpf = 80 * std::pow (150.0f, n99 ("DIST FILTER FC")); q = 0.6f + n99 ("DIST FILTER Q") * 9; level = n99 ("DIST MIX"); mix1 = n99 ("CHOR INTO REV"); mix2 = n99 ("DIST INTO CHOR"); } break;
            case PhaRev: rate = 0.03f + std::pow (n99 ("PHASE RATE"), 2.0f) * 10; centre = 300 * std::pow (16.0f, n99 ("PHASE CENTER")); width = n99 ("PHASE WIDTH") * 2.2f; feed = n99 ("PHASE FEEDBACK") * 0.9f; wet = n99 ("PHASE DEPTH"); break;
            case FlaRev: rate = 0.03f + std::pow (n99 ("FLANGE RATE"), 2.0f) * 10; centre = 20 + n99 ("FLANGE CENTER") * 500; width = n99 ("FLANGE WIDTH") * centre * 0.95f; feed = n99 ("FLANGE FEEDBACK") * 0.93f; wet = n99 ("FLANGE DEPTH"); break;
            case Roto: fastHz = 1 + n99 ("ROTOR FAST") * 8; slowHz = 0.1f + n99 ("ROTOR SLOW") * 3; inertia = 1 / (kRate * (0.05f + n99 ("ROTOR INERTIA") * 3)); gin = 1 + std::pow (n99 ("DIST GAIN IN"), 2.0f) * 60; gout = n99 ("DIST GAIN OUT"); level = 0.3f + n99 ("SPEAKER GAIN") * 1.6f; lpf = 500 * std::pow (30.0f, n99 ("DIST FILTER")); fastOn = (int) get ("FAST-SLOW"); break;
            case CmpDist: case WahDist: th = std::max (0.01f, std::pow (10.0f, (n99 ("COMP THRESHOLD") * 40 - 40) / 20)); gin = 1 + std::pow (n99 ("DIST GAIN IN"), 2.0f) * 90; gout = n99 ("DIST GAIN OUT"); lpf = 300 * std::pow (50.0f, n99 ("DIST LPF", 0.9f)); hpf = 20 * std::pow (60.0f, n99 ("DIST HPF")); rate = 0.03f + n99 ("DIST FLANGE RATE") * 4; sys = n99 ("SYSTEM FEEDBACK") * 0.5f; centre = 250 * std::pow (12.0f, n99 ("WAH CENTER")); width = n99 ("WAH RANGE") * 3.4f; break;
            case Room: for (int i = 0; i < 2; ++i) { t[i] = get (i ? "REFL2 TIME" : "REFL1 TIME"); fbk[i] = n99 (i ? "REFL2 LEVEL" : "REFL1 LEVEL"); vol[i] = n99 (i ? "REFL2 SEND" : "REFL1 SEND"); } level = n99 ("PRIMARY SEND", 1); mix3 = 0; break;
            case Three: for (int i = 0; i < 3; ++i) { const std::string k = "DELAY " + std::to_string (i + 1); vol[i] = get ((k + " VOL").c_str()) / 100; const float s = get ((k + " PAN").c_str()) / 50; pl[i] = std::min (1.0f, 1 - s); pr[i] = std::min (1.0f, 1 + s); t[i] = get ((k + " TIME").c_str()); fbk[i] = get ((k + " FDBK").c_str()) / 100; } break;
            case DistRing: gin = 1 + std::pow (n99 ("DIST GAIN"), 2.0f) * 90; level = n99 ("DIST LEVEL"); rate = get ("RING FREQ"); wet = get ("RING DEPTH") / 100; break;
            case Bands: eq[0].bell (get ("HIGH FREQ"), 0.7f, get ("HIGH GAIN"), 1); eq[3].bell (get ("LOW FREQ"), 0.7f, get ("LOW GAIN"), -1); break;
            case Modulation: type = (int) get ("TYPE"); rate = get ("SPEED") / 10; amt = n99 ("DEPTH"); feed = get ("FEEDBACK") / 100 * 0.95f; t[0] = get ("DELAY"); level = get ("TUNE"); wet = get ("MIX") / 100; break;
            case Echo: type = (int) get ("TYPE"); fbk[0] = get ("FEEDBACK") / 100; t[0] = std::max (1.0f, get ("TIME")); width = get ("L/R OFFSET") / 100; lpf = get ("HF DAMPING"); level = get ("LEVEL") / 100; break;
            case XlRev: { type = (int) get ("TYPE"); static constexpr float sz[8] = { 1.3f, 1.6f, 0.9f, 1.1f, 0.6f, 0.8f, 0.5f, 0.9f }; if (sz[type] != rev.scale) { rev.make (sz[type]); rev.clear(); } rev.rt = std::max (0.1f, get ("DECAY TIME") / 100); rev.diff = n99 ("DIFFUSION"); rev.dampK = pole (get ("HF DAMPING")); rev.bandK = 1; rev.lowGain = -0.3f * std::min (1.0f, get ("LF DAMPING") / 500); rev.preLen = (int) (get ("PRE-DELAY") * 44.1f); rev.rate = 0.6f; rev.depth = 4; rev.earlyLevel = 0.3f; rev.gate = type >= 5 ? std::max (0.06f, rev.rt * 0.35f) : 0; rev.reverse = type == 7; if (type >= 5) rev.rt *= 2; rev.update(); level = get ("LEVEL") / 100; break; }
            case Rev: break;
        }
        target = (int) get ("MOD SRC"); modAmt = n99 ("MOD AMT");
    }
    void process (const float* in, float* out, float wheel, bool insert)
    {
        const float b1l = in[0], b1r = in[1], b2l = in[2], b2r = in[3], b3l = in[4], b3r = in[5]; float l = 0, r = 0, w1 = 0, w2 = 0; const float m = target == 1 ? modAmt * wheel : 0;
        const auto dry = [&] (float k1, float k2, float k3) { if (insert) { l += b1l * (1 - k1) + b2l * (1 - k2) + b3l * (1 - k3); r += b1r * (1 - k1) + b2r * (1 - k2) + b3r * (1 - k3); } };
        switch (kind)
        {
            case Rev: { const float k = clamp1 (mix1 + m); rev.run (b1l * k + b2l * mix2 + b3l * mix3, b1r * k + b2r * mix2 + b3r * mix3, l, r); l *= 1.6f; r *= 1.6f; dry (k, mix2, mix3); break; }
            case Room: { dl.put ((b1l + b2l) * 0.5f + (b1r + b2r) * 0.5f); const float e1 = dl.at (t[0] * 44.1f), e2 = dl.at (t[1] * 44.1f), k = clamp1 (mix1 + m), x = b1l * k + b2l * mix2, y = b1r * k + b2r * mix2, s = e1 * vol[0] + e2 * vol[1]; rev.run (x * level + s, y * level + s, l, r); l = l * 1.6f + (e1 * fbk[0] * 0.9f + e2 * fbk[1] * 0.4f) * k; r = r * 1.6f + (e1 * fbk[0] * 0.4f + e2 * fbk[1] * 0.9f) * k; dry (k, mix2, 0); break; }
            case Delays:
            {
                // dos retardos estereo, uno por bus; comparten la memoria con cuatro tramos
                const auto tap = [&] (Line& z, int off, float ms) { return z.at ((float) off + std::min (ms * 44.1f, 130000.0f)); }; feedInto (dl, b1l, tapFb[0] * fbk[0]); feedInto (dr, b1r, tapFb[1] * fbk[0]); tapFb[0] = tap (dl, 0, t[0]); tapFb[1] = tap (dr, 0, t[1]);
                d2l.put (b2l + tapFb[2] * fbk[1]); d2r.put (b2r + tapFb[3] * fbk[1]); tapFb[2] = d2l.at (std::min (t[2] * 44.1f, 130000.0f)); tapFb[3] = d2r.at (std::min (t[3] * 44.1f, 130000.0f));
                const float k = clamp1 (mix1 + m); l = tapFb[0] * k + tapFb[2] * mix2; r = tapFb[1] * k + tapFb[3] * mix2; dry (k * 0.5f, mix2 * 0.5f, 0); break;
            }
            case ChoRev: case ChoRevDdl:
            {
                const float k = clamp1 (wet + m); mod.sweep (b1l, b1r, rate, 520, amt, feed, w1, w2); const float cl = w1 * k, cr = w2 * k; float rl, rr, x = (cl + b1l * (1 - k)) * mix1 + b2l * mix2, y = (cr + b1r * (1 - k)) * mix1 + b2r * mix2; if (kind == ChoRev) { x += b3l * mix3; y += b3r * mix3; } rev.run (x, y, rl, rr); l = cl + rl * 1.6f; r = cr + rr * 1.6f;
                if (kind == ChoRevDdl) { dl.put (b3l + tapFb[0] * fbk[0]); dr.put (b3r + tapFb[1] * fbk[0]); tapFb[0] = dl.at (t[0] * 44.1f); tapFb[1] = dr.at (t[1] * 44.1f); l += tapFb[0] * mix3; r += tapFb[1] * mix3; } dry (k, mix2, 0); break;
            }
            case PhaRev: case FlaRev:
            {
                const float f = std::clamp (feed + m, -0.95f, 0.95f); if (kind == PhaRev) mod.phase (b1l, b1r, rate, centre, width, f, 6, w1, w2); else mod.sweep (b1l, b1r, rate, centre + 10, width, f, w1, w2);
                // el efecto es la suma con el original: en envio se manda tambien
                const float cl = (b1l + w1 * wet) * 0.6f, cr = (b1r + w2 * wet) * 0.6f; float rl, rr; rev.run (cl * mix1 + b2l * mix2, cr * mix1 + b2r * mix2, rl, rr); l = cl + rl * 1.6f; r = cr + rr * 1.6f; dry (1, mix2, 0); break;
            }
            case Roto:
            {
                const float want = (fastOn == 1 || (fastOn == 2 && wheel > 0.5f)) ? 1.0f : 0.0f; fast += (want > fast ? inertia : -inertia); fast = clamp1 (fast); if (std::abs (want - fast) < inertia * 1.5f) fast = want; const float hz = slowHz + (fastHz - slowHz) * fast; hornAt += hz / kRate; if (hornAt >= 1) hornAt -= 1; drumAt += hz * 0.83f / kRate; if (drumAt >= 1) drumAt -= 1;
                float x = a1.lp (drive ((b1l + b1r) * 0.5f, gin) * gout * 2 + (b1l + b1r) * 0.5f * (1 - clamp1 ((gin - 1) * 0.3f)), pole (lpf)) * level; const float lo = b1.lp (x, pole (800)), hi = x - lo; dl.put (hi); dr.put (lo); const float h = Lfo::sine (hornAt), u = Lfo::sine (hornAt + 0.25f), dq = Lfo::sine (drumAt);
                l = dl.at (40 + 18 * h) * (0.65f + 0.35f * u) + dr.at (40 + 6 * dq) * (0.85f + 0.15f * dq); r = dl.at (40 - 18 * h) * (0.65f - 0.35f * u) + dr.at (40 - 6 * dq) * (0.85f - 0.15f * dq); float rl, rr; rev.run (l * mix1 + b2l * mix2, r * mix1 + b2r * mix2, rl, rr); l += rl * 1.6f; r += rr * 1.6f; dry (1, mix2, 0); break;
            }
            case CmpDist: case WahDist:
            {
                const float mono = (b1l + b1r) * 0.5f + x1 * (sys + m * 0.4f), g = comp.run (mono, th, 6); float x = mono * g / std::sqrt (th);
                if (kind == WahDist) { env = std::max (std::abs (mono), env * 0.9996f); float lp, bp; f1.run (x, std::clamp (centre * std::pow (2.0f, width * std::min (1.0f, env * 1.5f + (target == 1 ? wheel : 0))), 120.0f, 9000.0f), 4.5f, lp, bp); x = bp * 0.9f + lp * 0.25f; }
                x = drive (x, gin) * gout * 1.5f; x = a1.lp (x, pole (lpf)); x = a2.hp (x, pole (hpf)); float u = x, v = x; if (kind == CmpDist && rate > 0.035f) { mod.sweep (x, x, rate, 90, 60, 0.3f, w1, w2); u = (x + w1) * 0.6f; v = (x + w2) * 0.6f; } x1 = std::tanh (x); float rl, rr; rev.run (u * mix1 + b2l * mix2, v * mix1 + b2r * mix2, rl, rr); l = u + rl * 1.6f; r = v + rr * 1.6f; dry (1, mix2, 0); break;
            }
            case DistCho:
            {
                const float mono = (b1l + b1r) * 0.5f; float lp, bp; f1.run (drive (mono, gin) * gout * 2, std::clamp (lpf * std::pow (2.0f, m * 4), 60.0f, 15000.0f), q, lp, bp); const float x = lp * level + mono * (1 - level), cl0 = x * mix2 + b2l, cr0 = x * mix2 + b2r; mod.sweep (cl0, cr0, rate, 520, amt, 0, w1, w2); const float cl = w1 * wet + cl0 * (1 - wet) * (insert ? 1.0f : mix2), cr = w2 * wet + cr0 * (1 - wet) * (insert ? 1.0f : mix2); float rl, rr; rev.run (cl * mix1 + b3l * mix3, cr * mix1 + b3r * mix3, rl, rr); l = cl + x * (1 - mix2) + rl * 1.6f; r = cr + x * (1 - mix2) + rr * 1.6f; dry (1, 1, mix3); break;
            }
            case Three:
            {
                // un solo camino de retardo con tres lecturas: la realimentacion de cada una vuelve a las tres
                const float x = b1l + b2l + b3l, y = b1r + b2r + b3r; float fl = 0, fr = 0; for (int i = 0; i < 3; ++i) { const float u = dl.at (t[i] * 44.1f), v = dr.at (t[i] * 44.1f); l += u * vol[i] * pl[i]; r += v * vol[i] * pr[i]; fl += u * fbk[i]; fr += v * fbk[i]; } dl.put (std::clamp (x + fl, -2.0f, 2.0f)); dr.put (std::clamp (y + fr, -2.0f, 2.0f)); dry (0, 0, 0); break;
            }
            case DistRing: { const float x = b1l + b2l + b3l, y = b1r + b2r + b3r, c = Lfo::sine (lfo.run (rate)), k = 1 - wet + wet * c, e = gin > 1.001f ? 1.0f / std::tanh (std::min (3.0f, gin * 0.5f)) : 1; l = (gin > 1.001f ? drive (x, gin) * 0.6f * e : x) * level * k; r = (gin > 1.001f ? drive (y, gin) * 0.6f * e : y) * level * k; break; }
            case Bands:
            {
                const float s1 = Lfo::sine (lfo.run (get ("MID1 F-MOD") / 10)), s2 = Lfo::sine (lfo2.run (get ("MID2 F-MOD") / 10)); if (--retune < 0) { retune = 31; eq[1].bell (std::clamp (get ("MID1 FREQ") * std::pow (2.0f, s1 * n99 ("MID1 DEPTH") * 2), 40.0f, 18000.0f), 6 - 5.6f * n99 ("MID1 Q"), get ("MID1 GAIN"), 0); eq[2].bell (std::clamp (get ("MID2 FREQ") * std::pow (2.0f, s2 * n99 ("MID2 DEPTH") * 2), 40.0f, 18000.0f), 6 - 5.6f * n99 ("MID2 Q"), get ("MID2 GAIN"), 0); }
                l = b1l + b2l + b3l; r = b1r + b2r + b3r; for (auto& e : eq) { l = e.run (l, 0); r = e.run (r, 1); } break;
            }
            case Modulation:
            {
                const float x = b1l + b2l + b3l, y = b1r + b2r + b3r; float a0 = 0, b0 = 0;
                if (type == 0) { mod.phase (x, y, rate, 700, amt * 2, feed, 6, a0, b0); a0 = (x + a0) * 0.6f; b0 = (y + b0) * 0.6f; } else if (type == 1) { mod.sweep (x, y, rate, 130, amt * 120, feed, a0, b0); a0 = (x + a0) * 0.6f; b0 = (y + b0) * 0.6f; } else if (type == 2) { mod.sweep (x, y, rate, 620, amt * 300, feed, a0, b0); a0 = (x + a0) * 0.6f; b0 = (y + b0) * 0.6f; }
                else if (type == 3) { hornAt += rate / kRate; if (hornAt >= 1) hornAt -= 1; dl.put ((x + y) * 0.5f); const float h = Lfo::sine (hornAt), u = Lfo::sine (hornAt + 0.25f); a0 = dl.at (60 + amt * 40 * h) * (0.7f + 0.3f * u); b0 = dl.at (60 - amt * 40 * h) * (0.7f - 0.3f * u); }
                else if (type == 4) { mod.sweep (x, y, rate, 200, amt * 90, 0, a0, b0); const float s = mod.lfo.p, g = Lfo::sine (s); const float mono = (a0 + b0) * 0.5f; a0 = mono * std::sqrt (0.5f - 0.5f * g); b0 = mono * std::sqrt (0.5f + 0.5f * g); a0 *= 1.3f; b0 *= 1.3f; }
                else { const float fl = type == 6 ? x1 * feed : 0, fr = type == 6 ? x2 * feed : 0; shift.run (x + fl, y + fr, level, a0, b0); dl.put (a0); dr.put (b0); if (type == 6) { a0 = dl.at (1 + t[0] * 44.1f); b0 = dr.at (1 + t[0] * 44.1f); } x1 = std::tanh (a0); x2 = std::tanh (b0); }
                l = a0 * wet + (insert ? x * (1 - wet) : 0); r = b0 * wet + (insert ? y * (1 - wet) : 0); break;
            }
            case Echo:
            {
                float x = b1l + b2l + b3l, y = b1r + b2r + b3r; const float n = t[0] * 44.1f, nl = std::max (1.0f, n * (width < 0 ? 1 + width * 0.9f : 1)), nr = std::max (1.0f, n * (width > 0 ? 1 - width * 0.9f : 1)); if (type == 0) { y = 0; } else if (type == 1) { x = y = (x + y) * 0.5f; }
                const float u = a1.lp (dl.at (type == 0 ? n : nl), pole (lpf)), v = a2.lp (dr.at (nr), pole (lpf)); if (type == 2) { dl.put (x + v * fbk[0]); dr.put (y + u * fbk[0]); } else { dl.put (x + u * fbk[0]); dr.put (y + v * fbk[0]); } l = u * level; r = (type == 0 ? u : v) * level; if (insert) { l += b1l + b2l + b3l; r += b1r + b2r + b3r; } break;
            }
            case XlRev: rev.run (b1l + b2l + b3l, b1r + b2r + b3r, l, r); l *= 1.6f * level; r *= 1.6f * level; if (insert) { l += b1l + b2l + b3l; r += b1r + b2r + b3r; } break;
        }
        if (! full) { static const float k = pole (14500); l = band2.lp (band1.lp (l, k), k); r = band4.lp (band3.lp (r, k), k); }
        out[0] = l; out[1] = r;
    }
    static void feedInto (Line& z, float x, float f) { z.put (x + f); }
    float tapFb[4] {}; Line d2l, d2r;
};
FxUnit::FxUnit() : d (std::make_unique<Dsp>()) { d->d2l.size (131000); d->d2r.size (131000); choose (0, 0); } FxUnit::~FxUnit() = default;
void FxUnit::choose (int algo, int variation) { const auto& all = fxAlgos(); algo = std::clamp (algo, 0, (int) all.size() - 1); const auto& a = all[(size_t) algo]; variation = std::clamp (variation, 0, (int) a.values.size() - 1); restore (algo, variation, a.values[(size_t) variation]); }
void FxUnit::restore (int algo, int variation, const std::vector<int>& x) { const auto& all = fxAlgos(); algo = std::clamp (algo, 0, (int) all.size() - 1); const auto& a = all[(size_t) algo]; const bool other = algo != now || v.empty(); now = algo; var = variation; v = a.values[0]; for (size_t i = 0; i < v.size() && i < x.size(); ++i) v[i] = std::clamp (x[i], a.params[i].lo, a.params[i].hi); d->a = &a; d->vals = &v; if (other) clear(); d->update(); tell(); }
void FxUnit::set (int i, int x) { if (i < 0 || i >= (int) v.size()) return; const auto& p = fxAlgos()[(size_t) now].params[(size_t) i]; v[(size_t) i] = std::clamp (x, p.lo, p.hi); d->update(); tell(); }
std::function<std::unique_ptr<FxChip>()>& fxChips() { static std::function<std::unique_ptr<FxChip>()> f; return f; }
void FxUnit::live (std::unique_ptr<FxChip> c) { chip = std::move (c); tell(); }
// lo que tarda el sonido directo del bus 1 dentro de cada programa, medido con un impulso: los dinamicos miran 2 ms adelante y los demas casi nada
int FxUnit::late() const { if (! asAsr()) return 0; switch (fxAlgos()[(size_t) now].rom) { case 4: case 7: case 8: case 10: case 12: return kAsrLate + 3; case 5: return kAsrLate + 2; case 36: case 49: return kAsrLate + 5; case 42: case 44: case 45: return kAsrLate + 91; case 43: case 46: case 47: return kAsrLate + 89; default: return kAsrLate; } }
void FxUnit::tell() { const auto& a = fxAlgos()[(size_t) now]; onChip = a.rom > 0; if (chip != nullptr && onChip) chip->want (a, var, v); }      // sin su chip, los 15 primeros suenan con las versiones de este archivo y los demas dejan pasar el sonido
void FxUnit::process (const float* bus, float* out)
{
    const float dry[2] = { bus[0] + bus[2] + bus[4], bus[1] + bus[3] + bus[5] }; if (asAsr())
    {
        lineAt = (lineAt + 1) % 192; auto* l = &line[(size_t) lineAt * 2]; l[0] = dry[0]; l[1] = dry[1]; const auto* o = &line[(size_t) ((lineAt - late() + 192) % 192) * 2]; const float old[2] = { o[0], o[1] }; if (on) { if (--told < 0) { told = 64; chip->controls (wheel, pressure, bend); } if (chip->process (bus, out)) return; } out[0] = old[0]; out[1] = old[1]; return;
    }
    if (fxAlgos()[(size_t) now].rom > 15) { out[0] = dry[0]; out[1] = dry[1]; return; }
    if (! on) { out[0] = out[1] = 0; if (insert) { out[0] = bus[0] + bus[2] + bus[4]; out[1] = bus[1] + bus[3] + bus[5]; } return; } d->process (bus, out, wheel, insert); if (! std::isfinite (out[0] + out[1])) { clear(); out[0] = out[1] = 0; }
}
void FxUnit::clear() { if (chip != nullptr) chip->clear(); d->clear(); for (auto& x : d->tapFb) x = 0; d->d2l.clear(); d->d2r.clear(); } void FxUnit::drop() { clear(); }

void Biquad::shape (float hz, float q, float db, int type, float rate) { const float A = std::pow (10.0f, db / 40), w = 2 * kPi * std::min (hz, rate * 0.45f) / rate, cs = std::cos (w), al = std::sin (w) / (2 * q); float b0, b1, b2, a0, a1, a2; if (type == 0) { b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A; } else { const float s = 2 * std::sqrt (A) * al, e = type < 0 ? 1.0f : -1.0f; b0 = A * ((A + 1) - e * (A - 1) * cs + s); b1 = e * 2 * A * ((A - 1) - e * (A + 1) * cs); b2 = A * ((A + 1) - e * (A - 1) * cs - s); a0 = (A + 1) + e * (A - 1) * cs + s; a1 = -e * 2 * ((A - 1) + e * (A + 1) * cs); a2 = (A + 1) + e * (A - 1) * cs - s; } c[0] = b0 / a0; c[1] = b1 / a0; c[2] = b2 / a0; c[3] = a1 / a0; c[4] = a2 / a0; }
float Biquad::gainAt (float hz, float rate) const { const float w = 2 * kPi * hz / rate, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w); const float nr = c[0] + c[1] * c1 + c[2] * c2, ni = c[1] * s1 + c[2] * s2, dr = 1 + c[3] * c1 + c[4] * c2, di = c[3] * s1 + c[4] * s2; return std::sqrt ((nr * nr + ni * ni) / std::max (1e-12f, dr * dr + di * di)); }
void Eq3::update (float rate) { b[0].shape (lowHz, 0.7f, low, -1, rate); b[1].shape (midHz, midQ, mid, 0, rate); b[2].shape (highHz, 0.7f, high, 1, rate); } void Eq3::process (float* l, float* r, int n) { for (int i = 0; i < n; ++i) { l[i] = b[2].run (b[1].run (b[0].run (l[i], 0), 0), 0); r[i] = b[2].run (b[1].run (b[0].run (r[i], 1), 1), 1); } } float Eq3::dbAt (float hz, float rate) const { return 20 * std::log10 (b[0].gainAt (hz, rate) * b[1].gainAt (hz, rate) * b[2].gainAt (hz, rate) + 1e-9f); }
void MasterComp::process (float* s)
{
    if (! on) { gain = 1; return; } const float a = std::max (std::abs (s[0]), std::abs (s[1])), up = 1 - std::exp (-1 / (kRate * std::max (0.05f, attack) / 1000)), down = 1 - std::exp (-1 / (kRate * std::max (1.0f, release) / 1000)); env += (a > env ? up : down) * (a - env); const float db = 20 * std::log10 (std::max (env, 1e-6f)); gain = db > threshold ? std::pow (10.0f, (threshold - db) * (1 - 1 / ratio) / 20) : 1; const float g = gain * std::pow (10.0f, makeup / 20); s[0] *= g; s[1] *= g;
}
}
