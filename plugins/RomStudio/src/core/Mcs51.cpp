#include "Mcs51.h"

namespace rom90
{
namespace { enum : uint8_t { SP = 0x81, DPL = 0x82, DPH = 0x83, PCON = 0x87, TCON = 0x88, TMOD = 0x89, TL0 = 0x8a, TL1 = 0x8b, TH0 = 0x8c, TH1 = 0x8d, SCON = 0x98, SBUF = 0x99, IE = 0xa8, IP = 0xb8, PSW = 0xd0, ACC = 0xe0, B = 0xf0 }; }
void Mcs51::reset() { sfr.fill (0); S (SP) = 7; for (uint8_t a : { 0x80, 0x90, 0xa0, 0xb0 }) S (a) = 0xff; pc = 0; level = 0; rx.clear(); rxAt = txAt = 0; sending = false; cycles = 0; }
uint8_t Mcs51::rd (uint8_t a, bool latchOnly)
{
    if (a < 128) return ram[a]; if ((a == 0x90 || a == 0xb0) && ! latchOnly && pins) return uint8_t (S (a) & pins (a == 0x90 ? 1 : 3)); if (a == PSW) { uint8_t x = S (ACC); x ^= uint8_t (x >> 4); x ^= uint8_t (x >> 2); x ^= uint8_t (x >> 1); return uint8_t ((S (PSW) & 0xfe) | (x & 1)); } return S (a);
}
void Mcs51::wr (uint8_t a, uint8_t v)
{
    if (a < 128) { ram[a] = v; return; } if (a == SBUF) { sending = true; txAt = 320; if (serialOut) serialOut (v); return; } S (a) = v; if ((a == 0x90 || a == 0xb0) && latch) latch (a == 0x90 ? 1 : 3, v);
}
bool Mcs51::bit (uint8_t b, bool l) { return b < 128 ? ram[size_t (0x20 + (b >> 3))] >> (b & 7) & 1 : rd (b & 0xf8, l) >> (b & 7) & 1; }
void Mcs51::setBit (uint8_t b, bool v) { const uint8_t a = b < 128 ? uint8_t (0x20 + (b >> 3)) : uint8_t (b & 0xf8), m = uint8_t (1 << (b & 7)); const uint8_t o = a < 128 ? ram[a] : S (a); wr (a, v ? uint8_t (o | m) : uint8_t (o & ~m)); }
void Mcs51::add (uint8_t v, bool c) { const int a = S (ACC), k = c ? 1 : 0, r = a + v + k; uint8_t p = S (PSW) & 0x3b; if (r > 255) p |= 0x80; if ((a & 15) + (v & 15) + k > 15) p |= 0x40; if (~(a ^ v) & (a ^ r) & 0x80) p |= 4; S (PSW) = p; S (ACC) = uint8_t (r); }
void Mcs51::subb (uint8_t v) { const int a = S (ACC), k = S (PSW) >> 7, r = a - v - k; uint8_t p = S (PSW) & 0x3b; if (r < 0) p |= 0x80; if ((a & 15) - (v & 15) - k < 0) p |= 0x40; if ((a ^ v) & (a ^ r) & 0x80) p |= 4; S (PSW) = p; S (ACC) = uint8_t (r); }
void Mcs51::timers (int n)
{
    for (int t = 0; t < 2; ++t)
    {
        const uint8_t mode = S (TMOD) >> (t * 4) & 15; if (! (S (TCON) >> (4 + t * 2) & 1) || (mode & 4)) continue; auto &l = S (uint8_t (TL0 + t)), &h = S (uint8_t (TH0 + t)); bool over = false;
        if ((mode & 3) == 2) { int v = l + n; while (v > 255) { v = v - 256 + h; over = true; } l = uint8_t (v); } else if ((mode & 3) == 1) { const int v = (h << 8 | l) + n; over = v > 0xffff; h = uint8_t (v >> 8); l = uint8_t (v); } else if ((mode & 3) == 0) { const int v = (h << 5 | (l & 31)) + n; over = v > 0x1fff; h = uint8_t (v >> 5); l = uint8_t (v & 31); }
        if (over) S (TCON) |= uint8_t (t ? 0x80 : 0x20);
    }
    if (rxAt > 0) rxAt -= n; if (rxAt <= 0 && ! rx.empty() && (S (SCON) & 0x10) && ! (S (SCON) & 1)) { S (SBUF) = rx.front(); rx.pop_front(); S (SCON) |= 1; rxAt = 320; } if (sending && (txAt -= n) <= 0) { sending = false; S (SCON) |= 2; }
}
bool Mcs51::interrupts()
{
    const uint8_t ie = S (IE); if (! (ie & 0x80)) return false; const uint8_t tc = S (TCON); const bool on[5] = { bool (tc & 2), bool (tc & 0x20), bool (tc & 8), bool (tc & 0x80), bool (S (SCON) & 3) };
    for (int pri = 1; pri >= 0; --pri) { if (level > pri) break; for (int i = 0; i < 5; ++i) if (on[i] && (ie >> i & 1) && (S (IP) >> i & 1) == pri) { push (uint8_t (pc)); push (uint8_t (pc >> 8)); pc = uint16_t (3 + i * 8); levels[level > 1 ? 1 : level] = level; level = pri + 1; if (i == 1) S (TCON) &= 0xdf; if (i == 3) S (TCON) &= 0x7f; if (i == 0) S (TCON) &= 0xfd; if (i == 2) S (TCON) &= 0xf7; return true; } } return false;
}
int Mcs51::step()
{
    if (! justReti && interrupts()) { timers (2); cycles += 2; return 2; } justReti = false;
    const uint8_t op = fetch(); int n = 1; auto& A = S (ACC); const int lo = op & 15; auto dptr = [this] { return uint16_t (S (DPH) << 8 | S (DPL)); };
    auto src = [&] () -> uint8_t { return lo == 4 ? fetch() : lo == 5 ? rd (fetch()) : lo < 8 ? ram[R (lo & 1)] : R (lo & 7); };      // #dato, directo, @Ri, Rn
    if ((op & 31) == 1) { const uint8_t l = fetch(); pc = uint16_t ((pc & 0xf800) | (op & 0xe0) << 3 | l); n = 2; } else if ((op & 31) == 17) { const uint8_t l = fetch(); push (uint8_t (pc)); push (uint8_t (pc >> 8)); pc = uint16_t ((pc & 0xf800) | (op & 0xe0) << 3 | l); n = 2; }
    else if (lo >= 4) switch (op >> 4)
    {
        case 0: if (lo == 4) ++A; else if (lo == 5) { const uint8_t d = fetch(); wr (d, uint8_t (rd (d, true) + 1)); } else if (lo < 8) ++ram[R (lo & 1)]; else ++R (lo & 7); break;
        case 1: if (lo == 4) --A; else if (lo == 5) { const uint8_t d = fetch(); wr (d, uint8_t (rd (d, true) - 1)); } else if (lo < 8) --ram[R (lo & 1)]; else --R (lo & 7); break;
        case 2: add (src(), false); break; case 3: add (src(), S (PSW) & 0x80); break; case 4: A |= src(); break; case 5: A &= src(); break; case 6: A ^= src(); break;
        case 7: if (lo == 4) A = fetch(); else if (lo == 5) { const uint8_t d = fetch(); wr (d, fetch()); n = 2; } else if (lo < 8) ram[R (lo & 1)] = fetch(); else R (lo & 7) = fetch(); break;
        case 8: n = 2; if (lo == 4) { n = 4; if (S (B) == 0) { S (PSW) = uint8_t ((S (PSW) & 0x7f) | 4); } else { const uint8_t q = uint8_t (A / S (B)), r = uint8_t (A % S (B)); A = q; S (B) = r; S (PSW) &= 0x7b; } } else if (lo == 5) { const uint8_t s = fetch(), d = fetch(); wr (d, rd (s)); } else { const uint8_t d = fetch(); wr (d, lo < 8 ? ram[R (lo & 1)] : R (lo & 7)); } break;
        case 9: subb (src()); break;
        case 10: if (lo == 4) { n = 4; const int r = A * S (B); A = uint8_t (r); S (B) = uint8_t (r >> 8); S (PSW) = uint8_t ((S (PSW) & 0x7b) | (r > 255 ? 4 : 0)); } else if (lo == 5) {} else { n = 2; const uint8_t v = rd (fetch()); if (lo < 8) ram[R (lo & 1)] = v; else R (lo & 7) = v; } break;
        case 11: { n = 2; const uint8_t a = lo == 4 || lo == 5 ? A : lo < 8 ? ram[R (lo & 1)] : R (lo & 7), v = lo == 5 ? rd (fetch()) : fetch(), o = fetch(); S (PSW) = uint8_t ((S (PSW) & 0x7f) | (a < v ? 0x80 : 0)); if (a != v) rel (o); break; }
        case 12: if (lo == 4) A = uint8_t (A << 4 | A >> 4); else if (lo == 5) { const uint8_t d = fetch(), t = rd (d); wr (d, A); A = t; } else { auto& r = lo < 8 ? ram[R (lo & 1)] : R (lo & 7); const uint8_t t = r; r = A; A = t; } break;
        case 13: if (lo == 4) { int v = A; if ((v & 15) > 9 || (S (PSW) & 0x40)) v += 6; if (v > 0x9f || (S (PSW) & 0x80)) v += 0x60; if (v > 255) S (PSW) |= 0x80; A = uint8_t (v); } else if (lo == 5) { n = 2; const uint8_t d = fetch(), o = fetch(), v = uint8_t (rd (d, true) - 1); wr (d, v); if (v) rel (o); } else if (lo < 8) { auto& r = ram[R (lo & 1)]; const uint8_t t = r; r = uint8_t ((r & 0xf0) | (A & 15)); A = uint8_t ((A & 0xf0) | (t & 15)); } else { n = 2; const uint8_t o = fetch(); if (--R (lo & 7)) rel (o); } break;
        case 14: A = lo == 4 ? uint8_t (0) : src(); break;
        case 15: if (lo == 4) A = uint8_t (~A); else if (lo == 5) wr (fetch(), A); else if (lo < 8) ram[R (lo & 1)] = A; else R (lo & 7) = A; break;
    }
    else switch (op)
    {
        case 0x00: break; case 0x02: { const uint8_t h = fetch(), l = fetch(); pc = uint16_t (h << 8 | l); n = 2; break; } case 0x12: { const uint8_t h = fetch(), l = fetch(); push (uint8_t (pc)); push (uint8_t (pc >> 8)); pc = uint16_t (h << 8 | l); n = 2; break; }
        case 0x03: A = uint8_t (A >> 1 | A << 7); break; case 0x23: A = uint8_t (A << 1 | A >> 7); break; case 0x13: { const uint8_t c = A & 1; A = uint8_t (A >> 1 | (S (PSW) & 0x80)); S (PSW) = uint8_t ((S (PSW) & 0x7f) | c << 7); break; } case 0x33: { const uint8_t c = A >> 7; A = uint8_t (A << 1 | S (PSW) >> 7); S (PSW) = uint8_t ((S (PSW) & 0x7f) | c << 7); break; }
        case 0x10: { n = 2; const uint8_t b = fetch(), o = fetch(); if (bit (b, true)) { setBit (b, false); rel (o); } break; } case 0x20: { n = 2; const uint8_t b = fetch(), o = fetch(); if (bit (b)) rel (o); break; } case 0x30: { n = 2; const uint8_t b = fetch(), o = fetch(); if (! bit (b)) rel (o); break; }
        case 0x22: case 0x32: { n = 2; const uint8_t h = pop(), l = pop(); pc = uint16_t (h << 8 | l); if (op == 0x32) { level = level > 0 ? levels[level > 1 ? 1 : 0] : 0; if (level < 0) level = 0; justReti = true; } break; }
        case 0x40: { n = 2; const uint8_t o = fetch(); if (S (PSW) & 0x80) rel (o); break; } case 0x50: { n = 2; const uint8_t o = fetch(); if (! (S (PSW) & 0x80)) rel (o); break; } case 0x60: { n = 2; const uint8_t o = fetch(); if (A == 0) rel (o); break; } case 0x70: { n = 2; const uint8_t o = fetch(); if (A) rel (o); break; } case 0x80: n = 2; rel (fetch()); break;
        case 0x42: { const uint8_t d = fetch(); wr (d, rd (d, true) | A); break; } case 0x43: { n = 2; const uint8_t d = fetch(), v = fetch(); wr (d, rd (d, true) | v); break; } case 0x52: { const uint8_t d = fetch(); wr (d, rd (d, true) & A); break; } case 0x53: { n = 2; const uint8_t d = fetch(), v = fetch(); wr (d, rd (d, true) & v); break; } case 0x62: { const uint8_t d = fetch(); wr (d, rd (d, true) ^ A); break; } case 0x63: { n = 2; const uint8_t d = fetch(), v = fetch(); wr (d, rd (d, true) ^ v); break; }
        case 0x72: case 0xa0: case 0x82: case 0xb0: { n = 2; const uint8_t b = fetch(); const bool c = S (PSW) & 0x80, v = bit (b) != (op == 0xa0 || op == 0xb0), r = op == 0x72 || op == 0xa0 ? c || v : c && v; S (PSW) = uint8_t ((S (PSW) & 0x7f) | (r ? 0x80 : 0)); break; }
        case 0x73: pc = uint16_t (dptr() + A); n = 2; break; case 0x83: A = code (uint16_t (pc + A)); n = 2; break; case 0x93: A = code (uint16_t (dptr() + A)); n = 2; break; case 0x90: S (DPH) = fetch(); S (DPL) = fetch(); n = 2; break; case 0xa3: { const uint16_t d = uint16_t (dptr() + 1); S (DPH) = uint8_t (d >> 8); S (DPL) = uint8_t (d); n = 2; break; }
        case 0x92: { n = 2; const bool c = S (PSW) & 0x80; setBit (fetch(), c); break; } case 0xa2: { const bool v = bit (fetch()); S (PSW) = uint8_t ((S (PSW) & 0x7f) | (v ? 0x80 : 0)); break; }
        case 0xb2: { const uint8_t b = fetch(); setBit (b, ! bit (b, true)); break; } case 0xb3: S (PSW) ^= 0x80; break; case 0xc2: setBit (fetch(), false); break; case 0xc3: S (PSW) &= 0x7f; break; case 0xd2: setBit (fetch(), true); break; case 0xd3: S (PSW) |= 0x80; break;
        case 0xc0: n = 2; push (rd (fetch())); break; case 0xd0: { n = 2; const uint8_t d = fetch(); wr (d, pop()); break; }
        case 0xe0: A = readX (dptr()); n = 2; break; case 0xe2: case 0xe3: A = readX (uint16_t (S (0xa0) << 8 | R (op & 1))); n = 2; break; case 0xf0: writeX (dptr(), A); n = 2; break; case 0xf2: case 0xf3: writeX (uint16_t (S (0xa0) << 8 | R (op & 1)), A); n = 2; break;
        default: break;
    }
    timers (n); cycles += uint64_t (n); return n;
}
}
