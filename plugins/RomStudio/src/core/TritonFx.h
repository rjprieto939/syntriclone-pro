#pragma once
// Efectos de la TRITON: 5 de insercion, 2 maestros y EQ maestro. Los parametros se leen en vivo de la memoria del sistema
// original (tabla de direcciones y descriptores de cada ranura); los algoritmos son propios.
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <array>

namespace rom90
{
struct FxParam { std::string label; char part = 0; int value = 0; };
struct FxParams
{
    std::vector<FxParam> p; double bpm = 120;
    // part: seccion de los efectos dobles ([E], [F]...); k: aparicion
    const FxParam* find (const char* key, int k = 0, char part = 0) const { for (auto& x : p) if ((part == 0 || x.part == part) && x.label.rfind (key, 0) == 0 && k-- == 0) return &x; return nullptr; }
    float get (const char* key, float def, int k = 0, char part = 0) const { const auto* x = find (key, k, part); if (x == nullptr && part) x = find (key, k); return x ? (float) x->value : def; }
};
class FxUnit
{
public:
    virtual ~FxUnit() = default; virtual void set (const FxParams&) = 0; virtual void run (float* l, float* r, int n) = 0; static std::unique_ptr<FxUnit> make (int type);
};
struct EqBand { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z[2][2] {}; enum Kind { Low, Peak, High, Lp, Hp, Bp }; void set (Kind k, double f, double q, double db); float run (int c, float x) { const double y = b0 * x + z[c][0]; z[c][0] = b1 * x - a1 * y + z[c][1] + 1e-20; z[c][1] = b2 * x - a2 * y; return (float) y; } };
}
