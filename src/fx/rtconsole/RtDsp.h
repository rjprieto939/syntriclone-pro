#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <memory>
#include <vector>

/* Piezas de DSP de la consola analogica RETRACKER (portadas de Retracker v1.3.0).
   El original suena en el motor de audio del navegador (Web Audio); aqui se reproduce su
   comportamiento exacto: filtros biquad con las formulas de la especificacion Web Audio (Q en dB en
   los paso bajo/alto, estantes con S = 1), panoramizador estereo de potencia constante (con la ley
   distinta para senales mono), curvas de waveshaper interpoladas, convolucion normalizada como en
   Chromium, lineas de retardo con el minimo de 128 muestras dentro de un bucle de realimentacion,
   rampas setTargetAtTime de los parametros y los procesadores AudioWorklet (dinamica, canal "fat",
   reductor de bits y maquinas de cinta) linea a linea. */
namespace syntri::rtc
{
    constexpr int kQuantum = 128;           // bloque de render de Web Audio
    constexpr double kPi = 3.14159265358979323846;

    inline float dbToGain (double db) { return (float) std::pow (10.0, db / 20.0); }

    /** Parametro con rampa exponencial (AudioParam.setTargetAtTime con constante de tiempo tau). */
    struct Smooth
    {
        float v = 0.0f, target = 0.0f, coef = 1.0f;
        inline static bool snap = false;   // render sin rampas (exportar / pruebas)
        void prepare (double sr, double tau = 0.015) { coef = (float) (1.0 - std::exp (-1.0 / (jmax (1.0e-4, tau) * sr))); }
        void set (float t) { target = t; if (snap) v = t; }
        void jump (float t) { v = target = t; }
        inline float next() { v += (target - v) * coef; return v; }
        bool moving() const { return std::abs (target - v) > 1.0e-6f * (1.0f + std::abs (target)); }
        /** avanza n muestras de golpe (para parametros de coeficientes que se actualizan por bloque) */
        float advance (int n) { if (! moving()) { v = target; return v; } v = target + (v - target) * std::pow (1.0f - coef, (float) n); return v; }
    };

    // ------------------------------------------------------------------------------------------
    enum class BQ { lowpass, highpass, bandpass, lowshelf, highshelf, peaking, notch, allpass };

    /** BiquadFilterNode de Web Audio (formulas de Chromium). Estado por canal (2). */
    struct Biquad
    {
        BQ type = BQ::lowpass;
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double x1[2] {}, x2[2] {}, y1[2] {}, y2[2] {};
        double sr = 44100.0;
        float lf = -1, lq = -1, lg = -1e9f; BQ lt = BQ::notch;

        void prepare (double sampleRate) { sr = sampleRate; reset(); lf = -1; }
        void reset() { for (int c = 0; c < 2; ++c) x1[c] = x2[c] = y1[c] = y2[c] = 0; }
        void setNorm (double nb0, double nb1, double nb2, double na0, double na1, double na2)
        {
            const double k = 1.0 / na0;
            b0 = nb0 * k; b1 = nb1 * k; b2 = nb2 * k; a1 = na1 * k; a2 = na2 * k;
        }
        void setZ (double g) { b0 = g; b1 = b2 = a1 = a2 = 0; }
        /** f en Hz, q (en dB para paso bajo/alto, como Web Audio), g en dB. */
        void set (BQ t, float f, float q, float g)
        {
            if (t == lt && f == lf && q == lq && g == lg) return;
            lt = t; lf = f; lq = q; lg = g; type = t;
            const double nyq = sr * 0.5;
            const double fn = jlimit (0.0, 1.0, (double) f / nyq);
            const double A = std::pow (10.0, g / 40.0);
            const double w0 = kPi * fn, cw = std::cos (w0), sw = std::sin (w0);
            switch (t)
            {
                case BQ::lowpass:
                case BQ::highpass:
                {
                    if (fn >= 1.0) { if (t == BQ::lowpass) setZ (1); else setZ (0); return; }
                    if (fn <= 0.0) { if (t == BQ::lowpass) setZ (0); else setZ (1); return; }
                    const double res = std::pow (10.0, q / 20.0), al = sw / (2.0 * res);
                    if (t == BQ::lowpass) { const double be = (1 - cw) / 2; setNorm (be, 2 * be, be, 1 + al, -2 * cw, 1 - al); }
                    else { const double be = (1 + cw) / 2; setNorm (be, -2 * be, be, 1 + al, -2 * cw, 1 - al); }
                    return;
                }
                case BQ::lowshelf:
                case BQ::highshelf:
                {
                    if (fn >= 1.0) { setZ (t == BQ::lowshelf ? A * A : 1.0); return; }
                    if (fn <= 0.0) { setZ (t == BQ::lowshelf ? 1.0 : A * A); return; }
                    const double al = 0.5 * sw * std::sqrt (2.0), k2 = 2 * std::sqrt (A) * al, ap = A + 1, am = A - 1;
                    if (t == BQ::lowshelf)
                        setNorm (A * (ap - am * cw + k2), 2 * A * (am - ap * cw), A * (ap - am * cw - k2), ap + am * cw + k2, -2 * (am + ap * cw), ap + am * cw - k2);
                    else
                        setNorm (A * (ap + am * cw + k2), -2 * A * (am + ap * cw), A * (ap + am * cw - k2), ap - am * cw + k2, 2 * (am - ap * cw), ap - am * cw - k2);
                    return;
                }
                case BQ::peaking:
                {
                    if (fn <= 0.0 || fn >= 1.0) { setZ (1); return; }
                    if (q <= 0) { setZ (A * A); return; }
                    const double al = sw / (2.0 * q);
                    setNorm (1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
                    return;
                }
                case BQ::allpass:
                {
                    if (fn <= 0.0 || fn >= 1.0) { setZ (1); return; }
                    if (q <= 0) { setZ (-1); return; }
                    const double al = sw / (2.0 * q);
                    setNorm (1 - al, -2 * cw, 1 + al, 1 + al, -2 * cw, 1 - al);
                    return;
                }
                case BQ::bandpass:
                {
                    if (fn <= 0.0 || fn >= 1.0) { setZ (0); return; }
                    if (q <= 0) { setZ (1); return; }
                    const double al = sw / (2.0 * q);
                    setNorm (al, 0, -al, 1 + al, -2 * cw, 1 - al);
                    return;
                }
                case BQ::notch:
                {
                    if (fn <= 0.0 || fn >= 1.0) { setZ (1); return; }
                    if (q <= 0) { setZ (0); return; }
                    const double al = sw / (2.0 * q);
                    setNorm (1, -2 * cw, 1, 1 + al, -2 * cw, 1 - al);
                    return;
                }
            }
        }
        inline float tick (float x, int c)
        {
            const double y = b0 * x + b1 * x1[c] + b2 * x2[c] - a1 * y1[c] - a2 * y2[c];
            x2[c] = x1[c]; x1[c] = x; y2[c] = y1[c]; y1[c] = y;
            return (float) y;
        }
        void process (float* d, int c, int n) { for (int i = 0; i < n; ++i) d[i] = tick (d[i], c); }
        /** respuesta en magnitud (para dibujar curvas) */
        double magnitude (double hz) const
        {
            const double w = 2 * kPi * hz / sr;
            const std::complex<double> z1 = std::polar (1.0, -w), z2 = z1 * z1;
            return std::abs ((b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2));
        }
    };

    /** Biquad con frecuencia / Q / ganancia suavizados (setTargetAtTime 15 ms); coeficientes cada 16 muestras. */
    struct SBiquad
    {
        Biquad bq;
        Smooth f, q, g;
        BQ type = BQ::lowpass;
        void prepare (double sr, BQ t, float f0, float q0 = 1.0f, float g0 = 0.0f)
        {
            type = t; bq.prepare (sr);
            f.prepare (sr); q.prepare (sr); g.prepare (sr);
            f.jump (f0); q.jump (q0); g.jump (g0);
            bq.set (t, f0, q0, g0);
        }
        void setTargets (float nf, float nq, float ng) { f.set (nf); q.set (nq); g.set (ng); }
        void jumpTo (float nf, float nq, float ng) { f.jump (nf); q.jump (nq); g.jump (ng); bq.set (type, nf, nq, ng); }
        void process (float* const* ch, int nch, int n)
        {
            for (int s = 0; s < n; s += 16)
            {
                const int m = jmin (16, n - s);
                bq.set (type, f.advance (m), q.advance (m), g.advance (m));
                for (int c = 0; c < nch; ++c) bq.process (ch[c] + s, c, m);
            }
        }
        bool neutral() const
        {
            if (type == BQ::peaking || type == BQ::lowshelf || type == BQ::highshelf) return std::abs (g.v) < 1.0e-4f && std::abs (g.target) < 1.0e-4f;
            return false;
        }
    };

    // ------------------------------------------------------------------------------------------
    /** Sobremuestreo 2x de Chromium (UpSampler: sinc con ventana Blackman de 128 coeficientes;
        DownSampler: media banda de 256). Latencia total 128 muestras, igual que el navegador. */
    struct Chrome2x
    {
        static const std::vector<double>& upKernel();
        static const std::vector<double>& downKernel();   // 256 coeficientes (impares + 0,5 en el centro)
        std::vector<float> xin[2];    // historial de entrada (tasa original)
        std::vector<float> zin[2];    // historial a tasa doble
        int xw = 0, zw = 0;
        void reset() { for (auto& v : xin) v.assign (256, 0.0f); for (auto& v : zin) v.assign (512, 0.0f); xw = zw = 0; }
        /** procesa un canal muestra a muestra: f = funcion aplicada a la senal a tasa doble */
        template <typename F> float tick (int c, float x, F&& f)
        {
            auto& X = xin[c];
            X[(size_t) (xw & 255)] = x;
            const auto& uk = upKernel();
            // par: entrada retrasada 64 muestras; impar: convolucion con el nucleo
            const float even = X[(size_t) ((xw - 64) & 255)];
            double odd = 0;
            for (int i = 0; i < 128; ++i) odd += uk[(size_t) i] * X[(size_t) ((xw - i) & 255)];
            auto& Z = zin[c];
            Z[(size_t) (zw & 511)] = f (even);
            Z[(size_t) ((zw + 1) & 511)] = f ((float) odd);
            const int zn = zw;              // un paso a tasa doble de retraso (como el DownSampler de Chromium)
            const auto& dk = downKernel();
            double y = 0.5 * Z[(size_t) ((zn - 128) & 511)];
            for (int i = 1; i < 256; i += 2) y += dk[(size_t) i] * Z[(size_t) ((zn - i) & 511)];
            return (float) y;
        }
        void advance() { xw = (xw + 1) & 0x3fffffff; zw = (zw + 2) & 0x3fffffff; }
    };

    /** WaveShaperNode: curva con interpolacion lineal, saturada en los extremos; sobremuestreo 2x opcional. */
    struct Shaper
    {
        std::vector<float> curve;
        bool os2 = false;
        Chrome2x ovs;
        double sr = 44100.0;

        void prepare (double sampleRate, int) { sr = sampleRate; ovs.reset(); }
        inline float shape (float x) const
        {
            const int N = (int) curve.size();
            if (N == 0) return x;
            const float v = (float) (N - 1) * 0.5f * (x + 1.0f);
            if (v <= 0.0f) return curve[0];
            if (v >= (float) (N - 1)) return curve[(size_t) N - 1];
            const int k = (int) v;
            const float f = v - (float) k;
            return curve[(size_t) k] + f * (curve[(size_t) k + 1] - curve[(size_t) k]);
        }
        void process (float* const* ch, int nch, int n)
        {
            if (! os2)
            {
                for (int c = 0; c < nch; ++c) for (int i = 0; i < n; ++i) ch[c][i] = shape (ch[c][i]);
                return;
            }
            auto f = [this] (float v) { return shape (v); };
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < nch; ++c) ch[c][i] = ovs.tick (c, ch[c][i], f);
                ovs.advance();
            }
        }
    };

    // ------------------------------------------------------------------------------------------
    /** Panoramizador estereo de Web Audio (StereoPannerNode). mono = la entrada tiene un solo canal. */
    struct Panner
    {
        Smooth pan;
        void prepare (double sr, float p = 0) { pan.prepare (sr); pan.jump (p); }
        void process (const float* inL, const float* inR, bool mono, float* outL, float* outR, int n)
        {
            for (int i = 0; i < n; ++i)
            {
                const float p = jlimit (-1.0f, 1.0f, pan.next());
                if (mono)
                {
                    const float x = (p + 1.0f) * 0.5f * (float) kPi * 0.5f;
                    const float s = inL[i];
                    outL[i] = s * std::cos (x); outR[i] = s * std::sin (x);
                }
                else if (p <= 0.0f)
                {
                    const float x = (p + 1.0f) * (float) kPi * 0.5f;
                    const float l = inL[i], r = inR[i];
                    outL[i] = l + r * std::cos (x); outR[i] = r * std::sin (x);
                }
                else
                {
                    const float x = p * (float) kPi * 0.5f;
                    const float l = inL[i], r = inR[i];
                    outL[i] = l * std::cos (x); outR[i] = r + l * std::sin (x);
                }
            }
        }
    };

    // ------------------------------------------------------------------------------------------
    /** DelayNode: retardo con lectura interpolada linealmente; minimo de 128 muestras si esta en un bucle. */
    struct Delay
    {
        std::vector<float> buf[2];
        int size = 1, w = 0;
        bool inCycle = false;
        double sr = 44100.0;
        void prepare (double sampleRate, double maxSeconds, bool cycle)
        {
            sr = sampleRate; inCycle = cycle;
            size = juce::nextPowerOfTwo ((int) (maxSeconds * sr) + kQuantum * 2 + 4);
            for (auto& b : buf) b.assign ((size_t) size, 0.0f);
            w = 0;
        }
        void clear() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); }
        inline void write (float l, float r) { buf[0][(size_t) w] = l; buf[1][(size_t) w] = r; }
        inline float read (int c, double delaySamples) const
        {
            delaySamples = jlimit (0.0, (double) size - 3, delaySamples);
            double rp = (double) w - delaySamples;
            const int mask = size - 1;
            const int i0 = (int) std::floor (rp);
            const float fr = (float) (rp - i0);
            const float a = buf[c][(size_t) (i0 & mask)], b = buf[c][(size_t) ((i0 + 1) & mask)];
            return a + fr * (b - a);
        }
        inline void advance() { w = (w + 1) & (size - 1); }
    };

    /** En Web Audio un bucle de realimentacion se corta un bloque de render: lo que vuelve por la
        realimentacion llega 128 muestras tarde. */
    struct CycleFb
    {
        float b[2][kQuantum] {}; int w = 0;
        void clear() { for (auto& c : b) std::fill (std::begin (c), std::end (c), 0.0f); w = 0; }
        /** guarda el valor de ahora y devuelve el de hace 128 muestras */
        inline float swap (int c, float v) { const float o = b[c][w]; b[c][w] = v; return o; }
        inline void advance() { w = (w + 1) % kQuantum; }
    };

    // ------------------------------------------------------------------------------------------
    /** ConvolverNode (normalize = true, escala de Chromium) con IR estereo. */
    struct Convolver
    {
        juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 256 } };
        bool ready = false;
        void prepare (double sr, int block)
        {
            juce::dsp::ProcessSpec spec { sr, (juce::uint32) block, 2 };
            conv.prepare (spec);
        }
        /** carga una IR (2 canales) aplicando la normalizacion de Chromium */
        void load (juce::AudioBuffer<float> ir, double irRate)
        {
            double power = 0;
            for (int c = 0; c < ir.getNumChannels(); ++c)
            {
                const float* d = ir.getReadPointer (c);
                for (int i = 0; i < ir.getNumSamples(); ++i) power += (double) d[i] * d[i];
            }
            power = std::sqrt (power / (double) jmax (1, ir.getNumChannels() * ir.getNumSamples()));
            if (! std::isfinite (power) || power < 0.000125) power = 0.000125;
            double scale = 1.0 / power;
            scale *= std::pow (10.0, -58.0 * 0.05);
            scale *= 44100.0 / irRate;
            ir.applyGain ((float) scale);
            conv.loadImpulseResponse (std::move (ir), irRate, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no,
                                      juce::dsp::Convolution::Normalise::no);
            ready = true;
        }
        void process (float* const* ch, int n)
        {
            juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
            conv.process (juce::dsp::ProcessContextReplacing<float> (blk));
        }
        void reset() { conv.reset(); }
    };

    /** IR de "habitacion" de Retracker: ruido con caida (1 - t)^decay, 2 canales. */
    juce::AudioBuffer<float> noiseImpulse (double sr, double seconds, double decay, juce::int64 seed);
    /** IR del muelle del eco dub. */
    juce::AudioBuffer<float> springImpulse (double sr, juce::int64 seed);

    // ------------------------------------------------------------------------------------------
    struct Lfo
    {
        enum Wave { sine, square, saw, triangle } wave = sine;
        double ph = 0, sr = 44100.0;
        Smooth freq;
        void prepare (double s, float f) { sr = s; freq.prepare (s); freq.jump (f); ph = 0; }
        inline float next()
        {
            const float f = freq.next();
            float y;
            switch (wave)
            {
                case square: y = ph < 0.5 ? 1.0f : -1.0f; break;
                case saw: y = (float) (2.0 * ph - 1.0); break;
                case triangle: y = (float) (ph < 0.25 ? 4 * ph : ph < 0.75 ? 2 - 4 * ph : 4 * ph - 4); break;
                default: y = (float) std::sin (2 * kPi * ph); break;
            }
            ph += f / sr;
            ph -= std::floor (ph);
            return y;
        }
    };

    // ------------------------------------------------------------------------------------------
    /** Etapa de valvula (tubeStage): previo de canal o suma del bus (bus = con diafonia L/R). */
    struct TubeStage
    {
        bool bus = false;
        Shaper ws;
        Biquad low, high;
        Smooth wet, dry, lowG, highG, xt;
        float last = -1;
        double sr = 44100;
        void prepare (double s, int block, bool isBus);
        void set (float amount);
        void process (float* const* ch, bool& mono, int n, juce::AudioBuffer<float>& tmp);
    };

    /** Color del EQ (inductor + transformador): curva polinomica, nivel compensado. */
    struct EqDrive
    {
        Shaper ws;
        Biquad dc;
        Smooth pre, post, wet, dry;
        void prepare (double s, int block);
        void set (float color, float boostDb);
        void process (float* const* ch, int nch, int n, juce::AudioBuffer<float>& tmp);
    };

    // ------------------------------------------------------------------------------------------
    /** rt-dyn: compresor / limitador / puerta de precision (AudioWorklet de Retracker). */
    struct Dyn
    {
        struct P { bool gate = false; float thr = -18, ratio = 4, knee = 6, att = 10, rel = 120, rel2 = 0; bool rms = false;
                   float hpf = 0, mix = 1, makeup = 0, drive = 0, range = -60, hold = 40, hyst = 4, ceiling = 0; } p;
        double sr = 44100;
        float gs = 0, slow = 0, ms = 0, hx[2] {}, hy[2] {}, dcx[2] {}, dcy[2] {};
        bool open = false; int holdN = 0;
        std::atomic<float> meterGr { 0 }; std::atomic<bool> meterOpen { true };
        float mGr = 0; bool mOpen = false; int mN = 0;
        void prepare (double s) { sr = s; }
        void process (float* l, float* r, int n);
    };

    /** rt-fat: puerta -> compresor -> limitador (canal "fat"). */
    struct Fat
    {
        struct G { bool on = false; float thr = -45, range = -60, att = 0.3f, hold = 30, rel = 150; } gate;
        struct C { bool on = false; float thr = -18, ratio = 3, knee = 6, att = 10, rel = 120, makeup = 0; bool autoMk = false; } comp;
        struct L { bool on = false; float thr = -1; } lim;
        double sr = 44100;
        float gg = 0, cg = 0, lg = 0; bool open = false; int holdN = 0;
        std::atomic<bool> meterOpen { true }; std::atomic<float> meterGr { 0 }, meterLim { 0 };
        float mC = 0, mL = 0; bool mO = false; int mN = 0;
        void prepare (double s) { sr = s; }
        bool active() const { return gate.on || comp.on || lim.on; }
        void process (float* l, float* r, int n);
    };

    /** rt-crusher: bits y frecuencia de muestreo (muestreo y retencion). */
    struct Crusher
    {
        float bits = 0, rate = 0; double sr = 44100; double ph[2] {}; float h[2] {};
        void prepare (double s) { sr = s; ph[0] = ph[1] = 0; h[0] = h[1] = 0; }
        void process (float* const* ch, int n);
    };

    /** Maquinas de cinta del master (MachineDSP): digital 20 bits, cinta 1/4" 15 y 7,5 ips, casete. */
    struct Machine
    {
        juce::String model = "none", quality = "std"; bool nr = true;
        double sr = 44100;
        bool analog = false, digital = false, on = false;
        struct Coef { double s[9] {}; };
        struct ChF { Coef pre, de, bump, lp, lp2, hp, hiss; };
        ChF f[2];
        struct M { float drive = 0, pre = 0, bumpF = 0, bumpG = 0, lp = 0, hp = 0, wow = 0, wowF = 0, flut = 0, flutF = 0, hiss = 0, xt = 0, azimuth = 0; } m;
        struct Q { float mod = 1, noise = 1, hf = 1; bool drop = false; } q;
        std::vector<float> dl[2];
        int w = 0; double wowPh = 0, flPh = 0, drift = 0, drop = 1; int dropT = 0; float last[2] {};
        float e[2] {};
        juce::Random rnd;
        void prepare (double s);
        void set (const juce::String& model, const juce::String& quality, bool nr);
        void process (float* l, float* r, int n);
    };
}
