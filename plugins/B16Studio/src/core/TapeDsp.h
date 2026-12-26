// B-16: el camino de cada pista. Valores del manual de servicio: 15 ips, ecualizacion IEC (35 us), 0 VU = 320 nWb/m, 3 % de
// distorsion 10 dB por encima, 80 dB(A) de senal/ruido y 60 sin ponderar con Dolby C, 55 dB de diafonia, 0,06 % de fluctuacion.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace b16
{
constexpr float kVu = 0.2f;                  // 0 VU = -14 dBFS de pico
inline float db (float d) { return std::pow (10.0f, d * 0.05f); }

struct Settings
{
    float drive = 0;                         // dB
    float saturation = 0.5f;                 // 0,5 = la de la cinta de verdad
    float wow = 0.2f, flutter = 0.2f;        // 0,2 = los 0,06 % de la maquina
    float wear = 0;                          // 0 nueva - 1 muy usada
    float hiss = 0;                          // dB respecto al real; <= -60 apagado
    bool nr = true; float calibrate = 0;     // desajuste del decodificador, dB
    int formula = 0;                         // 456, 499, GP9
    bool slow = false;                       // 7,5 ips
    float bias = 0;                          // -1 poca (agudos y distorsion) .. 1 mucha
    float trim = 0, mix = 1;                 // dB, 0-1
    float pitch = 0; bool pitchOn = false;   // +-15 %
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float run (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void copy (const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    static Biquad peak (double sr, double f, double q, double gain); static Biquad low (double sr, double f, double q); static Biquad high (double sr, double f, double q);
};
// un polo con su inversa exacta: realza los agudos 'top' veces por encima de f
struct Shelf
{
    float b0 = 1, b1 = 0, a1 = 0, x = 0, y = 0; void set (double sr, double f, double top);
    float run (float in) { y = b0 * in + b1 * x - a1 * y; x = in; return y; }
    float undo (float in) { const float o = (in + a1 * x - b1 * y) / b0; x = in; y = o; return o; }     // aqui x = entrada anterior, y = salida anterior
};
// Dolby C: dos etapas de banda deslizante de 10 dB cada una. El decodificador resuelve la ecuacion del codificador, asi que
// si lo que llega es lo que se mando, lo deshace exacto; si la cinta cambio nivel o agudos, se equivoca como el circuito.
struct NrStage
{
    float thr = 0.006f, st = 0, env = 0; static constexpr float G = 2.162f;
    float side() const { const float e = env / thr, z = std::min (k0 * (1 + e * e), 1.2f), g = z * (15 - z * z) / (15 - 6 * z * z); return 1 / (1 + g); }
    void after (float s, float a) { const float g = 1 / a - 1, v = g * s; st += 2 * v; const float r = std::abs (s); env += (r - env) * (r > env ? up : down); }
    float encode (float x) { const float a = side(), s = a * (x - st); after (s, a); return x + G * s; }
    float decode (float y) { const float a = side(), x = (y + G * a * st) / (1 + G * a), s = a * (x - st); after (s, a); return x; }
    float k0 = 0.02f, up = 0.01f, down = 0.0005f; void prepare (double sr, float threshold); void reset() { st = env = 0; }
};
struct DolbyC
{
    NrStage high, low; Shelf skew; void prepare (double sr); void reset() { high.reset(); low.reset(); skew.x = skew.y = 0; }
    float encode (float x) { return skew.run (low.encode (high.encode (x))); }
    float decode (float y) { return high.decode (low.decode (skew.undo (y))); }
};
// media banda polifasica (2x)
struct Half { std::array<float, 8> x {}, y {}; float pass (float in, const float* c) { for (int i = 0; i < 4; ++i) { const size_t n = (size_t) i; const float o = c[i] * (in - y[n]) + x[n]; x[n] = in; y[n] = o; in = o; } return in; } };

struct RecordPath      // amplificador de grabacion + cabeza + cinta -> flujo
{
    DolbyC nr; Shelf pre, biasEq; float dcX = 0, dcY = 0, irr = 0, lastH = 0; Half upA, upB, dnA, dnB; float dnHold = 0; Biquad slowLp[2];
    void reset(); void run (const float* in, float* flux, int n, const struct Shared&);
};
struct PlayPath        // cabeza + amplificador de reproduccion
{
    DolbyC nr; Shelf post; Biquad bump, dip, rumble, gap, wear; unsigned seed = 1; float n1 = 0, m1 = 0, xl = 0, drop = 1, dropTo = 1; int dropLeft = 0;
    void reset(); void run (float* io, int n, const struct Shared&, bool moving);
};
struct Shared          // lo que es igual para las 16 pistas; se recalcula al mover un mando
{
    double sr = 48000; Settings s; float in = 1, k = 2.1f, hyst = 0.05f, hiss = 0, lf = 0, calUp = 1, calDn = 1, crossHi = 0, crossLo = 0, print = 0; bool nr = true; Shelf pre, biasEq; Biquad bump, dip, rumble, gap, wear, slowLp; bool slow = false; float xlK = 0.02f, dropRate = 0;
    void set (double rate, const Settings&);
};
float langevin (float x);      // 3 L(x): pendiente 1 en el origen, satura en 3
}
