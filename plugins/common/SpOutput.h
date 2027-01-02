// Las salidas de la SP-1200, por el esquema de su manual de servicio (hojas 16 y 17), para la MPC HYBRID y la XS-12 Turbo (de la SP-12 no hay esquema: es su hermana).
#pragma once
#include <algorithm>
#include <cmath>
namespace xstudio
{
// Los filtros de los canales 3 a 6: cinco polos (hoja 17), cada canal con sus resistencias. El convertidor sostiene la
// muestra, asi que entre paso y paso la entrada es constante y la solucion del circuito es exacta, no una aproximacion.
struct SpFixed { float a[4][5][5], b[4][5]; explicit SpFixed (double rate)
{
    constexpr double R[4][3] = { { 7.5e3, 3.6e3, 6.2e3 }, { 6.2e3, 3.0e3, 5.1e3 }, { 5.1e3, 2.4e3, 4.3e3 }, { 4.3e3, 2.2e3, 3.9e3 } }, C1 = 4700e-12, Cf = 0.01e-6, C2 = 1000e-12; const double T = 1 / rate;
    for (int k = 0; k < 4; ++k)
    {
        const double r1 = R[k][0], r2 = R[k][1], r3 = R[k][2]; double m[6][6] {};      // estados: C1, C del realimentado (nudo menos salida), C2, y los dos de la segunda etapa; la sexta fila es la entrada
        // nudo 1 = s0; nudo 2 = s1 + s2; salida de la primera etapa = s2; nudo 3 = s3 + s4; salida = s4
        m[0][0] = -(1 / r1 + 1 / r2) / C1; m[0][1] = m[0][2] = 1 / (r2 * C1); m[0][5] = 1 / (r1 * C1); m[1][0] = 1 / (r2 * Cf); m[1][1] = -(1 / r2 + 1 / r3) / Cf; m[1][2] = -1 / (r2 * Cf); m[2][1] = 1 / (r3 * C2); m[3][2] = 1 / (r3 * Cf); m[3][3] = -2 / (r3 * Cf); m[3][4] = -1 / (r3 * Cf); m[4][3] = 1 / (r3 * C2);
        double e[6][6] {}, p[6][6] {}; for (int i = 0; i < 6; ++i) e[i][i] = p[i][i] = 1;
        for (int n = 1; n < 40; ++n) { double q[6][6] {}; for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) for (int h = 0; h < 6; ++h) q[i][j] += p[i][h] * m[h][j] * T / n; for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) { p[i][j] = q[i][j]; e[i][j] += q[i][j]; } }
        for (int i = 0; i < 5; ++i) { b[k][i] = (float) e[i][5]; for (int j = 0; j < 5; ++j) a[k][i][j] = (float) e[i][j]; }
    }
} };
// un canal de la placa: 0 y 1 con el SSM2044, 2 a 5 con su filtro fijo, 6 y 7 directos. La entrada es la escalera del convertidor, a una frecuencia alta (la de la maquina por 4)
class SpChannel
{
public:
    void reset() { *this = SpChannel(); }
    // low: la linea de disparo esta baja (el sistema la baja unos 9 ms en cada golpe): descarga C111 y el filtro se abre; al soltarla se carga por R135 y se cierra
    float run (int channel, float x, bool low, const SpFixed& f, float rate)
    {
        if (channel >= 6) return x; if (channel >= 2) { float n[5]; const auto& a = f.a[channel - 2]; const auto& b = f.b[channel - 2]; for (int i = 0; i < 5; ++i) n[i] = a[i][0] * s[0] + a[i][1] * s[1] + a[i][2] * s[2] + a[i][3] * s[3] + a[i][4] * s[4] + b[i] * x; std::copy (n, n + 5, s); return s[4]; }
        constexpr float rest = 5.086f, down = 0.85f, oct = 1 / (15e3f * 2.66096e-3f * 0.019f); env += low ? (down - env) / (0.001f * rate) : (rest - env) / (0.10172f * rate);
        if ((age++ & 15) == 0) { const float h = 633 * std::exp2 ((rest - env) * oct); const auto pole = [rate] (float q) { const float w = std::tan (3.14159265f * std::min (q, 46000.0f) / (2 * rate)); return w / (1 + w); }; p[0] = pole (h); p[1] = pole (h * 12.195f); }
        const float drive = std::tanh (x * 0.29f) / 0.29f; float y = 0; for (int n = 0; n < 2; ++n) { float in = drive; for (int j = 0; j < 4; ++j) { const float d = (in - s[j]) * p[j == 3]; in = s[j] + d; s[j] = in + d; } y = in; } return y;
    }
private:
    float s[5] {}, p[2] {}, env = 5.086f; unsigned age = 0;
};
}
