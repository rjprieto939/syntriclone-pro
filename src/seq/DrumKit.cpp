#include "seq/DrumKit.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    constexpr float twoPi = MathConstants<float>::twoPi;

    AudioBuffer<float> make (double sr, double secs, const std::function<float (double t, Random&)>& fn)
    {
        AudioBuffer<float> b (1, (int) (sr * secs));
        Random rng (12345);
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, fn ((double) i / sr, rng));
        // normalizar a -1 dBFS
        const float pk = b.getMagnitude (0, b.getNumSamples());
        if (pk > 0.0f)
            b.applyGain (0.89f / pk);
        return b;
    }

    // Ruido filtrado por un paso alto/banda simple de un polo
    struct OnePole
    {
        float a = 0, z = 0;
        float lp (float x) { z += a * (x - z); return z; }
    };

    float expEnv (double t, double tau) { return (float) std::exp (-t / tau); }
}

std::vector<KitSound> makeDefaultKit (double sr)
{
    std::vector<KitSound> kit;

    // Bombo: seno con barrido de tono + click
    {
        double phase = 0.0;
        kit.push_back ({ 0, "Bombo", make (sr, 0.6, [&] (double t, Random&) {
            const double f = 45.0 + 110.0 * std::exp (-t / 0.03);
            phase += f / sr;
            const float click = t < 0.002 ? (float) (1.0 - t / 0.002) * 0.6f : 0.0f;
            return (float) std::sin (twoPi * phase) * expEnv (t, 0.18) + click;
        }) });
    }
    // Caja: tono 185 Hz + ruido
    {
        OnePole hp { 0.35f };
        double ph = 0.0;
        kit.push_back ({ 1, "Caja", make (sr, 0.35, [&] (double t, Random& r) {
            ph += 185.0 / sr;
            const float n = r.nextFloat() * 2 - 1;
            const float bright = n - hp.lp (n);
            return (float) std::sin (twoPi * ph) * expEnv (t, 0.05) * 0.6f + bright * expEnv (t, 0.09);
        }) });
    }
    // Charles cerrado y abierto: ruido muy brillante + metalico
    auto hat = [&] (double len, double tau) {
        OnePole lp { 0.92f };
        double p1 = 0, p2 = 0, p3 = 0;
        return make (sr, len, [=] (double t, Random& r) mutable {
            p1 += 3150.0 / sr; p2 += 4500.0 / sr; p3 += 6700.0 / sr;
            const float metal = (float) ((p1 - std::floor (p1) < 0.5 ? 1 : -1) + (p2 - std::floor (p2) < 0.5 ? 1 : -1) + (p3 - std::floor (p3) < 0.5 ? 1 : -1)) / 3.0f;
            const float n = r.nextFloat() * 2 - 1 + 0.5f * metal;
            return (n - lp.lp (n)) * expEnv (t, tau);
        });
    };
    kit.push_back ({ 2, "Charles cerrado", hat (0.12, 0.025) });
    kit.push_back ({ 3, "Charles abierto", hat (0.7, 0.22) });
    // Palmada: 3 rafagas de ruido
    {
        OnePole lp { 0.6f };
        kit.push_back ({ 4, "Palmada", make (sr, 0.4, [&] (double t, Random& r) {
            float e = 0.0f;
            for (double o : { 0.0, 0.011, 0.022 })
                if (t >= o) e += expEnv (t - o, o < 0.02 ? 0.006 : 0.12);
            const float n = r.nextFloat() * 2 - 1;
            return (n - lp.lp (n)) * e;
        }) });
    }
    // Aro (rim)
    {
        double p = 0;
        kit.push_back ({ 5, "Aro", make (sr, 0.08, [&] (double t, Random&) {
            p += 1700.0 / sr;
            return (float) std::sin (twoPi * p) * expEnv (t, 0.012);
        }) });
    }
    // Toms
    for (auto [pad, name, f] : { std::tuple<int, const char*, double> { 6, "Tom grave", 90.0 }, { 7, "Tom medio", 140.0 }, { 8, "Tom agudo", 200.0 } })
    {
        double p = 0;
        const double ff = f;
        kit.push_back ({ pad, name, make (sr, 0.5, [&p, ff, sr] (double t, Random& r) {
            p += (ff * (1.0 + 0.6 * std::exp (-t / 0.04))) / sr;
            return (float) std::sin (twoPi * p) * expEnv (t, 0.15) + (r.nextFloat() - 0.5f) * 0.1f * expEnv (t, 0.01);
        }) });
    }
    // Platillo (crash) y ride
    kit.push_back ({ 9, "Crash", hat (1.8, 0.6) });
    {
        double p = 0;
        auto ride = hat (1.2, 0.5);
        auto bell = make (sr, 1.2, [&] (double t, Random&) { p += 980.0 / sr; return (float) std::sin (twoPi * p) * expEnv (t, 0.4); });
        ride.addFrom (0, 0, bell, 0, 0, jmin (ride.getNumSamples(), bell.getNumSamples()), 0.5f);
        kit.push_back ({ 10, "Ride", std::move (ride) });
    }
    // Shaker
    {
        OnePole lp { 0.85f };
        kit.push_back ({ 11, "Shaker", make (sr, 0.15, [&] (double t, Random& r) {
            const float n = r.nextFloat() * 2 - 1;
            return (n - lp.lp (n)) * (float) (std::sin (MathConstants<double>::pi * jmin (1.0, t / 0.15)));
        }) });
    }
    // Cencerro
    {
        double p1 = 0, p2 = 0;
        kit.push_back ({ 12, "Cencerro", make (sr, 0.4, [&] (double t, Random&) {
            p1 += 562.0 / sr; p2 += 845.0 / sr;
            return ((p1 - std::floor (p1) < 0.5 ? 1.0f : -1.0f) + (p2 - std::floor (p2) < 0.5 ? 1.0f : -1.0f)) * 0.5f * expEnv (t, 0.08);
        }) });
    }
    // Conga
    {
        double p = 0;
        kit.push_back ({ 13, "Conga", make (sr, 0.35, [&] (double t, Random&) {
            p += (330.0 * (1.0 + 0.3 * std::exp (-t / 0.01))) / sr;
            return (float) std::sin (twoPi * p) * expEnv (t, 0.09);
        }) });
    }
    // Bajo 808 (nota C1, largo)
    {
        double p = 0;
        kit.push_back ({ 14, "Bajo 808", make (sr, 1.6, [&] (double t, Random&) {
            p += (32.7 * (1.0 + 1.5 * std::exp (-t / 0.02))) / sr;
            const float s = (float) std::sin (twoPi * p);
            return std::tanh (s * 1.6f) * expEnv (t, 0.6);
        }) });
    }
    // Chasquido de dedos (snap)
    {
        OnePole lp { 0.5f };
        kit.push_back ({ 15, "Chasquido", make (sr, 0.12, [&] (double t, Random& r) {
            const float n = r.nextFloat() * 2 - 1;
            return (n - lp.lp (n)) * expEnv (t, 0.015);
        }) });
    }
    return kit;
}
}
