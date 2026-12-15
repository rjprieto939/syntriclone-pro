#include "ChromaDSP.h"

namespace chroma
{
using namespace juce;

namespace
{
    constexpr double twoPi = MathConstants<double>::twoPi;
    inline float dbToGain (float db) { return db <= -59.9f ? 0.0f : std::pow (10.0f, db / 20.0f); }
    inline float softClip (float x) { return std::tanh (x); }
}

// ============================================================================ Biquad (RBJ)
void Biquad::lowShelf (double sr, double f, double db, double s)
{
    const double A = std::pow (10.0, db / 40.0), w = twoPi * jlimit (10.0, sr * 0.45, f) / sr, cw = std::cos (w), sw = std::sin (w);
    const double al = sw / 2.0 * std::sqrt ((A + 1 / A) * (1 / s - 1) + 2), sa = 2 * std::sqrt (A) * al;
    set (A * ((A + 1) - (A - 1) * cw + sa), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sa),
         (A + 1) + (A - 1) * cw + sa, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sa);
}
void Biquad::highShelf (double sr, double f, double db, double s)
{
    const double A = std::pow (10.0, db / 40.0), w = twoPi * jlimit (10.0, sr * 0.45, f) / sr, cw = std::cos (w), sw = std::sin (w);
    const double al = sw / 2.0 * std::sqrt ((A + 1 / A) * (1 / s - 1) + 2), sa = 2 * std::sqrt (A) * al;
    set (A * ((A + 1) + (A - 1) * cw + sa), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sa),
         (A + 1) - (A - 1) * cw + sa, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sa);
}
void Biquad::peak (double sr, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = twoPi * jlimit (10.0, sr * 0.45, f) / sr, al = std::sin (w) / (2 * q), cw = std::cos (w);
    set (1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
}
void Biquad::lowpass (double sr, double f, double q)
{
    const double w = twoPi * jlimit (10.0, sr * 0.45, f) / sr, al = std::sin (w) / (2 * q), cw = std::cos (w);
    set ((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + al, -2 * cw, 1 - al);
}
void Biquad::highpass (double sr, double f, double q)
{
    const double w = twoPi * jlimit (10.0, sr * 0.45, f) / sr, al = std::sin (w) / (2 * q), cw = std::cos (w);
    set ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + al, -2 * cw, 1 - al);
}
void Biquad::bandpass (double sr, double f, double q)
{
    const double w = twoPi * jlimit (10.0, sr * 0.45, f) / sr, al = std::sin (w) / (2 * q), cw = std::cos (w);
    set (al, 0, -al, 1 + al, -2 * cw, 1 - al);
}

StringArray moduleNames() { return { "CHARACTER", "MOVEMENT", "DIFFUSION", "TEXTURE" }; }
StringArray effectNames (int m)
{
    switch (m)
    {
        case 0: return { "DRIVE", "SWEETEN", "FUZZ", "HOWL", "SWELL" };
        case 1: return { "DOUBLER", "VIBRATO", "PHASER", "TREMOLO", "PITCH" };
        case 2: return { "CASCADE", "REELS", "SPACE", "COLLAGE", "REVERSE" };
        default: return { "FILTER", "SQUASH", "CASSETTE", "BROKEN", "INTERFERENCE" };
    }
}

// ============================================================================ A: CHARACTER (a 2x)
namespace
{
    /** DRIVE: previo de valvulas, recorte suave asimetrico en dos etapas. */
    class Drive : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; reset(); }
        void reset() override { for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); dc[c].reset(); } hp[0].setLP (sr, 40); hp[1].setLP (sr, 40); dc[0].setLP (sr, 10); dc[1].setLP (sr, 10); }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const float gain = dbToGain (3.0f + p.amount * 33.0f);
            const float comp = 1.0f / (0.6f + 0.4f * std::sqrt (gain));
            const double cut = 11000.0 - p.amount * 5000.0;
            lp[0].setLP (sr, cut); lp[1].setLP (sr, cut);
            const float bias = 0.22f;
            for (int c = 0; c < 2; ++c)
            {
                const float* in = c == 0 ? iL : iR; float* out = c == 0 ? oL : oR;
                for (int i = 0; i < n; ++i)
                {
                    float x = hp[c].hp (in[i]) * gain;
                    x = softClip (x + bias) - softClip (bias);                  // primera etapa asimetrica (armonicos pares)
                    x = 1.5f * x / (1.0f + std::abs (x)) * 0.9f;                 // segunda etapa suave
                    x = dc[c].hp (x);
                    out[i] = lp[c].lp (x) * comp * 1.6f;
                }
            }
        }
    private:
        OnePole hp[2], lp[2], dc[2];
    };

    /** SWEETEN: previo con compresion optica sutil, armonicos pares y curva de EQ musical. */
    class Sweeten : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; lo[0].lowShelf (sr, 110, 2.5); lo[1] = lo[0]; hi[0].highShelf (sr, 9000, 2.0); hi[1] = hi[0]; mid[0].peak (sr, 450, 0.8, -1.0); mid[1] = mid[0]; reset(); }
        void reset() override { env = 0; gr = 1; for (int c = 0; c < 2; ++c) { lo[c].reset(); hi[c].reset(); mid[c].reset(); dc[c].reset(); dc[c].setLP (sr, 12); } }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const float thr = dbToGain (-12.0f - p.amount * 14.0f), ratio = 1.5f + p.amount * 2.5f;
            const float att = (float) std::exp (-1.0 / (0.010 * sr));
            const float h = 0.15f + p.amount * 0.45f;
            for (int i = 0; i < n; ++i)
            {
                const float lvl = jmax (std::abs (iL[i]), std::abs (iR[i]));
                // celula optica: la liberacion se alarga cuanto mas comprime
                const float rel = (float) std::exp (-1.0 / ((0.08 + 0.5 * (1.0f - gr)) * sr));
                env = lvl > env ? att * env + (1 - att) * lvl : rel * env + (1 - rel) * lvl;
                const float target = env > thr ? std::pow (env / thr, 1.0f / ratio - 1.0f) : 1.0f;
                gr += 0.002f * (target - gr);
                const float mk = 1.0f + (1.0f - std::pow (thr, 1.0f - 1.0f / ratio)) * 0.35f;
                for (int c = 0; c < 2; ++c)
                {
                    float x = (c == 0 ? iL[i] : iR[i]) * gr * mk;
                    x = x + h * dc[c].hp (x * x);                                 // armonico par (2o)
                    x = mid[c].process (hi[c].process (lo[c].process (x)));
                    (c == 0 ? oL : oR)[i] = 0.98f * x / (1.0f + 0.15f * std::abs (x));
                }
            }
        }
    private:
        float env = 0, gr = 1;
        Biquad lo[2], hi[2], mid[2];
        OnePole dc[2];
    };

    /** FUZZ: fuzz de transistores con puerta sutil y respuesta al ataque (la polarizacion se mueve con la envolvente). */
    class Fuzz : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; reset(); }
        void reset() override
        {
            e.set (sr, 2, 60); e.reset(); gate = 1;
            for (int c = 0; c < 2; ++c) { hp[c].reset(); lp[c].reset(); dc[c].reset(); hp[c].setLP (sr, 90); dc[c].setLP (sr, 15); }
        }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const float gain = dbToGain (18.0f + p.amount * 30.0f);
            const double cut = 6500.0 - p.amount * 2500.0;
            lp[0].setLP (sr, cut); lp[1].setLP (sr, cut);
            const float gThr = 0.0025f + 0.004f * (1.0f - p.amount);
            for (int i = 0; i < n; ++i)
            {
                const float en = e.process (0.5f * (iL[i] + iR[i]));
                gate += ((en > gThr ? 1.0f : 0.0f) - gate) * (en > gThr ? 0.02f : 0.0008f);
                const float bias = 0.35f * (1.0f - jmin (1.0f, en * 8.0f));      // ataque: el transistor "se abre" con la pulsacion
                for (int c = 0; c < 2; ++c)
                {
                    float x = hp[c].hp (c == 0 ? iL[i] : iR[i]) * gain + bias;
                    x = x > 0 ? std::tanh (x * 1.2f) : jmax (-0.7f, std::tanh (x * 2.2f) * 0.75f);   // silicio asimetrico
                    x = dc[c].hp (x);
                    (c == 0 ? oL : oR)[i] = lp[c].lp (x) * gate * 0.55f;
                }
            }
        }
    private:
        Envelope e;
        float gate = 1;
        OnePole hp[2], lp[2], dc[2];
    };

    /** HOWL: fuzz agresivo y filtro resonante (paso banda / bajo) que sigue a la envolvente. */
    class Howl : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; reset(); }
        void reset() override { e.set (sr, 4, 140); e.reset(); for (int c = 0; c < 2; ++c) { f[c].reset(); hp[c].reset(); hp[c].setLP (sr, 80); } smooth = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const float gain = dbToGain (26.0f + p.amount * 22.0f);
            const double q = 3.0 + p.amount * 9.0;
            for (int i = 0; i < n; ++i)
            {
                const float en = e.process (0.5f * (iL[i] + iR[i]));
                smooth += 0.002f * (jmin (1.0f, en * 6.0f) - smooth);
                if ((i & 7) == 0)
                {
                    const double fc = 280.0 * std::pow (2.0, smooth * (2.5 + 2.5 * p.amount));   // auto-wah: abre con la pulsacion
                    f[0].set (sr, fc, q); f[1].set (sr, fc, q);
                }
                for (int c = 0; c < 2; ++c)
                {
                    float x = hp[c].hp (c == 0 ? iL[i] : iR[i]) * gain;
                    x = std::tanh (x) + 0.2f * std::tanh (x * 3.0f);
                    float l, b, h; f[c].process (x, l, b, h);
                    (c == 0 ? oL : oR)[i] = std::tanh ((b * 0.75f + l * 0.35f) * 0.9f) * 0.6f;
                }
            }
        }
    private:
        Envelope e;
        float smooth = 0;
        Svf f[2];
        OnePole hp[2];
    };

    /** SWELL: auto-volumen disparado por la envolvente, ataque exponencial suave. */
    class Swell : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; reset(); }
        void reset() override { e.set (sr, 1, 40); e.reset(); g = 0; armed = true; quiet = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const float rise = (float) (1.0 - std::exp (-1.0 / ((0.04 + p.amount * 1.8) * sr)));
            const float fall = (float) (1.0 - std::exp (-1.0 / (0.025 * sr)));
            const float on = 0.006f, off = 0.0025f;
            for (int i = 0; i < n; ++i)
            {
                const float en = e.process (jmax (std::abs (iL[i]), std::abs (iR[i])));
                if (armed && en > on) { armed = false; g = 0; }                   // nueva nota: empieza desde cero
                if (en < off) { if (++quiet > (int) (0.05 * sr)) armed = true; } else quiet = 0;
                const float target = armed ? 0.0f : 1.0f;
                g += (target > g ? rise : fall) * (target - g);
                const float curve = g * g * (3.0f - 2.0f * g);                    // curva suave
                oL[i] = iL[i] * curve; oR[i] = iR[i] * curve;
            }
        }
    private:
        Envelope e;
        float g = 0;
        bool armed = true;
        int quiet = 0;
    };
}

// ============================================================================ B: MOVEMENT
namespace
{
    class Doubler : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; d[0].prepare ((int) (0.06 * sr)); d[1].prepare ((int) (0.06 * sr)); drift.prepare (sr, 0.7); reset(); }
        void reset() override { d[0].reset(); d[1].reset(); ph = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const double baseL = (0.005 + p.amount * 0.022) * sr, baseR = (0.009 + p.amount * 0.036) * sr;
            const double depth = 0.00035 * sr * (0.5 + p.sec);
            const double inc = jmin (3.0, p.rateHz) * 0.35 / sr;
            const float wet = 0.55f + 0.35f * p.amount, dryG = 0.85f - 0.25f * p.amount;
            for (int i = 0; i < n; ++i)
            {
                ph += inc; if (ph >= 1.0) ph -= 1.0;
                const double dr = drift.next() * p.sec * 0.0008 * sr;
                const double mL = std::sin (twoPi * ph) * depth + dr, mR = std::sin (twoPi * (ph + 0.31)) * depth - dr;
                d[0].push (iL[i]); d[1].push (iR[i]);
                const float yl = d[0].read (baseL + mL), yr = d[1].read (baseR + mR);
                // pista doblada a cada lado (efecto Haas) sobre la original
                oL[i] = iL[i] * dryG + yr * wet * 0.8f + yl * wet * 0.2f;
                oR[i] = iR[i] * dryG + yl * wet * 0.8f + yr * wet * 0.2f;
            }
        }
    private:
        DelayLine d[2];
        double ph = 0;
        Drift drift;
    };

    class Vibrato : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; d[0].prepare ((int) (0.03 * sr)); d[1].prepare ((int) (0.03 * sr)); wow.prepare (sr, 1.2); flut.prepare (sr, 9.0); reset(); }
        void reset() override { d[0].reset(); d[1].reset(); ph = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            // profundidad en desviacion de tono (no en ms) para que suene igual a cualquier velocidad
            const double rate = jmax (0.05, p.rateHz);
            const double cents = 4.0 + p.amount * 60.0;
            const double depth = jmin (0.009 * sr, (std::pow (2.0, cents / 1200.0) - 1.0) * sr / (twoPi * rate));
            const double centre = 0.0105 * sr;
            for (int i = 0; i < n; ++i)
            {
                ph += rate / sr; if (ph >= 1.0) ph -= 1.0;
                const double tape = (wow.next() * 0.0012 + flut.next() * 0.00012) * sr * p.sec;   // fluctuacion de cinta
                const double m = std::sin (twoPi * ph) * depth + tape;
                d[0].push (iL[i]); d[1].push (iR[i]);
                oL[i] = d[0].read (centre + m); oR[i] = d[1].read (centre + m);
            }
        }
    private:
        DelayLine d[2];
        double ph = 0;
        Drift wow, flut;
    };

    class Phaser : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; drift.prepare (sr, 0.5); reset(); }
        void reset() override { for (auto& c : z) for (auto& s : c) s = 0; fb[0] = fb[1] = 0; ph = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const int stages = p.amount > 0.6f ? 6 : 4;
            const float feedback = 0.15f + p.amount * 0.6f;
            const double rate = jmax (0.02, p.rateHz);
            for (int i = 0; i < n; ++i)
            {
                ph += rate * (1.0 + drift.next() * p.sec * 0.4) / sr; if (ph >= 1.0) ph -= 1.0;
                for (int c = 0; c < 2; ++c)
                {
                    const double l = 0.5 + 0.5 * std::sin (twoPi * (ph + c * 0.25));
                    const double fc = 180.0 * std::pow (2.0, l * (2.5 + 2.5 * p.amount));
                    const double t = std::tan (MathConstants<double>::pi * jmin (fc, sr * 0.45) / sr);
                    const float a = (float) ((t - 1.0) / (t + 1.0));
                    const float x = (c == 0 ? iL[i] : iR[i]);
                    float y = x + std::tanh (fb[c] * feedback);                      // realimentacion calida
                    for (int s = 0; s < stages; ++s) { const float o = a * y + z[c][s]; z[c][s] = y - a * o; y = o; }
                    fb[c] = y;
                    (c == 0 ? oL : oR)[i] = 0.6f * (x + y);
                }
            }
        }
    private:
        float z[2][6] {}, fb[2] {};
        double ph = 0;
        Drift drift;
    };

    class Tremolo : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; drift.prepare (sr, 1.5); reset(); }
        void reset() override { ph = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            // AMOUNT: de seno suave (abajo) a cuadrada cortante (arriba), con mas profundidad
            const float depth = jmin (1.0f, 0.2f + p.amount * 1.1f);
            const float shape = 1.0f + std::pow (jmax (0.0f, p.amount - 0.35f) / 0.65f, 1.5f) * 14.0f;
            const double rate = jmax (0.05, p.rateHz);
            const float norm = 1.0f / std::tanh (shape);
            for (int i = 0; i < n; ++i)
            {
                ph += rate * (1.0 + drift.next() * p.sec * 0.3) / sr; if (ph >= 1.0) ph -= 1.0;
                const float s = std::tanh (shape * (float) std::sin (twoPi * ph)) * norm;
                const float g = 1.0f - depth * (0.5f - 0.5f * s);
                oL[i] = iL[i] * g; oR[i] = iR[i] * g;
            }
        }
    private:
        double ph = 0;
        Drift drift;
    };

    /** PITCH: desplazador granular de -1 a +1 octava (dos cabezas con ventana), glide y caracter lo-fi. */
    class Pitch : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; d[0].prepare ((int) (0.2 * sr)); d[1].prepare ((int) (0.2 * sr)); drift.prepare (sr, 3.0); reset(); }
        void reset() override { d[0].reset(); d[1].reset(); phase = 0; ratio = 1; lpz[0] = lpz[1] = 0; }
        static double semisFor (float amount)
        {
            double s = (amount - 0.5) * 24.0;
            for (double t : { -12.0, -7.0, -5.0, 0.0, 5.0, 7.0, 12.0 })
                if (std::abs (s - t) < 0.75) s = t + (s - t) * 0.15;                    // imanes musicales
            return s;
        }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const double targetRatio = std::pow (2.0, semisFor (p.amount) / 12.0);
            const double glide = 1.0 - std::exp (-1.0 / ((0.005 + p.p1 * 0.6) * sr));      // RATE = glide
            const double win = 0.06 * sr;
            const float lofiA = (float) (1.0 - std::exp (-twoPi * (16000.0 - p.sec * 12500.0) / sr));
            for (int i = 0; i < n; ++i)
            {
                ratio += glide * (targetRatio - ratio);
                const double wob = 1.0 + drift.next() * p.sec * 0.004;
                phase += (1.0 - ratio * wob) / win;
                phase -= std::floor (phase);
                d[0].push (iL[i]); d[1].push (iR[i]);
                const double ph2 = std::fmod (phase + 0.5, 1.0);
                const float w1 = (float) std::sin (MathConstants<double>::pi * phase), w2 = (float) std::sin (MathConstants<double>::pi * ph2);
                for (int c = 0; c < 2; ++c)
                {
                    const float y = d[c].read (2.0 + phase * win) * w1 * w1 + d[c].read (2.0 + ph2 * win) * w2 * w2;
                    lpz[c] += lofiA * (y - lpz[c]);
                    (c == 0 ? oL : oR)[i] = lpz[c];
                }
            }
        }
    private:
        DelayLine d[2];
        double phase = 0, ratio = 1;
        float lpz[2] {};
        Drift drift;
    };
}

// ============================================================================ C: DIFFUSION (salida = solo efecto)
namespace
{
    /** CASCADE: delay BBD, paso bajo en cada repeticion (mas oscuro cuanto mas largo), auto-oscilacion controlada. */
    class Cascade : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; for (auto& x : d) x.prepare ((int) (2.2 * sr)); drift.prepare (sr, 0.4); reset(); }
        void reset() override { for (int c = 0; c < 2; ++c) { d[c].reset(); lp[c].reset(); lp2[c].reset(); hp[c].reset(); } ts = -1; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const double target = jlimit (0.02, 2.0, p.timeSec) * sr;
            if (ts < 0) ts = target;
            const double cut = jlimit (1800.0, 9000.0, 9000.0 * std::pow (0.06 / jmax (0.02, p.timeSec), 0.35));
            for (int c = 0; c < 2; ++c) { lp[c].setLP (sr, cut); lp2[c].setLP (sr, cut * 1.3); hp[c].setLP (sr, 60); }
            const float fb = p.amount * 1.08f;
            for (int i = 0; i < n; ++i)
            {
                ts += (target - ts) * 0.00025;                                       // cambiar el tiempo "estira" el tono como el BBD
                const double mod = drift.next() * p.sec * 0.004 * sr + std::sin (twoPi * (i + cnt) * 0.6 / sr) * 0.0003 * sr;
                for (int c = 0; c < 2; ++c)
                {
                    const float y = d[c].read (ts + mod + c * 0.0007 * sr);
                    float w = lp2[c].lp (lp[c].lp (y));
                    w = hp[c].hp (w);
                    const float in = (c == 0 ? iL[i] : iR[i]);
                    d[c].push (softClip (in + w * fb));                              // la saturacion limita la auto-oscilacion
                    (c == 0 ? oL : oR)[i] = w;
                }
            }
            cnt += n;
        }
    private:
        DelayLine d[2];
        OnePole lp[2], lp2[2], hp[2];
        Drift drift;
        double ts = -1;
        int64 cnt = 0;
    };

    /** REELS: eco de cinta gastada, saturacion magnetica, wow y flutter, perdida de agudos progresiva. */
    class Reels : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; for (auto& x : d) x.prepare ((int) (2.2 * sr)); wow.prepare (sr, 0.6); flut.prepare (sr, 7.0); reset(); }
        void reset() override { for (int c = 0; c < 2; ++c) { d[c].reset(); lp[c].reset(); hp[c].reset(); } ts = -1; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const double target = jlimit (0.03, 2.0, p.timeSec) * sr;
            if (ts < 0) ts = target;
            const double cut = 5200.0 - p.amount * 1800.0;
            for (int c = 0; c < 2; ++c) { lp[c].setLP (sr, cut); hp[c].setLP (sr, 120); }
            const float fb = p.amount * 1.02f;
            for (int i = 0; i < n; ++i)
            {
                ts += (target - ts) * 0.00015;
                const double m = (wow.next() * (0.0008 + 0.004 * p.sec) + flut.next() * (0.00008 + 0.0004 * p.sec)) * sr;
                for (int c = 0; c < 2; ++c)
                {
                    const float y = d[c].read (ts + m);
                    float w = hp[c].hp (lp[c].lp (y));
                    const float in = (c == 0 ? iL[i] : iR[i]);
                    const float rec = in + w * fb;
                    d[c].push (std::tanh (rec * 1.4f) / 1.4f + (rnd.nextFloat() - 0.5f) * 0.0004f);   // cabeza de grabacion
                    (c == 0 ? oL : oR)[i] = w;
                }
            }
        }
    private:
        DelayLine d[2];
        OnePole lp[2], hp[2];
        Drift wow, flut;
        Random rnd;
        double ts = -1;
    };

    /** SPACE: reverb hibrida (difusores Schroeder + FDN de 8 lineas), de sala pequena a nube ambiental. */
    class Space : public Effect
    {
    public:
        void prepare (double r, int) override
        {
            sr = r;
            for (auto& l : lines) l.prepare ((int) (0.25 * 2.6 * sr) + 64);
            for (auto& a : ap) a.prepare ((int) (0.03 * 2.6 * sr) + 16);
            for (auto& dd : mods) dd.prepare (sr, 0.3 + rnd.nextFloat() * 0.4);
            reset();
        }
        void reset() override { for (auto& l : lines) l.reset(); for (auto& a : ap) a.reset(); for (auto& s : damp) s.reset(); }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            static const double base[8] = { 0.0297, 0.0371, 0.0411, 0.0437, 0.0533, 0.0617, 0.0683, 0.0749 };
            static const double apb[4] = { 0.0047, 0.0068, 0.0102, 0.0129 };
            const double size = 0.35 + p.p1 * 2.2;                                    // TIME = tamano
            const double rt60 = 0.3 + std::pow (p.amount, 1.6) * 14.0;               // AMOUNT = cola / densidad
            const double cut = 9500.0 - p.amount * 4000.0;
            for (auto& s : damp) s.setLP (sr, cut);
            const float diff = 0.45f + p.amount * 0.3f;
            for (int i = 0; i < n; ++i)
            {
                float x = 0.5f * (iL[i] + iR[i]);
                for (int k = 0; k < 4; ++k)
                {
                    const float dl = ap[k].read (apb[k] * size * sr);
                    const float v = x + dl * diff;
                    ap[k].push (v);
                    x = dl - v * diff;
                }
                float o[8];
                for (int k = 0; k < 8; ++k)
                {
                    const double len = base[k] * size * sr * (1.0 + mods[k].next() * p.sec * 0.012);
                    o[k] = lines[k].read (len);
                }
                // matriz de Householder (energia constante)
                float sum = 0; for (float v : o) sum += v;
                sum *= 0.25f;
                for (int k = 0; k < 8; ++k)
                {
                    const double len = base[k] * size;
                    const float g = (float) std::pow (10.0, -3.0 * len / rt60);
                    const float in = (k % 2 == 0 ? iL[i] : iR[i]) * 0.15f + x * 0.35f;
                    lines[k].push (damp[k].lp ((o[k] - sum) * g) + in);
                }
                oL[i] = (o[0] - o[2] + o[4] - o[6]) * 0.5f;
                oR[i] = (o[1] - o[3] + o[5] - o[7]) * 0.5f;
            }
        }
    private:
        DelayLine lines[8], ap[4];
        OnePole damp[8];
        Drift mods[8];
        Random rnd;
    };

    /** COLLAGE: micro-looper granular espontaneo: trozos del pasado reciente, saltos de octava, cortes ritmicos. */
    class Collage : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; len = (int) (8.0 * sr); buf.setSize (2, len); reset(); }
        void reset() override { buf.clear(); w = 0; next = 0; for (auto& g : grains) g.on = false; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const double gl = jlimit (0.04, 1.2, p.timeSec);
            const float fb = p.amount * 0.75f;
            for (int i = 0; i < n; ++i)
            {
                if (--next <= 0)
                {
                    // nuevo grano: desde un punto del pasado reciente, a veces una octava arriba / abajo o al reves
                    next = (int) (gl * sr * (0.5 + 0.5 * rnd.nextFloat()) * (1.3 - 0.8 * p.amount));
                    for (auto& g : grains)
                        if (! g.on)
                        {
                            g.on = true; g.pos = 0;
                            g.length = gl * sr * (0.6 + 0.4 * rnd.nextFloat());
                            const double back = g.length + rnd.nextFloat() * gl * sr * 2.0;
                            g.start = w - jmin ((double) len - 2, back);
                            const float rr = rnd.nextFloat();
                            g.rate = rr < p.sec * 0.35f ? 2.0 : rr < p.sec * 0.6f ? 0.5 : 1.0;
                            g.rev = rnd.nextFloat() < p.sec * 0.3f;
                            g.gain = rnd.nextFloat() < 0.15f * p.sec ? 0.0f : 1.0f;     // corte ritmico
                            g.pan = (rnd.nextFloat() - 0.5f) * 0.8f;
                            break;
                        }
                }
                float yl = 0, yr = 0;
                for (auto& g : grains)
                {
                    if (! g.on) continue;
                    const double t = g.pos / g.length;
                    if (t >= 1.0) { g.on = false; continue; }
                    const float wnd = (float) std::sin (MathConstants<double>::pi * t);
                    double rp = g.rev ? g.start + g.length - g.pos * g.rate : g.start + g.pos * g.rate;
                    while (rp < 0) rp += len;
                    const int i0 = (int) rp % len; const float fr = (float) (rp - std::floor (rp));
                    const int i1 = (i0 + 1) % len;
                    const float sL = buf.getSample (0, i0) + fr * (buf.getSample (0, i1) - buf.getSample (0, i0));
                    const float sR = buf.getSample (1, i0) + fr * (buf.getSample (1, i1) - buf.getSample (1, i0));
                    const float gg = wnd * wnd * g.gain;
                    yl += sL * gg * (1.0f - g.pan); yr += sR * gg * (1.0f + g.pan);
                    g.pos += 1.0;
                }
                buf.setSample (0, w, iL[i] + std::tanh (yl * fb));
                buf.setSample (1, w, iR[i] + std::tanh (yr * fb));
                w = (w + 1) % len;
                oL[i] = yl * 0.8f; oR[i] = yr * 0.8f;
            }
        }
    private:
        struct Grain { bool on = false; double start = 0, pos = 0, length = 1, rate = 1; bool rev = false; float gain = 1, pan = 0; };
        std::array<Grain, 6> grains;
        AudioBuffer<float> buf;
        int len = 1, w = 0, next = 0;
        Random rnd;
    };

    /** REVERSE: delay inverso en tiempo real (dos cabezas cruzadas con ventana), cambio de velocidad / octava. */
    class Reverse : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; for (auto& x : d) x.prepare ((int) (4.5 * sr)); reset(); }
        void reset() override { for (auto& x : d) x.reset(); phase = 0; fbz[0] = fbz[1] = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const double chunk = jlimit (0.05, 2.0, p.timeSec) * sr;
            // DRIFT: velocidad de lectura (normal, octava arriba, octava abajo)
            const double speed = p.sec < 0.34f ? 1.0 : p.sec < 0.67f ? 2.0 : 0.5;
            const float fb = p.amount * 0.85f;
            for (int i = 0; i < n; ++i)
            {
                phase += 1.0 / chunk; if (phase >= 1.0) phase -= 1.0;
                const double ph2 = std::fmod (phase + 0.5, 1.0);
                const float w1 = (float) std::sin (MathConstants<double>::pi * phase), w2 = (float) std::sin (MathConstants<double>::pi * ph2);
                for (int c = 0; c < 2; ++c)
                {
                    // la cabeza recorre el trozo hacia atras: retardo = (1 + speed) * posicion
                    const double dl1 = 2.0 + phase * chunk * (1.0 + speed), dl2 = 2.0 + ph2 * chunk * (1.0 + speed);
                    const float y = d[c].read (dl1) * w1 * w1 + d[c].read (dl2) * w2 * w2;
                    d[c].push ((c == 0 ? iL[i] : iR[i]) + std::tanh (fbz[c] * fb));
                    fbz[c] = y;
                    (c == 0 ? oL : oR)[i] = y;
                }
            }
        }
    private:
        DelayLine d[2];
        double phase = 0;
        float fbz[2] {};
    };
}

// ============================================================================ D: TEXTURE
namespace
{
    class FilterFx : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; reset(); }
        void reset() override { for (int c = 0; c < 2; ++c) { f[c].reset(); lo[c].reset(); hi[c].reset(); } lastA = -1; lastS = -1; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            if (p.filterStyle == 0)
            {
                // TILT: 0,5 plano; abajo oscuro, arriba brillante (+-12 dB)
                if (std::abs (p.amount - lastA) > 0.001f || lastS != 0)
                {
                    const double t = (p.amount - 0.5) * 2.0 * 12.0;
                    for (int c = 0; c < 2; ++c) { lo[c].lowShelf (sr, 700, -t * 0.5, 0.7); hi[c].highShelf (sr, 700, t * 0.5, 0.7); }
                    lastA = p.amount; lastS = 0;
                }
                for (int i = 0; i < n; ++i) { oL[i] = hi[0].process (lo[0].process (iL[i])); oR[i] = hi[1].process (lo[1].process (iR[i])); }
                return;
            }
            const bool lpMode = p.filterStyle == 1;
            const double fc = lpMode ? 20000.0 * std::pow (0.006, (double) p.amount) : 20.0 * std::pow (180.0, (double) p.amount);
            const double q = 0.75 + p.amount * 3.0;
            f[0].set (sr, fc, q); f[1].set (sr, fc, q);
            lastS = p.filterStyle;
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    float l, b, h; f[c].process (c == 0 ? iL[i] : iR[i], l, b, h);
                    (c == 0 ? oL : oR)[i] = lpMode ? l : h;
                }
        }
    private:
        Svf f[2];
        Biquad lo[2], hi[2];
        float lastA = -1; int lastS = -1;
    };

    /** SQUASH: compresor VCA agresivo con saturacion de pegamento y limitador. */
    class Squash : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; reset(); }
        void reset() override { env = 0; gr = 1; lim = 1; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const float thrDb = -6.0f - p.amount * 32.0f, ratio = 3.0f + p.amount * 17.0f, knee = 6.0f;
            const float att = (float) std::exp (-1.0 / (0.0008 * sr)), rel = (float) std::exp (-1.0 / (0.09 * sr));
            const float makeup = dbToGain (-thrDb * (1.0f - 1.0f / ratio) * 0.55f);
            const float limAtt = (float) std::exp (-1.0 / (0.0005 * sr)), limRel = (float) std::exp (-1.0 / (0.05 * sr));
            for (int i = 0; i < n; ++i)
            {
                const float lvl = jmax (std::abs (iL[i]), std::abs (iR[i]));
                env = lvl > env ? att * env + (1 - att) * lvl : rel * env + (1 - rel) * lvl;
                const float db = Decibels::gainToDecibels (env + 1.0e-9f), over = db - thrDb;
                float red = 0;
                if (over > knee * 0.5f) red = over * (1.0f - 1.0f / ratio);
                else if (over > -knee * 0.5f) { const float t = over + knee * 0.5f; red = (1.0f - 1.0f / ratio) * t * t / (2.0f * knee); }
                gr = dbToGain (-red);
                float l = iL[i] * gr * makeup, r = iR[i] * gr * makeup;
                l = std::tanh (l * 1.15f) / 1.15f; r = std::tanh (r * 1.15f) / 1.15f;   // pegamento
                const float pk = jmax (std::abs (l), std::abs (r));
                const float want = pk > 0.95f ? 0.95f / pk : 1.0f;
                lim = want < lim ? limAtt * lim + (1 - limAtt) * want : limRel * lim + (1 - limRel) * want;
                oL[i] = l * lim; oR[i] = r * lim;
            }
        }
    private:
        float env = 0, gr = 1, lim = 1;
    };

    /** CASSETTE: wow, flutter, drop-outs, compresion de cinta y ruido de fondo. */
    class Cassette : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; d[0].prepare ((int) (0.05 * sr)); d[1].prepare ((int) (0.05 * sr)); wow.prepare (sr, 0.5); flut.prepare (sr, 9.0); reset(); }
        void reset() override { d[0].reset(); d[1].reset(); for (int c = 0; c < 2; ++c) { lp[c].reset(); hp[c].reset(); hiss[c].reset(); } drop = 1; dropT = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const double cut = 13000.0 - p.amount * 7500.0;
            for (int c = 0; c < 2; ++c) { lp[c].lowpass (sr, cut, 0.6); hp[c].setLP (sr, 45); hiss[c].setLP (sr, 6000); }
            const float hissG = dbToGain (-78.0f + p.amount * 30.0f);
            const double depth = (0.0004 + p.amount * 0.0035) * sr;
            for (int i = 0; i < n; ++i)
            {
                if (dropT > 0) --dropT;
                else if (rnd.nextFloat() < p.amount * p.amount * 3.0e-5f) dropT = (int) ((0.03 + rnd.nextFloat() * 0.06) * sr);   // drop-out
                drop += ((dropT > 0 ? 0.35f : 1.0f) - drop) * 0.004f;
                const double m = 0.012 * sr + wow.next() * depth + flut.next() * depth * 0.12;
                for (int c = 0; c < 2; ++c)
                {
                    d[c].push (c == 0 ? iL[i] : iR[i]);
                    float x = d[c].read (m);
                    x = std::tanh (x * (1.0f + p.amount)) / (1.0f + p.amount * 0.6f);   // compresion de cinta
                    x = lp[c].process (hp[c].hp (x)) * drop;
                    x += hiss[c].lp (rnd.nextFloat() * 2.0f - 1.0f) * hissG * 4.0f;
                    (c == 0 ? oL : oR)[i] = x;
                }
            }
        }
    private:
        DelayLine d[2];
        Biquad lp[2];
        OnePole hp[2], hiss[2];
        Drift wow, flut;
        Random rnd;
        float drop = 1; int dropT = 0;
    };

    /** BROKEN: motor averiado (velocidad erratica), bit-crushing sutil y cortes intermitentes. */
    class Broken : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; d[0].prepare ((int) (0.25 * sr)); d[1].prepare ((int) (0.25 * sr)); motor.prepare (sr, 2.5); reset(); }
        void reset() override { d[0].reset(); d[1].reset(); slow = 0; cut = 1; cutT = 0; hold[0] = hold[1] = 0; hc = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            const float bits = 16.0f - p.amount * 9.0f, q = std::pow (2.0f, bits - 1.0f);
            const int down = 1 + (int) (p.amount * 3.0f);
            for (int i = 0; i < n; ++i)
            {
                // el motor se frena a tirones
                if (rnd.nextFloat() < p.amount * 4.0e-5f) slow = 1.0f;
                slow *= 0.99985f;
                const double m = (0.02 + 0.06 * jmax (0.0f, motor.next()) * p.amount + 0.08 * slow * p.amount) * sr;
                if (cutT > 0) --cutT; else if (rnd.nextFloat() < p.amount * 2.0e-5f) cutT = (int) ((0.02 + rnd.nextFloat() * 0.13) * sr);
                cut += ((cutT > 0 ? 0.0f : 1.0f) - cut) * 0.01f;
                const bool take = (++hc % down) == 0;
                for (int c = 0; c < 2; ++c)
                {
                    d[c].push (c == 0 ? iL[i] : iR[i]);
                    float x = d[c].read (m);
                    if (take) hold[c] = std::round (x * q) / q;
                    (c == 0 ? oL : oR)[i] = hold[c] * cut;
                }
            }
        }
    private:
        DelayLine d[2];
        Drift motor;
        Random rnd;
        float slow = 0, cut = 1, hold[2] {};
        int cutT = 0, hc = 0;
    };

    /** INTERFERENCE: banda de telefono, estatica de radio, modulacion en anillo sutil y artefactos digitales. */
    class Interference : public Effect
    {
    public:
        void prepare (double r, int) override { sr = r; car.prepare (sr, 0.3); reset(); }
        void reset() override { for (int c = 0; c < 2; ++c) { bpH[c].reset(); bpL[c].reset(); st[c].reset(); } ph = 0; glitchT = 0; crackle = 0; }
        void process (const float* iL, const float* iR, float* oL, float* oR, int n, const FxParams& p) override
        {
            for (int c = 0; c < 2; ++c) { bpH[c].highpass (sr, 300, 0.7); bpL[c].lowpass (sr, 3400, 0.9); st[c].setLP (sr, 4500); }
            const float tel = jmin (1.0f, p.amount * 1.3f), ring = p.amount * 0.35f;
            for (int i = 0; i < n; ++i)
            {
                ph += (60.0 + 140.0 * (0.5 + 0.5 * car.next())) / sr; if (ph >= 1.0) ph -= 1.0;
                const float rm = (float) std::sin (twoPi * ph);
                if (rnd.nextFloat() < 0.0004f * p.amount) crackle = 1.0f;
                crackle *= 0.995f;
                if (glitchT > 0) --glitchT;
                else if (rnd.nextFloat() < p.amount * 1.5e-5f) { glitchT = (int) ((0.005 + rnd.nextFloat() * 0.02) * sr); gL = iL[i]; gR = iR[i]; }
                for (int c = 0; c < 2; ++c)
                {
                    float x = (c == 0 ? iL[i] : iR[i]);
                    if (glitchT > 0) x = c == 0 ? gL : gR;                           // muestra congelada (glitch digital)
                    const float band = bpL[c].process (bpH[c].process (x)) * 1.6f;
                    float y = x * (1.0f - tel) + band * tel;
                    y = y * (1.0f - ring) + y * rm * ring;
                    const float noise = st[c].lp (rnd.nextFloat() * 2.0f - 1.0f);
                    y += noise * (0.004f + crackle * 0.08f) * p.amount;
                    (c == 0 ? oL : oR)[i] = std::tanh (y * 1.2f) / 1.2f;
                }
            }
        }
    private:
        Biquad bpH[2], bpL[2];
        OnePole st[2];
        Drift car;
        Random rnd;
        double ph = 0;
        int glitchT = 0;
        float crackle = 0, gL = 0, gR = 0;
    };
}

// ============================================================================ Modulo
Module::Module (int m) : id (m)
{
    switch (id)
    {
        case character: fx = { std::make_unique<Drive>(), std::make_unique<Sweeten>(), std::make_unique<Fuzz>(), std::make_unique<Howl>(), std::make_unique<Swell>() }; break;
        case movement:  fx = { std::make_unique<Doubler>(), std::make_unique<Vibrato>(), std::make_unique<Phaser>(), std::make_unique<Tremolo>(), std::make_unique<Pitch>() }; break;
        case diffusion: fx = { std::make_unique<Cascade>(), std::make_unique<Reels>(), std::make_unique<Space>(), std::make_unique<Collage>(), std::make_unique<Reverse>() }; break;
        default:        fx = { std::make_unique<FilterFx>(), std::make_unique<Squash>(), std::make_unique<Cassette>(), std::make_unique<Broken>(), std::make_unique<Interference>() }; break;
    }
}

void Module::prepare (double sampleRate, int block)
{
    sr = sampleRate;
    maxBlock = jmax (32, block);
    if (id == character)
    {
        over = std::make_unique<dsp::Oversampling<float>> (2, 1, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        over->initProcessing ((size_t) maxBlock);
        for (auto& e : fx) e->prepare (sr * 2.0, maxBlock * 2);
        wetA.setSize (2, maxBlock * 2); wetB.setSize (2, maxBlock * 2);
    }
    else
    {
        for (auto& e : fx) e->prepare (sr, maxBlock);
        wetA.setSize (2, maxBlock); wetB.setSize (2, maxBlock);
    }
    dry.setSize (2, maxBlock);
    os.setSize (2, maxBlock);
    fadeLen = jmax (1, (int) (0.03 * sr * (id == character ? 2 : 1)));
    for (auto* s : { &vol, &p1s, &amts, &secs }) s->reset (sr, 0.03);
    first = true;
    reset();
}

void Module::reset()
{
    for (auto& e : fx) e->reset();
    if (over) over->reset();
    for (auto& b : tiltLo) b.reset();
    for (auto& b : tiltHi) b.reset();
    prev = -1;
}

void Module::runEffect (int index, const float* inL, const float* inR, float* outL, float* outR, int n, const FxParams& p)
{
    fx[(size_t) index]->process (inL, inR, outL, outR, n, p);
}

void Module::process (float* L, float* R, int n, const State& st)
{
    if (n <= 0) return;
    if (n > maxBlock)
    {
        for (int o = 0; o < n; o += maxBlock) process (L + o, R + o, jmin (maxBlock, n - o), st);
        return;
    }
    if (first)
    {
        cur = st.fx; onGain = st.on ? 1.0f : 0.0f;
        vol.setCurrentAndTargetValue (dbToGain (st.volDb)); p1s.setCurrentAndTargetValue (st.p1); amts.setCurrentAndTargetValue (st.amount); secs.setCurrentAndTargetValue (st.sec);
        first = false;
    }
    if (st.fx != cur)
    {
        prev = cur; cur = st.fx;
        fx[(size_t) cur]->reset();
        fadePos = 0;
    }
    vol.setTargetValue (dbToGain (st.volDb));
    p1s.setTargetValue (st.p1); amts.setTargetValue (st.amount); secs.setTargetValue (st.sec);
    p1s.skip (n); amts.skip (n); secs.skip (n);
    FxParams p;
    p.p1 = p1s.getCurrentValue(); p.amount = amts.getCurrentValue(); p.sec = secs.getCurrentValue();
    p.rateHz = st.rateHz; p.timeSec = st.timeSec; p.filterStyle = st.filterStyle;

    dry.copyFrom (0, 0, L, n); dry.copyFrom (1, 0, R, n);
    const float onTarget = st.on ? 1.0f : 0.0f;
    const float onStepS = 1.0f / (float) (0.02 * sr);
    const bool needEffect = onGain > 0.0f || onTarget > 0.0f || (id == diffusion && st.trails);
    if (! needEffect) { act *= 0.9f; return; }

    // --- efecto actual (y el anterior mientras dura el fundido)
    auto runAll = [&] (float* inL, float* inR, int m) {
        float* aL = wetA.getWritePointer (0); float* aR = wetA.getWritePointer (1);
        runEffect (cur, inL, inR, aL, aR, m, p);
        if (prev >= 0)
        {
            float* bL = wetB.getWritePointer (0); float* bR = wetB.getWritePointer (1);
            runEffect (prev, inL, inR, bL, bR, m, p);
            for (int i = 0; i < m; ++i)
            {
                const float t = jmin (1.0f, (float) (fadePos + i) / (float) fadeLen);
                const float a = std::sin (t * MathConstants<float>::halfPi), b = std::cos (t * MathConstants<float>::halfPi);
                aL[i] = aL[i] * a + bL[i] * b; aR[i] = aR[i] * a + bR[i] * b;
            }
            fadePos += m;
            if (fadePos >= fadeLen) prev = -1;
        }
    };

    float* wl = wetA.getWritePointer (0); float* wr = wetA.getWritePointer (1);
    if (id == character)
    {
        // CHARACTER: sensibilidad (nivel de entrada), oversampling 2x, TILT despues
        const float sens = dbToGain ((p.sec - 0.5f) * 24.0f);
        float* tl = os.getWritePointer (0); float* tr = os.getWritePointer (1);
        for (int i = 0; i < n; ++i) { tl[i] = L[i] * sens; tr[i] = R[i] * sens; }
        float* chans[2] = { tl, tr };
        dsp::AudioBlock<float> blk (chans, 2, (size_t) n);
        auto up = over->processSamplesUp (blk);
        const int m = (int) up.getNumSamples();
        runAll (up.getChannelPointer (0), up.getChannelPointer (1), m);
        for (int i = 0; i < m; ++i) { up.getChannelPointer (0)[i] = wl[i]; up.getChannelPointer (1)[i] = wr[i]; }
        over->processSamplesDown (blk);
        if (std::abs (p.p1 - lastTilt) > 0.002f)
        {
            const double t = (p.p1 - 0.5) * 2.0 * 7.0;   // DARK <-> BRIGHT (+-7 dB)
            for (int c = 0; c < 2; ++c) { tiltLo[c].lowShelf (sr, 650, -t, 0.7); tiltHi[c].highShelf (sr, 650, t, 0.7); }
            lastTilt = p.p1;
        }
        const float unsens = 1.0f / jmax (0.25f, std::sqrt (sens));
        for (int i = 0; i < n; ++i) { wl[i] = tiltHi[0].process (tiltLo[0].process (tl[i])) * unsens; wr[i] = tiltHi[1].process (tiltLo[1].process (tr[i])) * unsens; }
    }
    else if (id == diffusion)
    {
        // DIFFUSION: con colas, la entrada se corta al hacer bypass pero el efecto sigue sonando
        float* tl = os.getWritePointer (0); float* tr = os.getWritePointer (1);
        float g = onGain;
        for (int i = 0; i < n; ++i) { g += jlimit (-onStepS, onStepS, onTarget - g); tl[i] = L[i] * g; tr[i] = R[i] * g; }
        runAll (tl, tr, n);
    }
    else
        runAll (L, R, n);

    // --- mezcla final con el volumen del efecto
    float pk = 0;
    for (int i = 0; i < n; ++i)
    {
        const float v = vol.getNextValue();
        onGain += jlimit (-onStepS, onStepS, onTarget - onGain);
        if (id == diffusion)
        {
            const float tailG = st.trails ? 1.0f : onGain;
            L[i] = dry.getSample (0, i) + wl[i] * v * tailG;
            R[i] = dry.getSample (1, i) + wr[i] * v * tailG;
        }
        else
        {
            L[i] = dry.getSample (0, i) * (1.0f - onGain) + wl[i] * v * onGain;
            R[i] = dry.getSample (1, i) * (1.0f - onGain) + wr[i] * v * onGain;
        }
        pk = jmax (pk, std::abs (wl[i]));
    }
    act = jmax (pk, act * 0.9f);
}
}
