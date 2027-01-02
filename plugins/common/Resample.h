// De la frecuencia de la maquina a la del ordenador, con filtro (seno cardinal con ventana): sin silbidos ni agudos apagados.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace xstudio
{
template <int Channels> class Resample
{
public:
    void prepare (double in, double out, double edge = 0.94, int taps = 16)
    {
        ratio = in / out; const double cut = std::min (1.0, out / in) * edge; half = int (std::ceil (taps / cut)); table.assign (size_t ((half * 2) * (kPhases + 1)), 0.0f);
        for (int p = 0; p <= kPhases; ++p)
        {
            double sum = 0; for (int i = 0; i < half * 2; ++i) { const double d = i - half + 1 - double (p) / kPhases, w = 0.5 + 0.5 * std::cos (kPi * std::clamp (d / half, -1.0, 1.0)), v = (std::abs (d) < 1e-9 ? cut : std::sin (kPi * d * cut) / (kPi * d)) * w; table[size_t (p * half * 2 + i)] = float (v); sum += v; }
            for (int i = 0; i < half * 2; ++i) table[size_t (p * half * 2 + i)] /= float (sum);
        }
        size = 1; while (size < half * 4) size *= 2; ring.assign (size_t (size * Channels), 0.0f); head = 0; pos = 0;
    }
    void reset() { std::fill (ring.begin(), ring.end(), 0.0f); head = 0; pos = 0; }
    // gen (float* c) produce la siguiente muestra de la maquina
    template <typename Gen> void next (float* out, Gen&& gen)
    {
        for (pos += ratio; pos >= 1; pos -= 1) { gen (&ring[size_t (head * Channels)]); head = (head + 1) & (size - 1); }
        const double q = pos * kPhases; const int p = int (q); const float f = float (q - p); const float* t = &table[size_t (p * half * 2)]; const float* u = t + half * 2;
        for (int c = 0; c < Channels; ++c) out[c] = 0;
        for (int i = 0; i < half * 2; ++i) { const float k = t[i] + (u[i] - t[i]) * f; const float* r = &ring[size_t (((head - half * 2 + i) & (size - 1)) * Channels)]; for (int c = 0; c < Channels; ++c) out[c] += r[c] * k; }
    }
private:
    static constexpr int kPhases = 128; static constexpr double kPi = 3.14159265358979323846;
    double ratio = 1, pos = 0; int half = 16, size = 64, head = 0; std::vector<float> table, ring;
};
}
