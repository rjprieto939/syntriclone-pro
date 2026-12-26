// Un resolvedor de circuitos pequeno: resistencias, condensadores y operacionales ideales. De la lista de componentes del esquema
// saca la funcion de transferencia exacta y la pasa a un filtro digital (transformacion bilineal).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace desk
{
struct Filter      // hasta orden 4, en doble precision
{
    static constexpr int kOrder = 4; std::array<double, kOrder + 1> b { 1, 0, 0, 0, 0 }, a { 1, 0, 0, 0, 0 }; std::array<double, kOrder> z {};
    double run (double x) { const double y = b[0] * x + z[0]; z[0] = b[1] * x - a[1] * y + z[1]; z[1] = b[2] * x - a[2] * y + z[2]; z[2] = b[3] * x - a[3] * y + z[3]; z[3] = b[4] * x - a[4] * y; return y; }
    void take (const Filter& o) { b = o.b; a = o.a; } double gain (double f, double sr) const { std::complex<double> n = 0, d = 0; for (int i = 0; i <= kOrder; ++i) { const auto e = std::polar (1.0, -6.283185307179586 * f / sr * i); n += b[(size_t) i] * e; d += a[(size_t) i] * e; } return std::abs (n / d); }
};
class Netlist
{
public:
    static constexpr int gnd = -1, in = -2;                 // los demas nudos se numeran desde 0
    void r (int p, int q, double ohms) { parts.push_back ({ p, q, 1 / std::max (ohms, 0.5), false }); } void c (int p, int q, double farads) { parts.push_back ({ p, q, farads, true }); ++caps; } void opamp (int plus, int minus, int out) { amps.push_back ({ plus, minus, out }); }
    void pot (int p, int wiper, int q, double ohms, double turn) { r (p, wiper, ohms * turn); r (wiper, q, ohms * (1 - turn)); }
    Filter solve (int out, double sr) const
    {
        using Z = std::complex<double>; int n = 0; for (auto& p : parts) n = std::max ({ n, p.p + 1, p.q + 1 }); for (auto& o : amps) n = std::max ({ n, o.plus + 1, o.minus + 1, o.out + 1 }); const int m = caps, k = m + 1; const double w0 = 6283; std::vector<Z> num ((size_t) k), den ((size_t) k); const auto N = (size_t) n;
        for (int i = 0; i < k; ++i)
        {
            const Z s = std::polar (w0, 6.283185307179586 * i / k); std::vector<Z> A (N * N), v (N); auto at = [&] (int row, int col) -> Z& { return A[(size_t) row * N + (size_t) col]; };
            for (auto& p : parts) { const Z y = p.cap ? s * p.v : Z (p.v); for (auto [x, o] : { std::pair (p.p, p.q), std::pair (p.q, p.p) }) if (x >= 0) { at (x, x) += y; if (o >= 0) at (x, o) -= y; else if (o == in) v[(size_t) x] += y; } }
            for (auto& o : amps) { for (int j = 0; j < n; ++j) at (o.out, j) = 0; v[(size_t) o.out] = 0; if (o.plus >= 0) at (o.out, o.plus) += 1; if (o.minus >= 0) at (o.out, o.minus) -= 1; if (o.plus == in) v[(size_t) o.out] -= 1; }      // entradas iguales
            auto B = A; for (int j = 0; j < n; ++j) B[(size_t) j * N + (size_t) out] = v[(size_t) j]; den[(size_t) i] = det (A, n); num[(size_t) i] = det (B, n);
        }
        // los coeficientes en s salen de la transformada de esos valores en circulo
        std::array<double, 5> ns {}, ds {}; for (int j = 0; j < k; ++j) { Z x = 0, y = 0; for (int i = 0; i < k; ++i) { const Z e = std::polar (1.0, -6.283185307179586 * i * j / k); x += num[(size_t) i] * e; y += den[(size_t) i] * e; } ns[(size_t) j] = x.real() / k; ds[(size_t) j] = y.real() / k; }      // ya normalizados a w0
        const double g = 2 * sr / w0; Filter f; f.b.fill (0); f.a.fill (0); for (int j = 0; j < k; ++j) { std::array<double, 5> p { 1, 0, 0, 0, 0 }; int d = 0; auto mul = [&] (double q) { for (int i = d + 1; i > 0; --i) p[(size_t) i] += q * p[(size_t) i - 1]; ++d; }; for (int i = 0; i < j; ++i) mul (-1); for (int i = j; i < m; ++i) mul (1); const double e = std::pow (g, j); for (size_t i = 0; i < 5; ++i) { f.b[i] += ns[(size_t) j] * e * p[i]; f.a[i] += ds[(size_t) j] * e * p[i]; } }
        const double q = 1 / f.a[0]; for (auto& x : f.b) x *= q; for (auto& x : f.a) x *= q; return f;
    }
private:
    struct Part { int p, q; double v; bool cap; }; struct Amp { int plus, minus, out; }; std::vector<Part> parts; std::vector<Amp> amps; int caps = 0;
    static std::complex<double> det (std::vector<std::complex<double>> a, int n)
    {
        std::complex<double> d = 1; const auto N = (size_t) n; for (size_t i = 0; i < N; ++i) { size_t p = i; for (size_t j = i + 1; j < N; ++j) if (std::abs (a[j * N + i]) > std::abs (a[p * N + i])) p = j; if (std::abs (a[p * N + i]) == 0) return 0; if (p != i) { for (size_t j = 0; j < N; ++j) std::swap (a[p * N + j], a[i * N + j]); d = -d; } d *= a[i * N + i]; for (size_t j = i + 1; j < N; ++j) { const auto f = a[j * N + i] / a[i * N + i]; for (size_t q = i; q < N; ++q) a[j * N + q] -= f * a[i * N + q]; } } return d;
    }
};
}
