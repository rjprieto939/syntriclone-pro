// license:BSD-3-Clause  copyright-holders:Angelo Salese, AJR (mapa de la placa, MAME), Patrick Mackinlay (perifericos del V50, MAME); reescrito para no depender de MAME
#include "M1Machine.h"
#include <algorithm>
#include <cmath>

namespace rom90
{
M1Machine::M1Machine() : ram (0x10000, 0), pcm (1u << 21, 0)
{
    cpu.in = [this] (uint16_t p, bool w) { return in (p, w); }; cpu.out = [this] (uint16_t p, uint16_t v, bool w) { out (p, v, w); }; cpu.acknowledge = [this] { return take(); }; cpu.map (0, 0x10000, ram.data(), true); matrix.fill (0x3f); analog = { 128, 0, 128, 0, 0, 0, 0xb0, 0 };
}
bool M1Machine::loadSystem (const std::vector<uint8_t>& h, const std::vector<uint8_t>& l) { if (h.size() != 0x10000 || l.size() != 0x10000) return false; os.resize (0x20000); for (size_t i = 0; i < 0x10000; ++i) { os[i * 2] = l[i]; os[i * 2 + 1] = h[i]; } cpu.map (0xe0000, 0x20000, os.data(), false); reset(); return true; }
void M1Machine::reset() { std::fill (std::begin (sys), std::end (sys), uint8_t (0)); for (auto& t : timer) t = {}; icu = {}; scu = {}; std::fill (std::begin (port), std::end (port), uint8_t (0)); lcd.reset(); rx.clear(); rxWait = txWait = 0; leds = 0; lcdHalf = false; voices.fill ({}); screenMode = slow = 0; cpu.reset(); }

//------------------------------------------------------------------------------ perifericos internos del V50
void M1Machine::line (int n, bool on) { const auto b = uint8_t (1 << n); if (on && ! (icu.lines & b)) icu.request |= b; if (! on) icu.request &= uint8_t (~b); icu.lines = on ? icu.lines | b : icu.lines & uint8_t (~b); update(); }
void M1Machine::update() { const uint8_t want = (icu.request | (icu.lines & 2)) & uint8_t (~icu.mask); bool irq = false; for (int i = 0; i < 8; ++i) { if (icu.service >> i & 1) break; if (want >> i & 1) { irq = true; break; } } cpu.irq = irq; }
int M1Machine::take() { const uint8_t want = (icu.request | (icu.lines & 2)) & uint8_t (~icu.mask); for (int i = 0; i < 8; ++i) { if (icu.service >> i & 1) break; if (want >> i & 1) { icu.request &= uint8_t (~(1 << i)); if (! icu.automatic) icu.service |= uint8_t (1 << i); update(); return icu.base + i; } } cpu.irq = false; return -1; }
void M1Machine::timers (int cycles)
{
    for (int i = 0; i < 3; ++i)
    {
        auto& t = timer[i]; clock[i] += cycles / double (2 << (sys[0] & 3)); const auto n = int (clock[i]); clock[i] -= n; if (! t.armed) continue; const int full = t.load ? t.load : 65536; t.count -= n; const int m = t.mode & 3; bool was = t.out;
        if (m == 2 || m == 3) { if (t.count <= 0) { while (t.count <= 0) t.count += full; if (i != 1) { if (m == 2) { line (i, false); line (i, true); } } } if (m == 3) { t.out = t.count > full / 2; if (i != 1 && t.out != was) line (i, t.out); } }
        else if (! t.out && t.count <= 0) { t.out = true; if (i != 1) line (i, true); }
    }
}
uint8_t M1Machine::inner (uint16_t p)
{
    if (p >= 0xfff0) return sys[p & 15]; const uint8_t o = uint8_t (p); const uint8_t on = sys[13];
    if ((on & 2) && (o & 0xfc) == (sys[10] & 0xfc)) return o & 2 ? icu.mask : icu.readService ? icu.service : icu.request;
    if ((on & 4) && (o & 0xf8) == (sys[9] & 0xf8)) { const int n = o >> 1 & 3; if (n == 3) return 0xff; auto& t = timer[n]; const uint16_t v = t.latched ? t.latch : uint16_t (t.count); uint8_t r; if (t.access == 3) { r = uint8_t (t.latchPhase ? v >> 8 : v); t.latchPhase ^= 1; if (! t.latchPhase) t.latched = false; } else { r = uint8_t (t.access == 2 ? v >> 8 : v); t.latched = false; } return r; }
    if ((on & 8) && (o & 0xf8) == (sys[8] & 0xf8)) switch (o >> 1 & 3) { case 0: scu.full = false; serial (0); return scu.data; case 1: return uint8_t ((txWait <= 0 ? 1 : 0) | (scu.full ? 2 : 0) | 4); case 3: return scu.mask; default: return scu.mode; }
    if (trace) trace ("in interno", p, 0); return 0xff;
}
void M1Machine::inner (uint16_t p, uint8_t v)
{
    if (p >= 0xfff0) { sys[p & 15] = v; if (trace) trace ("sys", p, v); return; } const uint8_t o = uint8_t (p); const uint8_t on = sys[13];
    if ((on & 2) && (o & 0xfc) == (sys[10] & 0xfc))
    {
        if (! (o & 2)) { if (v & 16) { icu.init = 1; icu.single = v & 2; icu.need4 = v & 1; icu.mask = 0; icu.request = icu.service = 0; icu.automatic = false; } else if (v & 8) { if (v & 2) icu.readService = v & 1; } else if (v & 0x20) { if (v & 0x40) icu.service &= uint8_t (~(1 << (v & 7))); else icu.service &= uint8_t (icu.service - 1); } }
        else if (icu.init == 1) { icu.base = v & 0xf8; icu.init = icu.single ? icu.need4 ? 3 : 0 : 2; } else if (icu.init == 2) icu.init = icu.need4 ? 3 : 0; else if (icu.init == 3) { icu.automatic = v & 2; icu.init = 0; } else icu.mask = v; update(); return;
    }
    if ((on & 4) && (o & 0xf8) == (sys[9] & 0xf8))
    {
        const int n = o >> 1 & 3; if (n == 3) { const int c = v >> 6; if (c == 3) return; auto& t = timer[c]; if ((v & 0x30) == 0) { t.latch = uint16_t (t.count); t.latched = true; t.latchPhase = 0; return; } t.access = v >> 4 & 3; t.mode = v >> 1 & 7; if ((t.mode & 3) >= 2) t.mode &= 3; t.phase = 0; t.armed = false; t.out = t.mode != 0; if (c != 1) line (c, false); if (trace) trace ("tcu modo", uint32_t (c), t.mode); return; }
        auto& t = timer[n]; if (t.access == 1) t.load = v; else if (t.access == 2) t.load = uint16_t (v << 8); else if (! t.phase) { t.load = uint16_t ((t.load & 0xff00) | v); t.phase = 1; return; } else { t.load = uint16_t ((t.load & 0xff) | v << 8); t.phase = 0; } if (t.mode < 2 || ! t.armed) t.count = t.load ? t.load : 65536; if (t.mode == 0) { t.out = false; if (n != 1) line (n, false); } if (trace && ! t.armed) trace ("tcu", uint32_t (n), t.load); t.armed = true; return;
    }
    if ((on & 8) && (o & 0xf8) == (sys[8] & 0xf8)) { switch (o >> 1 & 3) { case 0: if (sent.size() < 65536) sent.push_back (v); txWait = 2560; break; case 1: scu.command = v; break; case 2: scu.mode = v; break; default: scu.mask = v; break; } serial (0); return; }
    if (trace) trace ("out interno", p, v);
}
void M1Machine::serial (int cycles) { if (txWait > 0) txWait -= cycles; if (rxWait > 0) rxWait -= cycles; if (! scu.full && ! rx.empty() && rxWait <= 0 && (scu.command & 4)) { scu.data = rx.front(); rx.pop_front(); scu.full = true; rxWait = 2560; } const bool on = (scu.full && ! (scu.mask & 1)) || (txWait <= 0 && (scu.command & 1) && ! (scu.mask & 2)); if (on != bool (icu.lines & 2)) line (1, on); }

//------------------------------------------------------------------------------ placa
uint8_t M1Machine::inB (uint16_t p)
{
    if ((p >> 8) == sys[12] || p >= 0xfff0) return inner (p); if (p == 0x900) return adc;
    if (p >= 0xa00 && p < 0xa10) { switch (p >> 1 & 7) { case 0: return port[0]; case 1: return uint8_t (0xc0 | matrix[port[0] & 7]); case 2: return port[2]; case 3: return port[4] & 2 ? lcdBus : port[3]; case 4: return port[4]; default: return 0xff; } }
    if (p >= 0x1200 && p < 0x1220) return voices[size_t (p >> 1 & 15)].on;      // sigue sonando
    if (trace) trace ("in", p, 0); return p >= 0x100 && p < 0x500 ? 0 : p >= 0x1000 && p < 0x1300 ? 0 : 0xff;      // los filtros y el TG avisan aqui de que estan libres
}
void M1Machine::portE (uint8_t v) { const uint8_t was = port[4]; port[4] = v; const bool rs = v & 1, rw = v & 2; if ((v & 4) && ! (was & 4) && rw) lcdBus = lcd.read (rs); if (! (v & 4) && (was & 4) && ! rw) lcd.write (rs, port[3]); }
void M1Machine::outB (uint16_t p, uint8_t v)
{
    if ((p >> 8) == sys[12] || p >= 0xfff0) { inner (p, v); return; }
    if (p >= 0xa00 && p < 0xa10) { switch (p >> 1 & 7) { case 0: if ((v & 0x40) && ! (port[0] & 0x40)) adc = analog[v >> 3 & 7]; port[0] = v; break; case 2: port[2] = v; for (int i = 0; i < 3; ++i) if (! (v >> i & 1)) leds = (leds & ~(31u << (i * 5))) | uint32_t (v >> 3) << (i * 5); break; case 3: port[3] = v; break; case 4: portE (v); break; default: if (trace) trace ("pio", p, v); break; } return; }
    if (p >= 0x1000 && p < 0x1200) { auto& o = voices[size_t (p >> 3 & 15)]; o.reg[(p >> 7 & 3) * 4 + (p >> 1 & 3)] = v; return; }      // 1000 nivel y tono, 1080 principio, 1100 bucle, 1180 final
    if (p >= 0x1200 && p < 0x1220) { auto& o = voices[size_t (p >> 1 & 15)]; if (v & 1) keyOn (o); else o.on = false; return; }
    if (p >= 0x200 && p < 0x500)
    {
        // tres grupos de rampas por voz (velocidad en X, destino en X+40): 280 y 480 el corte de los dos filtros, 400 el volumen. 300: panorama y salidas
        auto& o = voices[size_t (p >> 2 & 15)]; const int g = p >> 6; uint8_t* r = nullptr; if (g == 0x0a) r = o.reg + 16; else if (g == 0x0b) r = o.reg + 18; else if (g == 0x10) r = o.reg + 20; else if (g == 0x11) r = o.reg + 22; else if (g == 0x0c) r = o.reg + 24; if (r == nullptr) return; r[p >> 1 & 1] = v; if (! (p & 2)) return; const int w = r[0] | r[1] << 8;
        if (g == 0x0a) o.cutRate = int16_t (w); else if (g == 0x0b) o.cutTo = w & 0x1fff; else if (g == 0x10) o.rate = int16_t (w); else if (g == 0x11) o.target = w & 0x1fff; else { const float x = float (w >> 6 & 63) / 63, y = float (w & 63) / 63; if (w & 0x3000) { o.l = x; o.r = y; o.c = w & 0x2000 ? 1.0f : 0.0f; o.d = w & 0x1000 ? 1.0f : 0.0f; } else { o.l = x; o.r = y; o.c = o.d = 0; } }
        return;
    }
    if (trace) trace ("out", p, v);
}
uint16_t M1Machine::in (uint16_t p, bool w) { return w ? uint16_t (inB (p) | inB (uint16_t (p + 1)) << 8) : inB (p); }
void M1Machine::out (uint16_t p, uint16_t v, bool w) { if (w && p >= 0x100 && p < 0x2000 && ! (p >= 0x900 && p < 0xb00)) { if (trace) trace ("OUT", p, v); return; } outB (p, uint8_t (v)); if (w) outB (uint16_t (p + 1), uint8_t (v >> 8)); }
void M1Machine::run (int cycles) { for (debt += cycles; debt > 0;) { const int c = cpu.step(); debt -= c; timers (c); serial (c); } }
std::string M1Machine::text (int row) const { std::string t; for (int i = 0; i < 40; ++i) { const uint8_t c = lcd.ddram[size_t (row * 64 + i)]; t += c >= 32 && c < 127 ? char (c) : c == 0x7e ? '>' : c ? '.' : ' '; } return t; }
//------------------------------------------------------------------------------ TG: 16 voces a 31,25 kHz con su filtro y su volumen, que el procesador mueve cada 21 ms
void M1Machine::keyOn (Voice& v)
{
    auto w = [&v] (int g) { return uint32_t (v.reg[g * 4] | v.reg[g * 4 + 1] << 8 | v.reg[g * 4 + 2] << 16) | uint32_t (v.reg[g * 4 + 3]) << 24; }; v.start = (w (1) >> 12) & 0xfffff; v.loop = w (2) & 0xfffff; v.looped = w (2) & 0x04000000; v.end = w (3) & 0xfffff; v.bank = w (3) & 0x100000; if (! v.looped) v.end = v.loop; v.pos = v.start; v.frac = 0; v.s1 = v.s2 = 0; v.y = 0; v.on = true; v.coef = -1;
}
void M1Machine::tick (float* o)
{
    o[0] = o[1] = 0; if (! ready()) return; run (256); if (release > 0 && --release == 0) { matrix.fill (0x3f); wait = 9000; } if (wait > 0 && --wait == 0 && after >= 0) { midi (0xc0); midi (uint8_t (after)); after = -1; } if (++slow >= 1500) { slow = 0; const auto t = text (0); if (t.rfind ("COMBI", 0) == 0) screenMode = 1; else if (t.rfind ("PROG", 0) == 0) screenMode = 0; else if (t.rfind ("SONG", 0) == 0) screenMode = 2; } if (slow == 1) fx.set (ram.data() + (screenMode == 1 ? 0x14e6 : screenMode == 2 ? 0x15f5 : 0x157f));
    float ab[2] = { 0, 0 }, cd[2] = { 0, 0 }; if (pcm.size() == 1u << 21) for (auto& v : voices)
    {
        auto ramp = [] (int now, int to, int rate) { const int s = std::max (1, std::abs (rate) >> 2); return now < to ? std::min (to, now + s) : std::max (to, now - s); }; v.level = ramp (v.level, v.target, v.rate); v.cut = ramp (v.cut, v.cutTo, v.cutRate); if (! v.on) { v.y *= 0.98f; continue; }
        const auto* w = pcm.data() + v.bank; const float x0 = w[v.pos], x1 = w[v.pos >= v.end && v.looped ? v.loop : std::min<uint32_t> (v.pos + 1, 0xfffff)]; float x = (x0 + (x1 - x0) * float (v.frac) / 4096.0f) / 32768.0f; v.frac += uint32_t (v.reg[2] | v.reg[3] << 8); v.pos += v.frac >> 12; v.frac &= 0xfff;
        if (v.pos > v.end) { if (! v.looped) v.on = false; else { const uint32_t n = v.end - v.loop + 1; v.pos = n > 0 ? v.loop + (v.pos - v.end - 1) % n : v.loop; } if (v.pos > 0xfffff) v.pos = 0xfffff; }
        // corte: 852 pasos por octava; arriba del todo queda abierto
        if (const int k = v.cut >> 2; k != v.coef) { v.coef = k; const float f = std::min (20.0f * std::exp2 (float (v.cut) / 852.0f), 14800.0f), t = std::tan (3.14159265f * f / 31250.0f); v.g = t; v.a = 1 / (1 + t * (t + 1.35f)); } if (v.cut < 0x1fc0) { const float h = (x - (1.35f + v.g) * v.s1 - v.s2) * v.a, bp = v.g * h + v.s1, lp = v.g * bp + v.s2; v.s1 = v.g * h + bp; v.s2 = v.g * bp + lp; x = lp; }
        x *= float (v.level) / 8192.0f; ab[0] += x * v.l; ab[1] += x * v.r; cd[0] += x * v.c; cd[1] += x * v.d;
    }
    fx.process (ab, cd); const float g = volume.load() * volume.load() * 1.6f; for (int c = 0; c < 2; ++c) { const float y = ab[c] * g; o[c] = std::abs (y) < 0.8f ? y : std::copysign (0.8f + 0.2f * std::tanh ((std::abs (y) - 0.8f) * 5), y); }
}
}
