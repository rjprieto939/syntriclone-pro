// license:BSD-3-Clause  copyright-holders:Olivier Galibert (instrucciones y modelo de los perifericos, MAME cpu/mcs96); reescrito para no depender de MAME
#include "Mcs96.h"

#if defined(__GNUC__)
 #pragma GCC diagnostic ignored "-Wconversion"
 #pragma GCC diagnostic ignored "-Wsign-conversion"
 #pragma GCC diagnostic ignored "-Wsign-compare"
#elif defined(_MSC_VER)
 #pragma warning (disable : 4242 4244 4245 4018 4365 4389)
#endif

namespace rom90
{
void Mcs96::reset()
{
    PC = 0x2080; PSW = 0; pending_irq = 0; irq_requested = false; inst_state = STATE_FETCH; for (auto& c : cam) c.on = false; ios0 = ios1 = 0; ioc0 = 0; ioc1 = 1; p1 = 0xff; p2 = 0xc1; spcon = spstat = 0; adAt = txAt = 0; base2 = clock; rx.clear(); overflow = (clock / 24 / 65536 + 1) * 65536 * 24; event = 0;
}
uint64_t Mcs96::until (int n, uint16_t value) const { const uint64_t b = n == 2 ? base2 : 0, d = (clock - b) / 24; uint32_t t = uint16_t (value - d); if (! t) t = 0x10000; return b + (d + t) * 24; }
void Mcs96::ad (int ch) { adResult = uint16_t (8 | (ch & 7) | (analog ? analog (ch & 7) : 0) << 6); adAt = clock + 168 * 3; event = 0; }
void Mcs96::update()
{
    for (auto& c : cam) if (c.on && clock >= c.at)
    {
        c.on = false; const int k = c.command & 15; if (k >= 8 && k <= 11) ios1 |= uint8_t (1 << (k & 3)); else if (k == 14) base2 = clock; else if (k == 15) ad (adResult & 7); else if (k < 6) { if (c.command & 32) ios0 |= uint8_t (1 << k); else ios0 &= uint8_t (~(1 << k)); } if (c.command & 16) irq (k >= 8 ? 0x20 : 0x08);
    }
    if (adAt && clock >= adAt) { adAt = 0; adResult &= uint16_t (~8); irq (0x02); } if (txAt && clock >= txAt) { txAt = 0; spstat |= 0x20; irq (0x40); if (sent) sent (txByte); }
    if (clock >= overflow) { overflow += 65536ull * 24; ios1 |= 0x20; if (ioc1 & 4) irq (0x01); }
    if (! rx.empty() && clock >= rxAt && ! (spstat & 0x40)) { sbuf = rx.front(); rx.pop_front(); rxAt = clock + 3840; spstat |= 0x40; irq (0x40); }
    event = overflow; for (auto& c : cam) if (c.on) event = std::min (event, c.at); if (adAt) event = std::min (event, adAt); if (txAt) event = std::min (event, txAt); if (! rx.empty()) event = std::min (event, std::max (rxAt, clock + 240));
}
uint8_t Mcs96::ioRead (uint8_t a)
{
    switch (a)
    {
        case 0x02: return uint8_t (adResult); case 0x03: return uint8_t (adResult >> 8); case 0x07: return sbuf; case 0x08: return uint8_t (PSW); case 0x09: return pending_irq; case 0x0a: return uint8_t (timer (1)); case 0x0b: return uint8_t (timer (1) >> 8); case 0x0c: return uint8_t (timer (2)); case 0x0d: return uint8_t (timer (2) >> 8);
        case 0x0e: return p0; case 0x0f: return p1 & p1in; case 0x10: return p2; case 0x11: { const uint8_t v = spstat; spstat &= 0x80; return v; } case 0x15: return ios0; case 0x16: { const uint8_t v = ios1; ios1 &= 0xc0; return v; } default: return 0;
    }
}
void Mcs96::ioWrite (uint8_t a, uint8_t v)
{
    switch (a)
    {
        case 0x02: adResult = (adResult & 0xfff8) | (v & 7); if (v & 8) ad (v & 7); break; case 0x04: hsoTime = uint16_t ((hsoTime & 0xff00) | v); break;
        case 0x05: hsoTime = uint16_t ((hsoTime & 0xff) | v << 8); for (auto& c : cam) if (! c.on) { c = { hsoCommand, hsoTime, until (hsoCommand & 64 ? 2 : 1, hsoTime), true }; event = std::min (event, c.at); break; } break;
        case 0x06: hsoCommand = v; break; case 0x07: txByte = v; txAt = std::max (txAt, clock) + 3840; event = std::min (event, txAt); break; case 0x08: PSW = uint16_t ((PSW & 0xff00) | v); check_irq(); break; case 0x09: pending_irq = v; check_irq(); break;
        case 0x0f: p1 = v; break; case 0x10: p2 = v; break; case 0x11: spcon = v; break; case 0x15: ioc0 = v; if (v & 2) base2 = clock; break; case 0x16: ioc1 = v; break; default: break;
    }
}
uint8_t Mcs96::addb (uint8_t v1, uint8_t v2, int c) { const uint16_t s = uint16_t (v1 + v2 + c); PSW &= ~(F_Z | F_N | F_C | F_V); if (! uint8_t (s)) PSW |= F_Z; else if (int8_t (s) < 0) PSW |= F_N; if (~(v1 ^ v2) & (v1 ^ s) & 0x80) { PSW |= F_V | F_VT; PSW ^= F_N; } if (s & 0xff00) PSW |= F_C; return uint8_t (s); }
uint16_t Mcs96::addw (uint16_t v1, uint16_t v2, int c) { const uint32_t s = uint32_t (v1) + v2 + uint32_t (c); PSW &= ~(F_Z | F_N | F_C | F_V); if (! uint16_t (s)) PSW |= F_Z; else if (int16_t (s) < 0) PSW |= F_N; if (~(v1 ^ v2) & (v1 ^ s) & 0x8000) { PSW |= F_V | F_VT; PSW ^= F_N; } if (s & 0xffff0000) PSW |= F_C; return uint16_t (s); }
uint8_t Mcs96::subb (uint8_t v1, uint8_t v2, int c) { const uint16_t d = uint16_t (v1 - v2 - c); PSW &= ~(F_N | F_V | F_Z | F_C); if (! uint8_t (d)) PSW |= F_Z; else if (int8_t (d) < 0) PSW |= F_N; if ((v1 ^ v2) & (v1 ^ d) & 0x80) { PSW |= F_V | F_VT; PSW ^= F_N; } if (! (d & 0xff00)) PSW |= F_C; return uint8_t (d); }
uint16_t Mcs96::subw (uint16_t v1, uint16_t v2, int c) { const uint32_t d = uint32_t (v1) - v2 - uint32_t (c); PSW &= ~(F_N | F_V | F_Z | F_C); if (! uint16_t (d)) PSW |= F_Z; else if (int16_t (d) < 0) PSW |= F_N; if ((v1 ^ v2) & (v1 ^ d) & 0x8000) { PSW |= F_V | F_VT; PSW ^= F_N; } if (! (d & 0xffff0000)) PSW |= F_C; return uint16_t (d); }
Mcs96::u32 Mcs96::shift (u32 value, unsigned width, unsigned count, shift_type kind)
{
    const u32 sign = u32 (1) << (width - 1), mask = u32 ((u64 (1) << width) - 1); PSW &= ~(F_Z | F_N | F_C | F_V | F_ST);
    if (kind == shift_type::LEFT)
    {
        if (count && count <= width && BIT (value, width - count)) PSW |= F_C;
        if (count) { const u32 top = count >= width ? value : value >> (width - count - 1), ones = count >= width ? mask : u32 ((u64 (1) << (count + 1)) - 1); if (count >= width ? value != 0 : top != 0 && top != ones) PSW |= F_V | F_VT; }
        value = count >= width ? 0 : (value << count) & mask;
    }
    else
    {
        if (count >= 2 && (value & u32 ((u64 (1) << std::min (count - 1, width)) - 1))) PSW |= F_ST; if (count && count <= width && BIT (value, count - 1)) PSW |= F_C;
        if (kind == shift_type::ARITHMETIC_RIGHT && (value & sign)) { if (count > width) PSW |= F_C; value = count >= width ? mask : u32 ((s64 (value) - (s64 (1) << width)) >> count) & mask; } else value = count >= width ? 0 : value >> count;
    }
    if (! value) PSW |= F_Z; else if (value & sign) PSW |= F_N; return value;
}
#include "Mcs96Ops.inc"
}
