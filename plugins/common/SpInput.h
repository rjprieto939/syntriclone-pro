// La entrada de sampleo de la SP-1200, por el esquema de su manual de servicio (hoja 14). La SP-12 Turbo la usa a 27,5 kHz: es su hermana y de ella no hay esquema.
#pragma once
#include "Band.h"
namespace xstudio
{
// Lo que oye su convertidor de entrada: un paso bajo eliptico de septimo orden, plano hasta 13,02 kHz (la mitad justa de 26,04) y a pico despues.
inline std::vector<float> sampledBySp1200 (const std::vector<float>& x, double rate, double to = 26040)
{
    if (x.empty() || std::abs (rate - to) < 60) return x;      // ya viene de ella
    const int over = (double) x.size() > 60 * rate ? 4 : 8; const double fs = to * over; constexpr double pi = 3.14159265358979323846, C = 1e-9; const double K = 2 * pi * 13020 / std::tan (pi * 13020 / fs); auto y = Band::all (x, rate, fs);
    struct S { double r, rq, hp, bp, lp; }; const S secs[3] = { { 19.1e3, 21.0e3, 107e3, 118e3, 14.7e3 }, { 13.3e3, 43.2e3, 124e3, 402e3, 47.5e3 }, { 12.1e3, 162e3, 6.19e3, 82.5e3, 3.92e3 } };      // R44 R50 R22 R23 R25; R26 R28 R16 R15 R13; R9 R7 R8 R10 R12
    double b[4][3], a[4][3]; const auto digital = [K] (const double* s, double* z) { z[0] = s[2] * K * K + s[1] * K + s[0]; z[1] = 2 * s[0] - 2 * s[2] * K * K; z[2] = s[2] * K * K - s[1] * K + s[0]; };
    for (int i = 0; i < 3; ++i) { const auto& q = secs[i]; const double t = q.r * C, d = q.r / q.rq, n[3] = { 1, q.lp * (t * d / q.hp - t / q.bp), q.lp * t * t / q.hp }, e[3] = { 1, t * d, t * t }; digital (n, b[i]); digital (e, a[i]); }
    { const double t = 31.6e3 * C; b[3][0] = b[3][1] = 1; b[3][2] = 0; a[3][0] = 1 + t * K; a[3][1] = 1 - t * K; a[3][2] = 0; }      // R6 y C51
    for (int i = 0; i < 4; ++i) { const double g = 1 / a[i][0]; double z1 = 0, z2 = 0; for (auto& v : y) { const double in = v, o = b[i][0] * g * in + z1; z1 = b[i][1] * g * in - a[i][1] * g * o + z2; z2 = b[i][2] * g * in - a[i][2] * g * o; v = (float) o; } }
    std::vector<float> o (y.size() / (size_t) over); for (size_t i = 0; i < o.size(); ++i) o[i] = y[i * (size_t) over]; return o;
}
}
