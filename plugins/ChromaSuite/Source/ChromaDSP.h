#pragma once
#include <JuceHeader.h>
#include <array>
#include <memory>
#include <vector>

/** ChromaSuite: motor DSP. Cuatro modulos en serie (orden libre) con 5 efectos cada uno:
      A CHARACTER  (Drive, Sweeten, Fuzz, Howl, Swell)             - etapas no lineales con oversampling 2x
      B MOVEMENT   (Doubler, Vibrato, Phaser, Tremolo, Pitch)
      C DIFFUSION  (Cascade, Reels, Space, Collage, Reverse)       - devuelven solo la senal procesada (wet)
      D TEXTURE    (Filter, Squash, Cassette, Broken, Interference)
    Los cambios de efecto y el bypass se hacen con fundidos (sin clics); DIFFUSION puede dejar sonar las colas. */
namespace chroma
{
    // ------------------------------------------------------------------ utilidades DSP
    struct OnePole
    {
        float a = 1, z = 0;
        void setLP (double sr, double hz) { a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * juce::jlimit (1.0, sr * 0.49, hz) / sr)); }
        float lp (float x) noexcept { z += a * (x - z); return z; }
        float hp (float x) noexcept { z += a * (x - z); return x - z; }
        void reset() { z = 0; }
    };

    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process (float x) noexcept { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() { z1 = z2 = 0; }
        void set (double b0_, double b1_, double b2_, double a0, double a1_, double a2_)
        { b0 = (float) (b0_ / a0); b1 = (float) (b1_ / a0); b2 = (float) (b2_ / a0); a1 = (float) (a1_ / a0); a2 = (float) (a2_ / a0); }
        void lowShelf (double sr, double f, double db, double s = 1.0);
        void highShelf (double sr, double f, double db, double s = 1.0);
        void peak (double sr, double f, double q, double db);
        void lowpass (double sr, double f, double q = 0.7071);
        void highpass (double sr, double f, double q = 0.7071);
        void bandpass (double sr, double f, double q);
    };

    /** Filtro de estado variable (TPT): LP / BP / HP a la vez, estable con modulacion rapida. */
    struct Svf
    {
        float ic1 = 0, ic2 = 0, g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0;
        void set (double sr, double hz, double q)
        {
            g = (float) std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, hz) / sr);
            k = (float) (1.0 / juce::jmax (0.05, q));
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        void process (float x, float& lp, float& bp, float& hp) noexcept
        {
            const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
            lp = v2; bp = v1; hp = x - k * v1 - v2;
        }
        void reset() { ic1 = ic2 = 0; }
    };

    /** Linea de retardo fraccional (interpolacion cubica de Hermite). */
    struct DelayLine
    {
        std::vector<float> buf;
        int mask = 0, w = 0;
        void prepare (int maxSamples)
        {
            int n = 1; while (n < maxSamples + 4) n <<= 1;
            buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
        }
        void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
        void push (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
        float read (double delay) const noexcept
        {
            delay = juce::jlimit (1.0, (double) mask - 3.0, delay);
            const double rp = (double) w - delay;
            int i = (int) std::floor (rp);
            const float f = (float) (rp - i);
            const float xm = buf[(size_t) ((i - 1) & mask)], x0 = buf[(size_t) (i & mask)], x1 = buf[(size_t) ((i + 1) & mask)], x2 = buf[(size_t) ((i + 2) & mask)];
            const float c = (x1 - xm) * 0.5f, v = x0 - x1, ww = c + v, a = ww + v + (x2 - x0) * 0.5f, b = ww + a;
            return ((a * f - b) * f + c) * f + x0;
        }
        int size() const { return mask + 1; }
    };

    /** Seguidor de envolvente (ataque / liberacion en ms). */
    struct Envelope
    {
        float env = 0, ga = 0, gr = 0;
        void set (double sr, double attMs, double relMs) { ga = (float) std::exp (-1.0 / (attMs * 0.001 * sr)); gr = (float) std::exp (-1.0 / (relMs * 0.001 * sr)); }
        float process (float x) noexcept { x = std::abs (x); env = x > env ? ga * env + (1 - ga) * x : gr * env + (1 - gr) * x; return env; }
        void reset() { env = 0; }
    };

    /** Deriva analogica: paseo aleatorio suavizado entre -1 y 1. */
    struct Drift
    {
        juce::Random rnd;
        float target = 0, value = 0, k = 0.001f;
        int counter = 0, period = 2000;
        void prepare (double sr, double speedHz) { period = juce::jmax (16, (int) (sr / juce::jmax (0.05, speedHz))); k = (float) (1.0 - std::exp (-4.0 / period)); }
        float next() noexcept
        {
            if (--counter <= 0) { counter = period; target = rnd.nextFloat() * 2.0f - 1.0f; }
            value += k * (target - value);
            return value;
        }
    };

    // ------------------------------------------------------------------ parametros que recibe un efecto
    struct FxParams
    {
        float p1 = 0.5f;        // TILT / RATE / TIME (normalizado)
        float amount = 0.5f;    // AMOUNT
        float sec = 0.0f;       // SENSITIVITY / DRIFT / DRIFT (normalizado)
        double rateHz = 1.0;    // MOVEMENT: velocidad (libre o sincronizada)
        double timeSec = 0.3;   // DIFFUSION: tiempo (libre o sincronizado)
        int filterStyle = 0;    // TEXTURE / FILTER: 0 tilt, 1 paso bajo, 2 paso alto
    };

    class Effect
    {
    public:
        virtual ~Effect() = default;
        virtual void prepare (double sampleRate, int maxBlock) = 0;
        virtual void reset() = 0;
        /** Procesa n muestras estereo: entrada y salida pueden ser el mismo buffer. */
        virtual void process (const float* inL, const float* inR, float* outL, float* outR, int n, const FxParams&) = 0;
    protected:
        double sr = 44100.0;
    };

    enum ModuleId { character = 0, movement = 1, diffusion = 2, texture = 3 };
    juce::StringArray effectNames (int module);
    juce::StringArray moduleNames();

    /** Un modulo: 5 efectos, fundido al cambiar de efecto y al hacer bypass, volumen del efecto. */
    class Module
    {
    public:
        explicit Module (int id);
        void prepare (double sampleRate, int maxBlock);
        void reset();
        struct State { int fx = 0; bool on = true; bool trails = true; float p1 = 0.5f, amount = 0.5f, sec = 0.0f, volDb = 0.0f; double rateHz = 1, timeSec = 0.3; int filterStyle = 0; };
        void process (float* L, float* R, int n, const State&);
        float activity() const { return act; }   // nivel de salida del efecto (para el LED)

    private:
        int id;
        double sr = 44100.0;
        int maxBlock = 512;
        std::array<std::unique_ptr<Effect>, 5> fx;
        int cur = 0, prev = -1;
        int fadePos = 0, fadeLen = 1;
        float onGain = 1.0f, onStep = 0.0f;
        bool first = true;
        juce::AudioBuffer<float> dry, wetA, wetB, os;
        std::unique_ptr<juce::dsp::Oversampling<float>> over;   // CHARACTER: 2x en las etapas no lineales
        Biquad tiltLo[2], tiltHi[2];
        float lastTilt = -99.0f;
        juce::SmoothedValue<float> vol, p1s, amts, secs;
        float act = 0;
        void runEffect (int index, const float* inL, const float* inR, float* outL, float* outR, int n, const FxParams&);
    };
}
