// license:BSD-3-Clause  copyright-holders:R. Belmont, AJR (mapa de la placa y chip L4003, MAME); reescrito para no depender de MAME
#include "Mpc60Machine.h"
#include "../../../SP12Studio/src/gui/LcdFont5x7.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

namespace rom90
{
// El unico volcado que circula del chip 2 de la version 1.12 (CRC DDF26146) esta danado: en sus primeros 600 bytes, uno de cada cuatro es copia del anterior.
// Son instrucciones de arranque; se han deducido por el codigo que las rodea. Pares posicion, valor.
static constexpr uint16_t kRepair[][2] = {
    { 0x2, 0xc1 }, { 0x6, 0x00 }, { 0xa, 0x00 }, { 0xe, 0x06 }, { 0x12, 0x22 }, { 0x16, 0x00 }, { 0x1a, 0x2b }, { 0x1e, 0xd1 }, { 0x22, 0x00 }, { 0x26, 0x1a }, { 0x2a, 0xc3 }, { 0x2e, 0x43 }, { 0x32, 0x1e }, { 0x36, 0xd8 },
    { 0x3a, 0x40 }, { 0x3e, 0x01 }, { 0x42, 0xdc }, { 0x46, 0xdc }, { 0x4a, 0xdc }, { 0x4e, 0x5b }, { 0x52, 0x5b }, { 0x56, 0x5b }, { 0x5a, 0x5b }, { 0x5e, 0x5b }, { 0x62, 0x51 }, { 0x66, 0x61 }, { 0x6a, 0x71 }, { 0x6e, 0x81 },
    { 0x72, 0x08 }, { 0x76, 0xbd }, { 0x7a, 0xbd }, { 0x7e, 0x08 }, { 0x82, 0x01 }, { 0x86, 0xc0 }, { 0x8a, 0x03 }, { 0x8e, 0xa2 }, { 0x92, 0x01 }, { 0x96, 0x00 }, { 0x9a, 0x4c }, { 0x9e, 0x24 }, { 0xa2, 0x36 }, { 0xa6, 0x9c },
    { 0xaa, 0x0d }, { 0xae, 0x03 }, { 0xb2, 0x9a }, { 0xb6, 0xee }, { 0xba, 0x00 }, { 0xbe, 0xb8 }, { 0xc2, 0xb2 }, { 0xc6, 0x90 }, { 0xca, 0x00 }, { 0xce, 0xdc }, { 0xd2, 0x07 }, { 0xd6, 0xe0 }, { 0xda, 0x40 }, { 0xde, 0xe0 },
    { 0xe2, 0x12 }, { 0xe6, 0x00 }, { 0xea, 0x0b }, { 0xee, 0xbb }, { 0xf2, 0xbd }, { 0xf6, 0xef }, { 0xfa, 0x56 }, { 0xfe, 0xff }, { 0x102, 0xeb }, { 0x106, 0x49 }, { 0x10a, 0x20 }, { 0x10e, 0x44 }, { 0x112, 0x55 }, { 0x116, 0x20 },
    { 0x11a, 0x8a }, { 0x11e, 0xc4 }, { 0x122, 0x15 }, { 0x126, 0xdb }, { 0x12a, 0x4a }, { 0x12e, 0xcb }, { 0x132, 0x45 }, { 0x136, 0x8c }, { 0x13a, 0x06 }, { 0x13e, 0x03 }, { 0x142, 0xc3 }, { 0x146, 0x05 }, { 0x14a, 0x05 }, { 0x14e, 0x02 },
    { 0x152, 0xbd }, { 0x156, 0xdc }, { 0x15a, 0xeb }, { 0x15e, 0xc0 }, { 0x162, 0x33 }, { 0x166, 0xdc }, { 0x16a, 0xff }, { 0x16e, 0xff }, { 0x172, 0xbd }, { 0x176, 0x9a }, { 0x17a, 0x04 }, { 0x17e, 0x51 }, { 0x182, 0x00 }, { 0x186, 0x8b },
    { 0x18a, 0x40 }, { 0x18e, 0xd8 }, { 0x192, 0xff }, { 0x196, 0x1a }, { 0x19a, 0xe2 }, { 0x19e, 0x89 }, { 0x1a2, 0xfe }, { 0x1a6, 0xcb }, { 0x1aa, 0x07 }, { 0x1ae, 0xd7 }, { 0x1b2, 0x00 }, { 0x1b6, 0x9a }, { 0x1ba, 0x9a }, { 0x1be, 0x06 },
    { 0x1c2, 0x00 }, { 0x1c3, 0xde }, { 0x1c6, 0xb8 }, { 0x1ca, 0xdc }, { 0x1ce, 0x9a }, { 0x1d2, 0x00 }, { 0x1d6, 0x00 }, { 0x1da, 0x10 }, { 0x1de, 0xb8 }, { 0x1e2, 0x9a }, { 0x1e6, 0xb8 }, { 0x1ea, 0xdc }, { 0x1ee, 0x50 }, { 0x1f2, 0x04 },
    { 0x1f6, 0xa6 }, { 0x1fa, 0x0b }, { 0x1fe, 0x8d }, { 0x202, 0xb8 }, { 0x206, 0xdc }, { 0x20a, 0x8d }, { 0x20e, 0xde }, { 0x212, 0x00 }, { 0x216, 0x50 }, { 0x21a, 0x50 }, { 0x21e, 0x06 }, { 0x222, 0x48 }, { 0x226, 0x09 }, { 0x22a, 0x10 },
    { 0x22e, 0x00 }, { 0x232, 0xcb }, { 0x236, 0x04 }, { 0x23a, 0x55 }, { 0x23e, 0xfc }, { 0x242, 0x83 }, { 0x246, 0x01 }, { 0x24a, 0x00 }, { 0x24e, 0x80 }, { 0x252, 0x46 }, { 0x256, 0x9a }, { 0x25a, 0x9a },
};
Mpc60Machine::Mpc60Machine() : dram (0x80000, 0), sound (1u << 20, 0)
{
    cpu.in = [this] (uint16_t p, bool w) { return p >= 0xff00 ? chips.read (p) : in (p, w); }; cpu.out = [this] (uint16_t p, uint16_t v, bool w) { if (p >= 0xff00) chips.write (p, v); else out (p, v, w); }; chips.in = cpu.in; chips.out = cpu.out; chips.timer1Clock = 0.2;
    cpu.testPin = [this] { return adcReady; }; cpu.map (0, 0x80000, dram.data(), true); cpu.readOther = [this] (uint32_t a) -> uint8_t { if (a >= 0xbf000 && a < 0xc0000) return a & 1 ? 0xff : nvram[(a & 0xfff) >> 1]; return 0xff; }; cpu.writeOther = [this] (uint32_t a, uint8_t v) { if (a >= 0xbf000 && a < 0xc0000 && ! (a & 1)) nvram[(a & 0xfff) >> 1] = v; };
}
bool Mpc60Machine::loadSystem (const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const std::vector<uint8_t>& c, const std::vector<uint8_t>& d)
{
    for (auto* v : { &a, &b, &c, &d }) if (v->size() != 0x10000) return false; os.resize (0x40000); for (size_t i = 0; i < 0x10000; ++i) { os[i * 2] = a[i]; os[i * 2 + 1] = b[i]; os[0x20000 + i * 2] = c[i]; os[0x20001 + i * 2] = d[i]; } int copies = 0; for (size_t i = 2; i < 0x25a; i += 4) copies += a[i] == a[i - 2]; if (copies > 140) for (auto& f : kRepair) os[size_t (f[0]) * 2] = uint8_t (f[1]);
    v112 = os[0x14d] == 0xe0 && os[0x151] == 0x69 && os[0x15c] == 0x03 && os[0x16e] == 0xf9;
    cpu.map (0xc0000, 0x40000, os.data(), false); reset(); return true;
}
void Mpc60Machine::reset() { if (! ready()) return; std::fill (dram.begin(), dram.end(), uint8_t (0)); voices.fill ({}); for (auto& u : uart) u = {}; lcd = {}; fdc = {}; leds = 0; portC = 0; debt = 0; chipData = chipControl = 0; ++lcdSerial; chips.reset(); cpu.reset(); }

//------------------------------------------------------------------------------ puertos
uint16_t Mpc60Machine::in (uint16_t p, bool)
{
    if (p < 4) return p < 2 ? chipData : chipControl; if (p == 0x80) { uint8_t m = 0x80; if (fdc.phase == 2) m |= 0x50; else if (fdc.phase == 1) m = 0x10; else if (! fdc.cmd.empty()) m |= 0x10; return m; } if (p == 0x82) return fdcRead(); if (p == 0xa0) return fdcDma (false, 0); if (p == 0xb0) return 0; if (p == 0xb2) { const uint8_t v = lcd.out; lcd.out = lcd.ram[lcd.cursor++ & 2047]; return v; }
    if (p >= 0x100 && p < 0x140 && ! (p & 9)) return uartRead (p & 0x20 ? (p >> 4 & 1) : 2 + (p >> 4 & 1), p >> 1 & 3); if (p == 0x202) return uint16_t (diskIn ? 4 : 0); if (p == 0x204) return portC; if (p == 0x200) return 0x40; if (p == 0x1a0) { adcReady = false; chips.drq (1, false); return adc; } if (trace) trace ("in", p, 0); return 0xff;
}
void Mpc60Machine::out (uint16_t p, uint16_t v, bool)
{
    const auto b = uint8_t (v); if (p < 2) { chipData = v; return; } if (p < 4) { chipControl = v; voiceWrite (v); return; } if (p == 0x82) { fdcWrite (b); return; } if (p == 0x90) { fdcStop(); return; } if (p == 0xa0) { fdcDma (true, b); return; } if (p == 0xb4) { lcd.ir = b; return; } if (p == 0xb6) { lcdData (b); return; }
    if (p >= 0x100 && p < 0x140 && ! (p & 9)) { uartWrite (p & 0x20 ? (p >> 4 & 1) : 2 + (p >> 4 & 1), p >> 1 & 3, b); return; }
    if (p >= 0x1c0 && p < 0x200) { const int o = p >> 1 & 15, n = (o & 7) + (p >= 0x1e0 ? 8 : 0); if (o & 8) leds |= uint16_t (1 << n); else leds &= uint16_t (~(1 << n)); return; }
    if (p == 0x1a0) { clickLevel = std::sqrt (float (std::min<int> (b, 100)) / 100.0f); clickAt = 0; return; }      // el metronomo es un circuito aparte: aqui solo llega su volumen, el doble en el primer tiempo
    if (p == 0x204 || p == 0x206) { const uint8_t was = portC; if (p == 0x204) portC = b; else if (b & 0x80) portC = 0; else { const int n = b >> 1 & 7; portC = uint8_t (b & 1 ? portC | 1 << n : portC & ~(1 << n)); } if ((portC & 1) && ! (was & 1)) { fdc = {}; } if ((was & 0x80) && ! (portC & 0x80)) chips.drq (1, false); return; } if (trace) trace ("out", p, v);
}
void Mpc60Machine::uartWrite (int n, int reg, uint8_t v) { auto& u = uart[n]; if (reg == 0) { if (n >= 2 && midiOut[n - 2].size() < 4096) midiOut[n - 2].push_back (v); if (u.txWait <= 0) { u.txWait = 3200; u.txNext = -1; } else u.txNext = v; } else if (reg == 1) { if (u.first) u.first = false; else { u.command = v; if (v & 0x40) { u.first = true; u.command = 0; } } } else if (reg == 3) u.mode = v; serial (0); }
uint8_t Mpc60Machine::uartRead (int n, int reg) { auto& u = uart[n]; if (reg == 0) { u.full = false; serial (0); return u.data; } if (reg == 1) return uint8_t ((u.txNext < 0 ? 1 : 0) | (u.full ? 2 : 0) | (u.txWait <= 0 && u.txNext < 0 ? 4 : 0) | 0x80); return reg == 3 ? u.mode : 0; }
void Mpc60Machine::serial (int cycles)
{
    bool rx = false, tx = false; for (int n = 0; n < 4; ++n)
    {
        auto& u = uart[n]; if (u.txWait > 0 && (u.txWait -= cycles) <= 0 && u.txNext >= 0) { u.txWait = 3200; u.txNext = -1; } if (u.rxWait > 0) u.rxWait -= cycles; if (! u.full && ! u.rx.empty() && u.rxWait <= 0 && (u.command & 4)) { u.data = u.rx.front(); u.rx.pop_front(); u.full = true; u.rxWait = 3200; }
        rx |= u.full && (u.mode & 0x40); tx |= (u.command & 1) && u.txNext < 0 && (u.mode & 0x20);
    }
    chips.line (1, rx); chips.line (2, tx);
}

//------------------------------------------------------------------------------ pantalla (LC7981 / HD61830)
void Mpc60Machine::lcdData (uint8_t v)
{
    ++lcdSerial; auto& l = lcd; switch (l.ir)
    {
        case 0: l.mode = v; break; case 1: l.hp = uint8_t ((v & 7) + 1); l.vp = uint8_t ((v >> 4) + 1); break; case 2: l.hn = uint8_t ((v & 0x7f) + 1); if (l.hn & 1) ++l.hn; break; case 3: l.nx = uint8_t ((v & 0x7f) + 1); break; case 4: l.cp = uint8_t ((v & 15) + 1); break; case 8: l.start = uint16_t ((l.start & 0xff00) | v); break; case 9: l.start = uint16_t ((l.start & 0xff) | v << 8); break;
        case 10: if ((l.cursor & 0x80) && ! (v & 0x80)) l.cursor = uint16_t (l.cursor + 0x100); l.cursor = uint16_t ((l.cursor & 0xff00) | v); break; case 11: l.cursor = uint16_t ((l.cursor & 0xff) | v << 8); break; case 12: l.ram[l.cursor++ & 2047] = v; break; case 14: l.ram[l.cursor++ & 2047] &= uint8_t (~(1 << (v & 7))); break; case 15: l.ram[l.cursor++ & 2047] |= uint8_t (1 << (v & 7)); break; default: break;
    }
}
std::array<std::array<uint8_t, 30>, 64> Mpc60Machine::screen (bool blink) const
{
    std::array<std::array<uint8_t, 30>, 64> s {}; const auto& l = lcd; if (! (l.mode & 0x20)) return s; auto dot = [&] (int x, int y) { if (x >= 0 && x < 240 && y >= 0 && y < 64) s[size_t (y)][size_t (x >> 3)] |= uint8_t (0x80 >> (x & 7)); };
    if (l.mode & 2) { for (int y = 0; y < 64; ++y) for (int c = 0; c < l.hn; ++c) { const uint8_t v = l.ram[(l.start + y * l.hn + c) & 2047]; for (int x = 0; x < l.hp; ++x) if (v >> x & 1) dot (c * l.hp + x, y); } return s; }
    for (int row = 0; row * l.vp < 64; ++row) for (int c = 0; c < l.hn; ++c) { const uint16_t a = uint16_t (l.start + row * l.hn + c); const uint8_t ch = l.ram[a & 2047]; if (ch >= 32 && ch < 127) for (int y = 0; y < 7; ++y) for (int x = 0; x < 5; ++x) if (sp12::kFont5x7[ch - 32][y] >> (4 - x) & 1) dot (c * l.hp + x, row * l.vp + y); if (blink && (l.mode & 8) && a == l.cursor) { for (int y = 0; y < l.vp; ++y) for (int x = 0; x < l.hp; ++x) if (c * l.hp + x < 240 && row * l.vp + y < 64) s[size_t (row * l.vp + y)][size_t ((c * l.hp + x) >> 3)] ^= uint8_t (0x80 >> ((c * l.hp + x) & 7)); } if ((l.mode & 4) && a == l.cursor) for (int x = 0; x < l.hp; ++x) dot (c * l.hp + x, row * l.vp + l.cp - 1); }
    return s;
}
std::string Mpc60Machine::text (int row) const { std::string s; if (lcd.mode & 2) return "(graficos)"; for (int c = 0; c < lcd.hn; ++c) { const uint8_t ch = lcd.ram[size_t ((lcd.start + row * lcd.hn + c) & 2047)]; s += ch >= 32 && ch < 127 ? char (ch) : ch ? '#' : ' '; } return s; }

//------------------------------------------------------------------------------ L4003: 16 voces de 12 bits
void Mpc60Machine::voiceWrite (uint16_t reg)
{
    if (reg == 0x200) { sound[voices[1].start & 0xfffff] = int16_t (chipData); return; } if (reg == 0x300) { chipControl = uint16_t (sound[voices[1].start & 0xfffff]); return; } if (reg >= 0x200) { if (trace) trace ("l4003", reg, chipData); return; } auto& v = voices[reg & 15]; const uint16_t d = chipData;
    switch (reg >> 4)
    {
        case 0: v.start = (v.start & ~15u) | d >> 12; break; case 1: v.start = (v.start & 15u) | uint32_t (d) << 4; break; case 2: if (d && ! v.step) { v.pos = v.frac = 0; v.acc = 0; v.state = 0; } v.step = d; break; case 3: v.send = uint8_t (d >> 8); v.dest = d & 15; break; case 4: v.volume = d; break; case 5: v.target = d; break; case 6: v.rate = d; break; case 7: v.l = uint8_t (d); v.r = uint8_t (d >> 8); break;
        case 0x11: chipData = uint16_t (v.start >> 4); break; case 0x12: chipData = uint16_t (v.step); break; case 0x14: chipData = uint16_t (v.volume); break; case 0x15: chipData = uint16_t (v.target); break; case 0x16: chipData = uint16_t (v.rate); break; default: if (trace) trace ("l4003", reg, d);
    }
}
void Mpc60Machine::tick (float* o)
{
    o[0] = o[1] = 0; if (! ready()) return; if (portC & 0x80) { adc = uint16_t (int16_t (std::clamp (input, -1.0f, 1.0f) * 32767.0f)); adcReady = true; chips.drq (1, true); } debt += kClock / 40000; while (debt > 0) { const int c = cpu.step(); debt -= c; chips.advance (c); serial (c); fdcAdvance (c); }
    for (auto& v : voices)
    {
        if (! v.step) continue; v.pos += v.frac >> 12; v.frac &= 0xfff; const int32_t s = sound[(v.start + v.pos) & 0xfffff]; v.frac += uint32_t (v.step);
        // la reconstruccion de 12 bits que usa la propia MPC3000 para leer los sonidos de la MPC60 (deenfasis)
        const int32_t t = int32_t (uint32_t (uint16_t (s)) << 16 | uint16_t (v.state)) >> 8, next = t + int32_t (int64_t (v.state) * 0x9e227 >> 20); int32_t y = int32_t (int64_t (next) * 0x5b708 >> 20) + int32_t (int64_t (v.state) * 0x645d >> 20); v.state = next; y = (y * 19) >> 4; const float x = std::clamp (float (y) / (256.0f * 32767.0f), -1.0f, 1.0f);
        v.acc += (v.rate ^ 0xffff) & 0xffff; const int n = v.acc >> 3; v.acc &= 7; if (v.volume < v.target) v.volume = std::min (v.target, v.volume + n); else if (v.volume > v.target) v.volume = std::max (v.target, v.volume - n);
        const float g = x * float (0xffff - v.volume) / 65535.0f; o[0] += g * float (v.l) / 255.0f; o[1] += g * float (v.r) / 255.0f;
    }
    if (clickAt < 1200) { const float t = float (clickAt++) / 40000.0f, y = 0.75f * clickLevel * std::sin (t * 2 * 3.14159265f * 1850.0f) * std::exp (-t * 260.0f); o[0] += y; o[1] += y; }
    const float g = volume.load(); o[0] *= g; o[1] *= g;
}

//------------------------------------------------------------------------------ disquetera (uPD72066, familia 765)
void Mpc60Machine::fdcWrite (uint8_t v)
{
    static constexpr int length[32] = { 0, 0, 9, 3, 2, 9, 9, 2, 1, 9, 2, 0, 9, 6, 0, 3, 1, 9, 0, 0, 0, 0, 0, 0, 0, 9, 0, 0, 0, 9, 0, 0 }; if (fdc.phase != 0) return; if (fdc.cmd.empty()) fdc.need = std::max (1, length[v & 31]); fdc.cmd.push_back (v); if (int (fdc.cmd.size()) >= fdc.need) fdcStart();
}
uint8_t Mpc60Machine::fdcRead() { if (fdc.phase != 2 || fdc.at >= fdc.res.size()) return 0xff; const uint8_t v = fdc.res[fdc.at++]; if (fdc.irq) { fdc.irq = false; chips.line (0, false); } if (fdc.at >= fdc.res.size()) { fdc.phase = 0; fdc.res.clear(); fdc.at = 0; } return v; }
bool Mpc60Machine::fdcSector (bool store)
{
    auto& f = fdc; const size_t a = (size_t (f.c) * 2 + size_t (f.h & 1)) * kSectors * 512 + size_t (f.r - 1) * 512; if (! diskIn || f.r < 1 || f.r > kSectors || f.n != 2 || a + 512 > disk.size()) return false; if (store) { std::copy (f.buf, f.buf + 512, disk.begin() + long (a)); diskChanged = true; } else std::copy (disk.begin() + long (a), disk.begin() + long (a) + 512, f.buf); diskActivity = 4000; return true;
}
void Mpc60Machine::fdcStart()
{
    auto& f = fdc; const auto c = f.cmd; f.cmd.clear(); f.op = c[0] & 31; f.mt = c[0] & 0x80; f.at = 0; if (trace) trace ("fdc", uint32_t (c[0]) << 8 | (c.size() > 1 ? c[1] : 0), c.size() > 4 ? uint32_t (c[2]) << 16 | uint32_t (c[3]) << 8 | c[4] : 0); auto answer = [&] (std::vector<uint8_t> r) { f.res = std::move (r); f.phase = 2; };
    switch (f.op)
    {
        case 3: return; case 4: { const uint8_t d = c[1] & 7; answer ({ uint8_t (d | 8 | (diskIn ? 0x20 : 0) | (f.pcn == 0 ? 0x10 : 0)) }); return; } case 8: if (f.seekDone) { f.seekDone = false; chips.line (0, false); f.irq = false; answer ({ f.st0, f.pcn }); } else answer ({ 0x80 }); return;
        case 7: f.pcn = 0; f.st0 = uint8_t (0x20 | (c[1] & 3) | (diskIn ? 0 : 0x08)); f.wait = 60000; f.phase = 3; return; case 15: f.pcn = c[2]; f.st0 = uint8_t (0x20 | (c[1] & 7)); f.wait = 40000; f.phase = 3; return;
        case 10: f.st0 = c[1] & 7; f.wait = 20000; f.phase = 1; f.c = f.pcn; f.h = c[1] >> 2 & 1; f.r = f.r % kSectors + 1; f.n = 2; return;
        case 5: case 6: case 9: case 12: f.st0 = c[1] & 7; f.c = c[2]; f.h = c[3]; f.r = c[4]; f.n = c[5]; f.eot = c[6]; f.wait = 15000; f.pos = 0; f.len = 512; f.phase = 1; return; case 13: f.st0 = c[1] & 7; f.n = c[2]; f.eot = c[3]; f.buf[1023] = c[5]; f.pos = 0; f.len = c[3] * 4; f.wait = 15000; f.phase = 1; return; default: answer ({ 0x80 });
    }
}
void Mpc60Machine::fdcEnd (uint8_t s0, uint8_t s1) { auto& f = fdc; f.ending = false; chips.drq (1, false); f.res = { uint8_t (f.st0 | s0), s1, 0, uint8_t (f.c), uint8_t (f.h), uint8_t (f.r), uint8_t (f.n) }; f.at = 0; f.phase = 2; f.irq = true; f.wait = 0; chips.line (0, true); }
void Mpc60Machine::fdcAdvance (int cycles)
{
    if (diskActivity > 0) diskActivity -= cycles > 200 ? 1 : 0; auto& f = fdc; if (f.wait <= 0 || (f.wait -= cycles) > 0) return; f.wait = 0; if (f.phase == 3) { f.phase = 0; f.seekDone = true; f.irq = true; chips.line (0, true); return; } if (f.phase != 1) return; if (f.ending) { f.r = 1; ++f.c; fdcEnd (0x40, 0x80); return; }
    if (! diskIn) { fdcEnd (0x40, 0x01); return; } if (f.op == 10) { fdcEnd (0, 0); return; } if (f.op == 6 || f.op == 12) { if (! fdcSector (false)) { fdcEnd (0x40, 0x04); return; } } f.pos = 0; chips.drq (1, true);
}
uint8_t Mpc60Machine::fdcDma (bool write, uint8_t v)
{
    auto& f = fdc; if (f.phase != 1 || f.wait > 0 || f.ending) return 0xff; if (write) f.buf[f.pos] = v; else v = f.buf[f.pos]; if (++f.pos < f.len) return v; chips.drq (1, false);
    if (f.op == 13) { for (int i = 0; i < f.eot; ++i) { f.c = f.buf[i * 4]; f.h = f.buf[i * 4 + 1]; f.r = f.buf[i * 4 + 2]; const size_t a = (size_t (f.c) * 2 + size_t (f.h & 1)) * kSectors * 512 + size_t (std::max (1, f.r) - 1) * 512; if (a + 512 <= disk.size() && f.r <= kSectors) std::fill (disk.begin() + long (a), disk.begin() + long (a) + 512, f.buf[1023]); } diskChanged = true; fdcEnd (0, 0); return v; }
    if (write && ! fdcSector (true)) { fdcEnd (0x40, 0x04); return v; } if (f.r == f.eot) { if (f.mt && ! (f.h & 1)) { f.h = 1; f.r = 1; } else { f.ending = true; f.wait = 3000; return v; } } else ++f.r; f.wait = 800; f.pos = 0; return v;
}
void Mpc60Machine::fdcStop() { auto& f = fdc; if (f.phase == 1 && f.op != 13) fdcEnd (0, 0); }

//------------------------------------------------------------------------------ foto completa del estado
template <typename A> void Mpc60Machine::state (A& a)
{
    cpu.state (a); chips.state (a); a (nvram); a (voices); a (chipData); a (chipControl); a (leds); a (portC); a (lcd); a (fdc.pcn); a (diskIn); a (diskChanged);
    for (auto& u : uart) { a (u.data); a (u.command); a (u.mode); a (u.full); a (u.first); a (u.rxWait); a (u.txWait); a (u.txNext); }
}
namespace
{
    struct Writer { std::vector<uint8_t>& o; template <typename T> void operator() (const T& v) { static_assert (std::is_trivially_copyable_v<T>); const auto* p = reinterpret_cast<const uint8_t*> (&v); o.insert (o.end(), p, p + sizeof (T)); } };
    struct Reader { const std::vector<uint8_t>& i; size_t at; bool good; template <typename T> void operator() (T& v) { if (at + sizeof (T) > i.size()) { good = false; return; } std::memcpy (&v, i.data() + at, sizeof (T)); at += sizeof (T); } };
    constexpr char kMark[8] = { 'X', 'M', 'P', 'C', '6', '0', '0', '1' };
}
std::vector<uint8_t> Mpc60Machine::snapshot()
{
    float o[2]; for (int i = 0; i < 40000 * 6 && busy(); ++i) tick (o); std::vector<uint8_t> v (std::begin (kMark), std::end (kMark)); if (! ready() || busy()) return {}; Writer w { v }; state (w); v.insert (v.end(), dram.begin(), dram.end());
    size_t n = sound.size(); while (n > 0 && sound[n - 1] == 0) --n; const auto u = uint32_t ((n + 1) & ~size_t (1)); w (u); for (size_t i = 0; i < u; ++i) { v.push_back (uint8_t (sound[i])); v.push_back (uint8_t (sound[i] >> 8)); } const auto d = uint32_t (disk.size()); w (d); v.insert (v.end(), disk.begin(), disk.end()); return v;
}
bool Mpc60Machine::restore (const std::vector<uint8_t>& v)
{
    if (! ready() || v.size() < 8 + dram.size() || std::memcmp (v.data(), kMark, 8) != 0) return false; reset(); Reader r { v, 8, true }; state (r); uint32_t n = 0, d = 0; if (! r.good || r.at + dram.size() + 4 > v.size()) { reset(); return false; } std::copy_n (v.begin() + long (r.at), dram.size(), dram.begin()); r.at += dram.size(); r (n);
    if (n > sound.size() || r.at + size_t (n) * 2 + 4 > v.size()) { reset(); return false; } std::fill (sound.begin(), sound.end(), int16_t (0)); for (size_t i = 0; i < n; ++i) sound[i] = int16_t (v[r.at + i * 2] | v[r.at + i * 2 + 1] << 8); r.at += size_t (n) * 2; r (d); if (r.at + d > v.size()) d = 0; disk.assign (v.begin() + long (r.at), v.begin() + long (r.at + d)); if (disk.empty()) diskIn = false; ++lcdSerial; return true;
}
}
