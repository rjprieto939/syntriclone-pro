#include "Hd6303.h"

namespace rom90
{
namespace { enum : uint8_t { C = 1, V = 2, Z = 4, N = 8, I = 16, H = 32 };
// ciclos de cada instruccion en el HD6303 (tabla de MAME)
const uint8_t kCycles[256] = {
    4,1,4,4,1,1,1,1,1,1,1,1,1,1,1,1, 1,1,4,4,4,4,1,1,2,2,4,1,4,4,4,4, 3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3, 1,1,3,3,1,1,4,4,4,5,1,10,5,7,9,12,
    1,4,4,1,1,4,1,1,1,1,1,4,1,1,4,1, 1,4,4,1,1,4,1,1,1,1,1,4,1,1,4,1, 6,7,7,6,6,7,6,6,6,6,6,5,6,4,3,5, 6,6,6,6,6,6,6,6,6,6,6,4,6,4,3,5,
    2,2,2,3,2,2,2,4,2,2,2,2,3,5,3,4, 3,3,3,4,3,3,3,3,3,3,3,3,4,5,4,4, 4,4,4,5,4,4,4,4,4,4,4,4,5,5,5,5, 4,4,4,5,4,4,4,4,4,4,4,4,5,6,5,5,
    2,2,2,3,2,2,2,4,2,2,2,2,3,4,3,4, 3,3,3,4,3,3,3,3,3,3,3,3,4,4,4,4, 4,4,4,5,4,4,4,4,4,4,4,4,5,5,5,5, 4,4,4,5,4,4,4,4,4,4,4,4,5,5,5,5 }; }

void Hd6303::reset()
{
    cc = 0xd0; halted = false; sp = 0; frc = 0; oc1 = oc2 = 0xffff; tcsr = tcsr2 = pend1 = pend2 = tcsr3 = 0; t2 = 0; tcon = 0xff; t2frac = 0; tout3 = false;
    rmcr = 0; trcsr = 0x20; rdr = 0; rRdrf = rOrfe = rTdre = false; rxAt = txAt = 0; sending = false; rcr = uint8_t ((rcr & 0x80) | 0x7c); p2 = ddr2 = p6 = ddr6 = 0; irq1 = irq2 = false; rx.clear(); cycles = 0; pc = rd16 (0xfffe);
}
uint8_t Hd6303::rd (uint16_t ad) { if (ad < 0x20) return io (uint8_t (ad)); if (ad >= 0x40 && ad < 0x100) return ram[size_t (ad - 0x40)]; return read (ad); }
void Hd6303::wr (uint16_t ad, uint8_t v) { if (ad < 0x20) ioW (uint8_t (ad), v); else if (ad >= 0x40 && ad < 0x100) ram[size_t (ad - 0x40)] = v; else write (ad, v); }

void Hd6303::port2()
{
    if (! out2) return; uint8_t d = ddr2; if (tcsr2 & 1) d |= 2; if (tcsr2 & 2) d |= 0x20; uint8_t v = uint8_t ((p2 & d) | ~d);
    if (tcsr3 & 0x0c) v = uint8_t ((v & 0xbf) | (tout3 ? 0x40 : 0)); out2 (v);
}
uint8_t Hd6303::io (uint8_t r)
{
    switch (r)
    {
        case 0x03: return uint8_t (((in2 ? in2() : 0xff) & ~ddr2) | (p2 & ddr2));
        case 0x08: pend1 = 0; return tcsr;
        case 0x09: if (! (pend1 & 0x20)) tcsr &= uint8_t (~0x20); frcLatch = uint8_t (frc); return uint8_t (frc >> 8);
        case 0x0a: return uint8_t (frc);
        case 0x0b: return uint8_t (oc1 >> 8); case 0x0c: return uint8_t (oc1);
        case 0x0d: if (! (pend1 & 0x80)) tcsr &= uint8_t (~0x80); return uint8_t (icr >> 8);
        case 0x0e: return uint8_t (icr);
        case 0x0f: pend1 &= uint8_t (~0xc0); pend2 = 0; return uint8_t (tcsr2 | (tcsr & 0xc0) | 0x10);
        case 0x10: return rmcr;
        case 0x11: if (trcsr & 0x20) rTdre = true; if (trcsr & 0x40) rOrfe = true; if (trcsr & 0x80) rRdrf = true; return trcsr;
        case 0x12: if (rOrfe) { rOrfe = false; trcsr &= uint8_t (~0x40); } if (rRdrf) { rRdrf = false; trcsr &= uint8_t (~0x80); } return rdr;
        case 0x14: return uint8_t (rcr | 0x30);
        case 0x15: { uint8_t v = in5 ? in5() : 0xff; if (irq1) v &= 0xfe; if (irq2) v &= 0xfd; return v; }
        case 0x17: return uint8_t (((in6 ? in6() : 0xff) & ~ddr6) | (p6 & ddr6));
        case 0x19: return uint8_t (oc2 >> 8); case 0x1a: return uint8_t (oc2);
        case 0x1b: return tcsr3; case 0x1d: return t2;
        default: return 0xff;
    }
}
void Hd6303::ioW (uint8_t r, uint8_t v)
{
    switch (r)
    {
        case 0x01: ddr2 = uint8_t ((v & 2 ? 0xfe : 0) | (v & 1)); port2(); break;
        case 0x03: p2 = v; port2(); break;
        case 0x08: tcsr = uint8_t ((v & 0x1f) | (tcsr & 0xe0)); pend1 &= tcsr; break;
        case 0x09: frcLatch = v; frc = 0xfff8; break;
        case 0x0a: frc = uint16_t (frcLatch << 8 | v); break;
        case 0x0b: if (! (pend1 & 0x40)) tcsr &= uint8_t (~0x40); oc1 = uint16_t ((oc1 & 0xff) | v << 8); break;
        case 0x0c: if (! (pend1 & 0x40)) tcsr &= uint8_t (~0x40); oc1 = uint16_t ((oc1 & 0xff00) | v); break;
        case 0x0f: tcsr2 = uint8_t ((v & 0x0f) | (tcsr2 & 0x20)); pend2 &= tcsr2; break;
        case 0x10: rmcr = v; break;
        case 0x11: trcsr = uint8_t ((trcsr & 0xe0) | (v & 0x1f)); break;
        case 0x13: if (rTdre) { rTdre = false; trcsr &= uint8_t (~0x20); } tdr = v; break;
        case 0x14: rcr = v; break;
        case 0x16: ddr6 = v; if (out6) out6 (uint8_t ((p6 & ddr6) | ~ddr6)); break;
        case 0x17: p6 = v; if (out6) out6 (uint8_t ((p6 & ddr6) | ~ddr6)); break;
        case 0x19: if (! (pend2 & 0x20)) tcsr2 &= uint8_t (~0x20); oc2 = uint16_t ((oc2 & 0xff) | v << 8); break;
        case 0x1a: if (! (pend2 & 0x20)) tcsr2 &= uint8_t (~0x20); oc2 = uint16_t ((oc2 & 0xff00) | v); break;
        case 0x1b: tcsr3 = uint8_t (v & (0x5f | (tcsr3 & 0x80))); if (! (v & 0x10)) tout3 = false; port2(); break;
        case 0x1c: tcon = v; break; case 0x1d: t2 = v; break;
        default: break;
    }
}
void Hd6303::setTin (bool level) { if (level == tin) return; tin = level; if (level != bool (tcsr & 2)) return; tcsr |= 0x80; pend1 |= 0x80; icr = frc; }
void Hd6303::timers (int n)
{
    if (tcsr3 & 0x10)
    {
        static constexpr int div[4] = { 1, 8, 128, 0 }; if (const int d = div[tcsr3 & 3]) for (t2frac += n; t2frac >= d; t2frac -= d)
            if (++t2 == uint8_t (tcon + 1)) { t2 = 0; if (tcsr3 & 8) tout3 = (tcsr3 & 4) != 0; else if (tcsr3 & 4) tout3 = ! tout3; if (tcsr3 & 0x0c) port2(); tcsr3 |= 0x80; }
    }
    // el contador pasa por OCR1 / OCR2 / 0
    const uint32_t from = frc, to = from + uint32_t (n); auto hit = [&] (uint16_t w) { const uint32_t t = w <= from ? w + 0x10000u : w; return t <= to; };
    if (hit (oc1)) { tcsr |= 0x40; pend1 |= 0x40; if (tcsr2 & 1) { p2 = uint8_t ((p2 & ~2) | (tcsr & 1) << 1); port2(); } }
    if (hit (oc2)) { tcsr2 |= 0x20; pend2 |= 0x20; if (tcsr2 & 2) { p2 = uint8_t ((p2 & ~0x20) | (tcsr2 & 4 ? 0x20 : 0)); port2(); } }
    if (to > 0xffff) { tcsr |= 0x20; pend1 |= 0x20; } frc = uint16_t (to);
    // serie: bytes enteros
    if (rxAt > 0) rxAt -= n;
    if (rxAt <= 0 && ! rx.empty() && (trcsr & 8) && ! (trcsr & 0x80)) { rdr = rx.front(); rx.pop_front(); trcsr |= 0x80; rRdrf = false; rxAt = byteCycles; }
    if (sending) { if ((txAt -= n) <= 0) { sending = false; if (serialOut) serialOut (sendByte); } }
    if (! sending && (trcsr & 2) && ! (trcsr & 0x20)) { sending = true; sendByte = tdr; trcsr |= 0x20; txAt = byteCycles; }
}
uint16_t Hd6303::pending()
{
    if (irq1 && (rcr & 1)) return 0xfff8; if ((tcsr & 0x90) == 0x90) return 0xfff6; if ((tcsr & 0x48) == 0x48 || (tcsr2 & 0x28) == 0x28) return 0xfff4; if ((tcsr & 0x24) == 0x24) return 0xfff2;
    if ((tcsr3 & 0xc0) == 0xc0) return 0xffec; if (irq2 && (rcr & 2)) return 0xffea; if (((trcsr & 0x10) && (trcsr & 0xc0)) || ((trcsr & 0x24) == 0x24)) return 0xfff0; return 0;
}
void Hd6303::pushAll() { push16 (pc); push16 (x); push (a); push (b); push (cc); }
void Hd6303::interrupt (uint16_t v) { pushAll(); cc |= I; pc = rd16 (v); }

uint8_t Hd6303::add (uint8_t l, uint8_t r, int c) { const int s = l + r + c; flag (H, (l ^ r ^ s) & 0x10); flag (V, (l ^ s) & (r ^ s) & 0x80); flag (C, s > 255); nz8 (uint8_t (s)); return uint8_t (s); }
uint8_t Hd6303::sub (uint8_t l, uint8_t r, int c) { const int s = l - r - c; flag (V, (l ^ r) & (l ^ s) & 0x80); flag (C, s < 0); nz8 (uint8_t (s)); return uint8_t (s); }
uint16_t Hd6303::sub16 (uint16_t l, uint16_t r) { const int s = l - r; flag (V, (l ^ r) & (l ^ s) & 0x8000); flag (C, s < 0); nz16 (uint16_t (s)); return uint16_t (s); }
uint16_t Hd6303::add16 (uint16_t l, uint16_t r) { const int s = l + r; flag (V, (l ^ s) & (r ^ s) & 0x8000); flag (C, s > 0xffff); nz16 (uint16_t (s)); return uint16_t (s); }
uint8_t Hd6303::rmw (int op, uint8_t v)
{
    const bool c = cc & C; uint8_t r = v;
    auto shift = [&] (bool out) { flag (C, out); nz8 (r); flag (V, bool (r & 0x80) != out); };
    switch (op)
    {
        case 0: r = uint8_t (-v); nz8 (r); flag (V, r == 0x80); flag (C, r != 0); break;
        case 3: r = uint8_t (~v); nz8 (r); flag (V, false); flag (C, true); break;
        case 4: r = uint8_t (v >> 1); shift (v & 1); break;
        case 6: r = uint8_t (v >> 1 | (c ? 0x80 : 0)); shift (v & 1); break;
        case 7: r = uint8_t (v >> 1 | (v & 0x80)); shift (v & 1); break;
        case 8: r = uint8_t (v << 1); shift (v & 0x80); break;
        case 9: r = uint8_t (v << 1 | (c ? 1 : 0)); shift (v & 0x80); break;
        case 10: r = uint8_t (v - 1); nz8 (r); flag (V, r == 0x7f); break;
        case 12: r = uint8_t (v + 1); nz8 (r); flag (V, r == 0x80); break;
        case 13: nz8 (v); flag (V, false); flag (C, false); break;
        case 15: r = 0; nz8 (0); flag (V, false); flag (C, false); break;
        default: break;
    }
    return r;
}
bool Hd6303::branch (int k) const
{
    const bool c = cc & C, v = cc & V, z = cc & Z, n = cc & N; bool r = false;
    switch (k >> 1) { case 0: r = true; break; case 1: r = ! (c || z); break; case 2: r = ! c; break; case 3: r = ! z; break; case 4: r = ! v; break; case 5: r = ! n; break; case 6: r = n == v; break; case 7: r = ! (z || n != v); break; }
    return r != bool (k & 1);
}
int Hd6303::step()
{
    int n = 0;
    if (const uint16_t v = pending()) { if (! (cc & I)) { if (halted) { halted = false; } interrupt (v); n = 12; timers (n); cycles += uint64_t (n); return n; } halted = false; }
    if (halted) { timers (4); cycles += 4; return 4; }
    const uint8_t op = fetch(); n = kCycles[op];
    auto trap = [&] { ++traps; pc = uint16_t (pc - 1); interrupt (0xffee); };
    if (op < 0x20) switch (op)
    {
        case 0x01: break;
        case 0x04: { const uint16_t d = uint16_t (a << 8 | b), r = uint16_t (d >> 1); flag (C, d & 1); nz16 (r); flag (V, d & 1); a = uint8_t (r >> 8); b = uint8_t (r); break; }
        case 0x05: { const uint16_t d = uint16_t (a << 8 | b), r = uint16_t (d << 1); flag (C, d & 0x8000); nz16 (r); flag (V, bool (r & 0x8000) != bool (d & 0x8000)); a = uint8_t (r >> 8); b = uint8_t (r); break; }
        case 0x06: cc = uint8_t (a | 0xc0); break; case 0x07: a = cc; break; case 0x08: ++x; flag (Z, x == 0); break; case 0x09: --x; flag (Z, x == 0); break;
        case 0x0a: flag (V, false); break; case 0x0b: flag (V, true); break; case 0x0c: flag (C, false); break; case 0x0d: flag (C, true); break; case 0x0e: flag (I, false); break; case 0x0f: flag (I, true); break;
        case 0x10: a = sub (a, b, 0); break; case 0x11: sub (a, b, 0); break; case 0x16: b = a; nz8 (b); flag (V, false); break; case 0x17: a = b; nz8 (a); flag (V, false); break;
        case 0x18: { const uint16_t t = x; x = uint16_t (a << 8 | b); a = uint8_t (t >> 8); b = uint8_t (t); break; }
        case 0x19: { int k = 0; const int lo = a & 15, hi = a & 0xf0; if (lo > 9 || (cc & H)) k |= 6; if (hi > 0x80 && lo > 9) k |= 0x60; if (hi > 0x90 || (cc & C)) k |= 0x60; const int t = a + k; flag (V, false); nz8 (uint8_t (t)); if (t & 0x100) flag (C, true); a = uint8_t (t); break; }
        case 0x1a: halted = true; break; case 0x1b: a = add (a, b, 0); break;
        default: trap(); break;
    }
    else if (op < 0x30) { const auto o = int8_t (fetch()); if (branch (op & 15)) pc = uint16_t (pc + o); }
    else if (op < 0x40) switch (op)
    {
        case 0x30: x = uint16_t (sp + 1); break; case 0x31: ++sp; break; case 0x32: a = pull(); break; case 0x33: b = pull(); break; case 0x34: --sp; break; case 0x35: sp = uint16_t (x - 1); break;
        case 0x36: push (a); break; case 0x37: push (b); break; case 0x38: x = pull16(); break; case 0x39: pc = pull16(); break; case 0x3a: x = uint16_t (x + b); break;
        case 0x3b: cc = uint8_t (pull() | 0xc0); b = pull(); a = pull(); x = pull16(); pc = pull16(); break;
        case 0x3c: push16 (x); break; case 0x3d: { const uint16_t r = uint16_t (a * b); a = uint8_t (r >> 8); b = uint8_t (r); flag (C, r & 0x80); break; }
        case 0x3e: halted = true; break; case 0x3f: interrupt (0xfffa); break; default: break;
    }
    else if (op < 0x60) { const int k = op & 15; if (k == 1 || k == 2 || k == 5 || k == 11 || k == 14) trap(); else { auto& r = op < 0x50 ? a : b; r = rmw (k, r); } }
    else if (op < 0x80)
    {
        const int k = op & 15; const bool idx = op < 0x70;
        if (k == 1 || k == 2 || k == 5 || k == 11)       // AIM, OIM, EIM, TIM
        {
            const uint8_t im = fetch(); const uint16_t ad = uint16_t (fetch() + (idx ? x : 0)); uint8_t m = rd (ad); m = k == 2 ? uint8_t (m | im) : k == 5 ? uint8_t (m ^ im) : uint8_t (m & im); nz8 (m); flag (V, false); if (k != 11) wr (ad, m);
        }
        else
        {
            const uint16_t ad = idx ? uint16_t (x + fetch()) : fetch16(); if (k == 14) pc = ad; else if (k == 13) rmw (k, rd (ad)); else if (k == 15) { rmw (k, 0); wr (ad, 0); } else wr (ad, rmw (k, rd (ad)));
        }
    }
    else
    {
        const int k = op & 15, mode = op >> 4 & 3; const bool B = op & 0x40; auto& r = B ? b : a;
        const bool wide = k == 3 || k == 12 || k == 14; uint16_t ad = 0;
        if (op == 0x8d) { const auto o = int8_t (fetch()); push16 (pc); pc = uint16_t (pc + o); }
        else if (mode == 0 && (k == 7 || k == 13 || k == 15)) trap();
        else
        {
            if (mode == 0) { ad = pc; pc = uint16_t (pc + (wide ? 2 : 1)); } else ad = mode == 1 ? fetch() : mode == 2 ? uint16_t (x + fetch()) : fetch16();
            auto logic = [&] (uint8_t v) { nz8 (v); flag (V, false); return v; };
            switch (k)
            {
                case 0: r = sub (r, rd (ad), 0); break; case 1: sub (r, rd (ad), 0); break; case 2: r = sub (r, rd (ad), cc & C); break;
                case 3: { const uint16_t m = rd16 (ad), d = uint16_t (a << 8 | b), s = B ? add16 (d, m) : sub16 (d, m); a = uint8_t (s >> 8); b = uint8_t (s); break; }
                case 4: r = logic (r & rd (ad)); break; case 5: logic (r & rd (ad)); break; case 6: r = logic (rd (ad)); break; case 7: logic (r); wr (ad, r); break;
                case 8: r = logic (r ^ rd (ad)); break; case 9: r = add (r, rd (ad), cc & C); break; case 10: r = logic (r | rd (ad)); break; case 11: r = add (r, rd (ad), 0); break;
                case 12: if (B) { const uint16_t m = rd16 (ad); a = uint8_t (m >> 8); b = uint8_t (m); nz16 (m); flag (V, false); } else sub16 (x, rd16 (ad)); break;
                case 13: if (B) { const uint16_t d = uint16_t (a << 8 | b); nz16 (d); flag (V, false); wr16 (ad, d); } else { push16 (pc); pc = ad; } break;
                case 14: { const uint16_t m = rd16 (ad); if (B) x = m; else sp = m; nz16 (m); flag (V, false); break; }
                case 15: { const uint16_t m = B ? x : sp; nz16 (m); flag (V, false); wr16 (ad, m); break; }
            }
        }
    }
    timers (n); cycles += uint64_t (n); return n;
}
}
