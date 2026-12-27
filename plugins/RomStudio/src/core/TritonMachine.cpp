#include "TritonMachine.h"
namespace rom90
{
uint8_t Fdc::read() { if (phase != Result || res.empty()) return 0; irq = false; const uint8_t v = res.front(); res.erase (res.begin()); if (res.empty()) { phase = Idle; cmd.clear(); } return v; }
void Fdc::finish (uint8_t s0, uint8_t s1, uint8_t s2) { res = { s0, s1, s2, (uint8_t) c, (uint8_t) h, (uint8_t) s, 2 }; phase = Result; irq = true; }
bool Fdc::nextSector() { if (++s > eot) { s = 1; if ((cmd[0] & 0x80) && h == 0) { h = 1; return true; } ++c; h = 0; return false; } return true; }
void Fdc::write (uint8_t v)
{
    if (phase != Idle) return; if (cmd.empty()) { switch (v & 31) { case 3: case 15: need = 3; break; case 4: case 7: case 10: need = 2; break; case 8: need = 1; break; case 5: case 6: case 9: case 12: case 2: case 17: case 25: case 29: need = 9; break; case 13: need = 6; break; case 11: need = 4; break; default: need = 1; break; } } cmd.push_back (v); if ((int) cmd.size() == need) start();
}
void Fdc::start()
{
    const int k = cmd[0] & 31; const uint8_t u = cmd.size() > 1 ? cmd[1] & 7 : 0; const bool ready = ! disk.empty() && (u & 3) == 1; auto quiet = [&] { cmd.clear(); phase = Idle; };
    switch (k) {
        case 3: case 11: case 14: quiet(); return; case 4: res = { (uint8_t) (u | (ready ? 0x20 : 0) | (cyl == 0 ? 0x10 : 0) | (disk.empty() || protectedDisk ? 0x40 : 0) | (ready ? 0 : 8)) }; phase = Result; return;
        case 7: case 15: cyl = k == 7 ? 0 : cmd[2]; st0 = (uint8_t) (0x20 | u); seek = 84000; quiet(); return;
        case 8: res = irq || st0 ? std::vector<uint8_t> { st0, (uint8_t) cyl } : std::vector<uint8_t> { 0x80 }; irq = false; st0 = 0; phase = Result; return;
        case 10: c = cyl; h = u >> 2 & 1; s = 1; if (ready) finish (u); else finish ((uint8_t) (0x40 | u), 1); return;
        case 5: case 6: if (! ready) { finish ((uint8_t) (0x48 | u), 1); return; } c = cmd[2]; h = cmd[3]; s = cmd[4]; eot = cmd[6]; reading = k == 6; format = false; if (! reading && protectedDisk) { finish ((uint8_t) (0x40 | u), 2); return; } if (cmd[5] != 2 || s < 1 || s > spt()) { finish ((uint8_t) (0x40 | u), 4); return; } pos = 0; left = 1; st0 = u; st1 = st2 = 0; phase = Exec; wait = 20000; return;
        case 13: if (! ready || protectedDisk) { finish ((uint8_t) (0x40 | u), 2); return; } format = true; h = u >> 2 & 1; eot = cmd[5]; c = cyl; left = cmd[3] * 4; ids.clear(); st0 = u; phase = Exec; wait = 20000; return;
        default: res = { 0x80 }; phase = Result; return; }
}
TritonMachine::TritonMachine() : lcdRam (0x100000, 0) { eeprom.fill (0xffff); an = { 0, 512, 512, 512, 512, 1023, 0, 1023 }; }
void TritonMachine::reset() { resetCpu(); lcd.fill (0); tgl.fill (0); toHost.clear(); eeLeft = eeBits = 0; eeDo = true; eeCs = eeSck = eeWr = false; scuMode = 0; scuHas = false; scanLeft = 0; led = {}; ledArg = 0; script.clear(); active = {}; readMask = {}; vreg = {}; chip2 = {}; for (auto& q : readQ) q.clear(); for (auto& q : slot) { q.table = 0; q.type = -1; q.unit.reset(); q.on = false; } fxBase = 0; scuTx = scuWait = 0; scuCmd = 0; at = kBlock; pa = 0; pe = 0; fdc.reset(); }
uint8_t TritonMachine::busR (uint32_t a)
{
    switch (a >> 20) { case 0xd: return (a & 3) == 0 ? fdc.status() : (a & 3) == 1 ? fdc.read() : fdc.drive; case 0xe: return 0xff; case 0x9: return lcdRam[a & 0xfffff]; case 0xa: { const uint32_t o = a & 0xfffff; return o < lcd.size() ? lcd[o] : 0; } case 0xb: return (uint8_t) (busR16 (a & ~1u) >> (a & 1 ? 0 : 8));
        case 0xf: if (a & 1) return (uint8_t) ((scuTx <= 0 ? 5 : 0) | (scuHas ? 2 : 0)); scuHas = false; scuWait = 3000; scuIrq(); return scuRx; default: break; } if (log) log ("r8", a, 0, 1); return 0xff;
}
uint16_t TritonMachine::busR16 (uint32_t a) { if (a >> 20 == 0xb) { const uint32_t o = a & 0x1ffff; uint16_t v = tgl[o >> 1]; if ((o & 0x7fc) == 0x194) readPcm (o >> 11 & 1); if ((o & 0x7ff) == 0x194) { auto& q = readQ[o >> 11 & 1]; if (! q.empty()) { tgl[o >> 1] = (uint16_t) (q.front() >> 16); tgl[(o >> 1) + 1] = (uint16_t) q.front(); q.pop_front(); v = tgl[o >> 1]; } } if ((o & 0x7ff) == 0) v = 0x0400; else if ((o & 0x7ff) == 0x608) v = 0; else if ((o & 0x7ff) >= 0x80 && (o & 0x7ff) < 0x88) v = (uint16_t) (active[o >> 11 & 1] >> (((o & 7) >> 1) * 16)); if (log) log ("tglr", o, v, 2); return v; } return (uint16_t) (busR (a) << 8 | busR (a + 1)); }
void TritonMachine::busW (uint32_t a, uint8_t v)
{
    switch (a >> 20) { case 0xd: if (log) log ("fdc", a, v, 1); if ((a & 3) == 1) fdc.write (v); else if ((a & 3) == 2) { if (v == 0xff) fdc.reset(); else if (v >> 4 == 14) fdc.drive |= v & 15; else if (v >> 4 == 13) fdc.drive &= (uint8_t) ~v; } return; case 0xe: return; case 0x9: lcdRam[a & 0xfffff] = v; if (log) log ("cm", a, v, 1); return; case 0xa: { const uint32_t o = a & 0xfffff; if (o < lcd.size() && lcd[o] != v) { lcd[o] = v; ++lcdSerial; } return; } case 0xb: { const uint32_t o = a & 0x1ffff; auto& t = tgl[o >> 1]; if (log) log ("tglw", o, v, 1); if ((o == 0x609 || o == 0xe09) && v == 1) v = 0; t = (uint16_t) (o & 1 ? (t & 0xff00) | v : (t & 0xff) | v << 8); return; }
        case 0xf: if (a & 1) { if (scuMode == 0) scuMode = 1; else if (v & 0x40) scuMode = 0; else scuCmd = v; scuIrq(); } else { scuTx = 900; scuIrq(); fromHost.push_back (v); if (onScu) onScu (v); if (ledArg != 0 && scanLeft == 0) { auto& w = led[(size_t) (v >> 5 & 1)]; const uint32_t b = 1u << (v & 31); if (ledArg == 0x50) { if (v == 6) { const double t = (double) cycles / kClock, d = t - ledAt; ledAt = t; if (d > 0.15 && d < 1.6) tempo = 60 / d; } w |= b; } else w &= ~b; ledArg = 0; } else if (scanLeft == 0 && (v == 0x50 || v == 0x52)) ledArg = v; if (v == 0xee && scanLeft == 0) { toHost.clear(); toHost.push_back (0x66); scanLeft = 8; } else if (scanLeft > 0) --scanLeft; } return; default: break; } if (log) log ("w8", a, v, 1);
}
void TritonMachine::busW16 (uint32_t a, uint16_t v) { if (a >> 20 == 0xb) { const uint32_t o = a & 0x1ffff; if (log) log ("tglw", o, v, 2); if ((o == 0x608 || o == 0xe08) && (v & 0xff) == 1) v &= 0xff00; tgl[o >> 1] = v; const uint32_t q = o & 0x7ff; const size_t ch = o >> 11 & 1; if (q >= 0x400 && q < 0x600) vreg[ch][tgl[(ch << 10) + (0x3c6 >> 1)] & 63][(q - 0x400) >> 1] = v; if (q >= 0x484 && q < 0x520) { const int vo = tgl[(ch << 10) + (0x3c6 >> 1)] & 63; chip2[ch].write (vreg[ch][(size_t) vo], vo, q - 0x400, v); } if (q == 0x2c6 && v) trigger ((int) ch, v); if (q >= 0x280 && q < 0x288 && v) trigger ((int) ch, (uint64_t) v << (((q & 7) >> 1) * 16)); return; } busW (a, (uint8_t) (v >> 8)); busW (a + 1, (uint8_t) v); }
void TritonMachine::trigger (int c, uint64_t mask)
{
    for (int i = 0; i < 64; ++i) if (mask >> i & 1) { if (vreg[(size_t) c][(size_t) i][4] & 0x200) readMask[(size_t) c] |= 1ull << i; else { active[(size_t) c] |= 1ull << i; chip2[(size_t) c].start (i, vreg[(size_t) c][(size_t) i]); } }
}
// lectura de la memoria PCM por la CPU: las voces avanzan (0x2000 = una palabra) y lo leido sale en cola por 194/196
void TritonMachine::readPcm (int c)
{
    auto& q = readQ[(size_t) c]; const auto mask = std::exchange (readMask[(size_t) c], 0); if (mask == 0) return; q.clear();
    for (int k = 1; k <= 3; ++k) for (int i = 0; i < 64; ++i) if (mask >> i & 1)
    {
        const auto& r = vreg[(size_t) c][(size_t) i]; const uint32_t inc = ((uint32_t) (r[11] & 0xff) << 16 | r[10]) >> 13, a = ((uint32_t) (r[7] & 0xff) << 16 | r[6]) + inc * (uint32_t) k; if (inc == 0 && k > 1) continue; q.push_back ((uint32_t) pcmWord (r[5], a) << 16 | pcmWord (r[5], a + 1));
    }
}
void TritonMachine::scuIrq() { irqPin (1, (scuHas && (scuCmd & 4)) || (scuTx <= 0 && (scuCmd & 1))); }
void TritonMachine::slice (int n) { if (! script.empty() && (scriptWait -= n) <= 0) { auto& q = script.front(); if (q.kind < 2) { if (q.kind == 0) press ((int) q.a, true); else touch (q.a, q.b, 0); q.kind += 2; scriptWait = 28000 * 60; } else if (q.kind < 4) { if (q.kind == 2) press ((int) q.a, false); else touch (q.a, q.b, 2); q.kind += 2; scriptWait = 28000 * q.wait; } else { script.pop_front(); scriptWait = 0; } } if (scuWait > 0) scuWait -= n; if (scuTx > 0 && (scuTx -= n) <= 0) scuIrq();
    if (fdc.phase == Fdc::Exec && (fdc.wait -= n) <= 0)
    {
        auto& f = fdc; f.wait = 60; if (f.left <= 0) { f.finish (f.st0, f.st1, f.st2); }
        else for (int k = std::max (1, n / 30); k-- > 0 && f.phase == Fdc::Exec;)
        {
            uint8_t v = 0; if (f.format) { if (! dmaSingle (1, false, v)) break; f.ids.push_back (v); if (--f.left == 0) { std::fill_n (f.disk.begin() + (int) (((size_t) (f.cyl * 2 + f.h) * (size_t) f.spt()) * 512), f.spt() * 512, (uint8_t) f.eot); f.written = true; f.finish (f.st0); } continue; }
            const size_t at = f.offset() + (size_t) f.pos; if (at >= f.disk.size()) { f.finish ((uint8_t) (0x40 | f.st0), 4); break; } if (f.reading) v = f.disk[at]; if (! dmaSingle (1, f.reading, v)) { f.finish (f.st0); break; } if (! f.reading) { f.disk[at] = v; f.written = true; } if (++f.pos == 512) { f.pos = 0; if (! f.nextSector()) f.finish (f.st0); }
        }
    }
    if (fdc.seek > 0 && (fdc.seek -= n) <= 0) fdc.irq = true;
    irqPin (0, fdc.irq); if (! scuHas && scuWait <= 0 && ! toHost.empty() && (scuCmd & 4)) { scuRx = toHost.front(); toHost.pop_front(); scuHas = true; scuIrq(); } }
uint32_t TritonMachine::portAIn() { return 0xffffffff; }
uint16_t TritonMachine::portEIn() { return (uint16_t) (0xffff & ~(eeDo ? 0 : 0x1000) & ~((cycles / 291 & 1) ? 0 : 0x400)); }
void TritonMachine::portAOut (uint32_t v) { pa = v; eeprom93 ((pa >> 16 & 1) != 0, (pa >> 9 & 1) != 0, (pe >> 13 & 1) != 0); }
void TritonMachine::portEOut (uint16_t v) { pe = v; eeprom93 ((pa >> 16 & 1) != 0, (pa >> 9 & 1) != 0, (pe >> 13 & 1) != 0); }
void TritonMachine::eeprom93 (bool cs, bool sck, bool di)
{
    if (! cs) { eeCs = false; eeBits = 0; eeIn = 0; eeLeft = 0; eeDo = true; eeSck = sck; return; } if (! eeCs) { eeCs = true; eeSck = sck; return; } const bool up = sck && ! eeSck; eeSck = sck; if (! up) return;
    if (eeLeft > 0) { eeDo = (eeOut >> --eeLeft & 1) != 0; return; } if (eeBits == 0 && ! di) return; eeIn = eeIn << 1 | (di ? 1u : 0u); ++eeBits; if (eeBits < 11) return; const uint32_t c = eeBits > 11 ? eeIn >> (eeBits - 11) : eeIn; const int op = c >> 8 & 3; const size_t ad = c & 255;
    if (op == 2 && eeBits == 11) { eeOut = eeprom[ad]; eeLeft = 16; eeDo = false; } else if (op == 3) { eeprom[ad] = 0xffff; } else if (op == 0 && eeBits == 11) { const int x = (int) ad >> 6; if (x == 3) eeWr = true; else if (x == 0) eeWr = false; else if (x == 2) eeprom.fill (0xffff); } else if (op == 1 && eeBits == 27 && eeWr) eeprom[ad] = (uint16_t) eeIn; if (op == 0 && ad >> 6 == 1 && eeBits == 27) eeprom.fill ((uint16_t) eeIn); if (false && eeBits >= 11) log ("ee", c, eeprom[ad], op);
}
}
