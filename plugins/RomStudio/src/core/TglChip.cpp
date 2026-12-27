#include "TritonMachine.h"
#include <cmath>
namespace rom90
{
std::vector<int16_t> unpackPcm (const std::vector<uint8_t>& rom)
{
    if (rom.size() < 0x1000000) return {}; std::vector<int16_t> out (0xc20000, 0); static constexpr uint32_t base[4] = { 0, 0x800000, 0xa00000, 0xc00000 };
    for (int z = 0; z < 4; ++z)
    {
        // cada zona usa 3 de cada 4 palabras de 32 bits de las que dejo libres la anterior
        const uint32_t words = 0x400000u >> (2 * z), groups = words / 4; auto word = [&] (uint32_t i) { for (int k = 0; k < z; ++k) i = i * 4 + 3; return &rom[(size_t) i * 4]; };
        for (uint32_t g = 0; g < groups; ++g) { uint8_t b[12]; for (uint32_t w = 0; w < 3; ++w) std::memcpy (b + w * 4, word (g * 4 + w), 4); int16_t* o = &out[base[z] + g * 8]; auto p = [&] (int i, int v) { o[i] = (int16_t) (v << 4); };
            p (0, (b[0] & 15) << 8 | b[1]); p (1, b[3] << 4 | b[0] >> 4); p (2, b[2] << 4 | (b[5] & 15)); p (3, b[4] << 4 | b[5] >> 4); p (4, (b[6] & 15) << 8 | b[7]); p (5, (b[6] >> 4) << 8 | b[9]); p (6, (b[11] & 15) << 8 | b[8]); p (7, b[10] << 4 | b[11] >> 4); }
    }
    return out;
}
void TglChip::write (std::array<uint16_t, 0x100>& r, int i, uint32_t reg, uint16_t x)
{
    auto& o = v[(size_t) i]; auto ramp = [&] (Ramp& p, uint16_t to, uint16_t slope) { p.to = (float) (to & 0x7fff) / 32768.0f; if (slope == 0x7fff) { p.now = p.to; p.step = 0; } else p.step = std::abs ((int) (int16_t) slope) / 65536.0f; };
    const auto at = [&] (uint32_t a) { return r[a >> 1]; };
    switch (reg) {
        case 0x84: o.twelve = (x & 0x8000) != 0; break; case 0x86: o.twelve = (at (0x84) & 0x8000) != 0; ramp (o.f, at (0x84), x); break; case 0x8e: ramp (o.h, at (0x8c), x); break; case 0x96: ramp (o.k, at (0x94), x); break; case 0x9e: ramp (o.g, at (0x9c), x); break; case 0xa6: ramp (o.amp, at (0xa4), x); break;
        case 0x100: ramp (o.pan, at (0x102), x == 0x7fff ? x : (uint16_t) std::max (1, std::abs ((int) (int16_t) x))); break; case 0x102: o.pan.to = (x & 0x7fff) / 32768.0f; break; case 0x104: ramp (o.s1, at (0x106), x); break; case 0x108: ramp (o.s2, at (0x10a), x); break; case 0x118: o.bus = x & 15; break; default: break; }
}
void TglChip::start (int i, const std::array<uint16_t, 0x100>& r) { auto& o = v[(size_t) i]; o.pos = (double) ((uint32_t) (r[3] & 0xff) << 16 | r[2]); std::fill (std::begin (o.z), std::end (o.z), 0.0f); o.hz[0] = o.hz[1] = 0; o.last = 0; o.on = true; }
void TglChip::render (float* mix, int n, std::array<std::array<uint16_t, 0x100>, 64>& regs, const std::array<std::vector<int16_t>, 8>& wave, uint64_t& active)
{
    static constexpr int kCh = (kBuses + 2) * 2;
    for (size_t i = 0; i < 64; ++i)
    {
        auto& o = v[i]; if (! o.on) continue; if (! (active >> i & 1)) { o.on = false; continue; } const auto& r = regs[i]; const auto& w = wave[r[5] & 7]; const double inc = (double) ((uint32_t) r[11] << 16 | r[10]) / 8192.0;
        const double c = (double) ((uint32_t) (r[7] & 0xff) << 16 | r[6]), e = (double) ((uint32_t) (r[1] & 0xff) << 16 | r[0]); const bool rev = (r[4] & 0x80) != 0 && (r[4] & 0x20) != 0, loop = e > c + 1.0; const size_t size = w.size(); float* m = mix + (o.bus == 9 ? 15 : o.bus) * 2; const float ind[4] = { (r[0x87] & 127) / 127.0f, (r[0x88] & 127) / 127.0f, (r[0x89] & 127) / 127.0f, (r[0x8a] & 127) / 127.0f }; const bool solo = ind[0] + ind[1] + ind[2] + ind[3] > 0; float* s = mix + kBuses * 2; bool ended = false;
        for (int k = 0; k < n; ++k, m += kCh, s += kCh)
        {
            if (k % 2 == 0) { o.f.tick(); o.h.tick(); o.k.tick(); o.g.tick(); o.amp.tick(); o.pan.tick(); o.s1.tick(); o.s2.tick(); }
            float x = 0; const auto q = (size_t) o.pos; if (q >= 1 && q + 2 < size) { const float t = (float) (o.pos - (double) q), a = w[q - 1], b = w[q], cc = w[q + 1], d = w[q + 2]; x = (b + 0.5f * t * (cc - a + t * (2 * a - 5 * b + 4 * cc - d + t * (3 * (b - cc) + d - a)))) / 32768.0f; }
            o.pos += rev ? -inc : inc; if (! rev && o.pos >= e) { if (loop) while (o.pos >= e) o.pos -= e - c; else { o.pos = e; ended = true; } } if (rev && o.pos <= c) { o.pos = c; ended = true; }
            x *= o.g.now; const float a = o.f.now, b = 1 - a; float y;
            if (o.twelve) { o.z[0] += b * (x - o.z[0]); o.z[1] += b * (o.z[0] - o.z[1]); y = o.z[1]; const float ha = 1 - o.h.now; if (ha > 0)      // tambien es un polo: cerca de 1, graves
                { o.hz[0] += ha * (y - o.hz[0]); y -= o.hz[0]; o.hz[1] += ha * (y - o.hz[1]); y -= o.hz[1]; } }
            else { float u = x - 4.0f * o.k.now * o.last; u = std::clamp (u, -2.0f, 2.0f); for (float& z : o.z) { z += b * (u - z); u = z; } o.last = u; y = u; }
            y *= o.amp.now; const float R = y * o.pan.now * 2.0f, L = y * (1.0f - o.pan.now) * 2.0f; m[0] += L; m[1] += R; if (solo) for (int j = 0; j < 4; ++j) mix[(size_t) (k * kCh + 20 + j)] += y * ind[j]; s[0] += L * o.s1.now; s[1] += R * o.s1.now; s[2] += L * o.s2.now; s[3] += R * o.s2.now;
        }
        if (ended || (o.amp.now <= 0 && o.amp.to <= 0)) { o.on = false; active &= ~(1ull << i); }
    }
}
}
