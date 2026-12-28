#include "E2Machine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
// nucleo Z80 de floooh/chips (licencia zlib), el mismo de la SP-1200 con otros nombres para que convivan en un programa
#define z80_init e2_z80_init
#define z80_reset e2_z80_reset
#define z80_tick e2_z80_tick
#define z80_prefetch e2_z80_prefetch
#define z80_opdone e2_z80_opdone
#define z80_t e2_z80_t
#define CHIPS_IMPL
#include "../../../../third_party/chips/z80.h"
namespace e2
{
struct Cpu::Impl { z80_t z {}; uint64_t pins = 0; };
Cpu::Cpu() : p (std::make_unique<Impl>()) { reset(); }
Cpu::~Cpu() = default;
void Cpu::reset() { p->pins = z80_init (&p->z); }
u16 Cpu::pc() const { return p->z.pc; }
size_t Cpu::size() { return sizeof (z80_t) + 8; }
std::vector<u8> Cpu::save() const { std::vector<u8> v (size()); std::memcpy (v.data(), &p->z, sizeof (z80_t)); std::memcpy (v.data() + sizeof (z80_t), &p->pins, 8); return v; }
void Cpu::load (const u8* d) { std::memcpy (&p->z, d, sizeof (z80_t)); std::memcpy (&p->pins, d + sizeof (z80_t), 8); }
//--- CTC
void Ctc::write (int i, u8 v)
{
    auto& k = c[i]; if (k.want) { k.tc = v; k.want = false; k.count = v ? v : 256; k.pre = 0; k.run = (k.ctl & 0x40) != 0 || (k.ctl & 8) == 0; return; }
    if ((v & 1) == 0) { if (i == 0) { vec = v & 0xf8; for (int j = 0; j < 4; ++j) chain->vec[(size_t) (base + j)] = (u8) (vec | j << 1); } return; } k.ctl = v; if (v & 2) k.run = false; k.want = (v & 4) != 0; if ((v & 0x80) == 0) chain->pend[(size_t) (base + i)] = 0;
}
void Ctc::zero (int i) { auto& k = c[i]; k.count += k.tc ? k.tc : 256; if (k.ctl & 0x80) chain->pend[(size_t) (base + i)] = 1; if (zc) zc (i); }
int Ctc::step (int n) { for (int i = 0; i < 4; ++i) { auto& k = c[i]; if (! k.run || (k.ctl & 0x40) != 0) continue; k.pre += n; const int p = (k.ctl & 0x20) ? 256 : 16; while (k.pre >= p) { k.pre -= p; if (--k.count <= 0) zero (i); } } return 0; }
void Ctc::trigger (int i) { auto& k = c[i]; if (! k.run && (k.ctl & 0x40) == 0) { if ((k.ctl & 2) == 0 || ! k.want) k.run = true; return; } if (k.run && (k.ctl & 0x40) != 0 && --k.count <= 0) zero (i); }
//--- DMA (los registros se leen como en la hoja de datos)
void Dma::write (u8 v)
{
    if (! params.empty()) { const int p = params.front(); params.erase (params.begin()); switch (p) { case 0: la = (la & 0xff00) | v; break; case 1: la = (la & 0xff) | (u32) v << 8; break; case 2: len = (len & 0xff00) | v; break; case 3: len = (len & 0xff) | v << 8; break; case 4: lb = (lb & 0xff00) | v; break; case 5: lb = (lb & 0xff) | (u32) v << 8; break; case 6: { ctl = v; std::vector<int> x; if (v & 8) x.push_back (7); if (v & 16) x.push_back (8); params.insert (params.begin(), x.begin(), x.end()); break; } case 8: vec = v; break; case 9: mask = v; break; default: break; } return; }
    if ((v & 0x80) == 0) { if ((v & 3) != 0) { wr0 = v; for (int i = 0; i < 4; ++i) if (v & (8 << i)) params.push_back (i); } else if ((v & 7) == 4) { wr1 = v; if (v & 0x40) params.push_back (20); } else if ((v & 7) == 0) { wr2 = v; if (v & 0x40) params.push_back (21); } return; }
    if ((v & 3) == 0) { wr3 = v; if (v & 8) params.push_back (22); if (v & 16) params.push_back (22); if (v & 0x40) on = true; return; }
    if ((v & 3) == 1) { wr4 = v; if (v & 4) params.push_back (4); if (v & 8) params.push_back (5); if (v & 16) params.push_back (6); return; }
    if ((v & 0xc7) == 0x82) { wr5 = v; return; }
    switch (v) { case 0xc3: ie = false; on = false; done = false; params.clear(); break; case 0xcf: a = la; b = lb; left = len + 1; done = false; break; case 0xd3: left = len + 1; break; case 0x87: on = true; break; case 0x83: on = false; break; case 0xbb: params.push_back (9); break; case 0xab: ie = true; break; case 0xaf: ie = false; break; case 0xa3: ie = false; break; case 0x8b: done = false; break; default: break; }
}
u8 Dma::read() { return done ? 0x1b : 0x3b; }
//--- pantalla 2 x 16 (o 1 x 32 segun la escriba el escaner)
void Lcd2::command (u8 v) { ++serial; if (v & 0x80) { ac = v & 127; cg = false; } else if (v & 0x40) { ac = v & 63; cg = true; } else if (v & 0x20) {} else if (v & 0x10) { if ((v & 8) == 0) ac = (ac + (v & 4 ? 1 : -1)) & 127; } else if (v & 8) { on = v & 4; cursor = v & 2; blink = v & 1; } else if (v & 4) {} else if (v & 2) ac = 0; else if (v & 1) { dd.fill (32); ac = 0; } }
void Lcd2::data (u8 v) { ++serial; if (cg) { cgram[(size_t) (ac & 63)] = v; ac = (ac + 1) & 63; return; } const int i = ac >= 64 ? 40 + (ac - 64) : ac; if (i < 80) dd[(size_t) i] = v; ac = (ac + 1) & 127; }
//--- maquina.  cadena principal: 0-3 SIO, 4 DMA, 5-8 CTC, 9 PIO A, 10 PIO B.  escaner: 0-3 CTC, 4 PIO A, 5 PIO B
Machine::Machine() : ram (0x80000), sram (0x800), scanRam (0x800)
{
    lcd.dd.fill (32); keyRow.fill (0xff); swRow.fill (0xff); swRow[1] = 0xe7; mctc.chain = &mc; mctc.base = 5; sctc.chain = &sc; sctc.base = 0;
}
bool Machine::loadRom (const std::vector<u8>& a, const std::vector<u8>& b)
{
    if (a.size() != 0x2000 || b.size() != 0x2000) return false; romM = a; romS = b;
    // la transferencia con la disquetera la hace el emulador: en 016e pide la operacion y en 0c60 esta el final de la rutina original
    static const u8 op[] = { 0xd3, 0x7f, 0xc9 }, fin[] = { 0xfb, 0xe5, 0xf5, 0xfd, 0xe5, 0xfd, 0x2a, 0x07, 0x20, 0xdb, 0x7f, 0xc3, 0xb1, 0x04 }; std::copy (op, op + 3, romM.begin() + 0x16e); std::copy (fin, fin + sizeof fin, romM.begin() + 0xc60); return true;
}
void Machine::reset() { cm.reset(); cs.reset(); segReset = true; mc = {}; sc = {}; mctc.chain = &mc; sctc.chain = &sc; for (auto& k : mctc.c) k = {}; for (auto& k : sctc.c) k = {}; dma = {}; pm = {}; ps = {}; usModeN = 0; diskWait = 0; std::fill (sram.begin(), sram.end(), 0); std::fill (scanRam.begin(), scanRam.end(), 0); }
void Machine::say (const char* t, int a, int v) { if (! log || logMax-- <= 0) return; char b[100]; std::snprintf (b, 100, "%.4f %s %02x = %02x (pc %04x / %04x)", (double) clocks / 4e6, t, a, v, cm.pc(), cs.pc()); log (b); }
u8 Machine::mRead (u16 a) { const int s = segReset ? 0 : seg[2 | a >> 15] & 15; const u32 p = (u32) s << 15 | (a & 0x7fff); if (p < 0x2000) return romM[p]; if (p < 0x2800) return sram[p - 0x2000]; return ram[p]; }
void Machine::mWrite (u16 a, u8 v) { const int s = segReset ? 0 : seg[2 | a >> 15] & 15; const u32 p = (u32) s << 15 | (a & 0x7fff); if (p < 0x2000) return; if (p < 0x2800) { sram[p - 0x2000] = v; return; } ram[p] = v; }
void Machine::diskOp()
{
    const auto mem = [this] (u16 a) -> u8 { return a < 0x2800 ? (a >= 0x2000 ? sram[a - 0x2000u] : romM[a]) : a < 0x8000 ? ram[a] : mRead (a); }; const u16 iy = (u16) (sram[7] | sram[8] << 8); const u8 cmd = mem (iy); u32 at = (u32) (mem ((u16) (iy + 1)) | mem ((u16) (iy + 2)) << 8 | mem ((u16) (iy + 3)) << 16) & 0x7ffff; const int n = mem ((u16) (iy + 4)), track = mem ((u16) (iy + 10)), drive = mem ((u16) (iy + 11)); mWrite ((u16) (iy + 9), 0);
    say ("DISCO orden", cmd, track); if (log && logMax > 0) { char b[80]; std::snprintf (b, 80, "   iy %04x dir %05x pistas %d pista %d unidad %d", iy, at, n, track, drive); log (b); } diskCode = 0x80;
    constexpr size_t T = 0xe00; if (! diskIn || drive != 0) diskCode = 0xc2; else for (int i = 0; i < n; ++i, at += T) { const size_t o = (size_t) (track + i) * T; if (o + T > disk.size()) { diskCode = 0xc5; break; } for (size_t k = 0; k < T; ++k) { const u32 m = (at + (u32) k) & 0x7ffff; if (cmd & 4) { disk[o + k] = m < 0x2800 ? (m >= 0x2000 ? sram[m - 0x2000] : 0) : ram[m]; dirty = true; } else if (m >= 0x2800) ram[m] = disk[o + k]; } }
    diskWait = 20000 + n * 6000;
}
void Machine::pioCtl (Pio& p, bool b, u8 v, Chain& c, int ia, int ib)
{
    if (b ? p.wantDirB : p.wantDirA) { (b ? p.dirB : p.dirA) = v; (b ? p.wantDirB : p.wantDirA) = false; return; } if (b && p.wantMask) { p.maskB = v; p.wantMask = false; return; } if ((v & 1) == 0) { (b ? p.vecB : p.vecA) = v; c.vec[(size_t) (b ? ib : ia)] = v; return; }
    if ((v & 15) == 15) { const u8 m = v >> 6; (b ? p.modeB : p.modeA) = m; if (m == 3) (b ? p.wantDirB : p.wantDirA) = true; return; } if ((v & 15) == 7) { (b ? p.ieB : p.ieA) = v & 0x80; (b ? p.ctlB : p.ctlA) = v; if (b && (v & 0x10)) p.wantMask = true; if ((v & 0x80) == 0) c.pend[(size_t) (b ? ib : ia)] = 0; else if (b ? (&p == &pm ? mainFull : scanFull) : (&p == &pm ? mainReady : scanReady)) { c.pend[(size_t) (b ? ib : ia)] = 1; if (! b) (&p == &pm ? mainReady : scanReady) = false; } return; } if ((v & 15) == 3) { (b ? p.ieB : p.ieA) = v & 0x80; if ((v & 0x80) == 0) c.pend[(size_t) (b ? ib : ia)] = 0; else if (b ? (&p == &pm ? mainFull : scanFull) : (&p == &pm ? mainReady : scanReady)) { c.pend[(size_t) (b ? ib : ia)] = 1; if (! b) (&p == &pm ? mainReady : scanReady) = false; } }
}
u8 Machine::mIn (u16 port)
{
    const int a = port & 0xff; u8 v = 0xff;
    if (a == 8) { const uint64_t now = clocks, slot = now / 144 + 1; stall = (int) (slot * 144 - now); if (clocks > lastRead + 1200000) inAt = 0; lastRead = clocks; { const auto i = (size_t) ((double) inAt++ * inRate / 27777.78); const float x = i < in.size() ? std::clamp (in[i], -1.0f, 1.0f) : 0.0f; const int k = (int) std::lround (std::log1p (255 * std::abs (x)) / std::log (256.0f) * 127); v = (u8) (x < 0 ? k : 0x80 | k); } return v; } if (a < 4) { if (a == 0) { v = usData; usRx = false; usWait = 1280; } else if (a == 1) v = (u8) (1 | (usRx ? 2 : 0) | 4 | 0xc0); else if (a == 2) v = usMode; else v = usCmd; }
    else if ((a & 0xf8) == 0x20) v = dma.read(); else if ((a & 0xf8) == 0x28) v = mctc.read (a & 3); else if (a == 0x30) { v = toMain; mainFull = false; mc.pend[10] = 0; if (ps.ieA) sc.pend[4] = 1; else scanReady = true; }
    else if (a == 0x32) v = (u8) ((pm.outB & ~pm.dirB) | ((diskIn ? 0xe0 : 0xe0) & pm.dirB) | (1 & pm.dirB)); else if (a >= 0x38 && a < 0x3c) { const int c = a >> 1 & 1; if (a & 1) { const int r = sioReg[c] & 7; sioReg[c] = 0; v = r == 0 ? 0x2c : r == 1 ? 0x01 : sioWr[1][2]; } else v = 0; }
    else if (a == 0x7f) v = diskCode; else if (onIo) say ("lee", a, 0); return v;
}
void Machine::mOut (u16 port, u8 v)
{
    const int a = port & 0xff;
    if (a >= 4 && a < 8) { if (a == 4) { midiOut.push_back (v); usTx = 1280; } else if (a == 6) { if (usModeN++ == 0) usMode = v; } else if (a == 7) { usCmd = v; if (v & 0x40) usModeN = 0; } return; }
    if (a >= 8 && a < 0x20) { const int g = (a >> 3) - 1, r = a & 3, base = g == 0 ? 6 : g == 1 ? 3 : 0; if (r == 3) { if (v >> 6 < 3) { pit.half[base + (v >> 6)] = false; pit.ctl[base + (v >> 6)] = v; } } else { auto& h = pit.half[base + r]; if (! h) pit.lo[base + r] = v; else { tone[(size_t) (base + r)] = (u16) (pit.lo[base + r] | v << 8); } h = ! h; } return; }
    if ((a & 0xf8) == 0x20) { dma.write (v); if (dma.on && onIo) onIo (0x20, v); if (dma.on && (dma.wr1 & 8) == 0 && (dma.wr2 & 8) == 0 && v == 0x87) { const auto tr = [this] (u32 x) { return (u32) (seg[x >> 15 & 1] & 15) << 15 | (x & 0x7fff); }; say ("DMA memoria", (int) dma.a, dma.left); for (int i = 0; i < dma.left; ++i) { u32 s = dma.aToB() ? dma.a : dma.b, d = dma.aToB() ? dma.b : dma.a; const u32 q = tr (s), w = tr (d); const u8 x = q < 0x2000 ? romM[q] : q < 0x2800 ? sram[q - 0x2000] : ram[q]; if (w >= 0x2800) ram[w] = x; else if (w >= 0x2000) sram[w - 0x2000] = x; if ((dma.wr1 & 0x20) == 0) dma.a = (dma.a + ((dma.wr1 & 0x10) ? 1 : 0xffff)) & 0xffff; if ((dma.wr2 & 0x20) == 0) dma.b = (dma.b + ((dma.wr2 & 0x10) ? 1 : 0xffff)) & 0xffff; } dma.on = false; dma.done = true; if (dma.ie && (dma.ctl & 2)) { mc.vec[4] = dma.vec; mc.pend[4] = 1; } } return; }
    if ((a & 0xf8) == 0x28) { mctc.write (a & 3, v); return; } if (a == 0x30) { toScan = v; mainReady = false; scanFull = true; if (ps.ieB) sc.pend[5] = 1; return; } if (a == 0x31) { pioCtl (pm, false, v, mc, 9, 10); return; } if (a == 0x32) { pm.outB = v; return; } if (a == 0x33) {  pioCtl (pm, true, v, mc, 9, 10); return; }
    if (a >= 0x38 && a < 0x3c) { const int c = a >> 1 & 1; if (a & 1) { const int r = sioReg[c] & 7; if (r == 0) sioReg[c] = v & 7; else { sioWr[c][r] = v; sioReg[c] = 0; } } return; }
    if (a >= 0x48 && a < 0x68) { const int g = (a >> 3) - 9; uc[g] = v; if (g == 3) { const int i = uc[0] & 31; rf[(size_t) i] = (u32) (uc[1] | uc[2] << 8 | uc[3] << 16); if (onIo) onIo (0x48, (u8) i); } return; }
    if (a >= 0x68 && a < 0x6c) { seg[a & 3] = v; segReset = false; return; } if (a == 0x70) { cv[v] = cvSel; return; } if (a == 0x78) { cvSel = v; return; } if (a == 0x7f) { diskOp(); return; } say ("OUT", a, v);
}
u8 Machine::sRead (u16 a) { return a < 0x8000 ? romS[a & 0x1fff] : scanRam[a & 0x7ff]; }
void Machine::sWrite (u16 a, u8 v) { if (a >= 0x8000) scanRam[a & 0x7ff] = v; }
u8 Machine::sIn (u16 port)
{
    const int a = port & 0x7f; if (a == 0x34 || a == 0x35) return adc[(size_t) adcCh]; if (a == 0x38 || a == 0x39) { const int s = ps.outB & 0x3f; if ((s & 0x20) == 0) return s < 20 ? keyRow[(size_t) s] : 0xff; return swRow[(size_t) ((s >> 2 & 2) | (s & 1))]; }
    if ((a & 0x73) >= 0x50 && (a & 0x73) < 0x54) { const int r = a & 3; if (r == 0) { const u8 v = toScan; scanFull = false; sc.pend[5] = 0; if (pm.ieA) mc.pend[9] = 1; else mainReady = true; return v; } if (r == 2) return (u8) ((ps.outB & ~ps.dirB) | ps.dirB); return 0; } if ((a & 0x73) >= 0x60 && (a & 0x73) < 0x64) return sctc.read (a & 3); say ("esc lee", a, 0); return 0xff;
}
void Machine::sOut (u16 port, u8 v)
{
    const int f = port & 0xff, a = f & 0x7f; if (f == 0xb0) { leds[0] = v; return; } if (f == 0xb2) { leds[1] = v; return; } if (f == 0xba) { leds[2] = v; return; } if (f == 0xbe) { lcd.command (v); return; } if (f == 0xbf) { lcd.data (v); return; } if (f == 0xb6) { adcCh = v & 7; adcWait = 800; return; } if (f == 0xbc) return;
    if ((a & 0x73) >= 0x50 && (a & 0x73) < 0x54) { const int r = a & 3; if (r == 0) { toMain = v; scanReady = false; mainFull = true; if (pm.ieB) mc.pend[10] = 1; } else if (r == 1) pioCtl (ps, false, v, sc, 4, 5); else if (r == 2) ps.outB = v; else pioCtl (ps, true, v, sc, 4, 5); return; } if ((a & 0x73) >= 0x60 && (a & 0x73) < 0x64) { sctc.write (a & 3, v); return; } say ("esc OUT", f, v);
}
void Machine::button (int n, bool down) { for (int i = 0; i < 32; ++i) if (romS[(size_t) (0x79e + i)] == n) { auto& r = swRow[(size_t) ((i >> 3) + 3 & 3)]; const u8 m = (u8) (1 << (i & 7)); r = down ? (u8) (r & ~m) : (u8) (r | m); return; } }
void Machine::key (int k, int vel)
{
    const auto set = [this] (int i, bool on) { const int l = 15 - (i >> 3), s = l == 0 ? 1 : 0x11 - l; const u8 m = (u8) (0x80 >> (i & 7)); auto& r = keyRow[(size_t) s]; r = on ? (u8) (r & ~m) : (u8) (r | m); }; if (k < 0 || k > 63) return; set (k, vel > 0); if (vel <= 0) { set (k + 64, false); std::erase_if (keysDue, [&] (const Pend& p) { return p.k == k + 64; }); } else keysDue.push_back ({ k + 64, 3000 + (127 - vel) * 480, true });
}
// un reloj de cada procesador (sin llamadas indirectas: son 8 millones por segundo)
template <bool Main> inline void Machine::clock()
{
    auto& c = Main ? *cm.p : *cs.p; auto& chain = Main ? mc : sc; auto q = c.pins; if (chain.line()) q |= Z80_INT; else q &= ~Z80_INT; q = z80_tick (&c.z, q);
    if (q & Z80_MREQ) { const u16 a = Z80_GET_ADDR (q); if (q & Z80_RD) { const u8 v = Main ? mRead (a) : sRead (a); Z80_SET_DATA (q, v); } else if (q & Z80_WR) { if (Main) mWrite (a, (u8) Z80_GET_DATA (q)); else sWrite (a, (u8) Z80_GET_DATA (q)); } }
    else if (q & Z80_IORQ) { const u16 a = Z80_GET_ADDR (q); if (q & Z80_M1) { Z80_SET_DATA (q, chain.ack()); } else if (q & Z80_RD) { const u8 v = Main ? mIn (a) : sIn (a); Z80_SET_DATA (q, v); } else if (q & Z80_WR) { if (Main) mOut (a, (u8) Z80_GET_DATA (q)); else sOut (a, (u8) Z80_GET_DATA (q)); } }
    if (q & Z80_RETI) chain.reti(); c.pins = q;
}
void Machine::run (int n)
{
    while (n > 0)
    {
        for (int i = 0; i < 4; ++i) { if (stall > 0) --stall; else clock<true>(); clock<false>(); } n -= 4; clocks += 4; mctc.step (4); sctc.step (4); if (adcWait > 0 && (adcWait -= 4) <= 0) sctc.trigger (3); if (diskWait > 0 && (diskWait -= 4) <= 0) { sram[0xf0] = 0x60; sram[0xf1] = 0x0c; mc.pend[5] = 1; mc.vec[5] = 0xf0; }
        if (usWait > 0) usWait -= 4; if (! usRx && usWait <= 0 && ! midiIn.empty()) { usData = midiIn.front(); midiIn.pop_front(); usRx = true; mctc.trigger (1); } if (! keysDue.empty()) { for (auto& d : keysDue) if ((d.at -= 4) <= 0) { const int l = 15 - (d.k >> 3), s = l == 0 ? 1 : 0x11 - l; keyRow[(size_t) s] &= (u8) ~(0x80 >> (d.k & 7)); } std::erase_if (keysDue, [] (const Pend& p) { return p.at <= 0; }); }
    }
}
// voces: DAC 6072 (ley mu, 8 bits), filtro de 4 polos SSM2045 y VCA; una muestra cada periodo del 8254
static float mu (u8 b) { const int m = b & 127, c = m >> 4, s = m & 15; const float v = ((float) (1 << c) * ((float) s + 16.5f) - 16.5f) / 4015.5f * 0.98f; return b & 0x80 ? v : -v; }
void Machine::render (float* out, int n)
{
    static const auto table = [] { std::array<float, 256> t {}; for (int i = 0; i < 256; ++i) t[(size_t) i] = mu ((u8) i); return t; }();
    std::fill (out, out + n * kOut, 0.0f);
    while (n > 0)
    {
        const int m = n < 8 ? n : 8; acc += 4.0e6 / 48000 * m; const int k = (int) acc & ~3; acc -= k; run (k);
        for (int c = 0; c < 8; ++c)
        {
            auto& v = voice[(size_t) c]; const int div = tone[(size_t) c] < 40 ? 40 : tone[(size_t) c]; const double inc = 10.0e6 / div / 48000; const float vca = std::max (0.0f, ((float) cv[(size_t) (0xf0 + c)] - 14) / 241.0f), hz = std::min (20000.0f, 21000.0f * std::pow (2.0f, -(float) cv[(size_t) (0xe8 + c)] / 24 + cutShift)), g0 = std::tan (3.14159265f * hz / 48000), g = g0 / (1 + g0), q = std::min (1.0f, (float) cv[(size_t) (0xd8 + c)] / 170.0f) * 3.8f, comp = 1 + q * 0.35f, fs = std::min (13000.0f, (float) (0.46 * 10.0e6 / div)), h0 = std::tan (3.14159265f * fs / 48000), dv = (vca - v.vca) / (float) m;
            if (vca <= 0 && v.vca < 1e-5f) { v.vca = 0; v.phase += inc * m; while (v.phase >= 1) { v.phase -= 1; fetch (c); } continue; }
            for (int i = 0; i < m; ++i)
            {
                v.phase += inc; float edge = 0; bool step = false; while (v.phase >= 1) { v.phase -= 1; v.prev = v.now; v.now = table[fetch (c)]; step = true; } if (step) edge = std::min (1.0f, (float) (v.phase / inc)); else edge = 1; float x = v.prev + (v.now - v.prev) * edge; if (! step) v.prev = v.now;
                for (int s = 0; s < 2; ++s) { const float r = s == 0 ? 1.8478f : 0.7654f, d = 1 / (1 + h0 * (h0 + r)); float* w = v.lp[s]; const float hp = (x - (r + h0) * w[0] - w[1]) * d, bp = h0 * hp + w[0], lo = h0 * bp + w[1]; w[0] = h0 * hp + bp; w[1] = h0 * bp + lo; x = lo; }
                { float* w = v.z; const float G = g * g * g * g, S = (1 - g) * (((w[0] * g + w[1]) * g + w[2]) * g + w[3]), u0 = (x * comp - q * S) / (1 + q * G), u = u0 / (1 + 0.14f * std::abs (u0)); x = u; for (int j = 0; j < 4; ++j) { const float e = (x - w[j]) * g; x = e + w[j]; w[j] = x + e; } }
                v.vca += dv; const float a = x * v.vca; float* o = out + i * kOut; o[0] += a * 0.6f * volume; o[1] += a * 0.6f * volume; o[2 + c] = a;
            }
            v.vca = vca;
        }
        out += m * kOut; n -= m;
    }
}
void Machine::type (int code, int waitAfter) { typed.push_back ({ code, true, 60 }); typed.push_back ({ code, false, waitAfter }); }
void Machine::next (float* out)
{
    if (at >= 8) { at = 0; if (typeWait > 0) typeWait -= 8 / 48.0f; else if (! typed.empty()) { const auto t = typed.front(); typed.pop_front(); if (t.code >= 0x100) { adc[(size_t) (4 + (t.code >> 8 & 3))] = (u8) t.code; } else button (t.code, t.down); typeWait = (float) t.wait; } render (chunk.data(), 8); }
    std::copy (chunk.begin() + at * kOut, chunk.begin() + (at + 1) * kOut, out); ++at;
}
std::string Machine::row (int r) const { std::string t; for (int i = 0; i < 16; ++i) { const u8 c = lcd.dd[(size_t) (r * 40 + i)]; t += c >= 32 && c < 127 ? (char) c : ' '; } return t; }
//--- foto completa
namespace { struct Out { std::vector<u8>& v; template <typename T> void operator() (const T& x) { const auto* q = reinterpret_cast<const u8*> (&x); v.insert (v.end(), q, q + sizeof x); } void bytes (const std::vector<u8>& x) { (*this) ((u32) x.size()); v.insert (v.end(), x.begin(), x.end()); } };
struct In { const std::vector<u8>& v; size_t at = 0; bool good = true; template <typename T> void operator() (T& x) { if (at + sizeof x > v.size()) { good = false; return; } std::copy (v.begin() + (std::ptrdiff_t) at, v.begin() + (std::ptrdiff_t) (at + sizeof x), reinterpret_cast<u8*> (&x)); at += sizeof x; } void bytes (std::vector<u8>& x) { u32 n = 0; (*this) (n); if (! good || at + n > v.size()) { good = false; return; } x.assign (v.begin() + (std::ptrdiff_t) at, v.begin() + (std::ptrdiff_t) (at + n)); at += n; } }; }
template <typename F> void Machine::each (F& f)
{
    for (auto* c : { &mctc, &sctc }) { for (auto& k : c->c) f (k); f (c->vec); } f (dma.a); f (dma.b); f (dma.la); f (dma.lb); f (dma.len); f (dma.left); f (dma.on); f (dma.done); f (dma.ie); f (dma.ctl); f (dma.wr0); f (dma.wr1); f (dma.wr2); f (dma.wr3); f (dma.wr4); f (dma.wr5); f (dma.vec); f (dma.mask);
    f (lcd); f (leds); f (cv); f (cvSel); f (tone); f (rf); f (seg); f (segReset); f (pm); f (ps); f (toScan); f (toMain); f (scanFull); f (mainFull); f (scanReady); f (mainReady); f (sioReg); f (sioWr); f (pit); f (usMode); f (usCmd); f (usModeN); f (uc); f (adcCh); f (adcWait); f (diskWait); f (diskCode); f (clocks); f (keyRow); f (swRow);
}
void Machine::save (std::vector<u8>& v) const { Out o { v }; auto* m = const_cast<Machine*> (this); o ((u32) 0x45320001); m->each (o); for (const auto* c : { &mc, &sc }) o (*c); o.bytes (cm.save()); o.bytes (cs.save()); o.bytes (sram); o.bytes (scanRam); o.bytes (ram); o.bytes (disk); }
bool Machine::load (const std::vector<u8>& v)
{
    In i { v }; u32 tag = 0; i (tag); if (tag != 0x45320001) return false; each (i); for (auto* c : { &mc, &sc }) i (*c); std::vector<u8> a, b; i.bytes (a); i.bytes (b); if (! i.good || a.size() != Cpu::size() || b.size() != Cpu::size()) return false; cm.load (a.data()); cs.load (b.data()); i.bytes (sram); i.bytes (scanRam); i.bytes (ram); i.bytes (disk); diskIn = ! disk.empty(); typed.clear(); midiIn.clear(); keysDue.clear(); usRx = false; keyRow.fill (0xff); swRow.fill (0xff); swRow[1] = 0xe7; return i.good && ram.size() == 0x80000 && sram.size() == 0x800 && scanRam.size() == 0x800;
}
// microcontrolador: registros actuales (3 direccion, 2 cuenta) y de bucle (1, 0). banderas: 4 seguir en bucle, 1 ida y vuelta, 2 hacia atras, 8 parado
u8 Machine::fetch (int c)
{
    u32* r = &rf[(size_t) c * 4]; if ((r[2] & 0x800000) != 0 && (r[2] & 0xfffff) == 0xfffff) return 0x80; const bool back = (r[2] & 0x200000) != 0; r[3] = (r[3] + (back ? 0x7ffff : 1)) & 0x7ffff; const u8 v = ram[r[3]]; const u32 cnt = (r[2] + 1) & 0xfffff;
    if (cnt != 0) r[2] = (r[2] & 0xf00000) | cnt; else if ((r[2] & 0x400000) != 0) { const u32 f = r[2] & 0x300000; if ((r[2] & 0x100000) != 0) { r[2] = (r[0] & 0xcfffff) | (f ^ 0x200000); } else { r[2] = r[0]; r[3] = r[1]; } } else r[2] = 0x8fffff; return v;
}
}
