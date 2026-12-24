#include "ProteusMachine.h"
#include "ProteusKernels.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace rom90
{
ProteusMachine::ProteusMachine()
{
    cpu.read8 = [this] (uint32_t a) { return r8 (a); }; cpu.read16 = [this] (uint32_t a) { return r16 (a); }; cpu.write8 = [this] (uint32_t a, uint8_t v) { w8 (a, v); }; cpu.write16 = [this] (uint32_t a, uint16_t v) { w16 (a, v); };
    cpu.acknowledge = [this] (int) { const int i = top (waiting & mask); if (i < 0) return 0x18; waiting &= uint8_t (~(1 << i)); serving |= uint8_t (1 << i); irqs(); return 0x41 + i; };
}
bool ProteusMachine::loadSystem (const std::vector<uint8_t>& h, const std::vector<uint8_t>& l)
{
    if (h.size() != 0x10000 || l.size() != 0x10000) return false; os.resize (0x20000); for (size_t i = 0; i < 0x10000; ++i) { os[i * 2] = h[i]; os[i * 2 + 1] = l[i]; } if (waves.empty()) waves.assign (1 << 21, 0); reset(); return true;
}
bool ProteusMachine::loadWaves (const std::array<std::vector<uint8_t>, 8>& c)
{
    for (auto& x : c) if (x.size() != 0x80000) return false; waves.resize (1 << 21); for (size_t i = 0; i < 0x80000; ++i) for (size_t k = 0; k < 4; ++k) waves[i * 4 + k] = int16_t (c[k * 2][i] << 8 | c[k * 2 + 1][i]); originalWaves = true; return true;
}
void ProteusMachine::reset() { config = control = 0; mask = waiting = serving = 0; regs.fill (0); voices = {}; lcd.reset(); rx.clear(); rxWait = txWait = volWait = 0; ms = eng = debt = 0; if (ready()) cpu.reset(); }
// como en el MC68901: al atender una pasa a "en servicio" y solo la interrumpe otra de mas prioridad (bit mas alto)
void ProteusMachine::irqs() { cpu.irq (top (waiting & mask) > top (serving) ? 1 : 0); }
//--- 600080/83 pantalla; 600100-600117 entrada y salida: 100 y 102 control (LED MIDI = bit 3), 104 divisor, 107 y 116 MIDI, 109 mide el volumen, 10d mascara de interrupciones, 10f las borra, 110 volumen, 112 botones y dial
uint8_t ProteusMachine::r8 (uint32_t a)
{
    if (a < 0x20000) return os[a]; if (a >= 0xffc000) return ram[a - 0xffc000]; if (a >= 0x800000 && a < 0x800400) { const uint16_t v = sndRead ((a & 0x3ff) >> 1); return a & 1 ? uint8_t (v) : uint8_t (v >> 8); }
    switch (a) { case 0x600081: return lcd.read (0); case 0x600083: return lcd.read (1); case 0x60010d: return mask; case 0x60010f: return serving; case 0x600112: return uint8_t (0xf9 | (phase & 3) << 1); case 0x600113: return uint8_t (0xf0 | keys); case 0x600116: return rxByte; case 0x600110: case 0x600111: { const uint16_t v = r16 (0x600110); return a & 1 ? uint8_t (v) : uint8_t (v >> 8); } default: break; }
    if (trace) trace (false, a, 0); return 0xff;
}
uint16_t ProteusMachine::r16 (uint32_t a)
{
    if (a < 0x20000) return uint16_t (os[a] << 8 | os[a + 1]); if (a >= 0xffc000) return uint16_t (ram[a - 0xffc000] << 8 | ram[a - 0xffbfff]); if (a >= 0x800000 && a < 0x800400) return sndRead ((a & 0x3ff) >> 1);
    if (a == 0x600110) return uint16_t (0x160 + std::clamp (volume.load(), 0.0f, 1.0f) * (0x1fff - 0x160)); return uint16_t (r8 (a) << 8 | r8 (a + 1));
}
void ProteusMachine::w8 (uint32_t a, uint8_t v)
{
    if (a >= 0xffc000) { ram[a - 0xffc000] = v; return; }
    switch (a)
    {
        case 0x600081: lcd.write (0, v); return; case 0x600083: lcd.write (1, v); return; case 0x600107: sent.push_back (v); txWait = 13; return; case 0x600109: volWait = 40; return;
        case 0x60010d: mask = v; irqs(); return; case 0x60010f: serving &= v; irqs(); return; default: break;
    }
    if (a >= 0x600009 && a <= 0x600047 && (a & 1)) { voices[(a - 0x600009) >> 1].pan = v; return; }
    if (trace) trace (true, a, v);
}
void ProteusMachine::w16 (uint32_t a, uint16_t v)
{
    if (a >= 0xffc000) { ram[a - 0xffc000] = uint8_t (v >> 8); ram[a - 0xffbfff] = uint8_t (v); return; } if (a >= 0x800000 && a < 0x800400) { sndWrite ((a & 0x3ff) >> 1, v); return; }
    if (a == 0x600100) { config = v; return; } if (a == 0x600102) { control = v; return; } if (a == 0x600104) { period = v; return; } if (trace) trace (true, a | 0x1000000, v);
}
void ProteusMachine::factoryMemory()
{
    // MASTER y EDIT al encender abren el diagnostico; el dial llega al 13 y ENTER lo confirma dos veces. A toda velocidad, sin que se oiga
    float o[2]; auto run = [&] (double s) { for (long i = 0; i < long (s * kRate); ++i) tick (o); }; ram.fill (0); const float v = volume.exchange (1.0f); key (Master, true); key (Edit, true); reset(); run (1.5); key (Master, false); key (Edit, false); run (0.3);
    for (int i = 0; i < 16 && line (1).rfind ("13", 0) != 0; ++i) { turn (1); run (0.15); } for (int i = 0; i < 2; ++i) { key (Enter, true); run (0.08); key (Enter, false); run (0.3); } run (2.5); volume = v; reset();
}
int ProteusMachine::preset() const { const auto a = line (0), b = line (1); if (a[0] != 'C' || a.find ("Vol") == std::string::npos) return -1; int n = 0; for (size_t i = 0; i < 3; ++i) { if (b[i] < '0' || b[i] > '9') return -1; n = n * 10 + b[i] - '0'; } return n; }
void ProteusMachine::seek()
{
    if (--wait > 0) return; const int now = preset(); if (now == target || ++tries > 400) { target = -1; key (Edit, false); return; }
    if (now < 0) { const bool down = ! (keys >> Edit & 1); key (Edit, ! down); wait = int (kRate * (down ? 0.25 : 0.06)); return; }      // en otra pantalla: EDIT vuelve a la de tocar
    const int d = target - now, far = std::abs (d); turn (d > 0 ? (far > 40 ? 3 : 1) : (far > 40 ? -3 : -1)); wait = int (kRate * (far > 40 ? 0.04 : 0.07));
}
//--- chip de sonido
static uint32_t gainOf (uint16_t l) { const uint32_t e = l >> 9 & 7, m = l & 0x1ff; return e ? (0x200 | m) << (e - 1) : m; }
void ProteusMachine::step (Voice& v)
{
    const bool back = v.pitch >> 17 & 1; const int32_t whole = int32_t (v.pitch << 14) >> 26; const uint32_t p = uint32_t (v.frac & 0xfff) + (v.pitch & 0xfff); v.frac = p & 0xfff; v.addr = (v.addr + uint32_t (whole) + (p >> 12)) & 0xffffff;
    if (back ? v.addr < v.loopEnd && v.loopEnd < v.loopStart : v.addr > v.loopEnd && v.loopEnd >= v.loopStart) v.addr = (v.addr - (v.loopEnd - v.loopStart)) & 0xffffff;
}
int32_t ProteusMachine::sample (const Voice& v) const
{
    const auto* k = KERNELS[v.pitch >> 21 & 7]; const int32_t f = v.frac & 0xfff; int64_t acc = 0;
    for (int j = 0; j < 8; ++j) { const int32_t u = j <= 3 ? ((3 - j) << 12) + f : ((j - 3) << 12) - f, a = u >> 7, w = u & 127, k1 = a < 128 ? k[a + 1] : 0; acc += int64_t (waves[(v.addr + 1 + uint32_t (j)) & 0x1fffff]) * (k[a] + (((k1 - k[a]) * w) >> 7)); }
    return std::clamp (int32_t (acc >> 16), -65536, 65535);
}
uint16_t ProteusMachine::sndRead (uint32_t o) { if ((o & 15) == 12) { auto& v = voices[o >> 4]; const auto d = uint16_t (waves[(v.addr + 4) & 0x1fffff]); if (v.pitch >> 18 & 1) step (v); return d; } return regs[o]; }
void ProteusMachine::sndWrite (uint32_t o, uint16_t d)
{
    regs[o] = d; const uint32_t n = o >> 4, r = o & 15; auto& v = voices[n]; auto l = [&] (uint32_t w) { return uint32_t (regs[n * 16 + w]) << 16 | regs[n * 16 + w + 1]; };
    switch (r)
    {
        case 0: case 1: v.addr = l (0) & 0xffffff; v.frac = 0; break; case 2: case 3: v.pitch = l (2); break; case 4: case 5: v.env = l (4); if (r == 5 && v.env >> 9 & 1) v.level = v.env >> 12 & 0xfff; break;
        case 8: case 9: v.loopStart = l (8) & 0xffffff; break; case 10: case 11: v.loopEnd = ~l (10) & 0xffffff; break; default: if (trace) trace (true, 0x800000 + o * 2, d); break;
    }
}
void ProteusMachine::tick (float* o)
{
    for (debt += 10000000.0 / kRate; debt > 0;) debt -= cpu.step();
    if ((ms += 1000.0 / kRate) >= 1) { ms -= 1; raise (0); } if ((eng += 1703.6 / kRate) >= 1) { eng -= 1; raise (1); }
    // dial: dos fases; cada paso avisa por el bit 2
    if (dialWait > 0) --dialWait; else if (dial != 0) { static constexpr uint8_t order[4] = { 0, 1, 3, 2 }; int i = 0; while (order[i] != phase) ++i; i = (i + (dial > 0 ? 1 : 3)) & 3; phase = order[i]; dial += dial > 0 ? -1 : 1; dialWait = 60; raise (2); }
    if (target >= 0) seek();
    if (volWait > 0 && --volWait == 0) raise (3); if (rxWait > 0) --rxWait; else if (! rx.empty() && ! (waiting >> 6 & 1)) { rxByte = rx.front(); rx.pop_front(); rxWait = 12; raise (6); } if (txWait > 0 && --txWait == 0) raise (5);
    int64_t left = 0, right = 0;
    for (auto& v : voices)
    {
        const uint16_t to = v.env >> 12 & 0xfff; if (v.level != to) { const int32_t rate = int32_t (v.env << 23) >> 23, d = rate ? std::abs (rate) : 1; int32_t q = v.level; q = q < to ? std::min<int32_t> (q + d, to) : std::max<int32_t> (q - d, to); v.level = uint16_t (q); }
        if (v.level) { const int32_t x = int32_t ((int64_t (sample (v)) * gainOf (v.level)) >> 16), p = v.pan & 15; left += int64_t (x) * p; right += int64_t (x) * (15 - p); } if (! (v.pitch >> 18 & 1)) step (v);
    }
    o[0] = float (left >> 6) / 32768.0f; o[1] = float (right >> 6) / 32768.0f;
}
std::string ProteusMachine::line (int y) const { std::string s; for (int i = 0; i < 16; ++i) { const uint8_t c = lcd.ddram[size_t ((y ? 0x40 : 0) + i)]; s += c >= 32 && c < 127 ? char (c) : c == 0 ? ' ' : '?'; } return s; }
}
