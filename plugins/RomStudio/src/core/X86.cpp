#include "X86.h"
#include <bit>
#include <utility>

namespace rom90
{
void X86::reset() { r.fill (0); s = { 0, 0xffff, 0, 0 }; ip = 0; flags = 0xf002; irq = nmi = halted = false; shadow = false; }
void X86::zspB (uint8_t v) { set (ZF, v == 0); set (SF, v & 0x80); set (PF, ! (std::popcount (v) & 1)); }
void X86::zspW (uint16_t v) { set (ZF, v == 0); set (SF, v & 0x8000); set (PF, ! (std::popcount (uint8_t (v)) & 1)); }
void X86::interrupt (int v) { push (flags); flags &= uint16_t (~(IF | TF)); push (s[CS]); push (ip); ip = rw (uint32_t (v) * 4); s[CS] = rw (uint32_t (v) * 4 + 2); halted = false; cycles += 42; }
void X86::modrm()
{
    mod = fetch(); if (mod >= 0xc0) return; cycles += 5; int seg = DS;
    switch (mod & 7) { case 0: ea = uint16_t (r[BX] + r[SI]); break; case 1: ea = uint16_t (r[BX] + r[DI]); break; case 2: ea = uint16_t (r[BP] + r[SI]); seg = SS; break; case 3: ea = uint16_t (r[BP] + r[DI]); seg = SS; break; case 4: ea = r[SI]; break; case 5: ea = r[DI]; break; case 6: if (mod < 0x40) ea = fetch16(); else { ea = r[BP]; seg = SS; } break; default: ea = r[BX]; }
    if (mod >= 0x80) ea = uint16_t (ea + fetch16()); else if (mod >= 0x40) ea = uint16_t (ea + int8_t (fetch())); eaSeg = over >= 0 ? over : seg;
}
uint16_t X86::alu (int op, uint16_t a, uint16_t c, bool w)
{
    const uint32_t top = w ? 0x8000 : 0x80, m = w ? 0xffff : 0xff; uint32_t v = 0; const uint32_t cy = flags & CF; a &= uint16_t (m); c &= uint16_t (m);
    switch (op)
    {
        case 0: case 2: v = uint32_t (a) + c + (op == 2 ? cy : 0); set (CF, v > m); set (AF, (a ^ c ^ v) & 16); set (OF, (a ^ v) & (c ^ v) & top); break; case 1: v = a | c; set (CF | OF | AF, false); break; case 4: v = a & c; set (CF | OF | AF, false); break; case 6: v = a ^ c; set (CF | OF | AF, false); break;
        default: v = uint32_t (a) - c - (op == 3 ? cy : 0); set (CF, v > m); set (AF, (a ^ c ^ v) & 16); set (OF, (a ^ c) & (a ^ v) & top); break;
    }
    if (w) zspW (uint16_t (v)); else zspB (uint8_t (v)); return uint16_t (v & m);
}
uint16_t X86::shift (int op, uint16_t a, int n, bool w)
{
    if (! nec) n &= 31; if (n == 0) return a; const int bits = w ? 16 : 8; const uint32_t m = w ? 0xffff : 0xff, top = w ? 0x8000 : 0x80; uint32_t v = a & m; cycles += n;
    for (int i = 0; i < n; ++i)
    {
        const uint32_t old = v; const bool c = flags & CF; switch (op)
        {
            case 0: v = (v << 1 | v >> (bits - 1)) & m; set (CF, v & 1); set (OF, (old ^ v) & top); break; case 1: set (CF, v & 1); v = v >> 1 | (v & 1 ? top : 0); set (OF, (old ^ v) & top); break;
            case 2: set (CF, v & top); v = (v << 1 | (c ? 1 : 0)) & m; set (OF, (old ^ v) & top); break; case 3: set (CF, v & 1); v = v >> 1 | (c ? top : 0); set (OF, (old ^ v) & top); break;
            case 4: case 6: set (CF, v & top); v = v << 1 & m; set (OF, (old ^ v) & top); break; case 5: set (CF, v & 1); v >>= 1; set (OF, old & top); break; default: set (CF, v & 1); v = v >> 1 | (v & top); set (OF, false); break;
        }
    }
    if (op >= 4) { if (w) zspW (uint16_t (v)); else zspB (uint8_t (v)); set (AF, false); } return uint16_t (v);
}
bool X86::cond (int c) const { bool t = false; const bool lt = bool (flags & SF) != bool (flags & OF); switch (c >> 1) { case 0: t = flags & OF; break; case 1: t = flags & CF; break; case 2: t = flags & ZF; break; case 3: t = flags & (CF | ZF); break; case 4: t = flags & SF; break; case 5: t = flags & PF; break; case 6: t = lt; break; default: t = lt || (flags & ZF); } return t != bool (c & 1); }
void X86::strings (uint8_t op)
{
    const bool w = op & 1; const auto d = uint16_t (flags & DF ? (w ? -2 : -1) : (w ? 2 : 1)); const int src = over >= 0 ? over : DS; if (rep && r[CX] == 0) return; const uint16_t back = start;
    for (;;)
    {
        cycles += 8; switch (op & 0xfe)
        {
            case 0xa4: if (w) ww (lin (ES, r[DI]), rw (lin (src, r[SI]))); else wb (lin (ES, r[DI]), rb (lin (src, r[SI]))); r[SI] += d; r[DI] += d; break;
            case 0xa6: if (w) alu (7, rw (lin (src, r[SI])), rw (lin (ES, r[DI])), true); else alu (7, rb (lin (src, r[SI])), rb (lin (ES, r[DI])), false); r[SI] += d; r[DI] += d; break;
            case 0xaa: if (w) ww (lin (ES, r[DI]), r[AX]); else wb (lin (ES, r[DI]), uint8_t (r[AX])); r[DI] += d; break; case 0xac: if (w) r[AX] = rw (lin (src, r[SI])); else b (0) = rb (lin (src, r[SI])); r[SI] += d; break;
            case 0xae: alu (7, w ? r[AX] : uint8_t (r[AX]), w ? rw (lin (ES, r[DI])) : rb (lin (ES, r[DI])), w); r[DI] += d; break; case 0x6c: { const uint16_t v = in (r[DX], w); if (w) ww (lin (ES, r[DI]), v); else wb (lin (ES, r[DI]), uint8_t (v)); r[DI] += d; break; } default: out (r[DX], w ? rw (lin (src, r[SI])) : rb (lin (src, r[SI])), w); r[SI] += d;
        }
        if (! rep) return; if (--r[CX] == 0) return; const uint8_t k = op & 0xfe; if (k == 0xa6 || k == 0xae) { const bool stop = rep == 1 ? ! (flags & ZF) : rep == 2 ? bool (flags & ZF) : rep == 3 ? ! (flags & CF) : bool (flags & CF); if (stop) return; }
        if ((irq && (flags & IF)) || nmi || cycles > 400) { ip = back; return; }       // sigue despues
    }
}
void X86::divide (bool w, bool sign)
{
    if (w)
    {
        const uint32_t n = uint32_t (r[DX]) << 16 | r[AX], d = getW(); if (d == 0) { interrupt (0); return; } if (! sign) { const uint32_t q = n / d; if (q > 0xffff) { interrupt (0); return; } r[AX] = uint16_t (q); r[DX] = uint16_t (n % d); } else { const auto sn = int64_t (int32_t (n)); const int sd = int16_t (d); const int64_t q = sn / sd; if (q > 32767 || q < -32768) { interrupt (0); return; } r[AX] = uint16_t (q); r[DX] = uint16_t (sn % sd); } cycles += 34;
    }
    else { const uint32_t n = r[AX], d = getB(); if (d == 0) { interrupt (0); return; } if (! sign) { const uint32_t q = n / d; if (q > 0xff) { interrupt (0); return; } r[AX] = uint16_t (q | (n % d) << 8); } else { const int sn = int16_t (n), sd = int8_t (d), q = sn / sd; if (q > 127 || q < -128) { interrupt (0); return; } r[AX] = uint16_t (uint8_t (q) | uint8_t (sn % sd) << 8); } cycles += 24; }
}
// instrucciones propias de NEC (0F xx): bits, decimales empaquetados y campos de bits
void X86::extra()
{
    const uint8_t op = fetch(); if (op >= 0x10 && op < 0x20)
    {
        const bool w = op & 1; modrm(); const int n = (op & 8 ? fetch() : b (1)) & (w ? 15 : 7); const auto m = uint16_t (1 << n); const uint16_t v = w ? getW() : getB(); switch (op >> 1 & 3) { case 0: set (ZF, ! (v & m)); set (CF | OF, false); return; case 1: if (w) putW (v & uint16_t (~m)); else putB (uint8_t (v & ~m)); return; case 2: if (w) putW (v | m); else putB (uint8_t (v | m)); return; default: if (w) putW (v ^ m); else putB (uint8_t (v ^ m)); return; }
    }
    if (op == 0x20 || op == 0x22 || op == 0x26)
    {
        const int n = (b (1) + 1) / 2, src = over >= 0 ? over : DS; bool c = false, z = true; for (int i = 0; i < n; ++i) { const uint8_t x = rb (lin (src, uint16_t (r[SI] + i))), y = rb (lin (ES, uint16_t (r[DI] + i))); int a = (y >> 4) * 10 + (y & 15), k = (x >> 4) * 10 + (x & 15); if (op == 0x20) { a += k + c; c = a > 99; a %= 100; } else { a -= k + c; c = a < 0; if (c) a += 100; } const auto v = uint8_t (a / 10 << 4 | a % 10); if (v) z = false; if (op != 0x26) wb (lin (ES, uint16_t (r[DI] + i)), v); cycles += 18; } set (CF, c); set (ZF, z); return;
    }
    if (op == 0x28 || op == 0x2a) { modrm(); const uint8_t v = getB(), a = b (0); if (op == 0x28) { putB (uint8_t (v << 4 | (a & 15))); b (0) = uint8_t ((a & 0xf0) | v >> 4); } else { putB (uint8_t (a << 4 | v >> 4)); b (0) = uint8_t ((a & 0xf0) | (v & 15)); } return; }
    if (op == 0x31 || op == 0x33 || op == 0x39 || op == 0x3b)
    {
        const uint8_t m = fetch(); const int off = b (m & 7) & 15, len = ((op & 8 ? fetch() : b (m >> 3 & 7)) & 15) + 1, end = off + len; const uint32_t mask = (1u << len) - 1; const bool ext = op & 2; const int seg = ext ? (over >= 0 ? over : DS) : ES; auto& p = ext ? r[SI] : r[DI]; uint32_t v = rw (lin (seg, p)) | uint32_t (rw (lin (seg, uint16_t (p + 2)))) << 16;
        if (ext) r[AX] = uint16_t (v >> off & mask); else { v = (v & ~(mask << off)) | (r[AX] & mask) << off; ww (lin (seg, p), uint16_t (v)); if (end > 16) ww (lin (seg, uint16_t (p + 2)), uint16_t (v >> 16)); } if (end >= 16) p += 2; b (m & 7) = uint8_t (end & 15); cycles += 30; return;
    }
    ++unknown;
}
int X86::step()
{
    cycles = 0; over = -1; rep = 0; start = ip;
    if (shadow) shadow = false; else if (nmi) { nmi = false; interrupt (2); } else if (irq && (flags & IF)) { const int v = acknowledge ? acknowledge() : -1; if (v >= 0) { interrupt (v); clock += uint64_t (cycles); return cycles; } }
    if (halted) { clock += 4; return 4; }
    for (;;)
    {
        const uint8_t op = fetch(); cycles += 3;
        if (op < 0x40)
        {
            const int k = op >> 3, f = op & 7; if (f < 6)
            {
                if (f < 4) { modrm(); const int g = mod >> 3 & 7; uint16_t v; switch (f) { case 0: v = alu (k, getB(), b (g), false); if (k != 7) putB (uint8_t (v)); break; case 1: v = alu (k, getW(), r[size_t (g)], true); if (k != 7) putW (v); break; case 2: v = alu (k, b (g), getB(), false); if (k != 7) b (g) = uint8_t (v); break; default: v = alu (k, r[size_t (g)], getW(), true); if (k != 7) r[size_t (g)] = v; } }
                else if (f == 4) { const uint16_t v = alu (k, b (0), fetch(), false); if (k != 7) b (0) = uint8_t (v); } else { const uint16_t v = alu (k, r[AX], fetch16(), true); if (k != 7) r[AX] = v; } break;
            }
            if (op == 0x0f && nec) { extra(); break; }
            switch (op)
            {
                case 0x06: case 0x0e: case 0x16: case 0x1e: push (s[size_t (k)]); cycles += 6; break; case 0x07: case 0x17: case 0x1f: s[size_t (k)] = pop(); if (op == 0x17) shadow = true; cycles += 6; break; case 0x26: case 0x2e: case 0x36: case 0x3e: over = k & 3; continue;
                case 0x27: { const uint8_t a = b (0); const bool c = flags & CF; if ((a & 15) > 9 || (flags & AF)) { b (0) = uint8_t (b (0) + 6); set (AF, true); } else set (AF, false); if (a > 0x99 || c) { b (0) = uint8_t (b (0) + 0x60); set (CF, true); } else set (CF, false); zspB (b (0)); break; }
                case 0x2f: { const uint8_t a = b (0); const bool c = flags & CF; if ((a & 15) > 9 || (flags & AF)) { b (0) = uint8_t (b (0) - 6); set (AF, true); } else set (AF, false); if (a > 0x99 || c) { b (0) = uint8_t (b (0) - 0x60); set (CF, true); } else set (CF, false); zspB (b (0)); break; }
                case 0x37: if ((r[AX] & 15) > 9 || (flags & AF)) { r[AX] = uint16_t (r[AX] + 0x106); set (AF | CF, true); } else set (AF | CF, false); r[AX] &= 0xff0f; break; case 0x3f: if ((r[AX] & 15) > 9 || (flags & AF)) { r[AX] = uint16_t (r[AX] - 6); b (4) = uint8_t (b (4) - 1); set (AF | CF, true); } else set (AF | CF, false); r[AX] &= 0xff0f; break; default: ++unknown;
            }
            break;
        }
        if (op < 0x50) { auto& x = r[op & 7]; const bool c = flags & CF; x = alu (op < 0x48 ? 0 : 5, x, 1, true); set (CF, c); break; }
        if (op < 0x58) { r[SP] -= 2; ww (lin (SS, r[SP]), r[op & 7]); cycles += 7; break; } if (op < 0x60) { const uint16_t v = pop(); r[op & 7] = v; cycles += 7; break; } if (op >= 0x70 && op < 0x80) { jump (cond (op & 15)); break; }
        if (op >= 0xb0 && op < 0xb8) { b (op & 7) = fetch(); break; } if (op >= 0xb8 && op < 0xc0) { r[op & 7] = fetch16(); break; } if (op > 0x90 && op < 0x98) { std::swap (r[AX], r[op & 7]); break; }
        switch (op)
        {
            case 0x60: { const uint16_t sp = r[SP]; for (int i = 0; i < 8; ++i) push (i == SP ? sp : r[size_t (i)]); cycles += 33; break; } case 0x61: for (int i = 7; i >= 0; --i) { const uint16_t v = pop(); if (i != SP) r[size_t (i)] = v; } cycles += 48; break;
            case 0x62: { modrm(); const auto v = int16_t (r[mod >> 3 & 7]); if (v < int16_t (memW (ea)) || v > int16_t (memW (uint16_t (ea + 2)))) interrupt (5); cycles += 30; break; } case 0x64: case 0x65: if (nec) { rep = op == 0x65 ? 3 : 4; continue; } ++unknown; break;
            case 0x68: push (fetch16()); cycles += 7; break; case 0x6a: push (uint16_t (int8_t (fetch()))); cycles += 7; break; case 0x69: case 0x6b: { modrm(); const int a = int16_t (getW()), c = op == 0x69 ? int16_t (fetch16()) : int8_t (fetch()); const int v = a * c; r[mod >> 3 & 7] = uint16_t (v); set (CF | OF, v != int16_t (v)); cycles += 20; break; }
            case 0x6c: case 0x6d: case 0x6e: case 0x6f: case 0xa4: case 0xa5: case 0xa6: case 0xa7: case 0xaa: case 0xab: case 0xac: case 0xad: case 0xae: case 0xaf: strings (op); break;
            case 0x80: case 0x82: { modrm(); const int k = mod >> 3 & 7; const uint8_t a = getB(); const uint16_t v = alu (k, a, fetch(), false); if (k != 7) putB (uint8_t (v)); break; } case 0x81: case 0x83: { modrm(); const int k = mod >> 3 & 7; const uint16_t a = getW(), c = op == 0x81 ? fetch16() : uint16_t (int8_t (fetch())); const uint16_t v = alu (k, a, c, true); if (k != 7) putW (v); break; }
            case 0x84: modrm(); alu (4, getB(), b (mod >> 3 & 7), false); break; case 0x85: modrm(); alu (4, getW(), r[mod >> 3 & 7], true); break; case 0x86: { modrm(); const uint8_t v = getB(); putB (b (mod >> 3 & 7)); b (mod >> 3 & 7) = v; break; } case 0x87: { modrm(); const uint16_t v = getW(); putW (r[mod >> 3 & 7]); r[mod >> 3 & 7] = v; break; }
            case 0x88: modrm(); putB (b (mod >> 3 & 7)); break; case 0x89: modrm(); putW (r[mod >> 3 & 7]); break; case 0x8a: modrm(); b (mod >> 3 & 7) = getB(); break; case 0x8b: modrm(); r[mod >> 3 & 7] = getW(); break; case 0x8c: modrm(); putW (s[mod >> 3 & 3]); break; case 0x8d: modrm(); r[mod >> 3 & 7] = ea; break; case 0x8e: modrm(); s[mod >> 3 & 3] = getW(); shadow = true; break;
            case 0x8f: { modrm(); const uint16_t v = pop(); putW (v); cycles += 12; break; } case 0x90: break; case 0x98: r[AX] = uint16_t (int8_t (r[AX])); break; case 0x99: r[DX] = r[AX] & 0x8000 ? 0xffff : 0; break; case 0x9a: { const uint16_t o = fetch16(), g = fetch16(); push (s[CS]); push (ip); ip = o; s[CS] = g; cycles += 20; break; } case 0x9b: if (testPin && ! testPin()) --ip; break;   // WAIT: espera a la patita TEST
            case 0x9c: push (flags); cycles += 6; break; case 0x9d: flags = uint16_t ((pop() & 0x0fd5) | 0xf002); cycles += 5; break; case 0x9e: flags = uint16_t ((flags & 0xff00) | (b (4) & 0xd5) | 2); break; case 0x9f: b (4) = uint8_t (flags); break;
            case 0xa0: b (0) = rb (lin (over >= 0 ? over : DS, fetch16())); cycles += 6; break; case 0xa1: r[AX] = rw (lin (over >= 0 ? over : DS, fetch16())); cycles += 6; break; case 0xa2: wb (lin (over >= 0 ? over : DS, fetch16()), b (0)); cycles += 6; break; case 0xa3: ww (lin (over >= 0 ? over : DS, fetch16()), r[AX]); cycles += 6; break;
            case 0xa8: alu (4, b (0), fetch(), false); break; case 0xa9: alu (4, r[AX], fetch16(), true); break; case 0xc0: modrm(); { const uint8_t a = getB(); putB (uint8_t (shift (mod >> 3 & 7, a, fetch(), false))); } break; case 0xc1: modrm(); { const uint16_t a = getW(); putW (shift (mod >> 3 & 7, a, fetch(), true)); } break;
            case 0xc2: { const uint16_t n = fetch16(); ip = pop(); r[SP] += n; cycles += 14; break; } case 0xc3: ip = pop(); cycles += 13; break; case 0xc4: case 0xc5: modrm(); r[mod >> 3 & 7] = memW (ea); s[op == 0xc4 ? ES : DS] = memW (uint16_t (ea + 2)); cycles += 10; break; case 0xc6: modrm(); putB (fetch()); break; case 0xc7: modrm(); putW (fetch16()); break;
            case 0xc8: { const uint16_t n = fetch16(); const int lv = fetch() & 31; push (r[BP]); const uint16_t f = r[SP]; if (lv > 0) { for (int i = 1; i < lv; ++i) { r[BP] -= 2; push (rw (lin (SS, r[BP]))); } push (f); } r[BP] = f; r[SP] -= n; cycles += 14; break; } case 0xc9: r[SP] = r[BP]; r[BP] = pop(); cycles += 6; break;
            case 0xca: { const uint16_t n = fetch16(); ip = pop(); s[CS] = pop(); r[SP] += n; cycles += 22; break; } case 0xcb: ip = pop(); s[CS] = pop(); cycles += 19; break; case 0xcc: interrupt (3); break; case 0xcd: interrupt (fetch()); break; case 0xce: if (flags & OF) interrupt (4); break; case 0xcf: ip = pop(); s[CS] = pop(); flags = uint16_t ((pop() & 0x0fd5) | 0xf002); cycles += 25; break;
            case 0xd0: modrm(); putB (uint8_t (shift (mod >> 3 & 7, getB(), 1, false))); break; case 0xd1: modrm(); putW (shift (mod >> 3 & 7, getW(), 1, true)); break; case 0xd2: modrm(); putB (uint8_t (shift (mod >> 3 & 7, getB(), b (1), false))); break; case 0xd3: modrm(); putW (shift (mod >> 3 & 7, getW(), b (1), true)); break;
            case 0xd4: { int n = fetch(); if (nec) n = 10; if (n == 0) { interrupt (0); break; } const uint8_t a = b (0); b (4) = uint8_t (a / n); b (0) = uint8_t (a % n); zspB (b (0)); cycles += 16; break; } case 0xd5: { int n = fetch(); if (nec) n = 10; b (0) = uint8_t (b (4) * n + b (0)); b (4) = 0; zspB (b (0)); cycles += 12; break; } case 0xd7: b (0) = rb (lin (over >= 0 ? over : DS, uint16_t (r[BX] + b (0)))); cycles += 8; break;
            case 0xd8: case 0xd9: case 0xda: case 0xdb: case 0xdc: case 0xdd: case 0xde: case 0xdf: modrm(); break; case 0xe0: --r[CX]; jump (r[CX] != 0 && ! (flags & ZF)); break; case 0xe1: --r[CX]; jump (r[CX] != 0 && (flags & ZF)); break; case 0xe2: --r[CX]; jump (r[CX] != 0); break; case 0xe3: jump (r[CX] == 0); break;
            case 0xe4: b (0) = uint8_t (in (fetch(), false)); cycles += 7; break; case 0xe5: r[AX] = in (fetch(), true); cycles += 7; break; case 0xe6: { const uint8_t p = fetch(); out (p, b (0), false); cycles += 6; break; } case 0xe7: { const uint8_t p = fetch(); out (p, r[AX], true); cycles += 6; break; }
            case 0xe8: { const uint16_t d = fetch16(); push (ip); ip = uint16_t (ip + d); cycles += 12; break; } case 0xe9: { const uint16_t d = fetch16(); ip = uint16_t (ip + d); cycles += 11; break; } case 0xea: { const uint16_t o = fetch16(), g = fetch16(); ip = o; s[CS] = g; cycles += 11; break; } case 0xeb: jump (true); break;
            case 0xec: b (0) = uint8_t (in (r[DX], false)); cycles += 5; break; case 0xed: r[AX] = in (r[DX], true); cycles += 5; break; case 0xee: out (r[DX], b (0), false); cycles += 4; break; case 0xef: out (r[DX], r[AX], true); cycles += 4; break; case 0xf0: continue; case 0xf2: rep = 2; continue; case 0xf3: rep = 1; continue; case 0xf4: halted = true; break; case 0xf5: flags ^= CF; break;
            case 0xf6: modrm(); switch (mod >> 3 & 7)
            {
                case 0: case 1: { const uint8_t a = getB(); alu (4, a, fetch(), false); break; } case 2: putB (uint8_t (~getB())); break; case 3: { const uint8_t a = getB(); putB (uint8_t (alu (5, 0, a, false))); break; } case 4: r[AX] = uint16_t (b (0) * getB()); set (CF | OF, r[AX] > 0xff); cycles += 24; break; case 5: r[AX] = uint16_t (int8_t (b (0)) * int8_t (getB())); set (CF | OF, int16_t (r[AX]) != int8_t (r[AX])); cycles += 24; break; case 6: divide (false, false); break; default: divide (false, true);
            }
            break;
            case 0xf7: modrm(); switch (mod >> 3 & 7)
            {
                case 0: case 1: { const uint16_t a = getW(); alu (4, a, fetch16(), true); break; } case 2: putW (uint16_t (~getW())); break; case 3: { const uint16_t a = getW(); putW (alu (5, 0, a, true)); break; } case 4: { const uint32_t v = uint32_t (r[AX]) * getW(); r[AX] = uint16_t (v); r[DX] = uint16_t (v >> 16); set (CF | OF, v > 0xffff); cycles += 34; break; } case 5: { const int32_t v = int32_t (int16_t (r[AX])) * int16_t (getW()); r[AX] = uint16_t (v); r[DX] = uint16_t (uint32_t (v) >> 16); set (CF | OF, v != int16_t (v)); cycles += 34; break; } case 6: divide (true, false); break; default: divide (true, true);
            }
            break;
            case 0xf8: set (CF, false); break; case 0xf9: set (CF, true); break; case 0xfa: set (IF, false); break; case 0xfb: set (IF, true); shadow = true; break; case 0xfc: set (DF, false); break; case 0xfd: set (DF, true); break;
            case 0xfe: { modrm(); const bool c = flags & CF; putB (uint8_t (alu (mod & 0x38 ? 5 : 0, getB(), 1, false))); set (CF, c); break; }
            case 0xff: modrm(); switch (mod >> 3 & 7)
            {
                case 0: case 1: { const bool c = flags & CF; putW (alu (mod & 8 ? 5 : 0, getW(), 1, true)); set (CF, c); break; } case 2: { const uint16_t v = getW(); push (ip); ip = v; cycles += 10; break; } case 3: { const uint16_t o = memW (ea), g = memW (uint16_t (ea + 2)); push (s[CS]); push (ip); ip = o; s[CS] = g; cycles += 33; break; } case 4: ip = getW(); cycles += 8; break; case 5: { const uint16_t o = memW (ea); s[CS] = memW (uint16_t (ea + 2)); ip = o; cycles += 22; break; } default: push (getW()); cycles += 8;
            }
            break;
            default: ++unknown;
        }
        break;
    }
    clock += uint64_t (cycles); return cycles;
}
}
