// Cambio de frecuencia con paso bajo de fase lineal, para lo que entra en una maquina (el convertidor delta-sigma de la ASR-10 hace lo mismo).
// Una interpolacion recta apaga los agudos y dobla hacia abajo todo lo que pasa de la mitad de la frecuencia de la maquina.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
namespace xstudio
{
class Band
{
public:
    void set (double from, double to)
    {
        const double c = std::min (1.0, to / from) * 0.95; if (std::abs (c - cut) < 1e-9) return; cut = c; half = (int) std::ceil (20 / cut); t.assign ((size_t) (half * 2 * (kSteps + 1)), 0.0f); constexpr double pi = 3.14159265358979323846;
        for (int p = 0; p <= kSteps; ++p) { double sum = 0; auto* q = &t[(size_t) (p * half * 2)]; for (int i = 0; i < half * 2; ++i) { const double d = i - half + 1 - (double) p / kSteps, w = 0.42 + 0.5 * std::cos (pi * std::clamp (d / half, -1.0, 1.0)) + 0.08 * std::cos (2 * pi * std::clamp (d / half, -1.0, 1.0)), v = (std::abs (d) < 1e-9 ? cut : std::sin (pi * d * cut) / (pi * d)) * w; q[i] = (float) v; sum += v; } for (int i = 0; i < half * 2; ++i) q[i] /= (float) sum; }
    }
    int reach() const { return half; }
    float at (const float* x, size_t n, double pos) const
    {
        const auto i0 = (long long) std::floor (pos); const double f = (pos - (double) i0) * kSteps; const int p = (int) f; const float m = (float) (f - p); const auto* a = &t[(size_t) (p * half * 2)]; const auto* b = p < kSteps ? a + half * 2 : a; float s = 0;
        for (int i = 0; i < half * 2; ++i) { const auto q = i0 + i - half + 1; if (q >= 0 && q < (long long) n) s += x[q] * (a[i] + (b[i] - a[i]) * m); } return s;
    }
    static std::vector<float> all (const std::vector<float>& x, double from, double to)
    {
        if (x.empty() || std::abs (from - to) < 0.01) return x; Band b; b.set (from, to); std::vector<float> o ((size_t) ((double) x.size() * to / from)); for (size_t i = 0; i < o.size(); ++i) o[i] = b.at (x.data(), x.size(), (double) i * from / to); return o;
    }
private:
    static constexpr int kSteps = 128; double cut = 0; int half = 0; std::vector<float> t;
};
}
