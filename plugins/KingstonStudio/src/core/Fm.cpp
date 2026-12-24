// Voces FM: programas de fabrica y lectura de bancos .syx de Yamaha (formatos publicos VMEM)
#include "core/Project.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace kingston
{
Patch::Patch()
{
    k.fill (0.0f);
    k[kCutoff] = 1; k[kFDecay] = 0.4f; k[kFSustain] = 0.3f; k[kFRelease] = 0.3f;
    k[kDecay] = 0.5f; k[kSustain] = 1; k[kRelease] = 0.15f; k[kTune] = k[kFine] = 0.5f; k[kVelocity] = 0.5f; k[kLfoRate] = 0.6f;
    engineDefaults();
}
void Patch::engineDefaults()
{
    k[kX1] = engine == Engine::Analog ? 0.25f : 0.5f;
    k[kX2] = engine == Engine::Analog ? 0.5f : 0.0f;
    k[kX3] = 0.0f;
}

int timingCorrect (int tick, int step, int length)
{
    return step <= 1 ? tick : ((tick + step / 2) / step * step) % std::max (1, length);
}

const std::vector<Clock>& clocks()
{
    static const std::vector<Clock> c = []
    {
        const std::vector<int> full { 7, 8, 1, 2, 3, 4, 5, 6 }; auto with = [&] (std::initializer_list<int> more) { auto v = full; v.insert (v.end(), more); return v; };
        std::vector<Clock> v {
            { "MPC60 / 3000", 96, {}, { 1, 2, 3, 4, 5, 6, 0 }, "96 por negra, swing 50-75 % de uno en uno" },
            // leido en su sistema 2.6: Autocorrect 1/4 ... 1/32t y HiRes, swing 50 54 58 63 67 71
            { "SP-12 / SP-1200", 48, { 50, 54, 58, 63, 67, 71 }, with ({ 0 }), "48 por negra, swing 50 54 58 63 67 71" },
            // medido con su sistema 2.21; los valores de QUANTIZE, de su manual
            { "OBERHEIM DMX", 48, { 50, 54, 58, 62, 66, 70 }, with ({ 0 }), "48 por negra, swing 50 54 58 62 66 70" },
            // leido en la pantalla de su sistema 3.53 (QUANTIZE TO 1/4 ... 1/64T); no tiene swing propio: aqui se le presta el de la MPC
            { "ENSONIQ ASR-10", 96, {}, with ({ 9, 10, 0 }), "96 por negra, hasta 1/64T; el swing es prestado" },
            // de su manual: 1/4 ... 1/64 y OFF; el swing va en pasos de un pulso (de 24 a 32 de cada 48 en semicorcheas)
            { "ALESIS HR-16", 96, { 50, 52, 54, 56, 58, 60, 63, 65, 67 }, with ({ 9, 0 }), "96 por negra, swing 50-67 % en 8 pasos" },
            { "ROLAND TR-707", 24, { 50, 58, 67, 75 }, { 2, 3, 4, 5 }, "24 por negra, 4 escalas y shuffle de 3 niveles" },
            { "KORG M1", 48, { 50, 54, 58, 63, 67, 71 }, with ({ 0 }), "48 por negra; el swing es prestado, no traia" } };
        for (int i = 50; i <= 75; ++i) { v[0].swings.push_back (i); v[3].swings.push_back (i); }
        return v;
    }();
    return c;
}
int allowedStep (int clock, int index)
{
    const auto& s = clocks()[(size_t) std::clamp (clock, 0, (int) clocks().size() - 1)].steps; int best = s[0]; index = std::clamp (index, 0, kNumSteps - 1);
    for (int x : s) if (std::abs (kTimingSteps[x] - kTimingSteps[index]) < std::abs (kTimingSteps[best] - kTimingSteps[index])) best = x; return best;
}
float nearestSwing (int clock, float s)
{
    const auto& w = clocks()[(size_t) std::clamp (clock, 0, (int) clocks().size() - 1)].swings;
    int best = w[0]; for (int x : w) if (std::abs ((float) x - s) < std::abs ((float) best - s)) best = x;
    return (float) best;
}

int swungTick (int tick, const Project& p)
{
    const int grid = kPpq / clocks()[(size_t) std::clamp (p.clock, 0, (int) clocks().size() - 1)].ppq;      // la maquina solo sabe caer en sus ticks
    const int half = p.swing8 ? kTicks16 * 2 : kTicks16, pair = half * 2, pos = tick % pair, base = tick - pos;
    const int at = (int) std::lround ((float) pair * nearestSwing (p.clock, p.swing) / 100.0f / (float) grid) * grid;   // donde cae la segunda
    const float x = pos < half ? (float) (pos * at) / (float) half : (float) at + (float) ((pos - half) * (pair - at)) / (float) half;
    return base + (int) std::lround (x / (float) grid) * grid;
}

namespace
{
    FmOp op (float ratio, int level, int r1, int r2, int r3, int r4, int l2, int l3, int vel = 2, int wave = 0, float det = 0)
    {
        FmOp o;
        o.ratio = ratio; o.level = level; o.wave = wave; o.velSens = vel; o.detune = det;
        const int r[4] = { r1, r2, r3, r4 }, l[4] = { 99, l2, l3, 0 };
        std::copy (r, r + 4, o.rate); std::copy (l, l + 4, o.env);
        o.rateScale = 1;
        return o;
    }
    FmVoice voice (const char* n, int ops, int alg1, int fb, std::vector<FmOp> o)
    {
        FmVoice v;
        v.name = n; v.ops = ops; v.algorithm = alg1 - 1; v.feedback = fb;
        for (size_t i = 0; i < o.size(); ++i) v.op[i] = o[i];
        return v;
    }
    const float kRatio4[64] = { 0.50f, 0.71f, 0.78f, 0.87f, 1.00f, 1.41f, 1.57f, 1.73f, 2.00f, 2.82f, 3.00f, 3.14f, 3.46f, 4.00f, 4.24f, 4.71f,
        5.00f, 5.19f, 5.65f, 6.00f, 6.28f, 6.92f, 7.00f, 7.07f, 7.85f, 8.00f, 8.48f, 8.65f, 9.00f, 9.42f, 9.89f, 10.00f, 10.38f, 10.99f, 11.00f,
        11.30f, 12.00f, 12.11f, 12.56f, 12.72f, 13.00f, 13.84f, 14.00f, 14.10f, 14.13f, 15.00f, 15.55f, 15.57f, 15.70f, 16.96f, 17.27f, 17.30f,
        18.37f, 18.84f, 19.03f, 19.78f, 20.41f, 20.76f, 21.20f, 21.98f, 22.49f, 23.55f, 24.22f, 25.95f };

    std::string text (const uint8_t* p, int n)
    {
        std::string s;
        for (int i = 0; i < n; ++i) s += (p[i] >= 32 && p[i] < 127) ? (char) p[i] : ' ';
        while (! s.empty() && s.back() == ' ') s.pop_back();
        return s.empty() ? "SIN NOMBRE" : s;
    }
    FmOp dx7Op (const uint8_t* p, int oscMode, int coarse, int fine, int detune, int rs, int kvs, int level)
    {
        FmOp o;
        for (int i = 0; i < 4; ++i) { o.rate[i] = std::min<int> (99, p[i]); o.env[i] = std::min<int> (99, p[4 + i]); }
        o.level = std::min (99, level); o.velSens = kvs & 7; o.rateScale = rs & 7;
        o.fixed = oscMode != 0;
        fine = std::min (99, fine);
        o.ratio = o.fixed ? std::pow (10.0f, (float) (coarse & 3) + (float) fine / 100.0f) : (coarse == 0 ? 0.5f : (float) coarse) * (1.0f + (float) fine / 100.0f);
        o.detune = (float) (std::min (14, detune) - 7) * 1.3f;
        return o;
    }
    FmVoice dx7Packed (const uint8_t* p)      // 128 bytes
    {
        FmVoice v; v.ops = 6;
        for (int i = 0; i < 6; ++i)
        {
            const uint8_t* q = p + i * 17;    // empieza por el operador 6
            v.op[(size_t) (5 - i)] = dx7Op (q, q[15] & 1, q[15] >> 1 & 31, q[16], q[12] >> 3 & 15, q[12] & 7, q[13] >> 2 & 7, q[14]);
        }
        v.algorithm = p[110] & 31; v.feedback = p[111] & 7; v.transpose = std::min<int> (48, p[117]) - 24; v.name = text (p + 118, 10);
        return v;
    }
    FmVoice dx7Single (const uint8_t* p)      // 155 bytes
    {
        FmVoice v; v.ops = 6;
        for (int i = 0; i < 6; ++i)
        {
            const uint8_t* q = p + i * 21;
            v.op[(size_t) (5 - i)] = dx7Op (q, q[17], q[18] & 31, q[19], q[20], q[13], q[15], q[16]);
        }
        v.algorithm = p[134] & 31; v.feedback = p[135] & 7; v.transpose = std::min<int> (48, p[144]) - 24; v.name = text (p + 145, 10);
        return v;
    }
    FmVoice fourOp (const uint8_t* p)         // VMEM de 4 operadores, 128 bytes
    {
        FmVoice v; v.ops = 4;
        static const int order[4] = { 3, 1, 2, 0 };     // op 4, 2, 3, 1
        for (int i = 0; i < 4; ++i)
        {
            const uint8_t* q = p + i * 10;
            const uint8_t* a = p + 73 + i * 2;          // TX81Z: onda, frecuencia fija y ajuste fino
            FmOp& o = v.op[(size_t) order[i]];
            o.rate[0] = 40 + (q[0] & 31) * 59 / 31;     // AR
            o.rate[1] = (q[1] & 31) == 0 ? 0 : 12 + (q[1] & 31) * 2;     // D1R
            o.rate[2] = (q[2] & 31) == 0 ? 0 : 12 + (q[2] & 31) * 2;     // D2R
            o.rate[3] = 18 + (q[3] & 15) * 5;           // RR
            const int d1l = q[4] & 15;                  // 3 dB por paso
            o.env[0] = 99; o.env[1] = d1l == 0 ? 0 : 99 - (15 - d1l) * 4; o.env[2] = 0; o.env[3] = 0;
            if (o.rate[2] == 0) o.env[2] = o.env[1];
            if (o.rate[1] == 0) { o.rate[1] = 99; o.env[1] = 99; }
            o.velSens = q[6] & 7; o.level = std::min<int> (99, q[7]);
            const float fine = (float) (a[1] & 15);
            const int crs = q[8] & 63;
            o.fixed = (a[0] >> 3 & 1) != 0;
            if (o.fixed) o.ratio = (float) ((crs >> 2) == 0 ? 8 : (crs >> 2) * 16) * (float) (1 << (a[0] & 7)) + fine * (float) (1 << (a[0] & 7));
            else o.ratio = kRatio4[crs] * (1.0f + fine / 16.0f * (kRatio4[crs] < 1.0f ? 0.94f : 1.0f / std::max (1.0f, kRatio4[crs])));
            o.wave = a[1] >> 4 & 7;
            o.rateScale = (q[9] >> 3 & 3) * 2; o.detune = (float) ((q[9] & 7) - 3) * 2.6f;
        }
        v.algorithm = p[40] & 7; v.feedback = p[40] >> 3 & 7; v.transpose = std::min<int> (48, p[46]) - 24; v.name = text (p + 57, 10);
        return v;
    }
}

const std::vector<FmVoice>& fmFactory()
{
    static const std::vector<FmVoice> v {
        // bajos
        voice ("Lately Bass", 4, 1, 5, { op (1, 99, 99, 42, 26, 72, 88, 0, 2), op (1, 76, 99, 46, 30, 70, 74, 0, 4, 1), op (3, 62, 99, 58, 30, 70, 55, 0, 4), op (1, 74, 99, 48, 34, 70, 78, 0, 3, 5) }),
        voice ("Solid Bass", 4, 3, 4, { op (1, 99, 99, 40, 24, 74, 90, 0, 1), op (0.5f, 78, 99, 48, 32, 70, 76, 0, 3), op (1, 70, 99, 54, 34, 70, 62, 0, 3), op (1, 72, 99, 44, 34, 70, 74, 0, 3) }),
        voice ("Bajo de Goma", 4, 5, 6, { op (1, 99, 99, 44, 28, 76, 86, 0, 2), op (1, 80, 99, 56, 34, 70, 60, 0, 5), op (0.5f, 90, 99, 40, 26, 76, 88, 0, 1), op (2, 58, 99, 62, 40, 70, 40, 0, 4) }),
        voice ("Sub FM", 4, 5, 0, { op (1, 99, 99, 36, 18, 74, 94, 0, 1), op (1, 48, 99, 56, 30, 70, 50, 0, 2), op (0.5f, 88, 99, 34, 18, 74, 94, 0, 1), op (1, 20, 99, 50, 30, 70, 50, 0) }),
        // campanas y percusion
        voice ("FM Tubular Bell", 6, 5, 3, { op (1, 95, 99, 34, 26, 40, 78, 0, 2), op (3.5f, 78, 99, 36, 26, 40, 70, 0, 3), op (1, 92, 99, 32, 24, 40, 78, 0, 2, 0, 3), op (3.5f, 72, 99, 36, 24, 40, 68, 0, 3, 0, -4),
                                             op (2, 78, 99, 44, 30, 44, 60, 0, 2), op (7.07f, 62, 99, 52, 34, 44, 40, 0, 4) }),
        voice ("Metallic Spring", 4, 5, 7, { op (1, 97, 99, 50, 38, 52, 66, 0, 3), op (5.19f, 82, 99, 52, 36, 50, 66, 0, 4), op (2.82f, 92, 99, 54, 40, 52, 58, 0, 3), op (7.85f, 80, 99, 56, 40, 50, 60, 0, 4) }),
        voice ("Agogo FM", 4, 5, 2, { op (2, 97, 99, 56, 44, 56, 60, 0, 3), op (3.46f, 74, 99, 62, 46, 56, 50, 0, 4), op (3, 90, 99, 58, 46, 56, 55, 0, 3), op (4.24f, 66, 99, 64, 46, 56, 45, 0, 4) }),
        voice ("FM Marimba", 4, 5, 0, { op (1, 99, 99, 50, 40, 56, 66, 0, 3), op (4, 66, 99, 70, 60, 60, 20, 0, 5), op (4, 76, 99, 66, 52, 60, 40, 0, 3), op (10, 52, 99, 76, 60, 60, 10, 0, 5) }),
        // teclas, metales y leads
        voice ("Piano Electrico FM", 6, 5, 4, { op (1, 97, 99, 34, 26, 58, 82, 0, 3), op (1, 64, 99, 38, 28, 58, 74, 0, 5), op (1, 94, 99, 34, 26, 58, 82, 0, 3, 0, 4), op (14, 58, 99, 56, 34, 58, 40, 0, 6),
                                                op (1, 88, 99, 34, 26, 58, 82, 0, 3, 0, -4), op (1, 66, 99, 40, 28, 58, 70, 0, 4) }),
        voice ("Organo FM", 4, 8, 3, { op (0.5f, 90, 99, 99, 99, 80, 99, 99, 0), op (1, 92, 99, 99, 99, 80, 99, 99, 0), op (2, 84, 99, 99, 99, 80, 99, 99, 0), op (3, 86, 99, 60, 60, 80, 40, 0, 2) }),
        voice ("Metales FM", 4, 2, 6, { op (1, 99, 70, 40, 30, 66, 92, 88, 2), op (1, 80, 62, 38, 30, 66, 86, 80, 4), op (1, 60, 64, 40, 30, 66, 80, 74, 3), op (1, 72, 60, 40, 30, 66, 88, 82, 3) }),
        voice ("Clavi Skank", 4, 1, 6, { op (1, 99, 99, 48, 36, 74, 72, 0, 3), op (3, 74, 99, 50, 38, 74, 66, 0, 4), op (1, 66, 99, 54, 40, 74, 60, 0, 3, 2), op (2, 70, 99, 56, 40, 74, 60, 0, 3) }) };
    return v;
}

const FmVoice* findFm (const std::string& name)
{
    for (auto& v : fmFactory()) if (v.name == name) return &v;
    return nullptr;
}

FmVoice fmFromDx100 (const uint8_t* rom)
{
    uint8_t v[128] = {}; std::memcpy (v, rom, 67); return fourOp (v);
}
std::vector<FmVoice> parseFmSysex (const std::vector<uint8_t>& d)
{
    std::vector<FmVoice> out;
    for (size_t i = 0; i + 6 < d.size();)
    {
        if (d[i] != 0xf0) { ++i; continue; }
        const size_t end = (size_t) (std::find (d.begin() + (long) i, d.end(), (uint8_t) 0xf7) - d.begin());
        if (d[i + 1] == 0x43 && (d[i + 2] & 0xf0) == 0)
        {
            const uint8_t* p = &d[i + 6];
            const size_t len = end - (i + 6);
            if (d[i + 3] == 9 && len >= 4096)      for (int n = 0; n < 32; ++n) out.push_back (dx7Packed (p + n * 128));
            else if (d[i + 3] == 4 && len >= 4096) for (int n = 0; n < 32; ++n) out.push_back (fourOp (p + n * 128));
            else if (d[i + 3] == 0 && len >= 155)  out.push_back (dx7Single (p));
        }
        i = end + 1;
    }
    if (out.empty() && d.size() == 4096) for (int n = 0; n < 32; ++n) out.push_back (dx7Packed (&d[(size_t) n * 128]));   // volcado sin cabecera
    return out;
}
}
