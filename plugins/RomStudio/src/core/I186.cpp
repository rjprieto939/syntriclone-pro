#include "I186.h"

namespace rom90
{
void I186::reset() { for (auto& t : timer) t = {}; for (auto& d : dma) d = {}; request = inService = 0; priority = 7; tcu = dmaCon[0] = dmaCon[1] = 15; for (auto& e : ext) e = 15; lines = timers = 0; prescale = 0; t1 = 0; cpu.irq = false; }
// bits: 0 temporizadores, 2-3 DMA, 4-7 INT0 a INT3
int I186::best (int& bit) const
{
    int top = 8; bit = -1; for (int i : { 0, 2, 3, 4, 5, 6, 7 }) { const bool want = i == 0 ? timers != 0 : bool (request >> i & 1); const int c = con (i), p = c & 7; if (want && ! (c & 8) && p < top && p <= priority) { top = p; bit = i; } }
    if (bit < 0) return -1; for (int i : { 0, 2, 3, 4, 5, 6, 7 }) if ((inService >> i & 1) && (con (i) & 7) <= top) return -1; return top;
}
void I186::update() { int b; cpu.irq = best (b) >= 0; }
int I186::take()
{
    int b; if (best (b) < 0) { cpu.irq = false; return -1; } inService |= uint16_t (1 << b); int v = 0;
    if (b == 0) { const int n = timers & 1 ? 0 : timers & 2 ? 1 : 2; timers &= uint8_t (~(1 << n)); v = n == 0 ? 8 : 0x11 + n; } else { if (b < 4 || ! (ext[b - 4] & 16)) request &= uint16_t (~(1 << b)); v = b < 4 ? 8 + b : 8 + b; } update(); return v;
}
void I186::bump (int n)
{
    auto& t = timer[n]; ++t.count; const bool useB = (t.control & 2) && (t.control & 0x1000); if (t.count != (useB ? t.b : t.a)) return; t.count = 0; t.control |= 0x20; if (t.control & 0x2000) { timers |= uint8_t (1 << n); update(); }
    if (n == 2) for (int i = 0; i < 2; ++i) { if ((timer[i].control & 0x800c) == 0x8008) bump (i); if ((dma[i].control & 0x12) == 0x12) transfer (i); }
    if ((t.control & 2) && ! useB) t.control |= 0x1000; else { t.control &= uint16_t (~0x1000); if (! (t.control & 1)) t.control &= 0x7fff; }
}
void I186::advance (int cycles)
{
    prescale += cycles; for (; prescale >= 4; prescale -= 4) { for (int i = 0; i < 2; ++i) if ((timer[i].control & 0x800c) == 0x8000) bump (i); if (timer[2].control & 0x8000) bump (2); }
    if ((timer[1].control & 0x8004) == 0x8004) for (t1 += cycles * timer1Clock; t1 >= 1; t1 -= 1) bump (1);
    for (int i = 0; i < 2; ++i) if (dma[i].control & 2) { if ((dma[i].control & 0xc0) == 0 && ! (dma[i].control & 16)) for (int k = 0; k < 4 && (dma[i].control & 2); ++k) transfer (i); else if (dma[i].drq) transfer (i); }
}
void I186::transfer (int ch)
{
    auto& d = dma[ch]; const bool w = d.control & 1; const int k = w ? 2 : 1; uint16_t v = 0; const bool refresh = (d.control & 0x9010) == 0x9010;   // memoria sobre si misma al ritmo del temporizador 2: refresco de la RAM, no mueve nada
    if (refresh) {} else if (d.control & 0x1000) v = w ? cpu.rw (d.src) : cpu.rb (d.src); else v = in (uint16_t (d.src), w); if (refresh) {} else if (d.control & 0x8000) { if (w) cpu.ww (d.dst, v); else cpu.wb (d.dst, uint8_t (v)); } else out (uint16_t (d.dst), v, w);
    switch (d.control >> 13 & 3) { case 1: d.dst += uint32_t (k); break; case 2: d.dst -= uint32_t (k); break; default: break; } switch (d.control >> 10 & 3) { case 1: d.src += uint32_t (k); break; case 2: d.src -= uint32_t (k); break; default: break; }
    if (--d.count == 0) { if ((d.control & 0x200) || (d.control & 0xc0) == 0) d.control &= uint16_t (~2); if (d.control & 0x100) { request |= uint16_t (4 << ch); update(); } }
}
uint16_t I186::read (uint16_t p)
{
    p &= 0xfe; if (p >= 0x50 && p < 0x68) { const auto& t = timer[(p - 0x50) >> 3]; switch (p & 6) { case 0: return t.count; case 2: return t.a; case 4: return t.b; default: return t.control; } }
    if (p >= 0xc0 && p < 0xe0) { const auto& d = dma[(p - 0xc0) >> 4]; switch (p & 14) { case 0: return uint16_t (d.src); case 2: return uint16_t (d.src >> 16); case 4: return uint16_t (d.dst); case 6: return uint16_t (d.dst >> 16); case 8: return d.count; case 10: return d.control; default: return 0; } }
    switch (p) { case 0x24: { const int v = take(); return v < 0 ? 0 : uint16_t (0x8000 | v); } case 0x26: { int b; return best (b) < 0 ? 0 : uint16_t (0x8000 | (b == 0 ? 8 : 8 + b)); } case 0x28: { uint16_t m = 0; for (int i : { 0, 2, 3, 4, 5, 6, 7 }) if (con (i) & 8) m |= uint16_t (1 << i); return m; } case 0x2a: return priority; case 0x2c: return inService; case 0x2e: return uint16_t ((request & 0xfc) | (timers ? 1 : 0)); case 0x30: return timers; case 0x32: return tcu; case 0x34: case 0x36: return dmaCon[(p - 0x34) >> 1]; case 0x38: case 0x3a: case 0x3c: case 0x3e: return ext[(p - 0x38) >> 1]; case 0xfe: return 0x20ff; default: return 0; }
}
void I186::write (uint16_t p, uint16_t v)
{
    p &= 0xfe; if (p >= 0x50 && p < 0x68) { auto& t = timer[(p - 0x50) >> 3]; const bool two = p >= 0x60; switch (p & 6) { case 0: t.count = v; break; case 2: t.a = v; break; case 4: t.b = v; break; default: { const uint16_t keep = two ? 0x1fde : 0x1fc0; uint16_t c = uint16_t ((v & ~keep) | (t.control & keep)); if (! (v & 0x4000)) c = uint16_t ((c & 0x7fff) | (t.control & 0x8000)); if (! (v & 0x20)) c &= uint16_t (~0x20); else c |= 0x20; c &= uint16_t (~0x4000); if (! (c & 2)) c &= uint16_t (~0x1000); t.control = c; } } return; }
    if (p >= 0xc0 && p < 0xe0) { auto& d = dma[(p - 0xc0) >> 4]; switch (p & 14) { case 0: d.src = (d.src & 0xf0000) | v; break; case 2: d.src = (d.src & 0xffff) | uint32_t (v & 15) << 16; break; case 4: d.dst = (d.dst & 0xf0000) | v; break; case 6: d.dst = (d.dst & 0xffff) | uint32_t (v & 15) << 16; break; case 8: d.count = v; break; case 10: if (! (v & 4)) v = uint16_t ((v & ~2) | (d.control & 2)); d.control = uint16_t (v & ~4); break; default: break; } return; }
    switch (p)
    {
        case 0x22: if (v & 0x8000) { int top = 8, bit = -1; for (int i : { 0, 2, 3, 4, 5, 6, 7 }) if ((inService >> i & 1) && (con (i) & 7) < top) { top = con (i) & 7; bit = i; } if (bit >= 0) inService &= uint16_t (~(1 << bit)); } else { const int k = v & 31; inService &= uint16_t (~(1 << (k == 8 || k == 0x12 || k == 0x13 ? 0 : k - 8))); } break;
        case 0x28: for (int i : { 0, 2, 3, 4, 5, 6, 7 }) { auto& c = i == 0 ? tcu : i < 4 ? dmaCon[i - 2] : ext[i - 4]; c = uint16_t ((c & ~8) | (v >> i & 1) << 3); } break; case 0x2a: priority = v & 7; break; case 0x2c: inService = v; break; case 0x2e: request = uint16_t ((request & ~0xc) | (v & 0xc)); break; case 0x30: timers = v & 7; break; case 0x32: tcu = v; break; case 0x34: case 0x36: dmaCon[(p - 0x34) >> 1] = v; break; case 0x38: case 0x3a: case 0x3c: case 0x3e: ext[(p - 0x38) >> 1] = v; break; default: break;
    }
    update();
}
}
