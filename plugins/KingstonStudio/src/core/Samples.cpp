#include "core/Samples.h"

#include "../../../XS50Studio/src/core/D50Data.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <set>

namespace kingston
{
namespace
{
    constexpr float kTau = 6.28318530718f;
    constexpr float kSr = 44100.0f;

    struct Rng { uint32_t s = 0x9e3779b9u; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (int32_t) s / 2147483648.0f; } };
    float hz (float note) { return 440.0f * std::exp2 ((note - 69.0f) / 12.0f); }

    // filtro de un polo y de dos polos para los modelos
    struct OnePole { float z = 0; float lp (float x, float f) { z += (x - z) * (1 - std::exp (-kTau * f / kSr)); return z; } float hp (float x, float f) { return x - lp (x, f); } };
    struct Svf
    {
        float a = 0, b = 0, low = 0, band = 0, high = 0;
        void run (float x, float f, float q)
        {
            const float g = std::tan (3.14159265f * std::min (f, kSr * 0.45f) / kSr), k = 1 / q, d = 1 / (1 + g * (g + k));
            high = (x - (g + k) * a - b) * d; band = g * high + a; a = g * high + band; low = g * band + b; b = g * band + low;
        }
    };
    void normalise (std::vector<float>& x, float peak = 0.9f)
    {
        float m = 0; for (float v : x) m = std::max (m, std::abs (v));
        if (m > 0) for (float& v : x) v *= peak / m;
        const size_t f = std::min<size_t> (x.size(), 200);           // final sin clic
        for (size_t i = 0; i < f; ++i) x[x.size() - 1 - i] *= (float) i / (float) f;
    }
    // bucle con fundido cruzado al final del sonido
    void makeLoop (Zone& z, float seconds)
    {
        const int n = (int) z.data.size(), len = (int) (seconds * z.rate), fade = len / 2;
        z.loopStart = n - len;
        for (int i = 0; i < fade; ++i)
        {
            const float t = (float) i / (float) fade;
            auto& v = z.data[(size_t) (n - fade + i)];
            v = v * std::sqrt (1 - t) + z.data[(size_t) (z.loopStart - fade + i)] * std::sqrt (t);
        }
        z.loop = true;
    }

    using Gen = std::function<std::vector<float> (float f, Rng& r)>;
    Sample multi (std::vector<float> roots, const Gen& g, float loopSeconds = 0)
    {
        Sample s; Rng r;
        for (float root : roots)
        {
            Zone z; z.root = root; z.data = g (hz (root), r);
            normalise (z.data);
            if (loopSeconds > 0) makeLoop (z, loopSeconds);
            s.zones.push_back (std::move (z));
        }
        return s;
    }
    std::vector<float> buf (float secs) { return std::vector<float> ((size_t) (secs * kSr), 0.0f); }

    // suma de parciales con caida propia
    void partial (std::vector<float>& x, float f, float amp, float decay, float phase = 0, float attack = 0.0015f)
    {
        if (f > 18000 || amp == 0) return;
        const double w = kTau * f / kSr;
        double c = std::cos (phase), s = std::sin (phase);
        const double cw = std::cos (w), sw = std::sin (w);
        const float k = decay > 0 ? std::exp (-1 / (decay * kSr)) : 1.0f;
        float e = amp;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const float a = std::min (1.0f, (float) i / (attack * kSr));
            x[i] += (float) s * e * a;
            const double nc = c * cw - s * sw; s = s * cw + c * sw; c = nc; e *= k;
        }
    }
    // cuerda pulsada (Karplus-Strong) con apagado regulable
    std::vector<float> pluck (float f, float secs, float bright, float damp, float pickPos, Rng& r)
    {
        auto x = buf (secs);
        const float period = kSr / f - 0.5f;
        const int n = (int) period; const float fr = period - (float) n;
        std::vector<float> d ((size_t) n + 2, 0.0f), e ((size_t) n, 0.0f);
        OnePole lp; for (auto& v : e) v = lp.lp (r(), bright);
        const int pp = std::max (1, (int) (pickPos * (float) n));
        for (int i = 0; i < n; ++i) d[(size_t) i] = e[(size_t) i] - e[(size_t) ((i + pp) % n)] * 0.8f;
        int w = 0; float last = 0; const int size = n + 2;
        int filled = n; w = filled;
        for (auto& out : x)
        {
            const float a = d[(size_t) ((w - n + size * 2) % size)], b = d[(size_t) ((w - n - 1 + size * 2) % size)];
            const float v = a + (b - a) * fr;
            const float y = (v * 0.5f + last * 0.5f) * damp; last = v;
            d[(size_t) (w % size)] = y; w = (w + 1) % size;
            out = v;
        }
        return x;
    }
    // conjunto de sierras desafinadas con filtro que se abre
    std::vector<float> ensemble (float f, float secs, int voices, float spread, float f0, float f1, float at, Rng& r)
    {
        auto x = buf (secs);
        std::vector<float> ph ((size_t) voices), inc ((size_t) voices);
        for (int v = 0; v < voices; ++v) { ph[(size_t) v] = 0.5f + 0.5f * r(); inc[(size_t) v] = f * std::exp2 (r() * spread / 1200.0f) / kSr; }
        Svf s1, s2;
        for (size_t i = 0; i < x.size(); ++i)
        {
            float m = 0;
            for (size_t v = 0; v < ph.size(); ++v)
            {
                ph[v] += inc[v]; if (ph[v] >= 1) ph[v] -= 1;
                float t = ph[v], b = 0; const float dt = inc[v];
                if (t < dt) { const float q = t / dt; b = q + q - q * q - 1; } else if (t > 1 - dt) { const float q = (t - 1) / dt; b = q * q + q + q + 1; }
                m += 2 * t - 1 - b;
            }
            const float t = (float) i / kSr, e = 1 - std::exp (-t / at);
            const float cut = f0 + (f1 - f0) * e * (0.75f + 0.25f * std::exp (-t * 5));
            s1.run (m, cut, 0.8f); s2.run (s1.low, cut * 1.2f, 0.7f);
            x[i] = s2.low * std::min (1.0f, t / (at * 0.4f + 0.002f));
        }
        return x;
    }

    //---------------------------------------------------------------- instrumentos
    void addInstruments (SampleBank& b)
    {
        b.add ("M1/Piano 16", multi ({ 40, 52, 64, 76 }, [] (float f, Rng& r)
        {
            // piano digital brillante y seco, con la octava de abajo
            auto x = buf (2.6f);
            const float in = 0.00035f;
            for (int oct = 0; oct < 2; ++oct)
                for (int k = 1; k <= 22; ++k)
                {
                    const float ff = f * (oct ? 0.5f : 1.0f) * (float) k * std::sqrt (1 + in * (float) (k * k));
                    const float a = std::pow ((float) k, -0.95f) * (k % 7 == 0 ? 0.35f : 1.0f) * (oct ? 0.55f : 1.0f);
                    partial (x, ff * 1.0006f, a * 0.6f, 1.5f / (1 + 0.16f * (float) k) * std::pow (260 / f, 0.35f), r() * 3);
                    partial (x, ff * 0.9994f, a * 0.4f, 0.55f / (1 + 0.10f * (float) k), r() * 3);
                }
            OnePole lp; for (size_t i = 0; i < 900 && i < x.size(); ++i) x[i] += lp.lp (r(), 2600) * 2.0f * std::exp (-(float) i / 180.0f);
            return x;
        }));
        b.add ("M1/Organ 2", multi ({ 40, 52, 64, 76 }, [] (float f, Rng&)
        {
            // organo de percusion: golpe corto con armonicos y cuerpo casi senoidal
            auto x = buf (2.0f);
            partial (x, f, 1.0f, 0); partial (x, f * 2.001f, 0.55f, 0); partial (x, f * 2.999f, 0.22f, 0); partial (x, f * 0.5f, 0.45f, 0);
            for (auto [m, a, d] : { std::array<float, 3> { 3, 0.8f, 0.06f }, { 4, 0.6f, 0.05f }, { 6, 0.45f, 0.035f }, { 8, 0.35f, 0.025f }, { 11, 0.25f, 0.015f } }) partial (x, f * m, a, d);
            return x;
        }, 0.8f));
        b.add ("M1/Brass 1", multi ({ 43, 55, 67, 79 }, [] (float f, Rng& r) { return ensemble (f, 2.2f, 4, 9, 500, 5200, 0.045f, r); }, 1.0f));
        b.add ("PROTEUS/Brass Section", multi ({ 43, 55, 67, 79 }, [] (float f, Rng& r)
        {
            auto x = ensemble (f, 2.2f, 5, 14, 400, 4200, 0.03f, r), y = ensemble (f * 2, 2.2f, 2, 10, 600, 6000, 0.03f, r);
            OnePole hp; for (size_t i = 0; i < x.size(); ++i) x[i] += y[i] * 0.45f + hp.hp (r(), 3000) * 0.5f * std::exp (-(float) i / 900.0f);
            return x;
        }, 1.0f));
        b.add ("PROTEUS/Strings", multi ({ 43, 55, 67, 79 }, [] (float f, Rng& r) { return ensemble (f, 3.0f, 7, 16, 900, 3800, 0.18f, r); }, 1.5f));
        b.add ("D50/Native Dance", multi ({ 36, 48, 60, 72 }, [] (float f, Rng& r)
        {
            // golpe metalico inarmonico + soplido + cama que late
            auto x = ensemble (f, 3.0f, 4, 12, 500, 2400, 0.12f, r);
            for (float& v : x) v *= 0.30f;
            static constexpr float m[8] = { 1, 2.76f, 4.07f, 5.40f, 6.72f, 8.93f, 11.3f, 13.6f };
            for (int i = 0; i < 8; ++i) partial (x, f * 2 * m[i], 1.2f / (1 + 0.4f * (float) i), 0.55f / (1 + 0.35f * (float) i), r() * 3);
            Svf bp;
            for (size_t i = 0; i < x.size(); ++i) { const float t = (float) i / kSr; bp.run (r(), f * 6, 4); x[i] += bp.band * 0.9f * std::exp (-t * 3) * (0.6f + 0.4f * std::sin (kTau * 6 * t)); }
            return x;
        }, 1.4f));
        b.add ("D50/Fantasia", multi ({ 40, 52, 64, 76 }, [] (float f, Rng& r)
        {
            auto x = ensemble (f, 3.2f, 5, 14, 600, 2600, 0.10f, r);
            for (float& v : x) v *= 0.34f;
            for (auto [m, a, d] : { std::array<float, 3> { 1, 0.9f, 1.1f }, { 3.98f, 0.7f, 0.7f }, { 6.8f, 0.30f, 0.35f }, { 9.6f, 0.22f, 0.20f }, { 13.1f, 0.15f, 0.12f } }) partial (x, f * 2 * m, a, d, r() * 3);
            return x;
        }, 1.4f));
        b.add ("U110/Mute Guitar", multi ({ 40, 52, 64 }, [] (float f, Rng& r)
        {
            auto x = pluck (f, 0.7f, 5200, 0.93f, 0.12f, r);
            for (size_t i = 0; i < x.size(); ++i) x[i] = std::tanh (x[i] * 1.8f) * std::exp (-(float) i / (0.10f * kSr));
            return x;
        }));
        b.add ("U110/Clean Guitar", multi ({ 40, 52, 64, 76 }, [] (float f, Rng& r) { return pluck (f, 2.4f, 6500, 0.996f, 0.18f, r); }));
        b.add ("U110/Slap Bass", multi ({ 28, 40, 52 }, [] (float f, Rng& r)
        {
            auto x = pluck (f, 1.8f, 7500, 0.995f, 0.08f, r);
            partial (x, f, 0.7f, 0.6f);
            OnePole hp; for (size_t i = 0; i < 1500; ++i) x[i] += hp.hp (r(), 2500) * 0.8f * std::exp (-(float) i / 260.0f);
            for (float& v : x) v = std::tanh (v * 1.3f);
            return x;
        }));
        b.add ("U110/Sub Bass", multi ({ 28, 40, 52 }, [] (float f, Rng&)
        {
            auto x = buf (2.0f);
            partial (x, f, 1.0f, 0, 0, 0.004f); partial (x, f * 2, 0.22f, 0.25f); partial (x, f * 3, 0.12f, 0.12f); partial (x, f * 5, 0.10f, 0.03f);
            return x;
        }, 0.9f));
        b.add ("U110/Orch Hit", multi ({ 48, 60, 72 }, [] (float f, Rng& r)
        {
            // golpe de orquesta: octavas y quinta, timbal y ruido
            auto x = buf (0.9f);
            for (float m : { 0.5f, 1.0f, 1.4983f, 2.0f, 4.0f }) { auto y = ensemble (f * m, 0.9f, 3, 18, 1200, 5200, 0.01f, r); for (size_t i = 0; i < x.size(); ++i) x[i] += y[i]; }
            partial (x, f * 0.25f, 5.0f, 0.18f);
            OnePole lp; for (size_t i = 0; i < x.size(); ++i) { const float t = (float) i / kSr; x[i] = (x[i] + lp.lp (r(), 4000) * 6 * std::exp (-t * 28)) * std::exp (-t * 4.2f); }
            return x;
        }));
        b.add ("PROTEUS/Acoustic Bass", multi ({ 28, 40, 52 }, [] (float f, Rng& r)
        {
            auto x = pluck (f, 1.9f, 1800, 0.992f, 0.30f, r);
            partial (x, f, 0.9f, 0.45f, 0, 0.006f);
            return x;
        }));
        b.add ("PROTEUS/Synth Bass", multi ({ 28, 40, 52 }, [] (float f, Rng& r)
        {
            auto x = ensemble (f, 1.6f, 2, 5, 2600, 420, 0.09f, r);
            partial (x, f, 1.4f, 0);
            for (float& v : x) v = std::tanh (v * 0.9f);
            return x;
        }, 0.7f));
        // timbres para los presets de M1, U-110 y Proteus (sus ondas estan en ROM que casi nadie tiene volcadas)
        const std::vector<float> R { 43, 60, 76 };
        auto bars = [&] (const char* n, std::vector<std::array<float, 3>> v, float secs, float hit) { b.add (std::string ("MODELO/") + n, multi (R, [=] (float f, Rng& r) { auto x = buf (secs); for (auto& [m, a, d] : v) partial (x, f * m, a, d * std::pow (260 / f, 0.4f), r() * 3); OnePole lp; for (size_t i = 0; i < 700; ++i) x[i] += lp.lp (r(), 3000) * hit * std::exp (-(float) i / 120); return x; })); };
        bars ("Piano Electrico", { { 1, 1, 1.1f }, { 2, 0.25f, 0.7f }, { 3, 0.10f, 0.5f }, { 14.1f, 0.22f, 0.09f }, { 7, 0.08f, 0.2f } }, 2.0f, 0.2f);
        bars ("Vibrafono", { { 1, 1, 1.6f }, { 4, 0.28f, 0.5f }, { 10.1f, 0.10f, 0.12f } }, 2.2f, 0.3f); bars ("Marimba", { { 1, 1, 0.28f }, { 3.93f, 0.35f, 0.09f }, { 9.6f, 0.15f, 0.04f } }, 0.9f, 0.8f); bars ("Kalimba", { { 1, 1, 0.5f }, { 5.4f, 0.35f, 0.12f }, { 2.01f, 0.12f, 0.3f }, { 14.7f, 0.12f, 0.04f } }, 1.2f, 0.7f);
        bars ("Campana", { { 0.5f, 0.4f, 1.6f }, { 1, 0.8f, 1.2f }, { 1.19f, 0.4f, 0.9f }, { 2, 0.7f, 0.8f }, { 2.74f, 0.5f, 0.6f }, { 3.76f, 0.4f, 0.4f }, { 5.2f, 0.35f, 0.3f }, { 6.8f, 0.25f, 0.2f } }, 2.2f, 0.4f); bars ("Metal", { { 1, 0.7f, 0.5f }, { 2.76f, 1, 0.5f }, { 5.4f, 0.8f, 0.35f }, { 8.9f, 0.6f, 0.25f }, { 13.3f, 0.4f, 0.15f }, { 18.6f, 0.3f, 0.1f } }, 1.3f, 0.9f);
        bars ("Tambor de Acero", { { 1, 1, 0.7f }, { 2, 0.7f, 0.55f }, { 3.01f, 0.45f, 0.35f }, { 4.1f, 0.3f, 0.2f }, { 6.2f, 0.15f, 0.1f } }, 1.4f, 0.5f); bars ("Timbal", { { 0.5f, 1, 0.8f }, { 0.75f, 0.6f, 0.55f }, { 0.995f, 0.45f, 0.4f }, { 1.23f, 0.25f, 0.3f } }, 1.5f, 1.6f);
        auto wave = [&] (const char* n, float secs, float loop, Gen g) { b.add (std::string ("MODELO/") + n, multi (R, g, loop)); (void) secs; };
        wave ("Clavinet", 1.5f, 0, [] (float f, Rng& r) { auto x = pluck (f, 1.5f, 12000, 0.990f, 0.05f, r); OnePole h; for (float& v : x) v = std::tanh (h.hp (v, 260) * 2.2f); return x; }); wave ("Clavecin", 1.8f, 0, [] (float f, Rng& r) { auto x = pluck (f, 1.8f, 16000, 0.994f, 0.09f, r), y = pluck (f * 2, 1.8f, 16000, 0.992f, 0.11f, r); OnePole h; for (size_t i = 0; i < x.size(); ++i) x[i] = h.hp (x[i] + y[i] * 0.6f, 300); return x; });
        wave ("Arpa", 2.2f, 0, [] (float f, Rng& r) { return pluck (f, 2.2f, 2600, 0.997f, 0.42f, r); }); wave ("Koto", 1.8f, 0, [] (float f, Rng& r) { auto x = pluck (f, 1.8f, 9000, 0.995f, 0.04f, r); for (float& v : x) v = std::tanh (v * 1.6f); return x; });
        wave ("Guitarra Distorsion", 2.4f, 1.0f, [] (float f, Rng& r) { auto x = pluck (f, 2.4f, 6000, 0.9995f, 0.13f, r), y = pluck (f * 1.4983f, 2.4f, 6000, 0.9995f, 0.16f, r); Svf s; for (size_t i = 0; i < x.size(); ++i) { s.run (std::tanh ((x[i] + y[i] * 0.5f) * 14), 3800, 0.8f); x[i] = s.low; } return x; });
        // vientos: fuente periodica con formante, soplo y vibrato
        auto blow = [&] (const char* n, int odd, float tilt, float formant, float q, float air, float at, float vib)
        { b.add (std::string ("MODELO/") + n, multi (R, [=] (float f, Rng& r) { auto x = buf (2.2f); Svf a, w; double ph = 0; const int top = std::min (24, (int) (15000 / f)); for (size_t i = 0; i < x.size(); ++i) { const float t = (float) i / kSr, e = 1 - std::exp (-t / at); ph += f * (1 + vib * 0.006f * std::min (1.0f, t * 1.5f) * std::sin (kTau * 5.4f * t)) / kSr; ph -= std::floor (ph); float v = 0;
              for (int h = 1; h <= top; h += odd) v += std::sin (kTau * (float) ph * (float) h) * std::pow ((float) h, -tilt - 1.2f * (1 - e)); a.run (v, formant, q); w.run (r(), f * 2, 2.5f); x[i] = (v * 0.55f + a.band * 0.9f + w.band * air * (0.4f + 1.6f * std::exp (-t * 14))) * e; } return x; }, 1.0f)); };
        blow ("Flauta", 1, 2.4f, 900, 1.2f, 0.10f, 0.035f, 1); blow ("Flauta de Pan", 1, 2.8f, 700, 1.0f, 0.42f, 0.03f, 0.5f); blow ("Clarinete", 2, 1.3f, 1500, 1.5f, 0.03f, 0.03f, 0.3f); blow ("Oboe", 1, 0.9f, 1100, 3.5f, 0.02f, 0.025f, 0.8f); blow ("Saxo", 1, 1.0f, 820, 2.4f, 0.10f, 0.03f, 1);
        blow ("Trompeta", 1, 0.7f, 1700, 1.6f, 0.02f, 0.03f, 0.6f); blow ("Trombon", 1, 0.95f, 900, 1.4f, 0.02f, 0.045f, 0.4f); blow ("Trompa", 1, 1.6f, 500, 1.2f, 0.02f, 0.05f, 0.3f); blow ("Cello", 1, 0.95f, 420, 1.8f, 0.03f, 0.07f, 1.2f);
        wave ("Coro", 3, 1.2f, [] (float f, Rng& r) { auto x = ensemble (f, 2.6f, 6, 18, 2600, 3200, 0.16f, r); Svf a, c, d; for (float& v : x) { a.run (v, 620, 5); c.run (v, 1150, 7); d.run (v, 2700, 8); v = a.band * 1.0f + c.band * 0.7f + d.band * 0.3f + v * 0.10f; } return x; });
        wave ("Colchon", 3, 1.4f, [] (float f, Rng& r) { return ensemble (f, 3.0f, 5, 14, 500, 2200, 0.30f, r); }); wave ("Colchon Piano", 3, 1.2f, [] (float f, Rng& r) { auto x = ensemble (f, 2.6f, 4, 10, 700, 1800, 0.3f, r); for (float& v : x) v *= 0.4f; for (int k = 1; k < 12; ++k) partial (x, f * (float) k, 1.0f / (float) k, 1.2f / (float) k, r()); return x; });
        wave ("Organo de Tubos", 2, 1.0f, [] (float f, Rng& r) { auto x = buf (2.0f); for (float m : { 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f }) for (int h = 1; h < 4; ++h) partial (x, f * m * (float) h * 1.0004f, 0.6f / (m * 0.5f + 1) / (float) (h * h), 0, r() * 3, 0.03f); return x; });
        auto osc = [&] (const char* n, int kind) { b.add (std::string ("MODELO/") + n, multi (R, [=] (float f, Rng& r) { auto x = buf (0.8f); for (int h = 1; h < 60 && f * (float) h < 17000; ++h) { const float H = (float) h; float a = 0; switch (kind) { case 0: a = h == 1; break; case 1: a = 1 / H; break; case 2: a = h % 2 ? 1 / H : 0; break; case 3: a = std::sin (3.14159f * H * 0.18f) / H; break; case 4: a = h % 2 ? std::pow (H, -0.8f) * (h < 10 ? 1.0f : 0.2f) : 0; break; default: a = (h == 1 ? 1.0f : 0.0f) + 0.5f * std::exp (-std::pow ((H - 9) / 3, 2.0f)); } partial (x, f * H, a, 0, 0); } (void) r; return x; }, 0.4f)); };
        osc ("Onda Seno", 0); osc ("Onda Sierra", 1); osc ("Onda Cuadrada", 2); osc ("Onda Pulso", 3); osc ("Onda Hueca", 4); osc ("Onda Digital", 5); wave ("Ruido", 2, 0.8f, [] (float, Rng& r) { auto x = buf (2.0f); for (float& v : x) v = r(); return x; });
        // efectos
        b.add ("SFX/Air Horn", multi ({ 60 }, [] (float, Rng& r)
        {
            auto x = buf (1.4f);
            for (float f : { 415.0f, 523.0f, 622.0f }) { auto y = ensemble (f, 1.4f, 2, 10, 2500, 4500, 0.02f, r); for (size_t i = 0; i < x.size(); ++i) x[i] += y[i]; }
            for (float& v : x) v = std::tanh (v * 1.4f);
            return x;
        }));
        b.add ("SFX/Laser", multi ({ 60 }, [] (float, Rng&)
        {
            auto x = buf (0.5f); float ph = 0;
            for (size_t i = 0; i < x.size(); ++i) { const float t = (float) i / kSr; ph += (140 + 5200 * std::exp (-t * 13)) / kSr; x[i] = (ph - std::floor (ph) < 0.5f ? 1.0f : -1.0f) * std::exp (-t * 6); }
            return x;
        }));
        b.add ("SFX/Rewind", multi ({ 60 }, [] (float, Rng& r)
        {
            auto x = buf (1.3f); Svf s;
            for (size_t i = 0; i < x.size(); ++i) { const float t = (float) i / kSr; s.run (r(), 500 + 4200 * t * t + 500 * std::sin (kTau * (6 + 22 * t) * t), 5); x[i] = s.band * std::min (1.0f, t * 6) * (t > 1.15f ? (1.3f - t) / 0.15f : 1.0f); }
            return x;
        }));
        b.add ("SFX/Zap Quack", multi ({ 60 }, [] (float, Rng&)
        {
            auto x = buf (0.4f); float ph = 0; Svf s;
            for (size_t i = 0; i < x.size(); ++i) { const float t = (float) i / kSr; ph += (190 - 60 * t * 3) / kSr; ph -= std::floor (ph); s.run (2 * ph - 1, 350 + 2600 * std::exp (-std::pow ((t - 0.05f) * 16, 2.0f)), 7); x[i] = s.low * std::exp (-t * 7) * std::min (1.0f, t * 120); }
            return x;
        }));
    }

    //---------------------------------------------------------------- baterias modeladas
    struct Kit { const char* m; float kick, kickDrop, kickDec, click, snTone, snDec, snNoise, bright, tom, drive; };
    void addDrums (SampleBank& b)
    {
        static const Kit kits[] = {
            { "DMX",    58, 95, 0.20f, 0.5f, 185, 0.16f, 1.00f, 6500, 1.00f, 1.6f },
            { "TR707",  62, 70, 0.14f, 0.8f, 205, 0.12f, 1.15f, 8500, 1.10f, 1.2f },
            { "HR16",   52, 130, 0.26f, 0.9f, 178, 0.20f, 1.05f, 9500, 0.95f, 1.1f },
            { "MPC60",  48, 60, 0.32f, 0.4f, 192, 0.14f, 0.90f, 7000, 0.90f, 2.0f },
            { "SP1200", 45, 80, 0.36f, 0.6f, 170, 0.22f, 1.10f, 6000, 0.85f, 2.6f } };
        for (auto& k : kits)
        {
            const std::string m = std::string (k.m) + "/";
            Rng r; r.s += (uint32_t) (k.kick * 1000);
            auto put = [&] (const char* n, std::vector<float> x, float drive = 1)
            {
                normalise (x, 1.0f);
                for (float& v : x) v = std::tanh (v * k.drive * drive);
                Zone z; z.data = std::move (x); normalise (z.data, 0.95f);
                Sample s; s.zones.push_back (std::move (z));
                b.add (m + n, std::move (s));
            };
            // membrana: seno con caida de tono
            auto drum = [&] (float f, float drop, float fall, float dec, float secs, float click)
            {
                auto x = buf (secs); float ph = 0; OnePole hp;
                for (size_t i = 0; i < x.size(); ++i)
                {
                    const float t = (float) i / kSr;
                    ph += (f + drop * std::exp (-t * fall)) / kSr;
                    x[i] = std::sin (kTau * ph) * std::exp (-t / dec) + hp.hp (r(), 1800) * click * std::exp (-t * 420);
                }
                return x;
            };
            // ruido filtrado
            auto noise = [&] (std::vector<float>& x, float f, float q, float dec, float amp, bool high, float at = 0)
            {
                Svf s;
                for (size_t i = (size_t) (at * kSr); i < x.size(); ++i)
                {
                    const float t = (float) i / kSr - at;
                    s.run (r(), f, q); x[i] += (high ? s.high : s.band) * amp * std::exp (-t / dec);
                }
            };
            // metal: cuadradas inarmonicas por un paso alto
            auto metal = [&] (std::vector<float>& x, float base, float dec, float amp, float hpHz)
            {
                static constexpr float mm[6] = { 1, 1.342f, 1.2312f, 1.6532f, 1.9523f, 2.1523f };
                float ph[6] {}; Svf s;
                for (size_t i = 0; i < x.size(); ++i)
                {
                    float v = 0;
                    for (int j = 0; j < 6; ++j) { ph[j] += base * mm[j] / kSr; ph[j] -= std::floor (ph[j]); v += ph[j] < 0.5f ? 1.0f : -1.0f; }
                    s.run (v * 0.17f + r() * 0.35f, hpHz, 0.9f);
                    x[i] += s.high * amp * std::exp (-(float) i / (dec * kSr));
                }
            };
            put ("Kick", drum (k.kick, k.kickDrop, 38, k.kickDec, 0.7f, k.click));
            { auto x = drum (k.snTone, 60, 60, 0.07f, 0.5f, 0.7f); noise (x, 1700, 0.7f, k.snDec, 1.3f * k.snNoise, false); noise (x, k.bright * 0.7f, 0.8f, k.snDec * 0.7f, 0.7f * k.snNoise, true); put ("Snare", x); }
            { auto x = buf (0.12f); partial (x, 480 * k.tom, 0.8f, 0.012f); partial (x, 1720 * k.tom, 1.0f, 0.010f); noise (x, 3000, 1.0f, 0.006f, 1.0f, false); put ("Rim", x); }
            { auto x = buf (0.45f); for (float at : { 0.0f, 0.011f, 0.021f }) noise (x, 1250, 1.6f, 0.006f, 1.6f, false, at); noise (x, 1300, 1.2f, k.snDec * 0.75f, 1.3f, false, 0.031f); put ("Clap", x); }
            { auto x = buf (0.16f); metal (x, 330 + k.bright * 0.012f, 0.028f, 1, k.bright); put ("Hat Cerrado", x, 0.8f); }
            { auto x = buf (0.75f); metal (x, 330 + k.bright * 0.012f, 0.22f, 1, k.bright); put ("Hat Abierto", x, 0.8f); }
            put ("Tom Alto", drum (165 * k.tom, 70, 22, 0.20f, 0.6f, 0.4f));
            put ("Tom Bajo", drum (92 * k.tom, 50, 18, 0.28f, 0.8f, 0.4f));
            { auto x = buf (0.3f); metal (x, 1250, 0.055f, 1, 6500); noise (x, 9000, 2, 0.07f, 0.8f, false); put ("Pandereta", x); }
            { auto x = buf (0.16f); noise (x, 5200, 1.6f, 0.045f, 1, false); for (size_t i = 0; i < 900; ++i) x[i] *= (float) i / 900.0f; put ("Shaker", x); }
            { auto x = buf (0.4f); for (float f : { 562.0f, 845.0f }) for (int h = 1; h < 8; h += 2) partial (x, f * k.tom * (float) h, 1.0f / (float) h, 0.09f); put ("Cencerro", x); }
            put ("Conga", drum (228 * k.tom, 35, 40, 0.13f, 0.45f, 0.25f));
            { auto x = buf (1.8f); metal (x, 420, 0.55f, 1, 4200); noise (x, 5500, 0.6f, 0.5f, 0.6f, true); put ("Platillo", x, 0.7f); }
        }
    }

    //---------------------------------------------------------------- lectura de archivos
    uint32_t le32 (const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }
    uint32_t le16 (const uint8_t* p) { return p[0] | (uint32_t) p[1] << 8; }

    bool readWav (const std::vector<uint8_t>& d, Zone& z)
    {
        if (d.size() < 44 || std::memcmp (&d[0], "RIFF", 4) || std::memcmp (&d[8], "WAVE", 4)) return false;
        uint32_t fmt = 0, ch = 0, bits = 0, rate = 0;
        for (size_t p = 12; p + 8 <= d.size();)
        {
            const size_t len = std::min<size_t> (le32 (&d[p + 4]), d.size() - p - 8);
            const uint8_t* c = d.data() + p + 8;
            if (! std::memcmp (&d[p], "fmt ", 4) && len >= 16) { fmt = le16 (c); ch = le16 (c + 2); rate = le32 (c + 4); bits = le16 (c + 14); if (fmt == 0xfffe && len >= 26) fmt = le16 (c + 24); }
            else if (! std::memcmp (&d[p], "data", 4) && ch > 0 && rate > 0)
            {
                const size_t by = bits / 8, fr = by ? len / (by * ch) : 0;
                if (! ((fmt == 1 && by >= 1 && by <= 4) || (fmt == 3 && by == 4))) return false;
                z.rate = (float) rate; z.data.resize (std::min<size_t> (fr, 60 * (size_t) rate));
                for (size_t i = 0; i < z.data.size(); ++i)
                {
                    float s = 0;
                    for (uint32_t k = 0; k < ch; ++k)
                    {
                        const uint8_t* q = c + (i * ch + k) * by;
                        if (fmt == 3) { float f; std::memcpy (&f, q, 4); s += std::isfinite (f) ? std::clamp (f, -4.0f, 4.0f) : 0.0f; }
                        else if (by == 1) s += ((float) q[0] - 128) / 128;
                        else if (by == 2) s += (float) (int16_t) le16 (q) / 32768;
                        else { uint32_t v = 0; for (size_t j = 0; j < by; ++j) v |= (uint32_t) q[j] << (8 * (j + 4 - by)); s += (float) (int32_t) v / 2147483648.0f; }
                    }
                    z.data[i] = s / (float) ch;
                }
            }
            else if (! std::memcmp (&d[p], "smpl", 4) && len >= 36)
            {
                if (le32 (c + 12) < 128) z.root = (float) le32 (c + 12);
                if (le32 (c + 28) > 0 && len >= 60) { z.loop = true; z.loopStart = (int) std::min<uint32_t> (le32 (c + 44), 0x7fffffff); }
            }
            p += 8 + len + (len & 1);
        }
        if (z.loop && z.loopStart >= (int) z.data.size() - 16) z.loop = false;
        return ! z.data.empty();
    }

    // PCM crudo: prueba formatos y se queda con el mas liso (el que parece audio)
    struct Raw { std::vector<float> x; float score = 0; const char* fmt = ""; };
    Raw decodeRaw (const std::vector<uint8_t>& d, bool allow8)
    {
        auto score = [] (const std::vector<float>& x)
        {
            double e = 0, df = 0, mean = 0; for (float v : x) mean += v; mean /= (double) std::max<size_t> (1, x.size());
            for (size_t i = 1; i < x.size(); ++i) { const double a = x[i] - x[i - 1]; df += a * a; e += (x[i] - mean) * (x[i] - mean); }
            return e < 1e-9 ? 99.0f : (float) (df / e);
        };
        Raw best; best.score = 1e9f;
        auto tryIt = [&] (const char* f, std::vector<float> x) { const float s = score (x); if (s < best.score) best = { std::move (x), s, f }; };
        std::vector<float> a (d.size() / 2), b (d.size() / 2);
        for (size_t i = 0; i < a.size(); ++i) { a[i] = (float) (int16_t) le16 (&d[i * 2]) / 32768; b[i] = (float) (int16_t) (d[i * 2] << 8 | d[i * 2 + 1]) / 32768; }
        tryIt ("16 bits LE", a); tryIt ("16 bits BE", b);
        if (allow8)
        {
            std::vector<float> u (d.size()), s (d.size());
            for (size_t i = 0; i < d.size(); ++i) { u[i] = ((float) d[i] - 128) / 128; s[i] = (float) (int8_t) d[i] / 128; }
            tryIt ("8 bits sin signo", u); tryIt ("8 bits con signo", s);
        }
        return best;
    }
    // corta un volcado largo en sonidos por los silencios
    std::vector<std::pair<size_t, size_t>> slices (const std::vector<float>& x)
    {
        std::vector<std::pair<size_t, size_t>> out;
        const size_t w = 64; size_t start = 0; bool on = false; int quiet = 0;
        for (size_t i = 0; i + w <= x.size(); i += w)
        {
            float lo = 9, hi = -9; for (size_t j = 0; j < w; ++j) { lo = std::min (lo, x[i + j]); hi = std::max (hi, x[i + j]); }
            const bool silent = hi - lo < 0.004f;
            if (! silent && ! on) { on = true; start = i; }
            quiet = silent ? quiet + 1 : 0;
            if (on && quiet >= 4) { if (i - start > 700) out.push_back ({ start, i }); on = false; }
        }
        if (on && x.size() - start > 700) out.push_back ({ start, x.size() });
        if (out.size() > 400) out.resize (400);
        return out;
    }
    std::string stem (const std::string& f) { const auto a = f.find_last_of ("/\\"); auto s = a == std::string::npos ? f : f.substr (a + 1); const auto p = s.find_last_of ('.'); return p == std::string::npos ? s : s.substr (0, p); }
    std::string ext (const std::string& f) { const auto p = f.find_last_of ('.'); std::string e = p == std::string::npos ? "" : f.substr (p + 1); for (auto& c : e) c = (char) std::tolower ((unsigned char) c); return e; }

    // EPROM de las tarjetas de la DMX (8 bits companded, AM6070), a unos 27 kHz
    int addDmx (SampleBank& b, const std::string& file, const std::vector<uint8_t>& d)
    {
        if (d.size() < 1024 || d.size() > 32768) return 0;
        const auto n = SampleBank::key (stem (file));
        for (const char* sys : { "system", "dmx", "dsx", "dx1", "dx2", "dx3", "oberheim", "silent" }) if (n.rfind (sys, 0) == 0) return 0;
        static constexpr int kChord[8] = { 0, 33, 99, 231, 495, 1023, 2079, 4191 };
        Zone z; z.rate = 27000; z.data.resize (d.size());
        for (size_t i = 0; i < d.size(); ++i) { const int c = d[i] >> 4 & 7, st = d[i] & 15; const float v = (float) (kChord[c] + st * (2 << c)) / 8031; z.data[i] = d[i] & 0x80 ? v : -v; }
        auto cut = [&] (size_t a, size_t e) { Zone y = z; y.data.assign (z.data.begin() + (long) a, z.data.begin() + (long) e); normalise (y.data, 0.95f); Sample s; s.user = true; s.zones = { y }; return s; };
        const size_t len = d.size();
        b.add ("DMX/" + stem (file), cut (0, len));
        int count = 1;
        auto as = [&] (const char* name, size_t a, size_t e) { b.add (std::string ("DMX/") + name, cut (a, e)); ++count; };
        auto has = [&] (const char* t) { return n.find (t) != std::string::npos; };
        // las del kit clasico sustituyen a los modelos
        if (n == "kick64" || n == "21kick") as ("Kick", 0, len);
        else if (n == "regsnar" || n == "snare6") as ("Snare", 0, len);
        else if (n == "dxhats" || n == "hat1a") { as ("Hat Abierto", 0, len); auto s = cut (0, len); auto& x = s.zones[0].data; for (size_t i = 0; i < x.size(); ++i) x[i] *= std::exp (-(float) i / 900.0f); b.add ("DMX/Hat Cerrado", s); ++count; }
        else if (n == "dxtom" || n == "stom5") { as ("Tom Alto", 0, len); auto s = cut (0, len); s.zones[0].rate = 17000; b.add ("DMX/Tom Bajo", s); ++count; }
        else if (has ("tambrim")) { as ("Rim", 0, len / 2); as ("Pandereta", len / 2, len); }
        else if (n == "dxshake") { as ("Clap", 0, len / 2); as ("Shaker", len / 2, len); }
        else if (n == "conga") as ("Conga", 0, len);
        else if (n == "cowbell") as ("Cencerro", 0, len);
        return count;
    }
}

//==============================================================================
std::string SampleBank::key (const std::string& s)
{
    std::string k;
    for (unsigned char c : s) if (std::isalnum (c) || c == '/') k += (char) std::tolower (c); else if (c == '-' && ! k.empty() && s.find ("@-") != std::string::npos) k += '-';
    return k;
}
std::shared_ptr<const Sample> SampleBank::find (const std::string& n) const
{
    if (n.empty()) return {};
    const auto i = map.find (key (n));
    return i == map.end() ? nullptr : i->second.s;
}
void SampleBank::add (const std::string& n, Sample s) { map[key (n)] = { n, std::make_shared<const Sample> (std::move (s)) }; }
std::vector<std::string> SampleBank::names() const { std::vector<std::string> v; for (auto& [k, e] : map) v.push_back (e.name); return v; }
int SampleBank::userCount() const { int n = 0; for (auto& [k, e] : map) n += e.s->user; return n; }

const std::vector<std::string>& machines()
{
    static const std::vector<std::string> v { "M1", "D50", "U110", "PROTEUS", "MPC60", "SP1200", "DMX", "TR707", "HR16", "SFX" };
    return v;
}

const SampleBank& modeledBank()
{
    static const SampleBank b = [] { SampleBank x; addInstruments (x); addDrums (x); return x; }();
    return b;
}

bool addD50 (SampleBank& bank, const std::vector<std::vector<uint8_t>>& files)
{
    // el sistema se reconoce por su tabla de sonidos; A y B, porque cada sonido empieza en una muestra a cero
    std::vector<const std::vector<uint8_t>*> pcm; const std::vector<uint8_t>* prog = nullptr;
    xs50::PcmRom rom; std::string err;
    for (auto& f : files)
    {
        if (f.size() == 65536) { xs50::PcmRom t; if (t.loadProgram (f, err)) { prog = &f; } }
        else if (f.size() == 262144 || f.size() == 524288) pcm.push_back (&f);
    }
    if (! prog || pcm.size() < 2 || ! rom.loadProgram (*prog, err)) return false;
    auto score = [&] (const std::vector<uint8_t>& r, bool a)
    {
        int n = 0;
        for (int i = 0; i < 100; ++i) { const uint32_t s = rom.wave (i).start; if (a != (s < 131072)) continue; const size_t o = (size_t) (s % 131072) * 2; n += (r[o] & 0x7f) == 0 && (r[o + 1] & 0x7f) == 0; }
        return n;
    };
    const std::vector<uint8_t>*bestA = nullptr, *bestB = nullptr; int sa = 9, sb = 9;
    for (auto* r : pcm) { if (const int s = score (*r, true); s > sa) { sa = s; bestA = r; } }
    for (auto* r : pcm) { if (r == bestA) continue; if (const int s = score (*r, false); s > sb) { sb = s; bestB = r; } }
    if (! bestA || ! bestB || ! rom.loadPcm (*bestA, *bestB, err)) return false;
    for (int i = 0; i < 100; ++i)
    {
        const auto& w = rom.wave (i);
        Zone z; z.rate = 32000; z.root = 59.21f;         // 250 Hz a velocidad nativa
        z.data.assign (rom.data().begin() + (long) w.start, rom.data().begin() + (long) (w.start + w.length));
        z.loop = w.loop;
        Sample s; s.user = true; s.zones = { std::move (z) };
        bank.add ("D50/" + w.name, std::move (s));
    }
    return true;
}

std::vector<Sf2Instrument> readSf2 (const std::vector<uint8_t>& d)
{
    std::vector<Sf2Instrument> out; auto u16 = [&] (size_t o) { return o + 2 <= d.size() ? (int) (d[o] | d[o + 1] << 8) : 0; }; auto u32 = [&] (size_t o) { return o + 4 <= d.size() ? (size_t) d[o] | (size_t) d[o + 1] << 8 | (size_t) d[o + 2] << 16 | (size_t) d[o + 3] << 24 : (size_t) 0; };
    if (d.size() < 64 || std::string (d.begin(), d.begin() + 4) != "RIFF" || std::string (d.begin() + 8, d.begin() + 12) != "sfbk") return out;
    std::map<std::string, std::pair<size_t, size_t>> c; for (size_t o = 12; o + 8 <= d.size();) { const std::string id (d.begin() + (long) o, d.begin() + (long) o + 4); const size_t n = u32 (o + 4); if (id == "LIST") { o += 12; continue; } if (n > d.size() - o - 8) break; c[id] = { o + 8, n }; o += 8 + n + (n & 1); }
    for (auto* k : { "smpl", "inst", "ibag", "igen", "shdr" }) if (c.count (k) == 0) return out; const auto smpl = c["smpl"], inst = c["inst"], ibag = c["ibag"], igen = c["igen"], shdr = c["shdr"];
    for (size_t i = 0; i + 1 < inst.second / 22; ++i)
    {
        Sf2Instrument r; for (size_t k = 0; k < 20; ++k) { const char q = (char) d[inst.first + i * 22 + k]; if (! q) break; r.name += q; } r.sample.user = true; std::map<int, int> common; bool first = true;
        for (size_t b = (size_t) u16 (inst.first + i * 22 + 20), e = (size_t) u16 (inst.first + (i + 1) * 22 + 20); b < e && (b + 2) * 4 <= ibag.second; ++b)
        {
            auto g = common; for (size_t k = (size_t) u16 (ibag.first + b * 4), z = (size_t) u16 (ibag.first + (b + 1) * 4); k < z && (k + 1) * 4 <= igen.second; ++k) g[u16 (igen.first + k * 4)] = u16 (igen.first + k * 4 + 2);
            if (g.count (53) == 0) { if (first) common = g; first = false; continue; } first = false; const size_t h = shdr.first + (size_t) g[53] * 46; if (((size_t) g[53] + 2) * 46 > shdr.second) continue; auto sg = [&] (int id) { return g.count (id) ? (int) (int16_t) g[id] : 0; };
            const size_t a = u32 (h + 20), z = u32 (h + 24), l0 = u32 (h + 28), l1 = u32 (h + 32); if (z <= a || z * 2 > smpl.second || z - a > 60u * 48000u) continue; const int mode = sg (54); Zone y; y.loop = (mode & 1) && l1 > l0 + 8 && l1 <= z && l0 >= a; const size_t end = y.loop ? l1 : z;
            y.data.resize (end - a); for (size_t k = 0; k < y.data.size(); ++k) y.data[k] = (float) (int16_t) u16 (smpl.first + (a + k) * 2) / 32768.0f; if (y.loop) y.loopStart = (int) (l0 - a); y.rate = (float) u32 (h + 36);
            const int root = g.count (58) ? g[58] : d[h + 40]; r.transpose = sg (51); y.root = (float) root - (float) sg (51) - (float) (sg (52) + (int8_t) d[h + 41]) / 100.0f; if (g.count (43)) { y.keyLo = g[43] & 255; y.keyHi = g[43] >> 8; } if (g.count (44)) { y.velLo = g[44] & 255; y.velHi = g[44] >> 8; }
            r.sample.zones.push_back (std::move (y));
        }
        if (! r.sample.zones.empty()) out.push_back (std::move (r));
    }
    return out;
}
int addRomFile (SampleBank& bank, const std::string& machine, const std::string& file, const std::vector<uint8_t>& d, std::string& note)
{
    const auto e = ext (file); const auto name = machine + "/" + stem (file);
    Sample s; s.user = true; Zone z;
    if (readWav (d, z)) { s.zones = { std::move (z) }; bank.add (name, std::move (s)); return 1; }
    if (e == "wav") { note = file + ": WAV no valido"; return 0; }
    if (e == "snd" && d.size() > 40 && d[0] == 1 && d[1] <= 4)      // .SND de MPC (1.2 = MPC3000, 1.4 = 2000)
    {
        const size_t head = d[1] == 4 ? 42 : 38; const bool stereo = d[1] == 4 && d[21] == 1;
        const size_t n = (d.size() - head) / 2 / (stereo ? 2 : 1);
        z.data.resize (n); for (size_t i = 0; i < n; ++i) z.data[i] = (float) (int16_t) le16 (&d[head + i * 2]) / 32768;
        s.zones = { std::move (z) }; bank.add (name, std::move (s)); return 1;
    }
    if (e == "sf2") { auto v = readSf2 (d); if (v.empty()) note = file + ": SoundFont vacio o no valido"; for (auto& i : v) bank.add (machine + "/" + (i.name.empty() ? stem (file) : i.name), std::move (i.sample)); return (int) v.size(); }
    if (e != "bin" && e != "rom") return 0;
    if (machine == "DMX") { const int n = addDmx (bank, file, d); if (! n) note = file + ": no es una EPROM de sonido de la DMX"; return n; }
    if (machine == "D50") { note = file + ": el D-50 necesita el sistema y las dos ROM de PCM"; return 0; }
    // volcado crudo: solo si de verdad parece audio
    if (d.size() < 4096 || d.size() > 64u * 1024 * 1024) { note = file + ": tamano no valido"; return 0; }
    auto raw = decodeRaw (d, machine == "TR707" || machine == "HR16");
    if (raw.score > 0.9f) { note = file + ": el volcado esta comprimido o cifrado (no parece PCM); conviertelo a WAV"; return 0; }
    static const std::map<std::string, float> rates { { "M1", 32000.0f }, { "U110", 32000.0f }, { "PROTEUS", 39062.5f }, { "MPC60", 40000.0f }, { "SP1200", 26040.0f }, { "TR707", 25000.0f }, { "HR16", 47000.0f } };
    const auto r = rates.find (machine);
    int n = 0;
    for (auto [a, b] : slices (raw.x))
    {
        Zone y; y.rate = r == rates.end() ? 44100 : r->second; y.data.assign (raw.x.begin() + (long) a, raw.x.begin() + (long) b); normalise (y.data, 0.95f);
        Sample q; q.user = true; q.zones = { std::move (y) };
        ++n;
        const auto num = " " + std::string (n < 10 ? "00" : n < 100 ? "0" : "") + std::to_string (n);
        bank.add (name + num, std::move (q));
    }
    note = file + ": " + std::to_string (n) + " sonidos (" + raw.fmt + ")";
    return n;
}
}
