#include "E3Audio.h"
#include <algorithm>
#include <cmath>
namespace e3
{
static constexpr float kRate = 48000;
// tamano actual: bits 0-21 cuenta, 22 ida y vuelta, 23 siempre, 24 bucle. direccion: palabras, bit 23 = hacia atras
static float fetch (uint32_t* r, const std::vector<uint8_t>& ram)
{
    const uint32_t at = r[2] & 0x3fffff; const float v = (float) (int16_t) (ram[at * 2] | ram[at * 2 + 1] << 8) / 32768;
    if ((r[0] & 0x3fffff) != 0) { r[0] = (r[0] & ~0x3fffffu) | ((r[0] - 1) & 0x3fffff); r[2] = (r[2] & ~0x3fffffu) | ((r[2] + ((r[2] & 0x800000) ? ~0u : 1u)) & 0x3fffff); }
    else if ((r[0] & 0x1000000) != 0) { const bool turn = (r[0] & 0x400000) != 0; r[0] = r[1] | 0x1000000; if (turn) { r[2] = ((r[2] & ~0x3fffffu) ^ 0x800000) | (r[2] & 0x3fffff); } else r[2] = r[3]; }
    else return 0; return v;
}
void Audio::render (std::array<uint32_t, 64>& rf, const std::array<uint16_t, 16>& pitch, const std::array<uint16_t, 80>& cv, const std::vector<uint8_t>& ram, float* out, int n)
{
    std::fill (out, out + n * kOut, 0.0f);
    for (int c = 0; c < 16; ++c)
    {
        auto& k = ch[(size_t) c]; uint32_t* r = &rf[(size_t) c * 4]; const int d = 15 - c; const auto v = [&] (int g) { return (float) (cv[(size_t) (g * 16 + d)] & 0x3ffc) / 16380.0f; };
        const float vca = v (3), pan = v (4), cut = v (1), qv = v (2), ex = v (0); const int div = pitch[(size_t) c] & 0xfff; const bool run = div >= 0x80;
        if (vca <= 0 && k.vca < 1e-5f) { k.vca = 0; if (run) { k.phase += clock / div / kRate * n; while (k.phase >= 1) { k.phase -= 1; fetch (r, ram); } } k = { k.phase }; k.pan = pan; continue; }
        const double inc = run ? clock / div / kRate : 0; const float hz = std::min (21000.0f, 2494.0f * std::pow (2.0f, (cut * 16380 - 9348) / 1440 + cutShift)), t = std::tan (3.14159265f * hz / kRate), g = t / (1 + t), res = std::clamp (1 - qv / 0.8997f + resShift, 0.0f, 1.0f) * 3.7f, comp = 1 + res * 0.5f; const bool open = hz > 20000 && res < 0.05f;
        const float eh = std::min (20000.0f, 26000.0f * std::pow (2.0f, (ex * 16380 - 14740) / 1536)), et = std::tan (3.14159265f * eh / kRate), eg = et / (1 + et); const bool eOpen = eh > 19000;
        const float dv = (vca - k.vca) / (float) n, dp = (pan - k.pan) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            k.phase += inc; while (k.phase >= 1) { k.phase -= 1; k.h[0] = k.h[1]; k.h[1] = k.h[2]; k.h[2] = k.h[3]; k.h[3] = fetch (r, ram); }
            const float f = (float) k.phase, c1 = 0.5f * (k.h[2] - k.h[0]), c2 = k.h[0] - 2.5f * k.h[1] + 2 * k.h[2] - 0.5f * k.h[3], c3 = 0.5f * (k.h[3] - k.h[0]) + 1.5f * (k.h[1] - k.h[2]); float x = ((c3 * f + c2) * f + c1) * f + k.h[1];
            if (! eOpen) for (auto& w : k.x3) { const float e = (x - w) * eg; x = e + w; w = x + e; }
            if (! open) { float* w = k.z[0]; const float G = g * g * g * g, S = (1 - g) * (((w[0] * g + w[1]) * g + w[2]) * g + w[3]), u0 = (x * comp - res * S) / (1 + res * G), u = u0 / (1 + 0.12f * std::abs (u0)); x = u; for (int j = 0; j < 4; ++j) { const float e = (x - w[j]) * g; x = e + w[j]; w[j] = x + e; } }
            k.vca += dv; k.pan += dp; const float a = x * k.vca, gl = std::sqrt (std::max (0.0f, 1 - k.pan)), gr = std::sqrt (std::max (0.0f, k.pan)); float* o = out + i * kOut; o[0] += a * gl * volume; o[1] += a * gr * volume; o[2 + c] = a; o[18 + (c >> 2) * 2] += a * gl; o[19 + (c >> 2) * 2] += a * gr;
        }
        k.vca = vca; k.pan = pan;
    }
}
}
