// license:BSD-3-Clause  Direcciones, bucles y formato de las ondas: copyright-holders:Valley Bell (MAME sound/roland_lp y roland_cm32p). El resto, deducido del sistema de la maquina y su manual de servicio.
#include "U110Machine.h"
#include <cmath>
#include <cstring>

namespace rom90
{
U110Machine::U110Machine()
{
    fx.assign (1024, 0.0f); lcd.reset(); clearWaves(); cpu.read = [this] (uint16_t a) { return rd (a); }; cpu.write = [this] (uint16_t a, uint8_t v) { wr (a, v); }; cpu.write16 = [this] (uint16_t a, uint16_t v) { if (a >= 0x1400 && a < 0x1440) chipWrite ((a - 0x1400) >> 1, v, true); else { wr (a, uint8_t (v)); wr (uint16_t (a + 1), uint8_t (v >> 8)); } };
    cpu.analog = [] (int ch) { return ch == 0 ? 0x290 : 0; };    // la pila, a 3,2 V
}
void U110Machine::clearWaves() { wave.assign (kSpace, 0xff); pcm.assign (kSpace, 0); originalWaves = false; }
bool U110Machine::loadSystem (const std::vector<uint8_t>& r) { if (r.size() != 0x10000 || r[0x2080] != 0xfa) return false; os = r; reset(); return true; }
void U110Machine::reset() { if (! ready()) return; lcd.reset(); voices.fill ({}); chorus = tremolo = {}; waiting = 0; line0 = false; lcdAt = 0; effect = 0; route.fill (0); std::fill (fx.begin(), fx.end(), 0.0f); keys = 0x3f; debt = 0; cpu.reset(); }
std::string U110Machine::line (int y) const { std::string s; for (int x = 0; x < 16; ++x) { const uint8_t c = lcd.ddram[size_t ((y ? 0x40 : 0) + x)]; s += c >= 32 && c < 127 ? char (c) : c < 16 ? '*' : ' '; } return s; }

//------------------------------------------------------------------------------ memoria
uint8_t U110Machine::rd (uint16_t a)
{
    if (a >= 0x4000) { if (a >= 0xe000 && ! (cpu.p2 & 0x80)) return patches[a - 0xe000u]; return os[a]; } if (a >= 0x2100) return work[a - 0x2000u]; if (a >= 0x2000 || a < 0x1000) return os[a];
    if (a >= 0x1300 && a < 0x1400) return uint8_t (keys | 0xc0); if (a >= 0x1100 && a < 0x1200) return 0;
    if (a >= 0x1400 && a < 0x1440)
    {
        const int r = (a - 0x1400) >> 1; const bool hi = a & 1;
        if (r == 0) { if (hi) return 0; int v = 0; if (waiting) { while (! (waiting >> v & 1)) ++v; waiting &= ~(1ull << v); } line0 = false; return uint8_t (v); }
        if (r == 1) { const auto& v = voices[size_t (select & 31)]; return hi ? 0 : wave[(((v.start >> 14) + 2) & 0x3ffff) | uint32_t (v.bank & 0x3c00) << 8]; }
        if (r == 2) { const uint16_t v = inside (kind, asked); return uint8_t (hi ? v >> 8 : v); }
    }
    if (trace) trace (false, a, 0); return 0xff;
}
void U110Machine::wr (uint16_t a, uint8_t v)
{
    if (a >= 0xe000 && ! (cpu.p2 & 0x80)) { patches[a - 0xe000u] = v; return; } if (a >= 0x2100 && a < 0x4000) { work[a - 0x2000u] = v; return; }
    if (a >= 0x1100 && a < 0x1200) { const bool d = a & 2; lcd.write (d, v); lcdAt = cpu.clock + uint64_t (! d && v < 4 ? 19000 : 480); return; } if (a == 0x1200) { led = v & 3; return; } if (a >= 0x1f00 && a < 0x1f10) { route[a & 15] = v; return; }
    if (a >= 0x1400 && a < 0x1440 && ! (a & 1)) { chipWrite ((a - 0x1400) >> 1, v, false); return; } if (trace) trace (true, a, v);
}

//------------------------------------------------------------------------------ chip
// el volumen vive en un acumulador de 26 bits que sube y baja en linea recta. Los niveles que escribe el sistema son logaritmicos: cada 16 escalones, 6 dB (exponente y mantisa).
// Paso por muestra: 2 ^ (8 + ritmo / 8). Sale de como calcula el sistema el ritmo de una rampa que tiene que acabar en 10 ms, y de que en coro y tremolo el periodo no cambia con la profundidad
double U110Machine::amp (int l) { return l < 1 ? 0 : std::ldexp (16.0 + (l & 15), 6 + (l >> 4)); }
int U110Machine::Ramp::level() const { const auto a = uint32_t (amount) >> 6; if (a < 16) return 0; int e = 0; while (a >> e > 31) ++e; return std::min (255, e << 4 | int (a >> e & 15)); }
uint16_t U110Machine::inside (int k, int v) const
{
    const Ramp& r = v == 32 ? chorus : v == 33 ? tremolo : voices[size_t (v & 31)].vol; if (k == 0x16) return uint16_t (r.level() << 8 | r.rate);
    if (k == 0x1a) return uint16_t (voices[size_t (v & 31)].addr >> 16); const auto a = uint32_t (r.amount); return k == 0x10 ? uint16_t (a) : uint16_t (a >> 16 & 0x3ff);
}
void U110Machine::ramp (Ramp& r, uint16_t v) { if (v == r.last && cpu.clock - r.when < 600) return; r.last = v; r.when = cpu.clock; r.rate = uint8_t (v); r.target = uint8_t (v >> 8); r.busy = r.rate != 0; }
void U110Machine::run (Ramp& r, double scale, int id)
{
    if (! r.busy) return; const bool down = r.rate & 0x80; const int m = down ? uint8_t (~r.rate) & 127 : r.rate; static const auto table = [] { std::array<double, 128> t {}; for (int i = 0; i < 128; ++i) t[size_t (i)] = std::exp2 (8 + i / 8.0); return t; }(); const double d = table[size_t (m)] * scale, to = amp (r.target);
    if (down) { r.amount -= d; if (r.amount > to) return; } else { r.amount += d; if (r.amount < to) return; } r.amount = to; r.busy = false; waiting |= 1ull << id;
}
void U110Machine::enable (int first, uint16_t mask)
{
    for (int i = 0; i < 16; ++i)
    {
        auto& v = voices[size_t (first + i)]; const bool on = mask >> i & 1; if (on && ! v.on) { v.addr = v.start; v.dir = 1; const uint32_t b = uint32_t (v.bank & 0x3c00) << 8; v.base = pcm[b | (((v.addr >> 14) - 1) & 0x3ffff)]; } if (! on && v.on) { v.vol = {}; waiting &= ~(1ull << (first + i)); } v.on = on;
    }
}
void U110Machine::chipWrite (int r, uint16_t v, bool wide)
{
    if (! wide && (r == 2 || r >= 4 && r <= 14)) v &= 0xff; auto& c = voices[size_t (select & 31)]; const bool lfo = select >= 32;
    switch (r)
    {
        case 0x02: if (! lfo) c.bank = v; break; case 0x04: if (! lfo) c.step = v; break; case 0x06: ramp (select == 32 ? chorus : select == 33 ? tremolo : c.vol, v); break; case 0x08: if (! lfo) c.start = (c.start & 0xffff0000u) | v; break; case 0x0a: if (! lfo) c.start = (c.start & 0xffffu) | uint32_t (v) << 16; break;
        case 0x0c: if (! lfo) c.end = v; break; case 0x0e: if (! lfo) c.loop = v; break; case 0x10: case 0x12: case 0x16: case 0x1a: kind = r; asked = v & 63; break; case 0x11: enable (0, v); break; case 0x15: enable (16, v); break; case 0x1d: effect = uint8_t (v); break; case 0x1f: select = v & 63; break; case 0x00: break; default: if (trace) trace (true, uint16_t (0x1400 + r * 2), v);
    }
}
int16_t U110Machine::decode (int8_t d) { const int a = d < 0 ? -int (d) : d, s = a >> 4, m = a & 15; const int v = s ? (16 + m) << (s - 1) : m; return int16_t (d < 0 ? -v : v); }
uint32_t U110Machine::unscramble (uint32_t a) { static constexpr int b[19] = { 18, 17, 15, 14, 16, 12, 11, 7, 9, 13, 10, 8, 3, 2, 1, 6, 4, 5, 0 }; uint32_t o = 0; for (int i : b) o = o << 1 | (a >> i & 1); return o; }
uint8_t U110Machine::unscrambleData (uint8_t d) { static constexpr int b[8] = { 1, 2, 7, 3, 5, 0, 4, 6 }; int o = 0; for (int i : b) o = o << 1 | (d >> i & 1); return uint8_t (o); }
// las ondas van en diferencias: se suman una vez, y cada voz resta el valor de su punto de partida (asi el bucle no acumula error)
void U110Machine::loadChip (int slot, const std::vector<uint8_t>& d)
{
    if (d.empty()) return; const uint32_t at = uint32_t (slot) << 19; for (uint32_t i = 0; i < 0x80000; ++i) wave[at | unscramble (i)] = unscrambleData (d[i % d.size()]); int16_t sum = 0; for (uint32_t i = 0; i < 0x80000; ++i) { if (! (i & 0x3ffff)) sum = 0; sum = int16_t (sum + decode (int8_t (wave[at | i])) * 4); pcm[at | i] = sum; }
}
//------------------------------------------------------------------------------ una muestra
void U110Machine::tick (float* out)
{
    out[0] = out[1] = 0; if (! ready()) return; debt += kClock / kRate; const auto n = uint64_t (debt); debt -= double (n); const uint64_t to = cpu.clock + n; if (lcdAt && lcdAt <= to) { cpu.run (std::max (lcdAt, cpu.clock)); lcdAt = 0; cpu.hsi0(); } cpu.run (to); cpu.p1in = uint8_t (0xf0 | cards);
    // el reparto: 1 a 8 grupos de voces, cada uno en su hueco del DAC, y cada hueco a cualquiera de las 6 salidas
    const int split = effect >> 5 & 3; const bool on = effect & 16, whole = effect & 4; float slot[8] = {}, wet = 0; static constexpr int fill[4] = { 7, 3, 1, 0 };
    for (int i = 0; i < 32; ++i)
    {
        auto& v = voices[size_t (i)]; if (! v.on) continue; run (v.vol, 1.0, i); v.gain += (v.vol.gain() - v.gain) * 0.25f; if (v.dir == 0) continue; const uint32_t b = uint32_t (v.bank & 0x3c00) << 8, a = v.addr >> 14; const float f = float (v.addr & 0x3fff) / 16384.0f, x0 = float (int16_t (pcm[b | (a & 0x3ffff)] - v.base)), x1 = float (int16_t (pcm[b | ((a + 1) & 0x3ffff)] - v.base)), x = (x0 + (x1 - x0) * f) * v.gain;
        if (on && (split == 0 || (whole ? i >= 24 : i >= 16))) wet += x; else slot[((i >> 2 | fill[split]) + 2) & 7] += x;
        if (v.dir > 0) { v.addr += v.step; if ((v.addr >> 16) >= v.end) { if (v.bank & 0x8000) { v.addr = (uint32_t (v.end) << 17) - v.addr; v.dir = -1; } else v.addr -= uint32_t (v.end - v.loop) << 16; } } else { v.addr -= v.step; if ((v.addr >> 16) < v.loop) { v.addr = (uint32_t (v.loop) << 17) - v.addr; v.dir = 1; } }
    }
    if (on)
    {
        // coro: la rampa mueve el retardo de la RAM de efectos arriba y abajo; el otro canal lo recibe en contra. Tremolo: reparte entre los dos canales
        fx[fxAt] = wet; float l = wet, r = wet; if (effect & 8) { run (chorus, 1.0 / 64, 32); const double c = 136; const double d = std::clamp (chorus.gain() * 1024.0, 2.0, 2 * c - 2); auto tap = [&] (double t) { const size_t i = size_t (t); const float f = float (t - double (i)); return fx[(fxAt - i) & 1023] * (1 - f) + fx[(fxAt - i - 1) & 1023] * f; }; l = 0.7f * (wet + tap (d)); r = 0.7f * (wet + tap (2 * c - d)); }
        if (effect & 2) { run (tremolo, 1.0 / 64, 33); const float a = tremolo.gain(); l *= a; r *= 1 - a; } fxAt = (fxAt + 1) & 1023; slot[0] += l; slot[1] += r;
    }
    if (waiting && ! line0) { line0 = true; cpu.extint(); }
    // salidas 1, 3 y 5 a la izquierda y 2, 4 y 6 a la derecha: como la mezcla de la maquina. Lo que sale por todas va al centro
    float o[2] = {}; for (int s = 0; s < 8; ++s) for (int k = 0; k < 6; ++k) if (route[size_t (s)] >> k & 1) o[k & 1] += slot[s]; const float g = volume.load() / 32768.0f; for (int c = 0; c < 2; ++c) { hp[c] += (o[c] - hp[c]) * 0.0008f; out[c] = std::clamp ((o[c] - hp[c]) * g, -1.0f, 1.0f); }
}
}
