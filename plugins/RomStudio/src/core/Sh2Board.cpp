#include "TritonMachine.h"
#include <algorithm>

namespace rom90
{
namespace { uint16_t g16 (const uint8_t* p) { return (uint16_t) (p[0] << 8 | p[1]); } uint32_t g32 (const uint8_t* p) { return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 8 | p[3]; } void p16 (uint8_t* p, uint32_t v) { p[0] = (uint8_t) (v >> 8); p[1] = (uint8_t) v; } void p32 (uint8_t* p, uint32_t v) { p16 (p, v >> 16); p16 (p + 2, v); } }

Sh2Board::Sh2Board() : rom (0x40000, 0xff), flash (0x400000, 0xff), dram (0x1000000, 0) {}

void Sh2Board::resetCpu()
{
    io.fill (0); std::fill (std::begin (r), std::end (r), 0u); gbr = vbr = pr = mach = macl = 0; sr = 0xf0; pins = isr = 0; icr = 0; nmiPending = hold = sleeping = false; dirty = true; fstate = fstatus = 0; for (auto& m : mtu) m = {}; for (auto& t : mtu) std::fill (std::begin (t.tgr), std::end (t.tgr), (uint16_t) 0xffff); tstr = 0; std::memset (cmt, 0, sizeof cmt); cmt[0][2] = cmt[1][2] = 0xffff; cmstr = 0; cmtPre[0] = cmtPre[1] = 0; for (auto& s : sci) s = {}; adLeft = 0; std::memset (adr, 0, sizeof adr); pc = g32 (rom.data()); r[15] = g32 (rom.data() + 4);
}

// ---------------------------------------------------------------- memoria
uint16_t Sh2Board::fetch (uint32_t a) { if (a < 0x40000) return g16 (&rom[a & ~1u]); if (a >= 0x400000 && a < 0x800000) return g16 (&flash[a & 0x3ffffe]); if (a >= 0x1000000 && a < 0x2000000) return g16 (&dram[a & 0xfffffe]); return rd16 (a); }
uint32_t Sh2Board::flashR (uint32_t a) { const uint32_t o = a & 0x3ffffc; if (fstatus == 1) return 0x00800080; if (fstatus == 2) { switch (o >> 2 & 3) { case 0: return 0x00c200c2; case 1: return 0x00f100f1; default: return 0; } } return g32 (&flash[o]); }
void Sh2Board::flashW (uint32_t a, uint32_t v)
{
    // dos MX29F1610 en paralelo: las ordenes llegan iguales a los dos
    const uint32_t w = (a & 0x3ffffc) >> 2, c = v & 0xff; const auto unlocked = w & 0x7fff;
    if (fstate == 10) { p32 (&flash[a & 0x3ffffc], g32 (&flash[a & 0x3ffffc]) & v); flashDirty = true; if ((w & 63) == 63) { fstate = 0; fstatus = 1; } return; }
    if (c == 0xf0 || c == 0xff) { fstate = fstatus = 0; return; } if (fstate == 0 && unlocked == 0x5555 && c == 0xaa) { fstate = 1; return; } if (fstate == 1 && unlocked == 0x2aaa && c == 0x55) { fstate = 2; return; }
    if (fstate == 2 && unlocked == 0x5555) { fstate = 0; if (c == 0x90) fstatus = 2; else if (c == 0x70) fstatus = 1; else if (c == 0x50) fstatus = 1; else if (c == 0xa0) { fstate = 10; fstatus = 1; } else if (c == 0x80) fstate = 3; return; }
    if (fstate == 3 && c == 0xaa) { fstate = 4; return; } if (fstate == 4 && c == 0x55) { fstate = 5; return; }
    if (fstate == 5) { if (c == 0x30) { std::memset (&flash[a & 0x3c0000], 0xff, 0x40000); flashDirty = true; } fstate = 0; fstatus = 1; return; } fstate = 0;
}
uint8_t Sh2Board::rd8 (uint32_t a) { if (a >= 0x1000000 && a < 0x2000000) return dram[a & 0xffffff]; if (a < 0x40000) return rom[a]; if (a >= 0x400000 && a < 0x800000) return fstatus ? (uint8_t) (flashR (a) >> (24 - 8 * (a & 3))) : flash[a & 0x3fffff]; if (a >= 0xfffff000) return chip[a & 0xfff]; if (a >= 0xffff8000 && a < 0xffff8800) return ioR (a & 0x7ff); ++cycles; return busR (a); }
uint16_t Sh2Board::rd16 (uint32_t a) { a &= ~1u; if (a >= 0x1000000 && a < 0x2000000) return g16 (&dram[a & 0xffffff]); if (a < 0x40000) return g16 (&rom[a]); if (a >= 0x400000 && a < 0x800000) return fstatus ? (uint16_t) (flashR (a) >> (16 - 8 * (a & 2))) : g16 (&flash[a & 0x3fffff]); if (a >= 0xfffff000) return g16 (&chip[a & 0xfff]); if (a >= 0xffff8000 && a < 0xffff8800) return ioR16 (a & 0x7ff); ++cycles; return busR16 (a); }
uint32_t Sh2Board::rd32 (uint32_t a) { a &= ~3u; if (a >= 0x1000000 && a < 0x2000000) return g32 (&dram[a & 0xffffff]); if (a < 0x40000) return g32 (&rom[a]); if (a >= 0x400000 && a < 0x800000) return flashR (a); if (a >= 0xfffff000) return g32 (&chip[a & 0xfff]); const uint32_t h = rd16 (a); return h << 16 | rd16 (a + 2); }
void Sh2Board::wr8 (uint32_t a, uint8_t v) { if (a >= 0x1000000 && a < 0x2000000) { dram[a & 0xffffff] = v; return; } if (a >= 0xfffff000) { chip[a & 0xfff] = v; return; } if (a >= 0xffff8000 && a < 0xffff8800) { ioW (a & 0x7ff, v); return; } if (a < 0x800000) return; ++cycles; busW (a, v); }
void Sh2Board::wr16 (uint32_t a, uint16_t v) { a &= ~1u; if (a >= 0x1000000 && a < 0x2000000) { p16 (&dram[a & 0xffffff], v); return; } if (a >= 0xfffff000) { p16 (&chip[a & 0xfff], v); return; } if (a >= 0xffff8000 && a < 0xffff8800) { ioW16 (a & 0x7ff, v); return; } if (a < 0x800000) return; ++cycles; busW16 (a, v); }
void Sh2Board::wr32 (uint32_t a, uint32_t v) { a &= ~3u; if (a >= 0x1000000 && a < 0x2000000) { p32 (&dram[a & 0xffffff], v); return; } if (a >= 0xfffff000) { p32 (&chip[a & 0xfff], v); return; } if (a >= 0xffff8000 && a < 0xffff8800) { ioW32 (a & 0x7ff, v); return; } if (a >= 0x400000 && a < 0x800000) { flashW (a, v); return; } if (a < 0x400000) return; wr16 (a, (uint16_t) (v >> 16)); wr16 (a + 2, (uint16_t) v); }

// ---------------------------------------------------------------- perifericos del SH7043
namespace { struct MtuAt { int c, reg; };       // reg: 0 tcr 1 tmdr 2/3 tior 4 tier 5 tsr 6 cnt 8.. tgr
MtuAt mtuAt (uint32_t a) { if (a >= 0x260 && a < 0x270) return { 0, (int) (a - 0x260) }; if (a >= 0x280 && a < 0x28c) return { 1, (int) (a - 0x280) }; if (a >= 0x2a0 && a < 0x2ac) return { 2, (int) (a - 0x2a0) }; switch (a) { case 0x200: return { 3, 0 }; case 0x201: return { 4, 0 }; case 0x208: return { 3, 4 }; case 0x209: return { 4, 4 }; case 0x22c: return { 3, 5 }; case 0x22d: return { 4, 5 }; case 0x210: case 0x211: return { 3, (int) (6 + a - 0x210) }; case 0x212: case 0x213: return { 4, (int) (6 + a - 0x212) }; default: break; } if (a >= 0x218 && a < 0x21c) return { 3, (int) (8 + a - 0x218) }; if (a >= 0x21c && a < 0x220) return { 4, (int) (8 + a - 0x21c) }; if (a >= 0x224 && a < 0x228) return { 3, (int) (12 + a - 0x224) }; if (a >= 0x228 && a < 0x22c) return { 4, (int) (12 + a - 0x228) }; return { -1, 0 }; } }

uint8_t Sh2Board::ioR (uint32_t a)
{
    if (a >= 0x1a0 && a < 0x1c0) { auto& s = sci[a >> 4 & 1]; switch (a & 15) { case 0: return s.smr; case 1: return s.brr; case 2: return s.scr; case 3: return s.tdr; case 4: return s.ssr; case 5: return s.rdr; default: return 0; } }
    if (a >= 0x200 && a < 0x2c0) { if (a == 0x240) return tstr; const auto m = mtuAt (a); if (m.c < 0) return io[a]; auto& t = mtu[m.c]; switch (m.reg) { case 0: return t.tcr; case 4: return t.tier; case 5: return t.tsr; case 6: return (uint8_t) (t.cnt >> 8); case 7: return (uint8_t) t.cnt; default: break; } if (m.reg >= 8) { const auto v = t.tgr[(m.reg - 8) / 2]; return (uint8_t) (m.reg & 1 ? v : v >> 8); } return io[a]; }
    if (a >= 0x380 && a < 0x400) return (uint8_t) (ioR16 (a & ~1u) >> (a & 1 ? 0 : 8)); if (a >= 0x400 && a < 0x410) return (uint8_t) (adr[(a - 0x400) / 2] >> (a & 1 ? 0 : 8)); if (a == 0x35a) return 0; if (a == 0x35b) return (uint8_t) (isr | (pins & ~icr)); return io[a];
}
uint16_t Sh2Board::ioR16 (uint32_t a)
{
    switch (a) {
        case 0x380: case 0x382: { const uint32_t d = reg32 (0x380), o = reg32 (0x384), v = (d & o) | (portAIn() & ~o); return (uint16_t) (a & 2 ? v : v >> 16); }
        case 0x390: { const uint16_t o = g16 (&io[0x394]); return (uint16_t) ((g16 (&io[a]) & o) | (portBIn() & ~o)); }
        case 0x3b0: { const uint16_t o = g16 (&io[0x3b4]); return (uint16_t) ((g16 (&io[a]) & o) | (portEIn() & ~o)); }
        case 0x3b2: { uint16_t v = 0; for (int i = 0; i < 8; ++i) if (adc (i) > 512) v |= (uint16_t) (1 << i); return v; }
        case 0x3d0: return cmstr; case 0x3d2: return cmt[0][0]; case 0x3d4: return cmt[0][1]; case 0x3d6: return cmt[0][2]; case 0x3d8: return cmt[1][0]; case 0x3da: return cmt[1][1]; case 0x3dc: return cmt[1][2]; default: break; }
    if (a >= 0x3f0 && a < 0x400) return (uint16_t) (adr[(a - 0x3f0) / 2] >> 6);
    if ((a >= 0x200 && a < 0x2c0) || (a >= 0x1a0 && a < 0x1c0) || a == 0x35a || (a >= 0x400 && a < 0x410)) return (uint16_t) (ioR (a) << 8 | ioR (a + 1)); return g16 (&io[a]);
}
void Sh2Board::ioW (uint32_t a, uint8_t v)
{
    if (a >= 0x1a0 && a < 0x1c0) { auto& s = sci[a >> 4 & 1]; switch (a & 15) { case 0: s.smr = v; break; case 1: s.brr = v; break; case 2: s.scr = v; if (! (v & 0x20)) s.ssr |= 0x84; break; case 3: s.tdr = v; break; case 4: s.ssr = (uint8_t) ((s.ssr & (v | 0x06)) | (v & 1)); if (! (s.ssr & 0x80)) { s.ssr &= (uint8_t) ~4; if (! s.sending && (s.scr & 0x20)) { s.shift = s.tdr; s.sending = true; s.txLeft = byteTime (s); s.ssr |= 0x80; } } break; default: break; } dirty = true; return; }
    if (a >= 0x200 && a < 0x2c0) { io[a] = v; dirty = true; if (a == 0x240) { tstr = v; return; } const auto m = mtuAt (a); if (m.c < 0) return; auto& t = mtu[m.c]; switch (m.reg) { case 0: t.tcr = v; break; case 4: t.tier = v; break; case 5: t.tsr &= v; break; case 6: t.cnt = (uint16_t) ((t.cnt & 0xff) | v << 8); break; case 7: t.cnt = (uint16_t) ((t.cnt & 0xff00) | v); break; default: if (m.reg >= 8) { auto& g = t.tgr[(m.reg - 8) / 2]; g = (uint16_t) (m.reg & 1 ? (g & 0xff00) | v : (g & 0xff) | v << 8); } break; } return; }
    if (a >= 0x348 && a < 0x358) { io[a] = v; dirty = true; return; } if (a == 0x358) { icr = (uint16_t) ((icr & 0xff) | v << 8); io[a] = v; return; } if (a == 0x359) { icr = (uint16_t) ((icr & 0xff00) | v); io[a] = v; dirty = true; return; } if (a == 0x35b) { isr &= v; dirty = true; return; } if (a == 0x35a) return;
    if (a == 0x3e0 || a == 0x410 || a == 0x411) { const uint8_t old = io[a]; io[a] = (uint8_t) ((v & 0x7f) | (old & v & 0x80)); if (v & 0x20) adLeft = 200; dirty = true; return; }
    if (a >= 0x380 && a < 0x3e0) { const uint32_t w = a & ~1u; const uint16_t old = w >= 0x3d0 ? ioR16 (w) : g16 (&io[w]); ioW16 (w, (uint16_t) (a & 1 ? (old & 0xff00) | v : (old & 0xff) | v << 8)); return; }
    io[a] = v;
}
void Sh2Board::ioW16 (uint32_t a, uint16_t v)
{
    if (a >= 0x380 && a < 0x3e0) { switch (a) { case 0x3d0: cmstr = v; return; case 0x3d2: case 0x3d8: { auto& c = cmt[a == 0x3d8][0]; c = (uint16_t) ((v & 0x43) | (c & v & 0x80)); dirty = true; return; } case 0x3d4: cmt[0][1] = v; return; case 0x3d6: cmt[0][2] = v; return; case 0x3da: cmt[1][1] = v; return; case 0x3dc: cmt[1][2] = v; return; default: break; } p16 (&io[a], v); if (a >= 0x380 && a < 0x388) portAOut (reg32 (0x380) & reg32 (0x384)); if (a == 0x3b0 || a == 0x3b4) portEOut ((uint16_t) (g16 (&io[0x3b0]) & g16 (&io[0x3b4]))); return; }
    if (a >= 0x610 && a < 0x614) return; if (a == 0x6b0) { p16 (&io[a], v); dmaSoft(); return; } if (a >= 0x6c0 && a < 0x700) { p16 (&io[a], v); if ((a & 15) == 14) dmaSoft(); return; } ioW (a, (uint8_t) (v >> 8)); ioW (a + 1, (uint8_t) v);
}
void Sh2Board::ioW32 (uint32_t a, uint32_t v)
{
    if (a == 0x380) { put32 (0x380, v); portAOut (v & reg32 (0x384)); return; } if (a >= 0x6c0 && a < 0x700) { if ((a & 15) == 12) { const uint32_t old = reg32 ((int) a); put32 ((int) a, (v & ~2u) | (old & v & 2)); dirty = true; dmaSoft(); } else put32 ((int) a, v); return; } ioW16 (a, (uint16_t) (v >> 16)); ioW16 (a + 2, (uint16_t) v);
}
void Sh2Board::dmaSoft() { if (! (io[0x6b1] & 1)) return; for (int c = 0; c < 4; ++c) { const uint32_t k = reg32 (0x6cc + c * 16); if ((k & 3) == 1 && (k >> 8 & 15) == 4) dma (c); } }
void Sh2Board::dma (int c)
{
    const int b = 0x6c0 + c * 16; uint32_t s = reg32 (b), d = reg32 (b + 4), n = reg32 (b + 8) & 0xffffff, k = reg32 (b + 12); if (n == 0) n = 0x1000000; const int ts = k >> 3 & 3, sz = 1 << ts, sm = k >> 12 & 3, dm = k >> 14 & 3; cycles += n * 2;
    for (; n; --n) { if (ts == 0) wr8 (d, rd8 (s)); else if (ts == 1) wr16 (d, rd16 (s)); else wr32 (d, rd32 (s)); s += (uint32_t) (sm == 1 ? sz : sm == 2 ? -sz : 0); d += (uint32_t) (dm == 1 ? sz : dm == 2 ? -sz : 0); }
    put32 (b, s); put32 (b + 4, d); put32 (b + 8, 0); put32 (b + 12, k | 2); dirty = true;
}
bool Sh2Board::dmaSingle (int c, bool toMemory, uint8_t& v)
{
    const int b = 0x6c0 + c * 16; const uint32_t k = reg32 (b + 12); if ((k & 3) != 1 || ! (io[0x6b1] & 1)) return false; const int at = toMemory ? b + 4 : b, m = (toMemory ? k >> 14 : k >> 12) & 3; uint32_t p = reg32 (at), n = reg32 (b + 8) & 0xffffff; if (toMemory) wr8 (p, v); else v = rd8 (p);
    put32 (at, m == 1 ? p + 1 : m == 2 ? p - 1 : p); put32 (b + 8, --n); if (n == 0) { put32 (b + 12, k | 2); dirty = true; } return true;
}

void Sh2Board::tick (int n)
{
    static constexpr int kDiv[5][8] = { { 0, 2, 4, 6, -1, -1, -1, -1 }, { 0, 2, 4, 6, -1, -1, 8, -1 }, { 0, 2, 4, 6, -1, -1, -1, 10 }, { 0, 2, 4, 6, 8, 10, -1, -1 }, { 0, 2, 4, 6, 8, 10, -1, -1 } };
    for (int c = 0; c < 5; ++c)
    {
        static constexpr int kStart[5] = { 1, 2, 4, 0x40, 0x80 }; if (! (tstr & kStart[c])) continue; auto& t = mtu[c]; const int sh = kDiv[c][t.tcr & 7]; if (sh < 0) continue; t.pre += n; int k = t.pre >> sh; t.pre &= (1 << sh) - 1; if (k == 0) continue;
        const int cclr = t.tcr >> 5 & 7, clr = cclr == 1 ? 0 : cclr == 2 ? 1 : cclr == 5 ? 2 : cclr == 6 ? 3 : -1, regs = (c == 1 || c == 2) ? 2 : 4; const uint32_t from = t.cnt; uint32_t to = from + (uint32_t) k; const uint32_t top = clr >= 0 && t.tgr[clr] >= from ? t.tgr[clr] : 0xffffu; const bool wrap = to > top;
        for (int g = 0; g < regs; ++g) { const uint32_t v = t.tgr[g]; if ((v > from && v <= std::min (to, top)) || (wrap && v <= to - top - 1)) { if (! (t.tsr & (1 << g))) { t.tsr |= (uint8_t) (1 << g); dirty = true; } } } if (wrap) { if (top == 0xffff && clr < 0) { t.tsr |= 0x10; dirty = true; } to = (to - top - 1) % (top + 1); } t.cnt = (uint16_t) to;
    }
    for (int c = 0; c < 2; ++c) if (cmstr & (1 << c)) { cmtPre[c] += n; const int sh = 3 + 2 * (cmt[c][0] & 3); int k = cmtPre[c] >> sh; cmtPre[c] &= (1 << sh) - 1; while (k-- > 0) { if (cmt[c][1] == cmt[c][2]) { cmt[c][1] = 0; } else if (++cmt[c][1] == cmt[c][2]) { cmt[c][0] |= 0x80; dirty = true; } } }
    for (int c = 0; c < 2; ++c) { auto& s = sci[c]; if (s.sending && (s.txLeft -= n) <= 0) { sciOut (c, s.shift); if (! (s.ssr & 0x80)) { s.shift = s.tdr; s.txLeft += byteTime (s); s.ssr |= 0x80; } else { s.sending = false; s.ssr |= 4; } dirty = true; } if (! s.rx.empty() && (s.scr & 0x10)) { if (s.rxLeft > 0) s.rxLeft -= n; if (s.rxLeft <= 0 && ! (s.ssr & 0x40)) { s.rdr = s.rx.front(); s.rx.pop_front(); s.ssr |= 0x40; s.rxLeft = byteTime (s); dirty = true; } } }
    if (adLeft > 0 && (adLeft -= n) <= 0) { for (int i = 0; i < 8; ++i) adr[i] = (uint32_t) (adc (i) & 1023) << 6; bool again = false; for (int a : { 0x3e0, 0x410, 0x411 }) if (io[(size_t) a] & 0x20) { io[(size_t) a] |= 0x80; if (! (io[(size_t) a] & 0x10)) io[(size_t) a] &= 0xdf; else again = true; } if (again) adLeft = 2000; dirty = true; }
}

bool Sh2Board::pending (int& vec, int& lev)
{
    lev = 0; auto t = [&] (bool on, int v, int l) { if (on && l > lev) { lev = l; vec = v; } }; const uint8_t q = (uint8_t) (isr | (pins & ~icr)); for (int i = 0; i < 8; ++i) t ((q & (0x80 >> i)) != 0, 64 + i, ipr (i / 4, 12 - 4 * (i & 3)));
    for (int c = 0; c < 4; ++c) t ((reg32 (0x6cc + c * 16) & 6) == 6, 72 + 4 * c, ipr (2, 12 - 4 * c));
    for (int c = 0; c < 5; ++c) { static constexpr int w[5] = { 3, 3, 4, 4, 5 }, s[5] = { 12, 4, 12, 4, 12 }, v[5] = { 88, 96, 104, 112, 120 }; if (! (mtu[c].tsr & mtu[c].tier)) continue; for (int g = 0; g < 4; ++g) t (mtuInt (c, g), v[c] + g, ipr (w[c], s[c])); t (mtuInt (c, 4), v[c] + 4, ipr (w[c], s[c] - 4)); }
    for (int c = 0; c < 2; ++c) { const auto& s = sci[c]; const int l = ipr (5, 4 - 4 * c); t ((s.scr & 0x40) && (s.ssr & 0x38), 128 + 4 * c, l); t ((s.scr & 0x40) && (s.ssr & 0x40), 129 + 4 * c, l); t ((s.scr & 0x80) && (s.ssr & 0x80), 130 + 4 * c, l); t ((s.scr & 4) && (s.ssr & 4), 131 + 4 * c, l); }
    t ((io[0x3e0] & 0xc0) == 0xc0 || (io[0x410] & 0xc0) == 0xc0, 136, ipr (6, 12)); t ((io[0x411] & 0xc0) == 0xc0, 137, ipr (6, 12)); for (int c = 0; c < 2; ++c) t ((cmt[c][0] & 0xc0) == 0xc0, 144 + 4 * c, ipr (6, 4 - 4 * c)); return lev > (int) (sr >> 4 & 15);
}
void Sh2Board::except (int vec, int level) { r[15] -= 4; wr32 (r[15], sr); r[15] -= 4; wr32 (r[15], pc); if (level >= 0) sr = (sr & ~0xf0u) | (uint32_t) level << 4; pc = rd32 (vbr + (uint32_t) vec * 4); cycles += 9; sleeping = false; }

void Sh2Board::run (int n)
{
    const uint64_t end = cycles + (uint64_t) std::max (0, n);
    while (cycles < end)
    {
        const uint64_t start = cycles, stop = std::min (end, start + 64);
        while (cycles < stop)
        {
            if (dirty && ! hold) { int v = 0, l = 0; if (nmiPending) { nmiPending = false; except (11, 15); } else if (pending (v, l)) { if (v < 72) isr &= (uint8_t) ~(0x80 >> (v - 64)); except (v, l); } else dirty = false; }
            hold = false; if (sleeping) { cycles = stop; break; }
            if (trace) trace (pc); const uint16_t o = fetch (pc); pc += 2; ++cycles; op (o);
        }
        tick ((int) (cycles - start)); slice ((int) (cycles - start));
    }
}

void Sh2Board::delay (uint32_t target) { const uint16_t o = fetch (pc); pc += 2; const uint32_t keep = pc; (void) keep; ++cycles; op (o); pc = target; ++cycles; }

void Sh2Board::op (uint16_t o)
{
    const int n = o >> 8 & 15, m = o >> 4 & 15; const uint32_t d4 = o & 15; const int32_t i8 = (int8_t) o; const uint32_t u8 = o & 255; auto& T = sr; auto setT = [&] (bool b) { T = (T & ~1u) | (b ? 1u : 0u); };
    switch (o >> 12)
    {
        case 0:
            switch (o & 15)
            {
                case 2: r[n] = m == 0 ? sr & 0x3f3 : m == 1 ? gbr : vbr; hold = true; return;
                case 3: { const uint32_t t = pc + 2 + r[n]; if (m == 0) { const uint32_t ret = pc + 2; const uint32_t tt = t; pr = ret; delay (tt); } else if (m == 2) delay (t); else ++badOps; return; }
                case 4: wr8 (r[0] + r[n], (uint8_t) r[m]); return; case 5: wr16 (r[0] + r[n], (uint16_t) r[m]); return; case 6: wr32 (r[0] + r[n], r[m]); return; case 7: macl = r[n] * r[m]; cycles += 1; return;
                case 8: if (m == 0) setT (false); else if (m == 1) setT (true); else if (m == 2) mach = macl = 0; return; case 9: if (m == 0) return; if (m == 1) { sr &= ~0x301u; return; } if (m == 2) { r[n] = sr & 1; return; } ++badOps; return;
                case 10: r[n] = m == 0 ? mach : m == 1 ? macl : pr; hold = true; return;
                case 11: if (m == 0) { delay (pr); return; } if (m == 1) { sleeping = true; return; } if (m == 2) { const uint32_t t = rd32 (r[15]); r[15] += 4; const uint32_t s = rd32 (r[15]); r[15] += 4; const uint16_t q = fetch (pc); pc += 2; sr = s & 0x3f3; ++cycles; op (q); pc = t; cycles += 2; dirty = true; return; } ++badOps; return;
                case 12: r[n] = (uint32_t) (int8_t) rd8 (r[0] + r[m]); return; case 13: r[n] = (uint32_t) (int16_t) rd16 (r[0] + r[m]); return; case 14: r[n] = rd32 (r[0] + r[m]); return;
                case 15: { const int64_t a = (int32_t) rd32 (r[n]); r[n] += 4; const int64_t b = (int32_t) rd32 (r[m]); r[m] += 4; int64_t acc = (int64_t) ((uint64_t) mach << 32 | macl); if (sr & 2) { acc = (acc << 16) >> 16; acc += a * b; constexpr int64_t hi = 0x7fffffffffffLL, lo = -0x800000000000LL; acc = std::min (hi, std::max (lo, acc)); } else acc = (int64_t) ((uint64_t) acc + (uint64_t) (a * b)); mach = (uint32_t) ((uint64_t) acc >> 32); macl = (uint32_t) acc; cycles += 2; return; }
                default: ++badOps; return;
            }
        case 1: wr32 (r[n] + d4 * 4, r[m]); return;
        case 2:
            switch (o & 15) { case 0: wr8 (r[n], (uint8_t) r[m]); return; case 1: wr16 (r[n], (uint16_t) r[m]); return; case 2: wr32 (r[n], r[m]); return; case 4: { const uint32_t v = r[m]; r[n] -= 1; wr8 (r[n], (uint8_t) v); return; } case 5: { const uint32_t v = r[m]; r[n] -= 2; wr16 (r[n], (uint16_t) v); return; } case 6: { const uint32_t v = r[m]; r[n] -= 4; wr32 (r[n], v); return; }
                case 7: { const uint32_t q = r[n] >> 31, k = r[m] >> 31; sr = (sr & ~0x301u) | q << 8 | k << 9 | (q ^ k); return; } case 8: setT ((r[n] & r[m]) == 0); return; case 9: r[n] &= r[m]; return; case 10: r[n] ^= r[m]; return; case 11: r[n] |= r[m]; return; case 12: { const uint32_t x = r[n] ^ r[m]; setT (! (x & 0xff000000) || ! (x & 0xff0000) || ! (x & 0xff00) || ! (x & 0xff)); return; } case 13: r[n] = r[n] >> 16 | r[m] << 16; return; case 14: macl = (r[n] & 0xffff) * (r[m] & 0xffff); return; case 15: macl = (uint32_t) ((int32_t) (int16_t) r[n] * (int32_t) (int16_t) r[m]); return; default: ++badOps; return; }
        case 3:
            switch (o & 15) { case 0: setT (r[n] == r[m]); return; case 2: setT (r[n] >= r[m]); return; case 3: setT ((int32_t) r[n] >= (int32_t) r[m]); return;
                case 4: { const uint32_t oq = sr >> 8 & 1, M = sr >> 9 & 1; uint32_t q = r[n] >> 31; r[n] = r[n] << 1 | (sr & 1); const uint32_t t = r[n], s = r[m]; bool c; if (oq == M) { r[n] = t - s; c = r[n] > t; } else { r[n] = t + s; c = r[n] < t; } if (M == 0) q = oq == M ? (q ? ! c : c) : (q ? (uint32_t) ! c : (uint32_t) c); else q = q ? (uint32_t) c : (uint32_t) ! c;
                    // Q = Q ^ M ^ acarreo
                    sr = (sr & ~0x101u) | q << 8 | (q == M ? 1u : 0u); return; }
                case 5: { const uint64_t p = (uint64_t) r[n] * r[m]; mach = (uint32_t) (p >> 32); macl = (uint32_t) p; cycles += 1; return; } case 6: setT (r[n] > r[m]); return; case 7: setT ((int32_t) r[n] > (int32_t) r[m]); return; case 8: r[n] -= r[m]; return; case 10: { const uint32_t a = r[n], t = a - r[m], v = t - (sr & 1); setT (a < t || t < v); r[n] = v; return; } case 11: { const int64_t v = (int64_t) (int32_t) r[n] - (int32_t) r[m]; r[n] = (uint32_t) v; setT (v != (int32_t) v); return; } case 12: r[n] += r[m]; return;
                case 13: { const int64_t p = (int64_t) (int32_t) r[n] * (int32_t) r[m]; mach = (uint32_t) ((uint64_t) p >> 32); macl = (uint32_t) p; cycles += 1; return; } case 14: { const uint32_t a = r[n], t = a + r[m], v = t + (sr & 1); setT (a > t || t > v); r[n] = v; return; } case 15: { const int64_t v = (int64_t) (int32_t) r[n] + (int32_t) r[m]; r[n] = (uint32_t) v; setT (v != (int32_t) v); return; } default: ++badOps; return; }
        case 4:
            if ((o & 15) == 15) { const int32_t a = (int16_t) rd16 (r[n]); r[n] += 2; const int32_t b = (int16_t) rd16 (r[m]); r[m] += 2; if (sr & 2) { const int64_t v = (int64_t) (int32_t) macl + (int64_t) a * b; if (v != (int32_t) v) { mach |= 1; macl = v < 0 ? 0x80000000u : 0x7fffffffu; } else macl = (uint32_t) v; } else { const uint64_t v = ((uint64_t) mach << 32 | macl) + (uint64_t) ((int64_t) a * b); mach = (uint32_t) (v >> 32); macl = (uint32_t) v; } cycles += 2; return; }
            switch (o & 255)
            {
                case 0x00: case 0x20: setT (r[n] >> 31); r[n] <<= 1; return; case 0x01: setT (r[n] & 1); r[n] >>= 1; return; case 0x21: setT (r[n] & 1); r[n] = (uint32_t) ((int32_t) r[n] >> 1); return; case 0x04: setT (r[n] >> 31); r[n] = r[n] << 1 | r[n] >> 31; return; case 0x05: setT (r[n] & 1); r[n] = r[n] >> 1 | r[n] << 31; return; case 0x24: { const uint32_t t = r[n] >> 31; r[n] = r[n] << 1 | (sr & 1); setT (t); return; } case 0x25: { const uint32_t t = r[n] & 1; r[n] = r[n] >> 1 | sr << 31; setT (t); return; }
                case 0x08: r[n] <<= 2; return; case 0x18: r[n] <<= 8; return; case 0x28: r[n] <<= 16; return; case 0x09: r[n] >>= 2; return; case 0x19: r[n] >>= 8; return; case 0x29: r[n] >>= 16; return; case 0x10: --r[n]; setT (r[n] == 0); return; case 0x11: setT ((int32_t) r[n] >= 0); return; case 0x15: setT ((int32_t) r[n] > 0); return;
                case 0x02: r[n] -= 4; wr32 (r[n], mach); hold = true; return; case 0x12: r[n] -= 4; wr32 (r[n], macl); hold = true; return; case 0x22: r[n] -= 4; wr32 (r[n], pr); hold = true; return; case 0x03: r[n] -= 4; wr32 (r[n], sr); hold = true; return; case 0x13: r[n] -= 4; wr32 (r[n], gbr); hold = true; return; case 0x23: r[n] -= 4; wr32 (r[n], vbr); hold = true; return;
                case 0x06: mach = rd32 (r[n]); r[n] += 4; hold = true; return; case 0x16: macl = rd32 (r[n]); r[n] += 4; hold = true; return; case 0x26: pr = rd32 (r[n]); r[n] += 4; hold = true; return; case 0x07: sr = rd32 (r[n]) & 0x3f3; r[n] += 4; hold = dirty = true; return; case 0x17: gbr = rd32 (r[n]); r[n] += 4; hold = true; return; case 0x27: vbr = rd32 (r[n]); r[n] += 4; hold = true; return;
                case 0x0a: mach = r[n]; hold = true; return; case 0x1a: macl = r[n]; hold = true; return; case 0x2a: pr = r[n]; hold = true; return; case 0x0e: sr = r[n] & 0x3f3; hold = dirty = true; return; case 0x1e: gbr = r[n]; hold = true; return; case 0x2e: vbr = r[n]; hold = true; return;
                case 0x0b: { const uint32_t t = r[n]; pr = pc + 2; delay (t); if (t >= callLo && t <= callHi) called (t); return; } case 0x2b: { const uint32_t t = r[n]; delay (t); return; } case 0x1b: { const uint8_t v = rd8 (r[n]); setT (v == 0); wr8 (r[n], v | 0x80); cycles += 3; return; } default: ++badOps; return;
            }
        case 5: r[n] = rd32 (r[m] + d4 * 4); return;
        case 6:
            switch (o & 15) { case 0: r[n] = (uint32_t) (int8_t) rd8 (r[m]); return; case 1: r[n] = (uint32_t) (int16_t) rd16 (r[m]); return; case 2: r[n] = rd32 (r[m]); return; case 3: r[n] = r[m]; return; case 4: { const uint32_t v = (uint32_t) (int8_t) rd8 (r[m]); r[m] += 1; r[n] = v; return; } case 5: { const uint32_t v = (uint32_t) (int16_t) rd16 (r[m]); r[m] += 2; r[n] = v; return; } case 6: { const uint32_t v = rd32 (r[m]); r[m] += 4; r[n] = v; return; } case 7: r[n] = ~r[m]; return;
                case 8: r[n] = (r[m] & 0xffff0000) | (r[m] >> 8 & 0xff) | (r[m] & 0xff) << 8; return; case 9: r[n] = r[m] >> 16 | r[m] << 16; return; case 10: { const uint32_t t = 0u - r[m], v = t - (sr & 1); setT (0 < t || t < v); r[n] = v; return; } case 11: r[n] = 0u - r[m]; return; case 12: r[n] = r[m] & 0xff; return; case 13: r[n] = r[m] & 0xffff; return; case 14: r[n] = (uint32_t) (int8_t) r[m]; return; default: r[n] = (uint32_t) (int16_t) r[m]; return; }
        case 7: r[n] += (uint32_t) i8; return;
        case 8:
            switch (n) { case 0: wr8 (r[m] + d4, (uint8_t) r[0]); return; case 1: wr16 (r[m] + d4 * 2, (uint16_t) r[0]); return; case 4: r[0] = (uint32_t) (int8_t) rd8 (r[m] + d4); return; case 5: r[0] = (uint32_t) (int16_t) rd16 (r[m] + d4 * 2); return; case 8: setT (r[0] == (uint32_t) i8); return; case 9: if (sr & 1) { pc = pc + 2 + (uint32_t) (i8 * 2); cycles += 2; } return; case 11: if (! (sr & 1)) { pc = pc + 2 + (uint32_t) (i8 * 2); cycles += 2; } return; case 13: if (sr & 1) delay (pc + 2 + (uint32_t) (i8 * 2)); return; case 15: if (! (sr & 1)) delay (pc + 2 + (uint32_t) (i8 * 2)); return; default: ++badOps; return; }
        case 9: r[n] = (uint32_t) (int16_t) rd16 (pc + 2 + u8 * 2); return;
        case 10: case 11: { const uint32_t t = pc + 2 + (uint32_t) (((int32_t) (o << 20)) >> 19); if (o >> 12 == 11) pr = pc + 2; delay (t); return; }
        case 12:
            switch (n) { case 0: wr8 (gbr + u8, (uint8_t) r[0]); return; case 1: wr16 (gbr + u8 * 2, (uint16_t) r[0]); return; case 2: wr32 (gbr + u8 * 4, r[0]); return; case 3: except ((int) u8, -1); return; case 4: r[0] = (uint32_t) (int8_t) rd8 (gbr + u8); return; case 5: r[0] = (uint32_t) (int16_t) rd16 (gbr + u8 * 2); return; case 6: r[0] = rd32 (gbr + u8 * 4); return; case 7: r[0] = ((pc + 2) & ~3u) + u8 * 4; return; case 8: setT ((r[0] & u8) == 0); return; case 9: r[0] &= u8; return; case 10: r[0] ^= u8; return; case 11: r[0] |= u8; return;
                case 12: setT ((rd8 (gbr + r[0]) & u8) == 0); cycles += 2; return; case 13: wr8 (gbr + r[0], (uint8_t) (rd8 (gbr + r[0]) & u8)); cycles += 2; return; case 14: wr8 (gbr + r[0], (uint8_t) (rd8 (gbr + r[0]) ^ u8)); cycles += 2; return; default: wr8 (gbr + r[0], (uint8_t) (rd8 (gbr + r[0]) | u8)); cycles += 2; return; }
        case 13: r[n] = rd32 (((pc + 2) & ~3u) + u8 * 4); return; case 14: r[n] = (uint32_t) i8; return; default: ++badOps; return;
    }
}
}
