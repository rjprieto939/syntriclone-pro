#include "core/Engine.h"
#include "core/RealSounds.h"

#include <algorithm>
#include <cmath>

namespace kingston
{
namespace
{
    constexpr float kPi = 3.14159265358979f, kTau = 2 * kPi;
    constexpr int kVoices = 8, kCtl = 16;

    float cutHz (float v)   { return 25.0f * std::pow (760.0f, v); }             // 25 Hz - 19 kHz
    float secsOf (float v)  { return 0.001f + 6.0f * v * v * v; }
    float lfoHz (float v)   { return 0.05f * std::pow (500.0f, v); }             // 0,05 - 25 Hz
    float dbGain (float db) { return std::pow (10.0f, db / 20.0f); }
    float noteHz (float n)  { return 440.0f * std::exp2 ((n - 69.0f) / 12.0f); }

    //---------------------------------------------------------------- algoritmos FM
    struct Alg { uint8_t mod[6]; uint8_t carriers; uint8_t fb; };                // mod[i] = mascara de operadores que modulan a i
    constexpr uint8_t O (int a, int b = 0, int c = 0) { return (uint8_t) ((a ? 1 << (a - 1) : 0) | (b ? 1 << (b - 1) : 0) | (c ? 1 << (c - 1) : 0)); }
    constexpr uint8_t A5 = 0x1f, A6 = 0x3f;
    const Alg kDx7[32] = {
        { { O(2), 0, O(4), O(5), O(6), 0 }, O(1,3), 6 }, { { O(2), 0, O(4), O(5), O(6), 0 }, O(1,3), 2 },
        { { O(2), O(3), 0, O(5), O(6), 0 }, O(1,4), 6 }, { { O(2), O(3), 0, O(5), O(6), 0 }, O(1,4), 6 },
        { { O(2), 0, O(4), 0, O(6), 0 }, O(1,3,5), 6 },  { { O(2), 0, O(4), 0, O(6), 0 }, O(1,3,5), 6 },
        { { O(2), 0, O(4,5), 0, O(6), 0 }, O(1,3), 6 },  { { O(2), 0, O(4,5), 0, O(6), 0 }, O(1,3), 4 },
        { { O(2), 0, O(4,5), 0, O(6), 0 }, O(1,3), 2 },  { { O(2), O(3), 0, O(5,6), 0, 0 }, O(1,4), 3 },
        { { O(2), O(3), 0, O(5,6), 0, 0 }, O(1,4), 6 },  { { O(2), 0, O(4,5,6), 0, 0, 0 }, O(1,3), 2 },
        { { O(2), 0, O(4,5,6), 0, 0, 0 }, O(1,3), 6 },   { { O(2), 0, O(4), O(5,6), 0, 0 }, O(1,3), 6 },
        { { O(2), 0, O(4), O(5,6), 0, 0 }, O(1,3), 2 },  { { O(2,3,5), 0, O(4), 0, O(6), 0 }, O(1), 6 },
        { { O(2,3,5), 0, O(4), 0, O(6), 0 }, O(1), 2 },  { { O(2,3,4), 0, 0, O(5), O(6), 0 }, O(1), 3 },
        { { O(2), O(3), 0, O(6), O(6), 0 }, O(1,4,5), 6 }, { { O(3), O(3), 0, O(5,6), 0, 0 }, O(1,2,4), 3 },
        { { O(3), O(3), 0, O(6), O(6), 0 }, (uint8_t) (O(1,2,4) | O(5)), 3 }, { { O(2), 0, O(6), O(6), O(6), 0 }, (uint8_t) (O(1,3,4) | O(5)), 6 },
        { { 0, O(3), 0, O(6), O(6), 0 }, (uint8_t) (O(1,2,4) | O(5)), 6 }, { { 0, 0, O(6), O(6), O(6), 0 }, A5, 6 },
        { { 0, 0, 0, O(6), O(6), 0 }, A5, 6 },           { { 0, O(3), 0, O(5,6), 0, 0 }, O(1,2,4), 6 },
        { { 0, O(3), 0, O(5,6), 0, 0 }, O(1,2,4), 3 },   { { O(2), 0, O(4), O(5), 0, 0 }, O(1,3,6), 5 },
        { { 0, 0, O(4), 0, O(6), 0 }, (uint8_t) (O(1,2,3) | O(5)), 6 }, { { 0, 0, O(4), O(5), 0, 0 }, (uint8_t) (O(1,2,3) | O(6)), 5 },
        { { 0, 0, 0, 0, O(6), 0 }, A5, 6 },              { { 0, 0, 0, 0, 0, 0 }, A6, 6 } };
    const Alg kFour[8] = {
        { { O(2), O(3), O(4), 0, 0, 0 }, O(1), 4 }, { { O(2), O(3,4), 0, 0, 0, 0 }, O(1), 4 }, { { O(2,4), O(3), 0, 0, 0, 0 }, O(1), 4 },
        { { O(2,3), 0, O(4), 0, 0, 0 }, O(1), 4 },  { { O(2), 0, O(4), 0, 0, 0 }, O(1,3), 4 }, { { O(4), O(4), O(4), 0, 0, 0 }, O(1,2,3), 4 },
        { { 0, 0, O(4), 0, 0, 0 }, O(1,2,3), 4 },   { { 0, 0, 0, 0, 0, 0 }, (uint8_t) (O(1,2,3) | O(4)), 4 } };

    // las 8 ondas del TX81Z
    struct Tables
    {
        static constexpr int N = 2048;
        float w[8][N + 1];
        Tables()
        {
            for (int i = 0; i <= N; ++i)
            {
                const double x = 2 * M_PI * i / N, s = std::sin (x), d = std::sin (2 * x); const bool h = i < N / 2;
                w[0][i] = (float) s;                w[1][i] = (float) (s * std::abs (s));
                w[2][i] = h ? (float) s : 0;        w[3][i] = h ? (float) (s * s) : 0;
                w[4][i] = h ? (float) d : 0;        w[5][i] = h ? (float) (d * std::abs (d)) : 0;
                w[6][i] = h ? (float) std::abs (d) : 0; w[7][i] = h ? (float) (d * d) : 0;
            }
        }
        float at (int wave, float ph) const
        {
            ph -= std::floor (ph);
            const float p = ph * N; const int i = std::min (N - 1, (int) p);
            return w[wave][i] + (w[wave][i + 1] - w[wave][i]) * (p - (float) i);
        }
    };
    const Tables& tables() { static const Tables t; return t; }

    struct Adsr
    {
        int stage = 0; float v = 0;      // 1 ataque, 2 caida, 3 relajacion, 0 fin
        void on() { stage = 1; }
        void off() { if (stage) stage = 3; }
        float tick (float a, float d, float s, float r)      // coeficientes por muestra
        {
            if (stage == 1) { v += a; if (v >= 1) { v = 1; stage = 2; } }
            else if (stage == 2) v += (s - v) * d;
            else if (stage == 3) { v -= v * r; if (v < 1e-4f) { v = 0; stage = 0; } }
            return v;
        }
    };
    struct FmState { float ph[6] {}, db[6] {}, amp[6] {}, target[6] {}; int stage[6] {}; float out[6] {}, f1 = 0, f2 = 0; };

    float blep (float t, float dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1; }
        if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
        return 0;
    }
    struct Rng { uint32_t s = 22222; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (int32_t) s / 2147483648.0f; } };

    struct Voice
    {
        bool on = false, snap = false; int note = 60; float vel = 1; uint64_t age = 0; bool gate = false, chokeOut = false;
        float pitch = 60, target = 60;
        Adsr amp, fil;
        float ph = 0, ph2 = 0, sub = 0, chokeGain = 1;
        double posA = 0, posB = 0;
        const Sample *sA = nullptr, *sB = nullptr; const Zone *zA = nullptr, *zB = nullptr; float offA = 0;
        FmState fm, fm2;
        float lad[4] {}, ic1 = 0, ic2 = 0, vca = 0;
        float hTime = 0, hScoop = 0, hTune = 0, hRate = 5, hPh = 0, hBody = 0, hLp = 0;      // expresion
    };

    struct OnePole { float z = 0; float lp (float x, float c) { z += (x - z) * c; return z; } };

    // emulacion de los conversores de cada sampler
    struct ColorState { double phase = 0; float held = 0, prev = 0, env = 0, s[4] {}, aa = 0, aa2 = 0, sh = 0; };

    struct Channel
    {
        std::array<Voice, kVoices> v;
        std::vector<int> stack; const Zone* last = nullptr;
        float lastPitch = -1, bend = 0, mod = 0;
        float lfoPh = 0, lfo = 0, lfoRnd = 0;
        ColorState col;
        bool fresh = true; float l = 0, r = 0, ds = 0, rs = 0, meter = 0;
        std::vector<float> out, outR;
        // insercion
        std::vector<float> line; int linePos = 0; float insPh = 0, ap[2][6] {}, fbL = 0, fbR = 0, eqZ[4] {};
    };
    struct Hall      // red de 8 retardos con matriz de Householder
    {
        std::vector<float> b[8]; int p[8] {}; float z[8] {}; std::vector<float> pre; int pp = 0;
        void prepare (double sr)
        {
            static constexpr float ms[8] = { 31.3f, 37.1f, 41.7f, 46.9f, 53.3f, 59.9f, 67.1f, 73.9f };
            for (int i = 0; i < 8; ++i) { b[i].assign ((size_t) (sr * ms[i] * 0.0015) + 4, 0); p[i] = 0; z[i] = 0; }
            pre.assign ((size_t) (sr * 0.05) + 4, 0); pp = 0;
        }
        void run (float in, float size, float gain, float damp, float& l, float& r)
        {
            float a[8], sum = 0;
            for (int i = 0; i < 8; ++i)
            {
                const int n = (int) b[i].size(), len = std::max (8, (int) ((float) n * size));
                a[i] = b[i][(size_t) ((p[i] - len + n + n) % n)]; sum += a[i];
            }
            sum *= 0.25f;
            for (int i = 0; i < 8; ++i)
            {
                z[i] += (a[i] - sum - z[i]) * damp;
                b[i][(size_t) p[i]] = in * (i & 1 ? -0.35f : 0.35f) + z[i] * gain;
                p[i] = (p[i] + 1) % (int) b[i].size();
            }
            l = a[0] - a[2] + a[4] - a[6]; r = a[1] - a[3] + a[5] - a[7];
        }
    };
    struct Spring
    {
        std::vector<float> ap, line; int apPos = 0, stretch = 6, len = 1000, pos = 0; float lp = 0, hp = 0, fb = 0;
        static constexpr int kStages = 56;
        void prepare (double sr, float ms) { stretch = std::max (1, (int) (sr / 9000.0)); ap.assign ((size_t) (kStages * stretch), 0); len = (int) (sr * ms * 0.001); line.assign ((size_t) len, 0); pos = apPos = 0; lp = hp = fb = 0; }
        float run (float x, float decay, float tone)
        {
            // dispersion: una fila de pasatodos estirados da el "goteo" del muelle
            float y = x + fb * decay;
            for (int i = 0; i < kStages; ++i)
            {
                float& z = ap[(size_t) (i * stretch + apPos)];
                const float o = z + 0.62f * y; z = y - 0.62f * o; y = o;
            }
            apPos = (apPos + 1) % stretch;
            float& c = line[(size_t) pos];
            const float o = c; c = y; pos = (pos + 1) % len;
            lp += (o - lp) * tone; hp += (lp - hp) * 0.03f;
            fb = -(lp - hp);
            return fb;
        }
    };
}

std::shared_ptr<const Compiled> compile (const Project& p, std::shared_ptr<const SampleBank> bank)
{
    auto c = std::make_shared<Compiled>();
    c->p = p; c->bank = bank;
    auto get = [&] (const std::string& n) -> std::shared_ptr<const Sample>
    {
        if (n.empty() || n.rfind ("LIVE/", 0) == 0) return {};      // una maquina en vivo: el sonido viene de fuera
        if (bank) if (auto s = bank->find (n)) return s;
        if (auto s = realSound (n)) return s;
        return modeledBank().find (n);
    };
    for (size_t i = 0; i < kChannels; ++i)
    {
        const auto& ch = p.ch[i];
        if (ch.engine != Engine::Rompler) continue;
        if (! ch.rom.empty() && bank) if ((c->s1[i] = bank->find (ch.rom)) != nullptr) continue;
        if (! c->s1[i]) c->s1[i] = get (ch.source);
        c->s2[i] = get (ch.source2);
    }
    if (c->p.pats.empty()) c->p.pats.emplace_back();
    c->play.resize (c->p.pats.size());
    for (size_t k = 0; k < c->p.pats.size(); ++k)
    {
        const int len = c->p.pats[k].length();
        for (size_t i = 0; i < kChannels; ++i)
        {
            auto& out = c->play[k][i];
            for (auto n : c->p.pats[k].notes[i])
            {
                if (n.tick < 0 || n.tick >= len) continue;
                const int start = swungTick (n.tick, p), end = swungTick (n.tick + std::max (1, n.length), p);
                n.tick = ((start + p.ch[i].shift) % len + len) % len;
                n.length = std::max (1, end - start);
                out.push_back (n);
            }
            std::stable_sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.tick < b.tick; });
        }
    }
    return c;
}

//==============================================================================
struct Workstation::Impl
{
    double sr = 44100;
    const Compiled* c = nullptr;
    std::array<Channel, kChannels> ch;
    std::array<size_t, kChannels> next {};
    struct Off { int channel, note; double left; };
    std::vector<Off> offs;
    uint64_t age = 0;
    Rng rng;
    float bpm = 96;
    // consola
    std::vector<float> dL, dR, laL, laR, tapeIn[2], springIn;
    int dPos = 0, laPos = 0;
    float dLen = 10000, dLpL = 0, dLpR = 0, dHpL = 0, dHpR = 0, wow = 0, thr = 0;
    Spring sp[2];
    Hall hall; float gate = 0;
    float sirenPh = 0, sirenLfo = 0, sirenEnv = 0, sirenLp = 0;
    float hpS[2][2] {}, master = 0, gr = 1, env = 0, click = 0, clickPh = 0, clickF = 0;
    float tail = 0;

    float coef (float hz) const { return 1 - std::exp (-kTau * std::min (hz, (float) sr * 0.45f) / (float) sr); }
    float tcoef (float s) const { return 1 - std::exp (-1 / std::max (1.0f, s * (float) sr)); }

    void prepare (double s)
    {
        sr = s;
        dL.assign ((size_t) (sr * 2.2) + 8, 0); dR = dL;
        laL.assign ((size_t) (sr * 0.0015) + 1, 0); laR = laL;
        sp[0].prepare (sr, 37); sp[1].prepare (sr, 43.7f);
        for (auto& x : ch) { x.stack.reserve (128); x.out.assign (kCtl, 0); x.outR.assign (kCtl, 0); x.line.assign ((size_t) (sr * 0.05) + 8, 0); }
        hall.prepare (sr);
        offs.reserve (2048);
        reset();
    }
    void reset()
    {
        for (auto& x : ch) { for (auto& v : x.v) v = Voice {}; x.stack.clear(); x.col = {}; x.lastPitch = -1; x.meter = 0; x.fresh = true; std::fill (x.line.begin(), x.line.end(), 0.0f); x.fbL = x.fbR = 0; for (float& z : x.eqZ) z = 0; for (auto& a : x.ap) for (float& z : a) z = 0; }
        hall.prepare (sr);
        for (auto* b : { &dL, &dR, &laL, &laR }) std::fill (b->begin(), b->end(), 0.0f);
        sp[0].prepare (sr, 37); sp[1].prepare (sr, 43.7f);
        offs.clear(); dLpL = dLpR = dHpL = dHpR = sirenEnv = click = 0; gr = 1; env = 0;
        for (auto& a : hpS) for (float& z : a) z = 0;
        tail = 0;
    }

    //------------------------------------------------------------ voces
    // la zona mas cercana a la nota dentro de su capa de velocidad; entre varias tomas del mismo golpe, una al azar que no sea la ultima
    const Zone* zoneFor (const Sample* s, int note, int vel, const Zone* last)
    {
        if (! s || s->zones.empty()) return nullptr;
        auto far = [&] (const Zone& z) { return std::abs ((z.key >= 0 ? z.key : z.root) - (float) note); };
        if (s->zones[0].keyLo >= 0)      // programa de Akai: manda el grupo de teclas
        {
            const Zone* g = nullptr; for (auto& z : s->zones) if (note >= z.keyLo && note <= z.keyHi) { const int in = vel >= z.velLo && vel <= z.velHi ? 0 : 1000, was = g ? (vel >= g->velLo && vel <= g->velHi ? 0 : 1000) + g->keyHi - g->keyLo : 9999; if (in + z.keyHi - z.keyLo < was) g = &z; }      // entre capas, la del grupo mas estrecho
            // un golpe suelto (menos de una octava de teclas): fuera de ellas suena el grupo mas cercano, en su tono (setSamples)
            if (g == nullptr) { int lo = 127, hi = 0; for (auto& z : s->zones) { lo = std::min (lo, z.keyLo); hi = std::max (hi, z.keyHi); } if (hi - lo < 12) return zoneFor (s, std::clamp (note, lo, hi) == note ? s->zones[0].keyLo : std::clamp (note, lo, hi), vel, last); }
            return g;
        }
        const Zone* b = nullptr;
        for (auto& z : s->zones) if (vel >= z.velLo && vel <= z.velHi && (! b || far (z) < far (*b))) b = &z;
        if (! b) { b = &s->zones[0]; for (auto& z : s->zones) if (far (z) < far (*b)) b = &z; return b; }
        const Zone* same[8]; int n = 0;
        for (auto& z : s->zones) if (n < 8 && vel >= z.velLo && vel <= z.velHi && z.velLo == b->velLo && (z.key >= 0 ? z.key == b->key : std::abs (z.root - b->root) < 0.5f)) same[n++] = &z;
        if (n < 2) return b;
        int k = std::min (n - 1, (int) ((rng() * 0.5f + 0.5f) * (float) n));
        if (same[k] == last) k = (k + 1) % n;
        return same[k];
    }
    void setSamples (Voice& v, int i, const Patch& p)
    {
        v.sA = c->s1[(size_t) i].get(); v.sB = p.k[kX2] > 0.001f ? c->s2[(size_t) i].get() : nullptr;
        const int vel = (int) (v.vel * 127 + 0.5f); auto& last = ch[(size_t) i].last;
        v.zA = zoneFor (v.sA, v.note, vel, last); v.zB = zoneFor (v.sB, v.note, vel, nullptr); last = v.zA; v.offA = 0; if (v.zA && v.zA->keyLo >= 0) v.offA = (float) (std::clamp (v.note, v.zA->keyLo, v.zA->keyHi) - v.note);
        v.posA = v.zA ? p.k[kX3] * 0.9 * (double) v.zA->data.size() : 0; v.posB = 0;
    }
    static void fmStart (FmState& f) { for (int o = 0; o < 6; ++o) { f.stage[o] = 0; if (f.amp[o] < 1e-3f) { f.db[o] = -60; f.ph[o] = 0; } } }

    void noteOn (int i, int note, int vel)
    {
        if (! c || vel <= 0 || i < 0 || i >= kChannels) return;
        auto& x = ch[(size_t) i]; const auto& p = c->p.ch[(size_t) i];
        if (p.choke > 0)
            for (int j = 0; j < kChannels; ++j)
                if (j != i && c->p.ch[(size_t) j].choke == p.choke) for (auto& v : ch[(size_t) j].v) if (v.on) v.chokeOut = true;
        x.stack.erase (std::remove (x.stack.begin(), x.stack.end(), note), x.stack.end());
        if (x.stack.size() < 120) x.stack.push_back (note);
        Voice* v = nullptr;
        bool legato = false;
        if (p.mono) { v = &x.v[0]; legato = v->on && v->gate && ! p.oneShot; }
        else
        {
            for (auto& q : x.v) if (q.on && q.note == note) { v = &q; break; }
            if (! v) for (auto& q : x.v) if (! q.on) { v = &q; break; }
            if (! v) for (auto& q : x.v) if (! q.gate && (! v || q.age < v->age)) v = &q;
            if (! v) for (auto& q : x.v) if (! v || q.age < v->age) v = &q;
        }
        const float glideFrom = v->on ? v->pitch : x.lastPitch;
        if (! v->on) { *v = Voice {}; }
        v->on = v->gate = true; v->note = note; v->age = ++age; v->chokeOut = false; v->chokeGain = 1;
        v->target = (float) note;
        v->pitch = p.k[kGlide] > 0.001f && glideFrom >= 0 && (p.mono) ? glideFrom : v->target;
        x.lastPitch = v->target;
        if (legato) return;
        v->vel = (float) vel / 127.0f;
        v->hLp = 0; if (p.touch > 0 && p.human <= 0) { v->hTune = rng() * 0.05f * p.touch; v->hBody = 1 - 0.1f * p.touch * (rng() * 0.5f + 0.5f); }      // ninguna nota sale igual que la anterior
        if (p.human > 0) { v->hTime = 0; v->hPh = 0; v->hScoop = -(0.18f + 0.22f * (rng() * 0.5f + 0.5f)) * (1.3f - v->vel); v->hTune = rng() * 0.045f; v->hRate = 4.9f + rng() * 0.45f; v->hBody = 0.92f + rng() * 0.08f; v->hLp = 0; }
        v->amp.on(); v->fil.on();
        if (p.engine == Engine::Rompler)
        {
            setSamples (*v, i, p);
            // ataque a cero: el golpe del sonido sale entero, sin rampa
            v->snap = p.k[kAttack] < 0.005f;
            if (v->snap) { v->amp.v = 1; v->amp.stage = 2; } else v->vca = 0;
        }
        else if (p.engine == Engine::FM) { fmStart (v->fm); fmStart (v->fm2); }
    }
    void release (Voice& v, const Patch& p)
    {
        v.gate = false; v.amp.off(); v.fil.off();
        if (p.engine == Engine::FM) for (int o = 0; o < 6; ++o) { v.fm.stage[o] = 3; v.fm2.stage[o] = 3; }
    }
    void noteOff (int i, int note)
    {
        if (! c || i < 0 || i >= kChannels) return;
        auto& x = ch[(size_t) i]; const auto& p = c->p.ch[(size_t) i];
        x.stack.erase (std::remove (x.stack.begin(), x.stack.end(), note), x.stack.end());
        if (p.oneShot) { for (auto& v : x.v) if (v.on && v.note == note) v.gate = false; return; }
        if (p.mono && ! x.stack.empty())
        {
            auto& v = x.v[0];
            if (v.on && v.gate && v.note == note) { v.note = x.stack.back(); v.target = (float) v.note; if (p.k[kGlide] <= 0.001f) v.pitch = v.target; x.lastPitch = v.target; }
            return;
        }
        for (auto& v : x.v) if (v.on && v.gate && v.note == note) release (v, p);
    }

    // una voz FM: bloque de n muestras (n <= kCtl) sumado en out
    void fmBlock (FmState& f, const FmVoice& vc, const Patch& p, const Voice& v, float semis, float* out, int n, float gain)
    {
        const auto& t = tables();
        const Alg& a = vc.ops == 6 ? kDx7[vc.algorithm & 31] : kFour[vc.algorithm & 7];
        const int ops = vc.ops == 6 ? 6 : 4;
        const float base = noteHz (semis + (float) vc.transpose), dt = (float) n / (float) sr;
        float inc[6], g[6], dg[6];
        int carriers = 0;
        for (int o = 0; o < ops; ++o)
        {
            const auto& q = vc.op[(size_t) o];
            const bool car = a.carriers >> o & 1; carriers += car;
            inc[o] = (q.fixed ? q.ratio : base * q.ratio * std::exp2 (q.detune / 1200.0f)) / (float) sr;
            // envolvente en decibelios con tasas y niveles 0-99
            const int st = f.stage[o];
            const float want = (float) (q.env[st] - 99) * 0.75f - (q.env[st] <= 0 ? 24.0f : 0.0f);
            const float rate = std::clamp ((float) q.rate[st] + (float) q.rateScale * ((float) v.note - 48) / 12.0f, 0.0f, 99.0f);
            const float slope = 0.28f * std::exp2 (rate * 0.164f) * dt;
            if (f.db[o] < want) f.db[o] = std::min (want, f.db[o] + slope * (0.6f - f.db[o] * 0.12f));
            else f.db[o] = std::max (want, f.db[o] - slope);
            if (f.db[o] == want && st < 2) ++f.stage[o];
            float lv = (float) (q.level - 99) * 0.75f + (float) q.velSens * (v.vel - 0.8f) * 5.0f;
            if (! car) lv += (p.k[kX1] - 0.5f) * 30.0f;
            const float amp = q.level <= 0 || f.db[o] < -95 ? 0.0f : dbGain (std::min (3.0f, f.db[o] + lv));
            g[o] = f.amp[o]; dg[o] = (amp - f.amp[o]) / (float) n; f.amp[o] = amp;
        }
        const int fbOp = std::min (a.fb - 1, ops - 1);
        const float fbLevel = (float) vc.feedback + p.k[kX2] * 7.0f, fb = fbLevel <= 0 ? 0 : std::exp2 (std::min (8.0f, fbLevel) - 7.0f) * 0.55f;
        const float cg = gain * 0.55f / std::sqrt ((float) std::max (1, carriers));
        for (int i = 0; i < n; ++i)
        {
            float y = 0;
            for (int o = ops - 1; o >= 0; --o)
            {
                float m = 0;
                for (int k = o + 1; k < ops; ++k) if (a.mod[o] >> k & 1) m += f.out[k];
                m *= 2.0f;                                   // nivel 99 = indice de 4 pi
                if (o == fbOp) m += (f.f1 + f.f2) * 0.5f * fb;
                f.ph[o] += inc[o]; if (f.ph[o] >= 1) f.ph[o] -= std::floor (f.ph[o]);
                g[o] += dg[o];
                const float s = t.at (ops == 6 ? 0 : vc.op[(size_t) o].wave & 7, f.ph[o] + m) * g[o];
                f.out[o] = s;
                if (o == fbOp) { f.f2 = f.f1; f.f1 = s; }
                if (a.carriers >> o & 1) y += s;
            }
            out[i] += y * cg;
        }
    }

    std::array<float, 512> side {}, tmpSide {};
    float readZone (const Zone& z, double& pos, double inc, bool& end) { return readZone (z, z.data, pos, inc, end); }
    float readZone (const Zone& z, const std::vector<float>& D, double& pos, double inc, bool& end)
    {
        const double n = (double) z.data.size();
        if (z.loop && pos >= n) pos = z.loopStart + std::fmod (pos - z.loopStart, n - z.loopStart);
        if (pos >= n - 1) { if (! z.loop) { end = true; return 0; } }
        const size_t i = (size_t) pos, size = z.data.size(); const float f = (float) (pos - (double) i);
        auto at = [&] (size_t k) { return k < size ? D[k] : z.loop ? D[(size_t) z.loopStart + (k - size) % (size - (size_t) z.loopStart)] : 0.0f; };
        const float a = i > 0 ? D[i - 1] : D[0], b = D[i], cc = at (i + 1), d = at (i + 2);
        pos += inc;
        // interpolacion cubica (Hermite)
        const float c1 = 0.5f * (cc - a), c2 = a - 2.5f * b + 2 * cc - 0.5f * d, c3 = 0.5f * (d - a) + 1.5f * (b - cc);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

    void renderChannel (int i, int n)
    {
        auto& x = ch[(size_t) i]; const auto& p = c->p.ch[(size_t) i]; const auto& K = p.k;
        std::fill (x.out.begin(), x.out.end(), 0.0f); bool wide = false; std::fill (side.begin(), side.end(), 0.0f);
        // LFO del canal
        x.lfoPh += lfoHz (K[kLfoRate]) * (float) n / (float) sr;
        if (x.lfoPh >= 1) { x.lfoPh -= std::floor (x.lfoPh); x.lfoRnd = rng(); }
        switch (p.lfoWave)
        {
            case LfoWave::Triangle: x.lfo = x.lfoPh < 0.5f ? 4 * x.lfoPh - 1 : 3 - 4 * x.lfoPh; break;
            case LfoWave::Square: x.lfo = x.lfoPh < 0.5f ? 1.0f : -1.0f; break;
            case LfoWave::Saw: x.lfo = 1 - 2 * x.lfoPh; break;
            case LfoWave::Random: x.lfo = x.lfoRnd; break;
        }
        bool any = false; for (auto& v : x.v) any = any || v.on;
        if (any)
        {
            const float aA = 1 / (secsOf (K[kAttack]) * (float) sr), aD = tcoef (secsOf (K[kDecay]) / 3), aR = tcoef (secsOf (K[kRelease]) / 3);
            const float fA = 1 / (secsOf (K[kFAttack]) * (float) sr), fD = tcoef (secsOf (K[kFDecay]) / 3), fR = tcoef (secsOf (K[kFRelease]) / 3);
            const float gl = K[kGlide] > 0.001f ? 1 - std::exp (-(float) n / (float) sr / (0.6f * K[kGlide] * K[kGlide] + 0.002f)) : 1.0f;
            const float q = 0.55f + 11.0f * K[kReso] * K[kReso], lk = 4.3f * K[kReso];
            const float drive = 1 + 9 * K[kDrive] * K[kDrive], dcomp = 1 / std::sqrt (drive);
            const bool sampler = p.color != Color::Clean;
            const float clock = sampler ? (p.clock - 0.5f) * 24.0f : 0.0f;
            const float trem = 1 - K[kLfoAmp] * 0.5f * (1 - x.lfo);
            const float ck = tcoef (0.0012f);
            const bool openFilter = p.filter == Filter::LP24 && K[kCutoff] > 0.995f && K[kReso] < 0.01f && K[kLfoFilter] < 0.001f;
            for (auto& v : x.v)
            {
                if (! v.on) continue;
                float tmp[kCtl] {};
                v.pitch += (v.target - v.pitch) * gl;
                float semisLive = 0; float semis = v.pitch + (K[kTune] - 0.5f) * 48 + (K[kFine] - 0.5f) * 2 + x.bend + x.lfo * (K[kLfoPitch] * K[kLfoPitch] * 12 + x.mod * 0.6f);
                float body = 1, bright = 0.3f + 0.72f * v.vel;
                if (p.touch > 0 && p.human <= 0) { semisLive = v.hTune; body = v.hBody; }
                if (p.human > 0)      // como un musico: entra un poco bajo y sube, el vibrato aparece en las notas largas, el aire empuja y el brillo sigue a la fuerza
                {
                    v.hTime += (float) n / (float) sr; v.hPh += v.hRate * (float) n / (float) sr; v.hPh -= std::floor (v.hPh);
                    const float late = std::clamp ((v.hTime - 0.24f) / 0.45f, 0.0f, 1.0f), wave = std::sin (kTau * v.hPh);
                    semisLive = v.hTune + v.hScoop * std::exp (-v.hTime / 0.045f) + wave * late * 0.13f * p.human;
                    body = v.hBody * (1 - 0.16f * std::exp (-v.hTime / 0.05f) - 0.13f * std::clamp ((v.hTime - 0.07f) / 0.2f, 0.0f, 1.0f) + 0.16f * late) * (1 + wave * late * 0.05f);
                    bright = 0.35f + 0.65f * v.vel * (0.75f + 0.25f * late);
                }
                semis += semisLive; bool end = false, stereo = false;
                if (p.engine == Engine::FM)
                {
                    const float two = K[kX3] * 0.25f;
                    fmBlock (v.fm, p.fm, p, v, semis - two, tmp, n, two > 0 ? 0.75f : 1.0f);
                    if (two > 0) fmBlock (v.fm2, p.fm, p, v, semis + two, tmp, n, 0.75f);
                }
                else if (p.engine == Engine::Analog)
                {
                    const float inc = std::min (0.45f, noteHz (semis) / (float) sr);
                    const int w = std::min (4, (int) (K[kX1] * 4 + 0.5f));
                    const float pw = w == 2 ? 0.5f : w == 4 ? 0.5f + 0.42f * x.lfo : 0.5f - 0.45f * K[kX2];
                    for (int s = 0; s < n; ++s)
                    {
                        float o;
                        const float t = v.ph;
                        if (w == 0) o = t < 0.5f ? 4 * t - 1 : 3 - 4 * t;
                        else if (w == 1) o = (2 * t - 1 - blep (t, inc)) * 0.8f;
                        else { float t2 = t - pw; t2 -= std::floor (t2); o = ((t < pw ? 1.0f : -1.0f) + blep (t, inc) - blep (t2, inc) - (2 * pw - 1)) * 0.7f; }
                        v.ph += inc; if (v.ph >= 1) v.ph -= 1;
                        v.sub += inc * 0.5f; if (v.sub >= 1) v.sub -= 1;
                        tmp[s] = o * (1 - 0.35f * K[kX3]) + tables().at (0, v.sub) * K[kX3] * 1.1f + (K[kNoise] > 0 ? rng() * K[kNoise] : 0.0f);
                    }
                }
                else
                {
                    if (! v.zA && ! v.zB) { v.on = false; continue; }
                    bool eA = v.zA == nullptr, eB = v.zB == nullptr;
                    const double iA = v.zA ? std::exp2 (((v.zA->fixed ? semis - (float) v.note + 60 : semis + v.offA) + clock - v.zA->root) / 12.0) * v.zA->rate / sr : 0;
                    const double iB = v.zB ? std::exp2 ((semis + clock + (K[kX1] - 0.5f) * 24 - (v.zB->fixed ? (float) v.note - 60 : 0.0f) - v.zB->root) / 12.0) * v.zB->rate / sr : 0;
                    if (v.zA && ! v.zA->side.empty() && ! eA) { stereo = wide = true; double at = v.posA; bool e = false; for (int s = 0; s < n; ++s) tmpSide[(size_t) s] = e ? 0.0f : readZone (*v.zA, v.zA->side, at, iA, e) * 0.9f; }
                    for (int s = 0; s < n; ++s)
                    {
                        float o = 0;
                        if (! eA) o += readZone (*v.zA, v.posA, iA, eA);
                        if (! eB) o += readZone (*v.zB, v.posB, iB, eB) * K[kX2];
                        tmp[s] = o * 0.9f + (K[kNoise] > 0 ? rng() * K[kNoise] * 0.5f : 0.0f);
                    }
                    end = eA && eB;
                }
                const float tone = std::max (p.human, p.touch); if (tone > 0) { const float c = coef (std::min (15000.0f, 1500 + 11500 * bright * bright * std::exp2 (((float) v.note - 60) / 24))); for (int k = 0; k < n; ++k) { v.hLp += (tmp[k] - v.hLp) * c; tmp[k] = (tmp[k] + (v.hLp - tmp[k]) * 0.85f * tone) * (1 + (body - 1) * (p.human > 0 ? p.human : 1)); } }
                // filtro y VCA
                const float velG = 1 - K[kVelocity] * (1 - v.vel);
                const float envF = v.fil.v;
                const float hz = cutHz (K[kCutoff]) * std::exp2 (envF * K[kEnvAmt] * 7 * (0.6f + 0.4f * v.vel) + x.lfo * K[kLfoFilter] * 3 + ((float) v.note - 60) / 12 * 0.33f);
                const float g = std::tan (kPi * std::clamp (hz, 18.0f, (float) sr * 0.44f) / (float) sr);
                for (int s = 0; s < n; ++s)
                {
                    v.fil.tick (fA, fD, K[kFSustain], fR);
                    const float e = v.amp.tick (aA, aD, K[kSustain], aR);
                    if (v.chokeOut) v.chokeGain -= v.chokeGain * tcoef (0.002f);
                    float o = tmp[s];
                    if (K[kDrive] > 0.001f) o = std::tanh (o * drive) * dcomp;
                    if (openFilter) {}
                    else if (p.filter == Filter::LP24)
                    {
                        const float G = g / (1 + g), inv = 1 / (1 + g);
                        const float S = ((v.lad[0] * G + v.lad[1]) * G + v.lad[2]) * G * inv + v.lad[3] * inv;
                        float u = std::tanh ((o * 0.5f * (1 + 0.25f * lk) - lk * S) / (1 + lk * G * G * G * G));
                        for (float& z : v.lad) { const float d = (u - z) * G; u = z + d; z = u + d; }
                        o = u * 2;
                    }
                    else
                    {
                        const float kk = 1 / q + 0.02f * v.ic1 * v.ic1, d1 = 1 / (1 + g * (g + kk)), v3 = o - v.ic2;
                        const float b1 = d1 * v.ic1 + g * d1 * v3, l2 = v.ic2 + g * b1;
                        v.ic1 = 2 * b1 - v.ic1; v.ic2 = 2 * l2 - v.ic2;
                        const float hi = o - kk * b1 - l2;
                        o = p.filter == Filter::LP12 ? l2 : p.filter == Filter::BP ? b1 * std::min (1.0f, kk + 0.3f) : p.filter == Filter::HP ? hi : l2 + hi;
                    }
                    const float to = e * velG * trem * v.chokeGain;
                    if (v.snap) { v.vca = to; v.snap = false; } else v.vca += (to - v.vca) * ck;
                    x.out[(size_t) s] += o * v.vca; if (stereo) side[(size_t) s] += tmpSide[(size_t) s] * v.vca;
                }
                const bool fmDone = p.engine == Engine::FM && ! v.gate && *std::max_element (v.fm.amp, v.fm.amp + 6) < 1e-4f;
                if (end || fmDone || (v.amp.stage == 0 && v.vca < 1e-4f) || v.chokeGain < 1e-3f) { v.on = false; }
            }
        }
        if (p.color != Color::Clean) colour (x, p, n);
        inserts (x, p, n);
        if (wide) for (int s = 0; s < n; ++s) { x.out[(size_t) s] += side[(size_t) s]; x.outR[(size_t) s] -= side[(size_t) s]; }
    }

    // EQ de tres bandas y efecto de modulacion; deja el canal en estereo
    void inserts (Channel& x, const Patch& p, int n)
    {
        const float gl = dbGain ((p.eqLow - 0.5f) * 30), gm = dbGain ((p.eqMid - 0.5f) * 30), gh = dbGain ((p.eqHigh - 0.5f) * 30);
        const bool eq = std::abs (p.eqLow - 0.5f) + std::abs (p.eqMid - 0.5f) + std::abs (p.eqHigh - 0.5f) > 0.004f;
        const float c1 = coef (220), c2 = coef (3200);
        if (eq) for (int i = 0; i < n; ++i)
        {
            float& y = x.out[(size_t) i];
            x.eqZ[0] += (y - x.eqZ[0]) * c1; x.eqZ[1] += (y - x.eqZ[1]) * c2;
            const float lo = x.eqZ[0], hi = y - x.eqZ[1], mid = y - lo - hi;
            y = lo * gl + mid * gm + hi * gh;
        }
        if (p.insert <= 0) { std::copy (x.out.begin(), x.out.begin() + n, x.outR.begin()); return; }
        const float rate = 0.05f * std::pow (200.0f, p.insRate) / (float) sr, ms = (float) sr * 0.001f;
        const int size = (int) x.line.size();
        auto tap = [&] (float dl) { dl = std::clamp (dl, 1.0f, (float) size - 3); const int k = (int) dl; const float f = dl - (float) k; const float a = x.line[(size_t) ((x.linePos - k + size) % size)]; return a + (x.line[(size_t) ((x.linePos - k - 1 + size) % size)] - a) * f; };
        for (int i = 0; i < n; ++i)
        {
            const float in = x.out[(size_t) i];
            x.insPh += rate; if (x.insPh >= 1) x.insPh -= 1;
            const float a = tables().at (0, x.insPh), b = tables().at (0, x.insPh + 0.25f), dep = p.insDepth;
            float wl = in, wr = in, m = p.insMix;
            if (p.insert == 1 || p.insert == 2 || p.insert == 6)
            {
                const bool fl = p.insert == 2;
                x.line[(size_t) x.linePos] = in + (fl ? x.fbL * 0.72f : 0.0f);
                if (p.insert == 6) { wl = tap ((9 + 1.6f * dep * a) * ms) - 0.4f * tap ((13 - 1.6f * dep * a) * ms); wr = tap ((13 + 1.6f * dep * a) * ms) - 0.4f * tap ((9 - 1.6f * dep * a) * ms); }
                else { const float base = fl ? 0.4f : 7.0f, d1 = fl ? 3.0f : 5.0f; wl = tap ((base + d1 * dep * (0.5f + 0.5f * a)) * ms); wr = tap ((base + d1 * dep * (0.5f + 0.5f * b)) * ms); }
                x.fbL = wl;
                x.linePos = (x.linePos + 1) % size;
            }
            else if (p.insert == 3)
            {
                for (int s = 0; s < 2; ++s)
                {
                    const float g = std::tan (kPi * 300 * std::exp2 ((0.5f + 0.5f * (s ? b : a)) * 4 * dep) / (float) sr), k = (g - 1) / (g + 1);
                    float y = in + (s ? x.fbR : x.fbL) * 0.5f;
                    for (float& z : x.ap[s]) { const float o = k * y + z; z = y - k * o; y = o; }
                    (s ? x.fbR : x.fbL) = y; (s ? wr : wl) = y;
                }
            }
            else if (p.insert == 4) { wl = wr = in * (1 - dep * (0.5f + 0.5f * a)); m = 1; }
            else { wl = in * (1 + dep * a) ; wr = in * (1 - dep * a); m = 1; }
            if (m < 1) { const float dry = 1 - 0.45f * m; x.out[(size_t) i] = in * dry + wl * m; x.outR[(size_t) i] = in * dry + wr * m; }
            else { x.out[(size_t) i] = wl; x.outR[(size_t) i] = wr; }
        }
    }

    void colour (Channel& x, const Patch& p, int n)
    {
        auto& s = x.col;
        static constexpr float kRate[kNumColors] = { 0, 40000, 26040, 47000, 27000, 25000, 29762 };
        const float fs = kRate[(int) p.color] * std::exp2 ((p.clock - 0.5f) * 2);
        const double inc = fs / sr;
        const bool rough = p.color == Color::SP1200 || p.color == Color::TR707;      // las demas conservan el brillo: eran planas hasta cerca del limite
        const float aa = coef (fs * (rough ? 0.48f : 0.95f)), out = coef (rough ? std::min (fs * 0.42f, 18000.0f) : fs * 0.95f);
        for (int i = 0; i < n; ++i)
        {
            float in = x.out[(size_t) i];
            if (p.color == Color::MPC60) in = std::tanh (in * 1.35f) * 0.86f;          // entrada
            s.aa += (in - s.aa) * aa; s.aa2 += (s.aa - s.aa2) * aa;
            s.phase += inc;
            while (s.phase >= 1)
            {
                s.phase -= 1;
                float v = std::clamp (s.aa2, -1.0f, 1.0f);
                switch (p.color)
                {
                    case Color::SP1200: v = std::round (v * 2047) / 2047; break;       // 12 bits lineales
                    case Color::MPC60:                                                 // 12 bits no lineales
                    { const float m = std::sqrt (std::abs (v)); const float q = std::round (m * 2047) / 2047; v = std::copysign (q * q, v); break; }
                    case Color::DMX:                                                   // 8 bits companded (AM6070)
                    {
                        const float m = std::abs (v) * 8031; int c8 = 0;
                        static constexpr float ed[9] = { 0, 33, 99, 231, 495, 1023, 2079, 4191, 8415 };
                        while (c8 < 7 && m >= ed[c8 + 1]) ++c8;
                        const float st = (float) (2 << c8);
                        v = std::copysign ((ed[c8] + std::min (15.0f, std::round ((m - ed[c8]) / st)) * st) / 8031, v); break;
                    }
                    case Color::TR707: v = std::round (v * 127) / 127; break;
                    default: v = std::round (v * 32767) / 32767; break;
                }
                s.held = v;
            }
            float y = s.held;
            s.env = std::max (std::abs (y), s.env * (1 - tcoef (0.12f)));
            if (p.color == Color::SP1200)
            {
                // salida con filtro de 4 polos que se cierra con la caida (como las salidas 1-2 con SSM2044)
                const float f = coef (1800 + 9500 * std::min (1.0f, s.env * 1.6f));
                float u = std::tanh (y * 1.15f - s.s[3] * 0.25f);
                for (float& z : s.s) { z += (u - z) * std::min (0.95f, f * 1.6f); u = z; }
                y = u * 1.12f;
            }
            else
            {
                for (int k = 0; k < 2; ++k) { s.s[k] += (y - s.s[k]) * out; y = s.s[k]; }
                if (p.color == Color::ASR10) y = std::tanh (y * 1.12f) * 0.93f;             // OTTO: 16 bits a 29,76 kHz y salida con algo de saturacion
                else if (p.color == Color::MPC60) y = std::tanh (y * 1.25f) * 0.92f;
                else if (p.color == Color::HR16) { s.sh += (y - s.sh) * coef (5000); y += (y - s.sh) * 0.35f; }
                else if (p.color == Color::DMX || p.color == Color::TR707) y *= 1 - 0.25f * (1 - std::min (1.0f, s.env * 2));   // la VCA cierra la cola
            }
            x.out[(size_t) i] = y;
        }
    }
};

//==============================================================================
Workstation::Workstation() : d (std::make_unique<Impl>()) { tables(); held.reserve (64); d->prepare (44100); }
Workstation::~Workstation() = default;
void Workstation::prepare (double sr) { d->prepare (sr > 0 ? sr : 44100); }
void Workstation::reset() { d->reset(); }
double Workstation::bpmNow() const { return hostBpm > 0 ? hostBpm : d->c ? d->c->p.bpm : 96.0; }

void Workstation::setProject (const Compiled* c)
{
    if (c == d->c) return;
    // una voz no puede seguir leyendo un sonido o motor que ya no esta
    for (size_t i = 0; i < kChannels; ++i)
        for (auto& v : d->ch[i].v)
            if (v.on && (! c || (d->c && d->c->p.ch[i].engine != c->p.ch[i].engine) || (v.sA && v.sA != c->s1[i].get()) || (v.sB && v.sB != c->s2[i].get()))) v = Voice {};
    d->c = c;
    if (c && running) locate (pos);
}

void Workstation::locate (double t)
{
    if (! d->c) return;
    pat = std::clamp (pat, 0, (int) d->c->p.pats.size() - 1);
    const double len = d->c->p.pats[(size_t) pat].length();
    pos = std::fmod (std::max (0.0, t), len);
    for (size_t i = 0; i < kChannels; ++i)
    {
        const auto& n = d->c->play[(size_t) pat][i];
        d->next[i] = (size_t) (std::lower_bound (n.begin(), n.end(), pos - 1e-6, [] (const Note& a, double b) { return (double) a.tick < b; }) - n.begin());
    }
}
void Workstation::setPattern (int i)
{
    if (! d->c) { pat = std::max (0, i); return; }
    pat = std::clamp (i, 0, (int) d->c->p.pats.size() - 1); queued = -1;
    locate (running ? pos : 0);
}
void Workstation::locateAbsolute (double t)
{
    if (! d->c) return;
    const auto& P = d->c->p;
    if (! songMode || P.song.empty()) { locate (t); return; }
    double total = 0;
    auto len = [&] (const SongStep& s) { return (double) P.pats[(size_t) std::clamp (s.pattern, 0, (int) P.pats.size() - 1)].length(); };
    for (auto& s : P.song) total += len (s) * std::max (1, s.repeats);
    t = std::fmod (std::max (0.0, t), total);
    for (size_t k = 0; k < P.song.size(); ++k)
        for (int r = 0; r < std::max (1, P.song[k].repeats); ++r)
        {
            const double l = len (P.song[k]);
            if (t < l) { songStep = (int) k; songRep = r; pat = std::clamp (P.song[k].pattern, 0, (int) P.pats.size() - 1); locate (t); return; }
            t -= l;
        }
}
// fin de una secuencia: repite, pasa a la que esta en cola o al siguiente paso de la cancion
void Workstation::advancePattern()
{
    const auto& P = d->c->p;
    if (songMode && ! P.song.empty())
    {
        if (++songRep >= std::max (1, P.song[(size_t) songStep % P.song.size()].repeats)) { songRep = 0; if (++songStep >= (int) P.song.size()) { songStep = 0; if (! looping) { stop(); return; } } }
        pat = std::clamp (P.song[(size_t) songStep % P.song.size()].pattern, 0, (int) P.pats.size() - 1);
    }
    else if (queued >= 0) { pat = std::clamp (queued, 0, (int) P.pats.size() - 1); queued = -1; }
    else if (! looping) { stop(); return; }
    d->next.fill (0);
}
void Workstation::play (double from, int countInTicks)
{
    running = true; pre = countInTicks; repeatIndex = -1;
    if (songMode && d->c && ! d->c->p.song.empty() && from <= 0) { songStep = songRep = 0; pat = std::clamp (d->c->p.song[0].pattern, 0, (int) d->c->p.pats.size() - 1); }
    locate (from);
}
void Workstation::stop()
{
    running = false; pre = 0; freePos = 0; repeatIndex = -1;
    for (auto& o : d->offs) { d->noteOff (o.channel, o.note); if (listener) listener (listenerUser, o.channel, o.note, 0, pos, 0, Source::Sequence); }
    d->offs.clear();
}
void Workstation::noteOn (int c, int n, int v) { d->noteOn (c, n, v); if (listener) listener (listenerUser, c, n, v, pos, 0, Source::Live); }
void Workstation::setMod (int c, float m) { if (c >= 0 && c < kChannels) d->ch[(size_t) c].mod = m; }
void Workstation::holdRepeat (int c, int n, int v)
{
    releaseRepeat (c, n);
    if (held.empty() && ! running) { freePos = 0; repeatIndex = -1; }      // parada: el primer golpe suena al momento
    if (held.size() < 64) held.push_back ({ c, n, v });
}
void Workstation::releaseRepeat (int c, int n) { held.erase (std::remove_if (held.begin(), held.end(), [=] (const Held& h) { return h.channel == c && h.note == n; }), held.end()); }
// cuantos pasos de la rejilla (con swing) han pasado ya
long Workstation::gridIndex (double at) const
{
    long k = (long) std::floor (at / repeatStep) - 1;
    while ((double) swungTick ((int) (k + 1) * repeatStep, d->c->p) <= at + 1e-6) ++k;
    return k;
}
void Workstation::noteOff (int c, int n) { d->noteOff (c, n); if (listener) listener (listenerUser, c, n, 0, pos, 0, Source::Live); }
void Workstation::setBend (int c, float s) { if (c >= 0 && c < kChannels) d->ch[(size_t) c].bend = s; }
void Workstation::allNotesOff()
{
    if (listener) for (auto& o : d->offs) listener (listenerUser, o.channel, o.note, 0, pos, 0, Source::Sequence);
    d->offs.clear();
    for (size_t i = 0; i < kChannels; ++i) { d->ch[i].stack.clear(); if (d->c) for (auto& v : d->ch[i].v) if (v.on) d->release (v, d->c->p.ch[i]); }
}
float Workstation::meter (int c) const { return d->ch[(size_t) std::clamp (c, 0, 15)].meter; }
float Workstation::gainReduction() const { return d->gr; }
bool Workstation::silent() const
{
    for (auto& x : d->ch) for (auto& v : x.v) if (v.on) return false;
    return d->tail < 1e-4f;
}

void Workstation::render (float* outL, float* outR, int total, const StemOut* stems)
{
    auto& D = *d;
    std::fill (outL, outL + total, 0.0f); std::fill (outR, outR + total, 0.0f);
    if (! D.c) return;
    const Project& P = D.c->p; const Effects& F = P.fx;
    const float sr = (float) D.sr;
    bool solo = false; for (auto& c : P.ch) solo = solo || c.solo;
    int done = 0;
    while (done < total)
    {
        int n = std::min (kCtl, total - done);
        const double inc = bpmNow() / 60.0 * kPpq / D.sr;
        double wait = 1e9;
        auto offsDue = [&]
        {
            for (size_t k = 0; k < D.offs.size();)
            {
                if (D.offs[k].left <= 1e-6) { const auto o = D.offs[k]; D.offs[k] = D.offs.back(); D.offs.pop_back(); D.noteOff (o.channel, o.note); if (listener) listener (listenerUser, o.channel, o.note, 0, pos, done, Source::Sequence); }
                else { wait = std::min (wait, D.offs[k].left); ++k; }
            }
        };
        auto fire = [&] (int i, int note, int vel, double length, Source from)
        {
            for (auto& o : D.offs) if (o.channel == i && o.note == note) o.left = 1e9;     // la misma nota otra vez: la vieja ya no la apaga
            D.offs.erase (std::remove_if (D.offs.begin(), D.offs.end(), [] (const Impl::Off& o) { return o.left > 9e8; }), D.offs.end());
            D.noteOn (i, note, vel);
            if (listener) listener (listenerUser, i, note, vel, pos, done, from);
            if (D.offs.size() < D.offs.capacity()) D.offs.push_back ({ i, note, length });
            wait = std::min (wait, length);
        };
        auto repeats = [&] (double at)
        {
            if (repeatStep <= 0) return;
            const long k = gridIndex (at);
            if (k != repeatIndex)
            {
                // al empezar con la secuencia en marcha espera al siguiente paso, como en la maquina
                if (repeatIndex != -1 || ! running || std::abs (at - swungTick ((int) k * repeatStep, P)) < inc * 1.01) for (auto& h : held) fire (h.channel, h.note, h.vel, repeatStep * 0.9, Source::Repeat);
                repeatIndex = k;
            }
            wait = std::min (wait, std::max (1e-3, swungTick ((int) (k + 1) * repeatStep, P) - at));
        };
        auto advance = [&] { n = std::min (n, std::max (1, (int) std::ceil (wait / inc - 1e-9))); for (auto& o : D.offs) o.left -= n * inc; };
        if (running && pre > 0)
        {
            const double beat = std::fmod (pre, (double) kPpq);
            if (beat < 1e-6 || beat > kPpq - inc * 0.999) { D.click = 1; D.clickPh = 0; D.clickF = std::fmod (pre + 1, (double) kTicksBar) < 2 ? 1760.0f : 1175.0f; }
            wait = beat < 1e-6 ? kPpq : beat;
            offsDue(); advance();
            pre -= n * inc;
            if (pre < 1e-6) { pos += -pre; pre = 0; }
        }
        else if (running)
        {
            double len = P.pats[(size_t) pat].length();
            // dispara lo que toca justo ahora y calcula cuantas muestras faltan para lo siguiente
            offsDue();
            if (pos >= len - 1e-6)
            {
                pos = std::max (0.0, pos - len);
                advancePattern();
                if (! running) continue;
                len = P.pats[(size_t) pat].length();
            }
            for (int i = 0; i < kChannels; ++i)
            {
                const auto& list = D.c->play[(size_t) pat][(size_t) i]; auto& nx = D.next[(size_t) i];
                while (nx < list.size() && (double) list[nx].tick <= pos + 1e-6)
                {
                    const auto& e = list[nx++];
                    if (hush.load() >> i & 1) continue;
                    fire (i, e.note, e.vel, (double) e.length, Source::Sequence);
                }
                if (nx < list.size()) wait = std::min (wait, (double) list[nx].tick - pos);
            }
            if (metronome)
            {
                const double beat = std::fmod (pos, (double) kPpq);
                if (beat < inc * 0.999 || beat > kPpq - 1e-6) { D.click = 1; D.clickPh = 0; D.clickF = std::fmod (pos + 1e-6, (double) kTicksBar) < 1 ? 1760.0f : 1175.0f; }
                wait = std::min (wait, kPpq - beat < 1e-6 ? (double) kPpq : kPpq - beat);
            }
            wait = std::min (wait, len - pos);
            repeats (pos);
            advance();
            pos += n * inc;
        }
        else if (! held.empty() || ! D.offs.empty())
        {
            offsDue();
            if (! held.empty()) repeats (freePos);
            advance();
            freePos += n * inc;
        }
        float mL[kCtl] {}, mR[kCtl] {}, sD[kCtl] {}, sR[kCtl] {};
        const float sm = 1 - std::exp (-1 / (0.006f * sr));
        for (int i = 0; i < kChannels; ++i)
        {
            auto& x = D.ch[(size_t) i]; const auto& p = P.ch[(size_t) i];
            D.renderChannel (i, n);
            if (const float* e = extL[(size_t) i]) for (int s = 0; s < n; ++s) { x.out[(size_t) s] += e[done + s]; x.outR[(size_t) s] += extR[(size_t) i][done + s]; }
            const bool on = ! p.mute && (! solo || p.solo);
            const float v = on ? p.volume * p.volume * 1.4f : 0.0f;
            const float tl = v * std::cos (p.pan * kPi / 2) * 1.2f, tr = v * std::sin (p.pan * kPi / 2) * 1.2f;
            const float td = v * p.delaySend * p.delaySend, trv = v * p.reverbSend * p.reverbSend;
            if (x.fresh) { x.fresh = false; x.l = tl; x.r = tr; x.ds = td; x.rs = trv; }
            float pk = 0;
            for (int s = 0; s < n; ++s)
            {
                const float yl = x.out[(size_t) s], yr = x.outR[(size_t) s], y = (yl + yr) * 0.5f;
                x.l += (tl - x.l) * sm; x.r += (tr - x.r) * sm; x.ds += (td - x.ds) * sm; x.rs += (trv - x.rs) * sm;
                const float a = yl * x.l, b = yr * x.r;
                mL[s] += a; mR[s] += b; sD[s] += y * x.ds; sR[s] += y * x.rs;
                pk = std::max (pk, std::max (std::abs (a), std::abs (b)));
                if (stems && stems->ch[i][0]) { stems->ch[i][0][done + s] = a; stems->ch[i][1][done + s] = b; }
            }
            x.meter = std::max (pk, x.meter * (1 - (float) n / (sr * 0.15f)));
        }
        //---- consola
        const float bpm = (float) bpmNow(), want = std::clamp (60.0f / bpm / 4 * (float) std::clamp (F.delayDiv, 1, 8) * sr, 64.0f, (float) D.dL.size() - 64);
        const float tone = D.coef (900 * std::pow (7.0f, F.delayTone)), lowcut = D.coef (180);
        const float springTone = D.coef (1500 * std::pow (3.5f, F.springTone)), springDec = 0.35f + 0.6f * F.springDecay;
        const float hpG = std::tan (kPi * (18 + 900 * F.consoleHp * F.consoleHp) / sr), hpD = 1 / (1 + hpG * (hpG + 1.414f));
        const float drv = 1 + 3 * F.drive * F.drive, inG = 0.5f + F.limiter * 1.5f, gmaster = F.master * F.master * 1.4f;
        const bool sir = siren.load(), thr = delayThrow.load();
        for (int s = 0; s < n; ++s)
        {
            // dub siren: cuadrada suavizada con LFO de tono
            D.sirenEnv += ((sir ? 1.0f : 0.0f) - D.sirenEnv) * (sir ? 0.003f : 0.0006f);
            float sy = 0;
            if (D.sirenEnv > 1e-4f)
            {
                D.sirenLfo += (0.4f * std::pow (40.0f, F.sirenRate)) / sr; D.sirenLfo -= std::floor (D.sirenLfo);
                const float l = D.sirenLfo, m = F.sirenWave == 0 ? (l < 0.5f ? 4 * l - 1 : 3 - 4 * l) : F.sirenWave == 1 ? (l < 0.5f ? 1.0f : -1.0f) : F.sirenWave == 2 ? 2 * l - 1 : 1 - 2 * l;
                D.sirenPh += 110 * std::pow (16.0f, F.sirenPitch) * std::exp2 (m * F.sirenDepth * 1.5f) / sr; D.sirenPh -= std::floor (D.sirenPh);
                D.sirenLp += (std::tanh (std::sin (kTau * D.sirenPh) * 4) - D.sirenLp) * 0.35f;
                sy = D.sirenLp * D.sirenEnv * F.sirenLevel * 0.4f;
            }
            D.thr += ((thr ? 0.8f : 0.0f) - D.thr) * 0.002f;
            // eco de cinta sincronizado (1/8 con puntillo de fabrica), realimentacion filtrada y cruzada
            D.dLen += (want - D.dLen) * 0.0004f;
            D.wow += 0.8f / sr; D.wow -= std::floor (D.wow);
            const float dt = D.dLen + std::sin (kTau * D.wow) * sr * 0.0005f;
            const int dn = (int) D.dL.size();
            auto tap = [&] (const std::vector<float>& b) { float r = (float) D.dPos - dt; if (r < 0) r += (float) dn; const int i0 = (int) r; const float f = r - (float) i0; const float a = b[(size_t) (i0 % dn)]; return a + (b[(size_t) ((i0 + 1) % dn)] - a) * f; };
            float eL = tap (D.dL), eR = tap (D.dR);
            D.dLpL += (eL - D.dLpL) * tone; D.dLpR += (eR - D.dLpR) * tone;
            D.dHpL += (D.dLpL - D.dHpL) * lowcut; D.dHpR += (D.dLpR - D.dHpR) * lowcut;
            eL = D.dLpL - D.dHpL; eR = D.dLpR - D.dHpR;
            const float dIn = sD[s] + sy * 0.7f + (mL[s] + mR[s]) * 0.5f * D.thr;
            D.dL[(size_t) D.dPos] = std::tanh (dIn + eR * F.delayFeedback * 1.12f);
            D.dR[(size_t) D.dPos] = std::tanh (eL * F.delayFeedback * 1.12f + dIn * 0.25f);
            if (++D.dPos >= dn) D.dPos = 0;
            // muelles
            const float rin = sR[s] + sy * 0.2f + (eL + eR) * 0.08f;
            float a, b;
            if (F.reverb == 0) { a = D.sp[0].run (rin * 0.5f, springDec, springTone); b = D.sp[1].run (rin * 0.5f, springDec, springTone); }
            else
            {
                static constexpr float size[5] = { 0, 1.0f, 0.42f, 0.62f, 0.7f }, base[5] = { 0, 0.80f, 0.55f, 0.74f, 0.9f };
                const int k = std::clamp (F.reverb, 1, 4);
                D.hall.run (rin * 0.8f, size[k] * 0.98f, base[k] + (0.975f - base[k]) * F.springDecay, 0.25f + 0.7f * F.springTone, a, b);
                if (k == 4)      // puerta: la cola se corta de golpe
                {
                    if (std::abs (rin) > 0.015f) D.gate = (0.08f + 0.35f * F.springDecay) * sr; else D.gate = std::max (0.0f, D.gate - 1);
                    const float g = std::min (1.0f, D.gate / (0.02f * sr)); a *= g; b *= g;
                }
            }
            const float fL = eL * F.delayMix + (a * 0.85f + b * 0.35f) * F.springMix * 1.6f + sy, fR = eR * F.delayMix + (b * 0.85f + a * 0.35f) * F.springMix * 1.6f + sy;
            if (stems && stems->fx[0]) { stems->fx[0][done + s] = fL; stems->fx[1][done + s] = fR; }
            D.tail = std::max (std::max (std::abs (fL), std::abs (fR)), D.tail * 0.9998f);
            float o[2] = { mL[s] + fL, mR[s] + fR };
            // filtro de graves de la consola, transformador y limitador con anticipacion
            for (int k = 0; k < 2; ++k)
            {
                auto& z = D.hpS[k]; const float v3 = o[k] - z[1], v1 = hpD * z[0] + hpG * hpD * v3, v2 = z[1] + hpG * v1;
                z[0] = 2 * v1 - z[0]; z[1] = 2 * v2 - z[1];
                o[k] = o[k] - 1.414f * v1 - v2;
                o[k] = (F.drive > 0.001f ? std::tanh (o[k] * drv) / std::sqrt (drv) : o[k]) * inG;
            }
            const float pk = std::max (std::abs (o[0]), std::abs (o[1]));
            D.env = pk > D.env ? pk : D.env + (pk - D.env) * D.tcoef (0.09f);
            const float g = D.env > 0.89f ? 0.89f / D.env : 1.0f;
            D.gr += (g - D.gr) * (g < D.gr ? 0.12f : 0.002f);
            float l = D.laL[(size_t) D.laPos] * D.gr, r = D.laR[(size_t) D.laPos] * D.gr;
            D.laL[(size_t) D.laPos] = o[0]; D.laR[(size_t) D.laPos] = o[1];
            if (++D.laPos >= (int) D.laL.size()) D.laPos = 0;
            float ck = 0;
            if (D.click > 0.001f) { D.clickPh += D.clickF / sr; ck = std::sin (kTau * D.clickPh) * D.click * 0.35f; D.click *= 1 - 60 / sr; }
            D.master += (gmaster - D.master) * 0.002f;
            outL[done + s] = std::clamp (l, -0.97f, 0.97f) * D.master + ck;
            outR[done + s] = std::clamp (r, -0.97f, 0.97f) * D.master + ck;
        }
        done += n;
    }
    for (size_t i = 0; i < kChannels; ++i) if (extL[i]) { extL[i] += total; extR[i] += total; }
}
}
