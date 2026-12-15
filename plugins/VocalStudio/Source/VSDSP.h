#pragma once
#include <JuceHeader.h>
#include <array>
#include <vector>

/** VocalStudio Pro: bloques DSP de la cadena vocal. Filtros en doble precision; nada reserva memoria
    durante el proceso (todo se dimensiona en prepare). */
namespace vs
{
    // ------------------------------------------------------------------ filtros (doble precision)
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        inline double process (double x) noexcept { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() { z1 = z2 = 0; }
        void setNorm (double B0, double B1, double B2, double A0, double A1, double A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
        void lowpass (double sr, double f, double q);
        void highpass (double sr, double f, double q);
        void bandpass (double sr, double f, double q);
        void peak (double sr, double f, double q, double db);
        void lowShelf (double sr, double f, double q, double db);
        void highShelf (double sr, double f, double q, double db);
        void allpass (double sr, double f, double q);
    };

    struct Env
    {
        double a = 0, r = 0, v = 0;
        void set (double sr, double attMs, double relMs) { a = std::exp (-1.0 / (std::max (0.001, attMs) * 0.001 * sr)); r = std::exp (-1.0 / (std::max (0.001, relMs) * 0.001 * sr)); }
        inline double process (double x) noexcept { const double c = x > v ? a : r; v = x + c * (v - x); return v; }
    };

    /** Linea de retardo con lectura fraccional (Hermite). */
    struct Delay
    {
        std::vector<float> buf; int mask = 0, w = 0;
        void prepare (int maxSamples) { int n = 1; while (n < maxSamples + 4) n <<= 1; buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
        inline void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
        inline float read (double d) const noexcept
        {
            const double p = (double) w - 1.0 - d;
            const int i = (int) std::floor (p); const float f = (float) (p - i);
            auto at = [this] (int k) { return buf[(size_t) (k & mask)]; };
            const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
            const float c1 = 0.5f * (x1 - xm1), c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2, c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + x0;
        }
    };

    // ------------------------------------------------------------------ modulos
    class Gate
    {
    public:
        void prepare (double sr);
        void set (float threshDb, float rangeDb, float hystDb, float attMs, float relMs);
        void process (float* L, float* R, int n);
        float gr = 0;   // reduccion actual (dB, positiva)
    private:
        double sr = 44100, det = 0, g = 1, detC = 0, attC = 0, relC = 0;
        float th = -50, range = 40, hyst = 4; bool open = false; int hold = 0, holdLen = 0;
    };

    class HighPass
    {
    public:
        void prepare (double sr) { this->sr = sr; reset(); }
        void reset() { for (auto& b : f) b.reset(); }
        void set (float hz, bool steep);
        void process (float* L, float* R, int n);
    private:
        double sr = 44100; float lastHz = -1; bool lastSteep = false, steep = false;
        std::array<Biquad, 4> f;   // [L1 R1 L2 R2]
    };

    class Preamp
    {
    public:
        enum Type { british = 0, american, tube };
        void prepare (double sr, int maxBlock);
        void reset();
        void set (int type, float drive0to10, float outDb, int osFactor);
        void process (float* L, float* R, int n);
        int latency() const;
    private:
        double sr = 44100; int type = 0; float drive = 3, out = 0; int factor = 2;
        std::unique_ptr<juce::dsp::Oversampling<float>> os2, os4;
        juce::AudioBuffer<float> tmp;
        std::array<Biquad, 2> pre, post, post2;
        int lastType = -1;
        float dcx[2] {}, dcy[2] {};
    };

    class DeEsser
    {
    public:
        void prepare (double sr) { this->sr = sr; env.set (sr, 0.5, 60); reset(); lastF = -1; }
        void reset() { for (auto& b : bp) b.reset(); env.v = 0; }
        void set (float hz, float threshDb, float rangeDb, bool listen);
        void process (float* L, float* R, int n);
        float gr = 0;
    private:
        double sr = 44100; float th = -30, range = 10, lastF = -1; bool listen = false;
        std::array<Biquad, 2> bp; Biquad sc; Env env;
    };

    class FetComp
    {
    public:
        void prepare (double sr) { this->sr = sr; env = 0; }
        void set (float inputDb, float outputDb, float attMs, float relMs, int ratioIndex);
        void process (float* L, float* R, int n);
        float gr = 0;
    private:
        double sr = 44100, env = 0, att = 0, rel = 0; float inG = 1, outG = 1, ratio = 4; bool allButtons = false;
    };

    class OptoComp
    {
    public:
        void prepare (double sr) { this->sr = sr; e1 = e2 = 0; }
        void set (float peakReduction, float gainDb, bool limit);
        void process (float* L, float* R, int n);
        float gr = 0;
    private:
        double sr = 44100, e1 = 0, e2 = 0, held = 0; float th = 0, gain = 1, ratio = 3;
    };

    class VocalEq
    {
    public:
        struct Band { float f = 1000, g = 0, q = 1; };
        void prepare (double sr) { this->sr = sr; for (auto& b : bq) b.reset(); dirty = true; }
        void set (const std::array<Band, 5>& bands, float airDb, float airHz);
        void process (float* L, float* R, int n);
    private:
        double sr = 44100; std::array<Band, 5> cur; float air = 0, airF = 12000; bool dirty = true;
        std::array<Biquad, 12> bq;   // 6 filtros x 2 canales
    };

    /** EQ de igualacion (Reference Match): 24 campanas de 1/3 de octava. */
    class MatchEq
    {
    public:
        static constexpr int bands = 24;
        static double centre (int i) { return 50.0 * std::pow (2.0, i / 3.0); }   // 50 Hz .. ~10 kHz
        void prepare (double sr) { this->sr = sr; for (auto& b : bq) b.reset(); version = -1; }
        void setGains (const std::array<float, bands>& dB, float amount, int ver);
        void process (float* L, float* R, int n);
    private:
        double sr = 44100; int version = -1; float lastAmount = -1;
        std::array<Biquad, bands * 2> bq;
        bool active = false;
    };

    class Doubler
    {
    public:
        void prepare (double sr);
        void set (float width, float detuneCents, float mix) { this->width = width; detune = detuneCents; this->mix = mix; }
        void process (float* L, float* R, int n);
    private:
        double sr = 44100, ph1 = 0, ph2 = 0.37; float width = 0.6f, detune = 8, mix = 0.5f;
        Delay d1, d2;
    };

    class EchoDelay
    {
    public:
        void prepare (double sr);
        void reset() { dl.reset(); dr.reset(); }
        void set (double timeSec, float feedback, bool pingPong, float lowCut, float highCut, float duck, float mix, float tape);
        /** Envio: lee 'in' (mono de la voz) y suma el eco en L/R. */
        void process (const float* in, float* L, float* R, int n);
    private:
        double sr = 44100, time = 0.25, timeS = 0.25, wow = 0; float fb = 0.3f, duck = 0, mix = 0.2f, tape = 0; bool ping = false;
        Delay dl, dr; std::array<Biquad, 4> filt; Env duckEnv; float lc = -1, hc = -1;
    };

    class Reverb
    {
    public:
        enum Type { plate = 0, hall, room, chamber, spring };
        void prepare (double sr);
        void reset();
        void set (int type, float preDelayMs, float decaySec, float damp, float duck, float mix);
        void process (const float* in, float* L, float* R, int n);
    private:
        double sr = 44100; int type = -1; float pre = 20, decay = 1.5f, damp = 0.5f, duck = 0, mix = 0.15f;
        static constexpr int N = 8;
        std::array<Delay, N> lines; std::array<double, N> len {}, gain {}; std::array<float, N> lp {};
        std::array<Delay, 6> diff; std::array<double, 6> diffLen {}; float diffG = 0.6f;
        std::array<Delay, 12> springAp; Delay preDly; Env duckEnv;
        Biquad bandLo, bandHi; double modPh = 0;
        void configure();
    };
}
