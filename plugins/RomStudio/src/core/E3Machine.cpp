#include "E3Machine.h"
#include <algorithm>
#include <cstdio>
#include <cmath>
namespace e3
{
//--- pantalla de 4 x 20
void Lcd::command (u8 v)
{
    ++serial; if (v & 0x80) { ac = v & 127; cgMode = false; } else if (v & 0x40) { ac = v & 63; cgMode = true; } else if (v & 0x20) {} else if (v & 0x10) { if (! (v & 8)) ac = (u8) ((ac + (v & 4 ? 1 : -1)) & 127); } else if (v & 8) { on = v & 4; cursor = v & 2; blink = v & 1; } else if (v & 4) inc = v & 2; else if (v & 2) { ac = 0; cgMode = false; } else if (v & 1) { dd.fill (32); ac = 0; cgMode = false; inc = true; }
}
void Lcd::data (u8 v) { ++serial; if (cgMode) cg[ac & 63] = v; else dd[ac & 127] = v; next(); }
std::string Lcd::row (int r) const { static const int o[] = { 0, 64, 20, 84 }; std::string s; for (int i = 0; i < 20; ++i) { const u8 c = dd[(size_t) (o[r & 3] + i)]; s += c >= 32 && c < 127 ? (char) c : c < 8 ? '#' : '.'; } return s; }
//--- 8254
void Pit::write (int r, u8 v)
{
    if (r == 3) { const int n = v >> 6; if (n == 3) return; auto& k = c[n]; if ((v >> 4 & 3) == 0) { k.latch = k.count; k.latched = true; k.rlo = true; return; } k.rw = v >> 4 & 3; k.mode = v >> 1 & 7; k.wlo = k.rlo = true; k.run = false; k.out = k.mode != 0; return; }
    auto& k = c[r]; if (k.rw == 1) { k.reload = v; } else if (k.rw == 2) { k.reload = (u16) (v << 8); } else if (k.wlo) { k.reload = (u16) ((k.reload & 0xff00) | v); k.wlo = false; return; } else { k.reload = (u16) ((k.reload & 0xff) | v << 8); k.wlo = true; } if (! k.run || k.mode == 0 || k.mode == 4) { k.left = k.reload == 0 ? 65536 : k.reload; k.count = k.reload; if (k.mode == 0) k.out = false; } k.run = true;
}
u8 Pit::read (int r) { if (r == 3) return 0; auto& k = c[r]; const u16 v = k.latched ? k.latch : (u16) (int) k.left; if (k.rw == 1) { k.latched = false; return (u8) v; } if (k.rw == 2) { k.latched = false; return (u8) (v >> 8); } if (k.rlo) { k.rlo = false; return (u8) v; } k.rlo = true; k.latched = false; return (u8) (v >> 8); }
int Pit::step (int n, double t) { auto& k = c[n]; if (! k.run) return 0; k.left -= t; int up = 0; if (k.mode == 0 || k.mode == 4 || k.mode == 1 || k.mode == 5) { if (k.left <= 0) { k.run = false; if (! k.out || k.mode != 0) up = 1; k.out = true; k.left = 0; } } else { const double p = k.reload == 0 ? 65536 : std::max<int> (2, k.reload); while (k.left <= 0) { k.left += p; ++up; } } k.count = (u16) (int) k.left; return up; }
//--- WD1772
void Fdc::finish (u8 s) { status = (u8) ((status & 0x80) | s); irq = true; }
void Fdc::write (int r, u8 v)
{
    if (r == 1) { track = v; return; } if (r == 2) { sector = v; return; }
    if (r == 3) { data = v; if (writing && pos < len) { buf[pos++] = v; status &= ~2; if (pos >= len) { const size_t at = ((size_t) head * 2 + (size_t) side) * 5120 + (size_t) (sector - (secBase ? 0 : 1)) * 512; if (at + 512 <= disk.size()) std::copy (buf, buf + 512, disk.begin() + (std::ptrdiff_t) at); dirty = true; writing = false; if (multi) { ++sector; pending = last; wait = 3000; } else finish (0); } else wait = 160; } return; }
    irq = false; if ((v & 0xf0) == 0xd0) { status &= 0x80; status &= ~1; pending = 0; writing = multi = false; pos = len = 0; if (v & 8) irq = true; onIndex = (v & 4) != 0; typeOne = true; if (head == 0) status |= 4; return; } if (status & 1) return; status = 0x81; onIndex = false; typeOne = v < 0x80; pending = last = v; multi = (v & 0x90) == 0x90 && (v & 0xc0) == 0x80; wait = v < 0x80 ? 30000 : 4000; 
}
u8 Fdc::read (int r)
{
    if (r == 0) { irq = false; return (u8) ((status & ~(typeOne ? 6 : 0)) | (motor ? 0x80 : 0) | (typeOne && index < 40000 && motor && ! disk.empty() ? 2 : 0) | (typeOne && head == 0 ? 4 : 0) | (typeOne ? 0x20 : 0)); } if (r == 1) return track; if (r == 2) return sector; if (! writing && pos < len) { data = buf[pos++]; status &= ~2; if (pos >= len) { len = 0; if (multi) { ++sector; pending = last; wait = 3000; } else finish (0); } else wait = 160; } return data;
}
void Fdc::step (int n)
{
    if (motor && ! disk.empty()) { index += n; if (index >= 2000000) { index -= 2000000; if (onIndex) irq = true; } }
    if (wait <= 0) return; wait -= n; if (wait > 0) return; if (pending == 0) { if (writing || pos < len) status |= 2; return; } const u8 v = pending; pending = 0;
    if (v < 0x80) { const int k = v >> 4; if (k == 0) { track = 0; head = 0; } else if (k == 1) { track = data; head = data; } else { if (k >= 6) dir = -1; else if (k >= 4) dir = 1; head = (u8) std::clamp (head + dir, 0, 82); if (k & 1) track = (u8) (track + dir); } finish ((u8) ((head == 0 ? 4 : 0) | 0x20)); return; }
    if (disk.empty()) { finish (0x10); return; } const auto good = [&] { return track == head && sector >= 1 && sector <= 10 && head < 80; };
    if ((v & 0xe0) == 0x80) { if (log) { char t[60]; std::snprintf (t, 60, "R%02x c%d(%d) h%d s%d", v, track, head, side, sector); log (t, 0); } if (! good()) { finish (0x10); return; } const size_t at = ((size_t) head * 2 + (size_t) side) * 5120 + (size_t) (sector - 1) * 512; std::copy (disk.begin() + (std::ptrdiff_t) at, disk.begin() + (std::ptrdiff_t) at + 512, buf); pos = 0; len = 512; status = 0x83; }
    else if ((v & 0xe0) == 0xa0) { if (! good()) { finish (0x10); return; } writing = true; pos = 0; len = 512; status = 0x83; }
    else if ((v & 0xf0) == 0xc0) { turn = (u8) (turn % 10 + 1); const u8 id[6] = { head, (u8) side, turn, 2, 0, 0 }; std::copy (id, id + 6, buf); pos = 0; len = 6; status = 0x83; sector = head; } else finish (0);
}
//--- SCSI (NCR 5380) y discos
void Scsi::toPhase (int p) { phase = p; at = 0; req = false; reqWait = p == 3 ? 600 : 80; }
static size_t cmdLength (u8 c) { return c < 0x20 ? 6 : c < 0x60 ? 10 : 12; }
void Scsi::run()
{
    auto& d = dev[(size_t) target]; const u8 op = cmd[0]; ++count; buf.clear(); stat = 0; const uint32_t lba6 = (uint32_t) (cmd[1] & 31) << 16 | (uint32_t) cmd[2] << 8 | cmd[3]; if (log) { char t[80]; std::snprintf (t, sizeof t, "SCSI %d orden %02x %02x %02x %02x %02x %02x", target, op, cmd[1], cmd[2], cmd[3], cmd[4], cmd[5]); log (t); }
    const auto reads = [&] (uint32_t lba, uint32_t n) { buf.resize ((size_t) n * 512); if (lba + n > d.blocks || ! d.read (lba, buf.data(), n)) { buf.clear(); stat = 2; sense = 5; } };
    switch (op)
    {
        case 0x00: case 0x01: case 0x0b: case 0x15: case 0x1b: case 0x1e: case 0x04: if (op == 0x15 && cmd[4] > 0) { buf.resize (cmd[4]); writeLba = ~0u; toPhase (0); return; } break;
        case 0x03: buf.assign (std::max<size_t> (4, cmd[4]), 0); buf[0] = 0x70; if (buf.size() > 7) { buf[2] = sense; buf[7] = 10; } if (cmd[4] == 0) buf.resize (4); sense = 0; break;
        case 0x08: reads (lba6, cmd[4] ? cmd[4] : 256); break; case 0x28: reads ((uint32_t) cmd[2] << 24 | (uint32_t) cmd[3] << 16 | (uint32_t) cmd[4] << 8 | cmd[5], (uint32_t) cmd[7] << 8 | cmd[8]); break;
        case 0x0a: case 0x2a: { const uint32_t lba = op == 0x0a ? lba6 : (uint32_t) cmd[2] << 24 | (uint32_t) cmd[3] << 16 | (uint32_t) cmd[4] << 8 | cmd[5], n = op == 0x0a ? (cmd[4] ? cmd[4] : 256u) : (uint32_t) cmd[7] << 8 | cmd[8]; if (! d.write) { stat = 2; sense = 7; break; } writeLba = lba; buf.resize ((size_t) n * 512); toPhase (0); return; }
        case 0x12: { static const char id[] = "E-MU    VIRTUAL DISK    1.00"; buf.assign (36, 0); buf[0] = d.cd ? 5 : 0; buf[1] = d.cd ? 0x80 : 0; buf[2] = 1; buf[4] = 31; std::copy (id, id + 28, buf.begin() + 8); buf.resize (std::min<size_t> (36, cmd[4])); break; }
        case 0x25: { const uint32_t l = (uint32_t) d.blocks - 1; buf = { (u8) (l >> 24), (u8) (l >> 16), (u8) (l >> 8), (u8) l, 0, 0, 2, 0 }; break; }
        case 0x1a: { const uint32_t l = (uint32_t) d.blocks; buf.assign (12, 0); buf[0] = 11; buf[2] = d.write ? 0 : 0x80; buf[3] = 8; buf[5] = (u8) (l >> 16); buf[6] = (u8) (l >> 8); buf[7] = (u8) l; buf[10] = 2; buf.resize (std::min<size_t> (12, cmd[4])); break; } default: stat = 2; sense = 5; break;
    }
    toPhase (buf.empty() ? 3 : 1);
}
// fases: 0 datos hacia el disco, 1 datos del disco, 2 orden, 3 estado, 7 mensaje
void Scsi::ack()
{
    req = false; switch (phase) { case 0: if (++at >= buf.size()) { if (writeLba != ~0u) if (! dev[(size_t) target].write (writeLba, buf.data(), buf.size() / 512)) stat = 2; buf.clear(); toPhase (3); } else reqWait = 4; break; case 1: if (++at >= buf.size()) toPhase (3); else reqWait = 4; break; case 2: if (cmd.size() >= cmdLength (cmd[0])) run(); else reqWait = 20; break; case 3: toPhase (7); break; default: phase = -1; bsy = false; target = -1; if (mode & 4) irq = true; break; }
}
void Scsi::take (u8 v) { if (phase == 2) cmd.push_back (v); else if (phase == 0 && at < buf.size()) buf[at] = v; }
void Scsi::step (int n) { if (bsy && ! req && reqWait > 0) { reqWait -= n; if (reqWait <= 0 && (icr & 0x10) == 0) { req = true; if ((mode & 2) && phase >= 0 && phase != (tcr & 7)) irq = true; } else if (reqWait <= 0) reqWait = 1; } }
// el iniciador levanta SEL con el numero del disco en el bus y espera su BSY
void Scsi::choose() { if ((icr & 5) != 5 || (icr & 8) != 0 || (mode & 1) != 0 || bsy) return; for (int i = 0; i < 8; ++i) if ((odr >> i & 1) != 0 && dev[(size_t) i].blocks > 0) { target = i; bsy = true; return; } }
void Scsi::write (int r, u8 v)
{
    switch (r)
    {
        case 0: odr = v; choose(); break;
        case 1: { const u8 was = icr; icr = v; if (v & 0x80) { bsy = false; phase = -1; target = -1; irq = true; } if ((was & 4) != 0 && (v & 4) == 0 && target >= 0 && bsy) { cmd.clear(); toPhase (2); } choose(); if ((was & 0x10) == 0 && (v & 0x10) != 0 && req) { if (phase == 0 || phase == 2) take (odr); acked = true; req = false; } if ((was & 0x10) != 0 && (v & 0x10) == 0 && acked) { acked = false; ack(); } break; }
        case 2: mode = v; if ((v & 2) == 0) { dmaRun = false; irq = false; } break; case 3: tcr = v; break; case 4: selEn = v; break; case 5: case 6: case 7: dmaRun = true; break; default: break;
    }
}
u8 Scsi::read (int r)
{
    const u8 bus = phase == 1 && at < buf.size() ? buf[at] : phase == 3 ? stat : phase == 7 ? 0 : (icr & 1) ? odr : 0;
    switch (r) { case 0: return bus; case 1: return (u8) (icr | ((mode & 1) ? 0x40 : 0)); case 2: return mode; case 3: return tcr; case 4: return (u8) ((icr & 0x80) | (bsy || (icr & 8) ? 0x40 : 0) | (req ? 0x20 : 0) | (phase >= 0 ? (phase & 7) << 2 : 0) | ((icr & 4) ? 2 : 0)); case 5: return (u8) ((dmaRun && req && phase == (tcr & 7) ? 0x40 : 0) | (irq ? 0x10 : 0) | (phase < 0 || phase == (tcr & 7) ? 8 : 0) | (! bsy ? 4 : 0) | ((icr & 2) ? 2 : 0) | ((icr & 0x10) ? 1 : 0)); case 6: return bus; default: irq = false; return 0; }
}
u8 Scsi::dmaRead() { for (int i = 0; i < 400 && bsy && ! req; ++i) step (4); if (phase != 1 || phase != (tcr & 7) || ! req) return 0; const u8 v = buf[at]; ack(); for (int i = 0; i < 40 && bsy && ! req && phase == 1; ++i) step (4); return v; }
void Scsi::dmaWrite (u8 v) { for (int i = 0; i < 400 && bsy && ! req; ++i) step (4); if ((phase != 0 && phase != 2) || phase != (tcr & 7) || ! req) return; take (v); { const int was = phase; ack(); for (int i = 0; i < 40 && bsy && ! req && phase == was; ++i) step (4); } }
//--- puerto serie
void Scc::update() { irq = (c[0].wr[9] & 8) != 0 && pending() != 0; }
u8 Scc::pending() const { u8 v = 0; for (int i = 0; i < 2; ++i) { const auto& k = c[i]; const int s = i == 0 ? 3 : 0; if (! k.rx.empty() && (k.wr[1] & 0x18) != 0) v |= (u8) (4 << s); if (k.txIp && (k.wr[1] & 2) != 0) v |= (u8) (2 << s); } return v; }
void Scc::control (int ch, u8 v)
{
    auto& k = c[ch]; const int r = k.reg; k.reg = 0; if (r == 0) { k.reg = v & 7; const int cmd = v >> 3 & 7; if (cmd == 1) k.reg |= 8; else if (cmd == 5) k.txIp = false; update(); return; }
    if (r == 9) { c[0].wr[9] = c[1].wr[9] = v; const int m = v >> 6; for (int i = 0; i < 2; ++i) if (m == 3 || m == (i == 0 ? 2 : 1)) { const u8 keep = c[i].wr[9]; c[i] = {}; c[i].wr[9] = keep; } } else if (r == 2) c[0].wr[2] = c[1].wr[2] = v; else k.wr[r] = v; update();
}
u8 Scc::status (int ch)
{
    auto& k = c[ch]; const int r = k.reg; k.reg = 0; switch (r) { case 0: case 4: return (u8) ((k.rx.empty() ? 0 : 1) | (k.txBusy ? 0 : 4) | 0x40); case 1: case 5: return (u8) (7 | (k.txBusy ? 0 : 1)); case 2: case 6: if (ch == 0) return k.wr[2]; else { const u8 p = pending(); const int s = (p & 0x20) ? 6 : (p & 0x10) ? 4 : (p & 4) ? 2 : (p & 2) ? 0 : 3; return (u8) ((k.wr[2] & ~0x0e) | s << 1); } case 3: case 7: return ch == 0 ? pending() : 0; default: return k.wr[r]; }
}
void Scc::data (int ch, u8 v) { auto& k = c[ch]; k.txIp = false; k.txBusy = true; k.txLeft = 3200; if (ch == 0) out.push_back (v); update(); }
u8 Scc::take (int ch) { auto& k = c[ch]; u8 v = 0; if (! k.rx.empty()) { v = k.rx.front(); k.rx.pop_front(); } update(); return v; }
void Scc::step (int n) { for (auto& k : c) if (k.txBusy && (k.txLeft -= n) <= 0) { k.txBusy = false; k.txIp = true; update(); } }
//--- placa
Machine::Machine() : ram (0x30000), sound (0x800000) { cpu.read8 = [this] (u32 a) { return read (a); }; cpu.write8 = [this] (u32 a, u8 v) { write (a, v); }; for (u32 i = 0; i < 0x80; ++i) { cpu.page[0x40 + i] = &sound[(size_t) i << 16]; cpu.writable[0x40 + i] = true; } fdc.log = [this] (const char* t, u32 v) { say (t, fdc.head, v); }; scsi.log = [this] (const std::string& s) { if (log && logMax-- > 0) log (s); }; }
bool Machine::loadBoot (const std::vector<u8>& r) { if (r.size() != 0x8000) return false; rom = r; std::copy (r.begin(), r.end(), ram.begin()); cpu.page[1] = &ram[0x10000]; cpu.writable[1] = true; return true; }
void Machine::reset() { cpu.reset(); tg = st = false; }
void Machine::say (const char* t, u32 a, u32 v) { if (! log || logMax-- <= 0) return; char b[96]; std::snprintf (b, sizeof b, "%s %06x = %02x  (pc %06x)", t, a, v, cpu.m_pc); log (b); }
u8 Machine::latch() const { return (u8) ((scanIrq ? 0 : 1) | (scc.irq ? 0 : 2) | (fdc.irq ? 4 : 0) | (st ? 0 : 8) | (tg ? 16 : 0) | (scsi.irq ? 32 : 0) | 0x40); }
void Machine::irqs() { cpu.irq (scanIrq || scc.irq || fdc.irq || st || tg || scsi.irq); }
void Machine::run (int n)
{
    while (n > 0) { const int k = cpu.run (40); cycles += k; n -= k; if (pit.step (0, k) > 0) tg = true; if (pit.step (1, k / 10.0) > 0 && (misc & 0x40) == 0) st = true; scc.step (k); fdc.step (k); scsi.step (k); if (! scanIrq && ! scan.empty() && ++scanGap > 50) { scanIrq = true; scanGap = 0; } irqs(); }
}
// cola de botones del panel: pulsar, esperar, soltar
void Machine::type (int code, int waitAfter) { typed.push_back ({ code, true, 700000 }); typed.push_back ({ code, false, waitAfter * 10000 }); }
void Machine::button (int code, bool down) { if (code >= 0x100) { extra = down ? (u8) (extra | (code & 0xff)) : (u8) (extra & ~code); return; } if (code == 0x25) { if (down && reads > 6) { extra |= 8; return; } if (! down && (extra & 8) != 0) { extra &= ~8; return; } } scanPush (down ? 0xc0 : 0xc3); scanPush ((u8) code); }      // muestreando, el sistema solo mira ENTER en el puerto directo
void Machine::note (int key, int vel)      // el teclado es una matriz: posicion -> tecla (la 0 es el do grave)
{
    static constexpr u8 matrix[61] = { 0x00, 0x08, 0x10, 0x18, 0x20, 0x28, 0x30, 0x38, 0x01, 0x09, 0x11, 0x19, 0x21, 0x29, 0x31, 0x39, 0x02, 0x0a, 0x12, 0x1a, 0x22, 0x2a, 0x32, 0x3a, 0x03, 0x0b, 0x13, 0x1b, 0x23, 0x2b, 0x33, 0x3b, 0x04, 0x0c, 0x14, 0x1c, 0x24, 0x2c, 0x34, 0x3c, 0x05, 0x0d, 0x15, 0x1d, 0x25, 0x2d, 0x35, 0x2f, 0x06, 0x0e, 0x16, 0x1e, 0x26, 0x2e, 0x36, 0x37, 0x07, 0x0f, 0x17, 0x1f, 0x27 };
    for (int i = 0; i < 61; ++i) if (matrix[i] == key) { if (vel > 0) { scanPush ((u8) (0x80 | i)); scanPush ((u8) std::min (127, vel)); } else { scanPush (0xc2); scanPush ((u8) i); } return; }
}
void Machine::next (float* out)
{
    if (at >= 8)
    {
        at = 0; if (! typed.empty()) { if (typeWait > 0) typeWait -= 1667; else { const auto t = typed.front(); typed.pop_front(); button (t.code, t.down); typeWait = t.wait; } } else typeWait = 0; acc += 10.0e6 / 48000 * 8; const int k = (int) acc; acc -= k; run (k); audio.render (rf, pitch, cv, sound, chunk.data(), 8);
    }
    std::copy (chunk.begin() + at * Audio::kOut, chunk.begin() + (at + 1) * Audio::kOut, out); ++at;
}
//--- foto completa de la maquina
namespace { struct Out { std::vector<u8>& v; template <typename T> void operator() (const T& x) { const auto* p = reinterpret_cast<const u8*> (&x); v.insert (v.end(), p, p + sizeof x); } void bytes (const std::vector<u8>& x) { (*this) ((u32) x.size()); v.insert (v.end(), x.begin(), x.end()); } };
struct In { const std::vector<u8>& v; size_t at = 0; bool good = true; template <typename T> void operator() (T& x) { if (at + sizeof x > v.size()) { good = false; return; } std::copy (v.begin() + (std::ptrdiff_t) at, v.begin() + (std::ptrdiff_t) (at + sizeof x), reinterpret_cast<u8*> (&x)); at += sizeof x; } void bytes (std::vector<u8>& x) { u32 n = 0; (*this) (n); if (! good || at + n > v.size() || n != x.size()) { good = false; return; } std::copy (v.begin() + (std::ptrdiff_t) at, v.begin() + (std::ptrdiff_t) (at + n), x.begin()); at += n; } }; }
template <typename F> void Machine::each (F& f)
{
    auto& c = cpu; f (c.m_cfg); f (c.m_ssp); f (c.m_sps); f (c.m_pc); f (c.m_sb); f (c.m_fp); f (c.m_sp1); f (c.m_sp0); f (c.m_intbase); f (c.m_psr); f (c.m_mod); for (auto& x : c.m_r) f (x); for (auto& x : c.m_f) f (x); f (c.m_fsr); f (c.m_nmi_line); f (c.m_int_line); f (c.m_wait); f (c.m_sequential); f (c.m_ready);
    f (lcd); f (pit); f (fdc.status); f (fdc.track); f (fdc.sector); f (fdc.data); f (fdc.head); f (fdc.side); f (fdc.motor); f (fdc.index); f (scsi.odr); f (scsi.icr); f (scsi.mode); f (scsi.tcr); f (scsi.selEn); for (auto& x : scc.c) { f (x.wr); f (x.txIp); f (x.txBusy); f (x.txLeft); }
    f (leds); f (misc); f (rf); f (pitch); f (pitchHi); f (pitchHalf); f (cv); f (mux); f (extra); f (tg); f (st); f (cycles);
}
bool Machine::calm() const { return ! scsi.bsy && ! fdc.motor && typed.empty() && scan.empty(); }
void Machine::save (std::vector<u8>& v) const { Out o { v }; v.reserve (ram.size() + sound.size() / 2 + fdc.disk.size() + 2000); o ((u32) 0x45330001); const_cast<Machine*> (this)->each (o); o.bytes (ram); o.bytes (sound); o.bytes (fdc.disk); }
bool Machine::load (const std::vector<u8>& v) { In i { v }; u32 tag = 0; i (tag); if (tag != 0x45330001) return false; each (i); i.bytes (ram); i.bytes (sound); i.bytes (fdc.disk); scan.clear(); scanIrq = false; typed.clear(); scsi.bsy = scsi.req = scsi.irq = false; scsi.phase = scsi.target = -1; fdc.irq = false; irqs(); return i.good; }
u8 Machine::read (u32 a)
{
    if (a < 0x28000) return ram[a]; if (a >= 0xfffe00) return latch(); if ((a & 0xff0000) == 0x2c0000) return scsi.dmaRead(); if ((a & 0xfffff1) == 0x300000) { const u8 v = scsi.read (a >> 1 & 7); irqs(); return v; } if ((a & 0xfffff9) == 0x390000) return pit.read (a >> 1 & 3);
    if (a >= 0x3e8000 && a < 0x3e8100) { return (u8) (rf[(a >> 2) & 63] >> ((a & 3) * 8)); } if ((a & 0xfffff8) == 0xeb0000) return (a & 6) == 2 ? (u8) (lcd.ac & 127) : (a & 6) == 6 ? lcd.read() : 0;
    if ((a & 0xfffff9) == 0xf50008) { const u8 v = fdc.read (a >> 1 & 3); irqs(); return v; } if (a == 0xf10000) { u8 v = 0; if (! scan.empty()) { v = scan.front(); scan.pop_front(); } scanIrq = false; irqs(); return v; } if (a == 0xfa0000) return extra;
    if (a >= 0x368000 && a < 0x368004)
    {
        // pocas lecturas tras elegir canal: mandos. lecturas seguidas: esta muestreando, y el conversor marca el paso
        if (a == 0x368000 && ++reads > 6) { const double rate = (mux & 0x10) ? 44100.0 : 33333.0; if (cycles > lastRead + 3000000) inAt = 0; const auto slot = (uint64_t) ((double) cycles * rate / 1e7) + 1; const auto next = (uint64_t) ((double) slot * 1e7 / rate); if (next > cycles + 40) cpu.m_icount -= (int) std::min<uint64_t> (next - cycles - 40, 400); lastRead = cycles; const size_t i = (size_t) (inAt * inRate / rate); held[0] = i < inL.size() ? (int16_t) (inL[i] * 32000) : (int16_t) 0; held[1] = i < inR.size() ? (int16_t) (inR[i] * 32000) : held[0]; ++inAt; }
        if (reads > 6) { const u16 v = (u16) held[(a >> 1) & 1]; return (u8) (a & 1 ? v >> 8 : v); } const u16 v = (a & 2) ? (u16) (0 - adc[(size_t) (mux & 15)]) : 0; return (u8) (a & 1 ? v >> 8 : v);
    }
    if ((a & 0xfffff8) == 0x290000) { const int r = a >> 1 & 3; const u8 v = (a & 1) ? 0 : (r & 1) ? scc.take (r >= 2 ? 0 : 1) : scc.status (r >= 2 ? 0 : 1); irqs(); return v; } if (a >= 0xef0000 && a < 0xef0008) return (a & 7) == 3 ? 2 : 0; if (a >= 0xc00000 && a < 0xc80000) return 0;
    say ("lee", a, 0); return 0xff;
}
void Machine::write (u32 a, u8 v)
{
    if (a < 0x8000) return; if (a < 0x28000) { ram[a] = v; return; } if ((a & 0xff0000) == 0x2c0000) { scsi.dmaWrite (v); return; } if ((a & 0xfffff1) == 0x300000) { scsi.write (a >> 1 & 7, v); irqs(); return; } if ((a & 0xfffff9) == 0x390000) { pit.write (a >> 1 & 3, v); return; }
    if (a >= 0x3e8000 && a < 0x3e8100) { auto& r = rf[(a >> 2) & 63]; const int s = (a & 3) * 8; r = (r & ~(0xffu << s)) | (u32) v << s; return; } if (a == 0xc00000) { st = false; irqs(); return; } if (a == 0xc40000) { tg = false; irqs(); return; } if (a == 0xcc0000 || a == 0xcc0001) return;
    if (a == 0xd70000) {  misc = v; fdc.side = (v & 0x10) ? 0 : 1; fdc.motor = (v & 0x20) == 0; return; } if (a == 0xdb0000) { leds = (u16) ((leds & 0xff00) | v); return; } if (a == 0xdb0001) { leds = (u16) ((leds & 0xff) | v << 8); return; } if (a >= 0xd30010 && a < 0xd30030) { if (a & 1) return; const int i = (int) ((a - 0xd30010) >> 1) & 15; if ((pitchHalf >> i & 1) == 0) pitchHi[(size_t) i] = v; else pitch[(size_t) i] = (u16) ((pitchHi[(size_t) i] << 8 | v) & 0xfff); pitchHalf ^= (u16) (1 << i); return; }
    if (a >= 0xde0000 && a < 0xde00a0) { auto& p = cv[(a - 0xde0000) >> 1]; p = (u16) (a & 1 ? (p & 0xff) | v << 8 : (p & 0xff00) | v); return; } if (a == 0xeb0000) { lcd.command (v); return; } if (a == 0xeb0004) { lcd.data (v); return; } if ((a & 0xff0001) == 0xeb0001) return; if ((a & 0xfffff9) == 0xf50000) { fdc.write (a >> 1 & 3, v); irqs(); return; } if ((a & 0xfffff1) == 0xf50001) return;
    if (a == 0x360000) { mux = v; reads = 0; return; } if (a == 0x360001) return;
    if ((a & 0xfffff8) == 0x290000) { const int r = a >> 1 & 3; if (a & 1) return; if (r & 1) scc.data (r >= 2 ? 0 : 1, v); else scc.control (r >= 2 ? 0 : 1, v); irqs(); return; } if (a >= 0xef0000 && a < 0xef0008) { if ((a & 7) == 5 && serial) serial (v); return; } if (a >= 0xc00000 && a < 0xc80000) return;
    say ("escribe", a, v);
}
}
