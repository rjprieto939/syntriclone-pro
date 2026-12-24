#include "M68000.h"

namespace rom90
{
uint32_t M68000::rd (uint32_t a, int s) { a &= 0xffffff; if (s == 1) { cyc += 4; return read8 (a); } if (s == 2) { cyc += 4; return read16 (a & ~1u); } cyc += 8; const uint32_t h = read16 (a & ~1u); return h << 16 | read16 ((a + 2) & 0xfffffe); }
void M68000::wr (uint32_t a, int s, uint32_t v) { a &= 0xffffff; if (s == 1) { cyc += 4; write8 (a, uint8_t (v)); } else if (s == 2) { cyc += 4; write16 (a & ~1u, uint16_t (v)); } else { cyc += 8; write16 (a & ~1u, uint16_t (v >> 16)); write16 ((a + 2) & 0xfffffe, uint16_t (v)); } }
void M68000::reset() { for (auto& v : r) v = 0; sr = 0x2700; stopped = false; pending = 0; other = 0; r[15] = uint32_t (read16 (0)) << 16 | read16 (2); pc = uint32_t (read16 (4)) << 16 | read16 (6); }
void M68000::setSr (uint16_t v) { v &= 0xa71f; if ((v ^ sr) & 0x2000) std::swap (r[15], other); sr = v; }
void M68000::trap (int vec) { const uint16_t old = sr; setSr (uint16_t ((sr | 0x2000) & 0x7fff)); push (pc); push16 (old); pc = rd (uint32_t (vec) * 4, 4); cyc += 14; }
uint32_t M68000::index (uint32_t base) { const uint16_t e = fetch(); uint32_t x = r[e >> 12]; if (! (e & 0x800)) x = ext (x, 2); cyc += 2; return base + x + ext (e, 1); }
uint32_t M68000::ea (int m, int n, int s)
{
    switch (m)
    {
        case 2: return r[8 + n];
        case 3: { const uint32_t a = r[8 + n]; r[8 + n] += uint32_t (s == 1 && n == 7 ? 2 : s); return a; }
        case 4: cyc += 2; return r[8 + n] -= uint32_t (s == 1 && n == 7 ? 2 : s);
        case 5: { const uint32_t b = r[8 + n]; return b + ext (fetch(), 2); }
        case 6: return index (r[8 + n]);
        default: switch (n) { case 0: return ext (fetch(), 2); case 1: return fetch32(); case 2: { const uint32_t p = pc; return p + ext (fetch(), 2); } case 3: { const uint32_t p = pc; return index (p); } default: { const uint32_t p = pc; pc += s == 4 ? 4 : 2; cyc += s == 4 ? 8 : 4; return s == 1 ? p + 1 : p; } }
    }
}
uint32_t M68000::get (int m, int n, int s) { if (m == 0) return r[n] & mask (s); if (m == 1) return r[8 + n] & mask (s); at = ea (m, n, s); if (m == 7 && n == 4) { cyc -= s == 4 ? 8 : 4; } return rd (at, s); }
void M68000::put (int m, int n, int s, uint32_t v) { if (m == 0) r[n] = (r[n] & ~mask (s)) | (v & mask (s)); else if (m == 1) r[8 + n] = ext (v, s); else wr (ea (m, n, s), s, v); }
void M68000::again (int m, int n, int s, uint32_t v) { if (m == 0) r[n] = (r[n] & ~mask (s)) | (v & mask (s)); else wr (at, s, v); }     // escribe donde se acaba de leer
uint32_t M68000::add (uint32_t d, uint32_t s, int z, bool x, bool sticky)
{
    d &= mask (z); s &= mask (z); const uint64_t t = uint64_t (d) + s + (x && (sr & X) ? 1 : 0); const uint32_t v = uint32_t (t) & mask (z); const bool c = t > mask (z); int f = (v & msb (z) ? N : 0) | (c ? C | X : 0) | (((~(d ^ s) & (d ^ v)) & msb (z)) ? V : 0); if (v == 0) f |= sticky ? sr & Z : Z; sr = uint16_t ((sr & ~31) | f); return v;
}
uint32_t M68000::sub (uint32_t d, uint32_t s, int z, bool x, bool sticky, bool keepX)
{
    d &= mask (z); s &= mask (z); const uint64_t b = uint64_t (s) + (x && (sr & X) ? 1 : 0); const uint32_t v = uint32_t (d - b) & mask (z); const bool c = b > d; int f = (v & msb (z) ? N : 0) | (c ? C | (keepX ? 0 : X) : 0) | ((((d ^ s) & (d ^ v)) & msb (z)) ? V : 0); if (keepX) f |= sr & X; if (v == 0) f |= sticky ? sr & Z : Z; sr = uint16_t ((sr & ~31) | f); return v;
}
bool M68000::cond (int k) const
{
    const bool c = sr & C, v = sr & V, z = sr & Z, n = sr & N; bool b;
    switch (k >> 1) { case 0: b = true; break; case 1: b = ! c && ! z; break; case 2: b = ! c; break; case 3: b = ! z; break; case 4: b = ! v; break; case 5: b = ! n; break; case 6: b = n == v; break; default: b = ! z && n == v; break; } return (k & 1) ? ! b : b;
}
uint32_t M68000::shift (int type, bool left, uint32_t v, int n, int s)
{
    const uint32_t M = mask (s), H = msb (s); v &= M; bool c = false, o = false, x = sr & X; const int w = s * 8; if (type == 2 && n == 0) c = x;
    for (int i = 0; i < n; ++i)
    {
        if (left) { const bool out = v & H; uint32_t t = v << 1 & M; if (type == 2) t |= x; else if (type == 3) t |= out; if (type == 0 && ((t ^ v) & H)) o = true; c = out; if (type != 3) x = out; v = t; }
        else { const bool out = v & 1; uint32_t t = v >> 1; if (type == 0) t |= v & H; else if (type == 2) t |= x ? H : 0; else if (type == 3) t |= out ? H : 0; c = out; if (type != 3) x = out; v = t; }
    }
    (void) w; cyc += 2 * n + (s == 4 ? 4 : 2); sr = uint16_t ((sr & ~31) | (v & H ? N : 0) | (v == 0 ? Z : 0) | (c ? C : 0) | (o ? V : 0) | (x ? X : 0)); return v;
}
int M68000::step()
{
    cyc = 0; if (pending > ((sr >> 8) & 7) || pending == 7) { const int l = pending, vec = acknowledge (l); stopped = false; trap (vec); sr = uint16_t ((sr & ~0x700) | l << 8); return cyc + 10; }
    if (stopped) return 4; opPc = pc; const uint16_t op = fetch(); const int hi = op >> 12, m = op >> 3 & 7, n = op & 7, d = op >> 9 & 7, sz = op >> 6 & 3, s = sz == 0 ? 1 : sz == 1 ? 2 : 4; auto bad = [&] (int v) { pc = opPc; ++illegal; trap (v); };
    switch (hi)
    {
        case 0:
        {
            if (op & 0x100 && m == 1)      // MOVEP
            { const uint32_t a = r[8 + n] + ext (fetch(), 2); const bool l = sz & 1; const int bytes = l ? 4 : 2; if (sz & 2) for (int i = 0; i < bytes; ++i) wr (a + uint32_t (i) * 2, 1, r[d] >> ((bytes - 1 - i) * 8)); else { uint32_t v = 0; for (int i = 0; i < bytes; ++i) v = v << 8 | rd (a + uint32_t (i) * 2, 1); r[d] = l ? v : (r[d] & 0xffff0000u) | v; } break; }
            if ((op & 0x100) || d == 4)    // operaciones de un bit
            {
                const uint32_t bit = (op & 0x100) ? r[d] : fetch() & 0xffu; const int z = m == 0 ? 4 : 1; const uint32_t b = 1u << (bit & (m == 0 ? 31 : 7)); const uint32_t v = get (m, n, z); sr = uint16_t ((sr & ~Z) | ((v & b) ? 0 : Z)); if (sz == 0) { cyc += m == 0 ? 2 : 0; break; } cyc += m == 0 ? 4 : 0; again (m, n, z, sz == 1 ? v ^ b : sz == 2 ? v & ~b : v | b); break;
            }
            if (sz == 3) { bad (4); break; }
            const uint32_t i = imm (s);
            if (m == 7 && n == 4 && (d == 0 || d == 1 || d == 5)) { const uint16_t was = sz == 0 ? sr & 0xff : sr; if (sz && ! (sr & 0x2000)) { bad (8); break; } const uint16_t v = uint16_t (d == 0 ? was | i : d == 1 ? was & i : was ^ i); cyc += 12; if (sz) setSr (v); else sr = uint16_t ((sr & 0xff00) | (v & 31)); break; }
            const uint32_t v = get (m, n, s); if (m == 0 && s == 4) cyc += 4;
            switch (d) { case 0: again (m, n, s, (logic (v | i, s), v | i)); break; case 1: again (m, n, s, (logic (v & i, s), v & i)); break; case 2: again (m, n, s, sub (v, i, s, false, false)); break; case 3: again (m, n, s, add (v, i, s, false, false)); break; case 5: again (m, n, s, (logic (v ^ i, s), v ^ i)); break; case 6: sub (v, i, s, false, false, true); break; default: bad (4); }
            break;
        }
        case 1: case 2: case 3:
        {
            const int z = hi == 1 ? 1 : hi == 3 ? 2 : 4, dm = op >> 6 & 7; const uint32_t v = get (m, n, z); if (dm == 1) r[8 + d] = ext (v, z); else { logic (v, z); if (dm == 4) cyc -= 2; put (dm, d, z, v); } break;
        }
        case 4:
        {
            if ((op & 0x1c0) == 0x1c0) { r[8 + d] = ea (m, n, 4); break; }      // LEA
            if ((op & 0x1c0) == 0x180) { const int32_t top = int16_t (get (m, n, 2)), v = int16_t (r[d]); cyc += 6; if (v < 0 || v > top) { sr = uint16_t ((sr & ~N) | (v < 0 ? N : 0)); trap (6); } break; }
            switch (op >> 8 & 15)
            {
                case 0: if (sz == 3) { put (m, n, 2, sr); cyc += 2; } else { const uint32_t v = get (m, n, s); again (m, n, s, sub (0, v, s, true, true)); } break;
                case 2: { get (m, n, s); again (m, n, s, 0); sr = uint16_t ((sr & ~15) | Z); break; }
                case 4: if (sz == 3) { const uint32_t v = get (m, n, 2); sr = uint16_t ((sr & 0xff00) | (v & 31)); cyc += 8; } else { const uint32_t v = get (m, n, s); again (m, n, s, sub (0, v, s, false, false)); } break;
                case 6: if (sz == 3) { if (! (sr & 0x2000)) { bad (8); break; } const uint32_t v = get (m, n, 2); cyc += 8; setSr (uint16_t (v)); } else { const uint32_t v = ~get (m, n, s); logic (v, s); again (m, n, s, v); } break;
                case 8:
                    if (sz == 0) { const uint32_t v = get (m, n, 1), x = sr & X ? 1 : 0; uint32_t t = 0u - v - x; const uint32_t raw = t; if (((v & 15) + x) != 0) t -= 6; t &= 0xff; bool c = (v + x) != 0; if (c && ((raw & 0xf0) > 0x90 || true)) { int lo = 10 - int (v & 15) - int (x), hiN = 9 - int (v >> 4 & 15); if (lo >= 10) { lo -= 10; ++hiN; } if (hiN >= 10) { hiN -= 10; c = false; } t = uint32_t (((hiN & 15) << 4) + (lo & 15)); } sr = uint16_t ((sr & ~(C | X | N)) | (c ? C | X : 0) | (t & 0x80 ? N : 0)); if (t & 0xff) sr &= uint16_t (~Z); again (m, n, 1, t); cyc += 2; }
                    else if (sz == 1) { if (m == 0) { r[n] = r[n] << 16 | r[n] >> 16; logic (r[n], 4); } else { const uint32_t a = ea (m, n, 4); push (a); } }
                    else if (m == 0) { if (sz == 2) { const uint32_t v = ext (r[n], 1); r[n] = (r[n] & 0xffff0000u) | (v & 0xffff); logic (v, 2); } else { r[n] = ext (r[n], 2); logic (r[n], 4); } }
                    else      // MOVEM registros -> memoria
                    {
                        const uint16_t list = fetch(); const int z = sz == 2 ? 2 : 4; if (m == 4) { uint32_t a = r[8 + n]; const uint32_t was = a; for (int i = 0; i < 16; ++i) if (list >> i & 1) { a -= uint32_t (z); wr (a, z, 15 - i == 8 + n ? was : r[15 - i]); } r[8 + n] = a; }
                        else { uint32_t a = ea (m, n, z); for (int i = 0; i < 16; ++i) if (list >> i & 1) { wr (a, z, r[i]); a += uint32_t (z); } }
                    }
                    break;
                case 10: if (sz == 3) { if (op == 0x4afc) { bad (4); break; } const uint32_t v = get (m, n, 1); logic (v, 1); again (m, n, 1, v | 0x80); } else logic (get (m, n, s), s); break;
                case 12:
                {
                    if (sz < 2) { bad (4); break; } const uint16_t list = fetch(); const int z = sz == 2 ? 2 : 4; uint32_t a = m == 3 ? r[8 + n] : ea (m, n, z); for (int i = 0; i < 16; ++i) if (list >> i & 1) { r[i] = ext (rd (a, z), z); a += uint32_t (z); } if (m == 3) r[8 + n] = a; cyc += 4; break;
                }
                case 14:
                    if (sz == 1) switch (m)
                    {
                        case 0: case 1: trap (32 + (op & 15)); break;
                        case 2: { push (r[8 + n]); r[8 + n] = r[15]; r[15] += ext (fetch(), 2); break; }
                        case 3: { r[15] = r[8 + n]; const uint32_t v = pop(); r[8 + n] = v; break; }
                        case 4: if (sr & 0x2000) other = r[8 + n]; else bad (8); break;
                        case 5: if (sr & 0x2000) r[8 + n] = other; else bad (8); break;
                        case 6: switch (n)
                        {
                            case 0: cyc += 128; if (! (sr & 0x2000)) bad (8); break;
                            case 1: break;
                            case 2: if (sr & 0x2000) { setSr (fetch()); stopped = true; } else bad (8); break;
                            case 3: if (sr & 0x2000) { const uint16_t v = uint16_t (rd (r[15], 2)); r[15] += 2; pc = pop(); setSr (v); } else bad (8); break;
                            case 5: pc = pop(); cyc += 4; break;
                            case 6: if (sr & V) trap (7); break;
                            case 7: { const uint32_t v = rd (r[15], 2); r[15] += 2; sr = uint16_t ((sr & 0xff00) | (v & 31)); pc = pop(); break; }
                            default: bad (4);
                        } break;
                        default: bad (4);
                    }
                    else if (sz == 2) { const uint32_t a = ea (m, n, 4); push (pc); pc = a; cyc += 4; } else if (sz == 3) { pc = ea (m, n, 4); cyc += 4; } else bad (4);
                    break;
                default: bad (4);
            }
            break;
        }
        case 5:
        {
            if (sz == 3)
            {
                const int c = op >> 8 & 15; if (m == 1) { const uint32_t p = pc; const uint32_t off = ext (fetch(), 2); cyc += 2; if (! cond (c)) { const uint16_t v = uint16_t (r[n] - 1); r[n] = (r[n] & 0xffff0000u) | v; if (v != 0xffff) pc = p + off; else cyc += 2; } else cyc += 4; }
                else { const bool t = cond (c); get (m, n, 1); again (m, n, 1, t ? 0xff : 0); if (m == 0 && t) cyc += 2; } break;
            }
            const uint32_t q = uint32_t (d ? d : 8); if (m == 1) { r[8 + n] += (op & 0x100) ? 0u - q : q; cyc += 4; break; } const uint32_t v = get (m, n, s); if (m == 0 && s == 4) cyc += 4; again (m, n, s, (op & 0x100) ? sub (v, q, s, false, false) : add (v, q, s, false, false)); break;
        }
        case 6: { const int c = op >> 8 & 15; const uint32_t p = pc; uint32_t off = ext (op, 1); if ((op & 0xff) == 0) off = ext (fetch(), 2); if (c == 1) { push (pc); pc = p + off; cyc += 2; } else if (cond (c)) { pc = p + off; cyc += (op & 0xff) ? 6 : 2; } else cyc += 4; break; }
        case 7: r[d] = ext (op, 1); logic (r[d], 4); break;
        case 8: case 12:
        {
            if (sz == 3)
            {
                const uint32_t v = get (m, n, 2);
                if (hi == 12) { const uint32_t t = (op & 0x100) ? uint32_t (int32_t (int16_t (v)) * int32_t (int16_t (r[d]))) : (v & 0xffff) * (r[d] & 0xffff); r[d] = t; logic (t, 4); cyc += 50; break; }
                if ((v & 0xffff) == 0) { trap (5); break; } cyc += (op & 0x100) ? 150 : 130;
                if (op & 0x100) { const int64_t a = int32_t (r[d]), b = int16_t (v), q = a / b, e = a % b; if (q > 32767 || q < -32768) { sr = uint16_t ((sr & ~C) | V); break; } r[d] = uint32_t (e & 0xffff) << 16 | uint32_t (q & 0xffff); logic (uint32_t (q), 2); }
                else { const uint32_t b = v & 0xffff, q = r[d] / b, e = r[d] % b; if (q > 0xffff) { sr = uint16_t ((sr & ~C) | V); break; } r[d] = e << 16 | q; logic (q, 2); } break;
            }
            if ((op & 0x100) && m < 2)
            {
                if (sz == 0)      // ABCD / SBCD
                {
                    uint32_t a, b; if (m == 0) { a = r[n] & 0xff; b = r[d] & 0xff; } else { a = rd (ea (4, n, 1), 1); at = ea (4, d, 1); b = rd (at, 1); } const int x = sr & X ? 1 : 0; int lo, h; bool c;
                    if (hi == 12) { int t = int (a & 15) + int (b & 15) + x; if (t > 9) t += 6; t += int (a & 0xf0) + int (b & 0xf0); c = t > 0x99; if (c) t -= 0xa0; lo = t & 15; h = t >> 4 & 15; }
                    else { int t = int (b & 15) - int (a & 15) - x; if (t < 0) t -= 6; t += int (b & 0xf0) - int (a & 0xf0); c = t < 0; if (c) t += 0xa0; lo = t & 15; h = t >> 4 & 15; }
                    const uint32_t v = uint32_t (h << 4 | lo); sr = uint16_t ((sr & ~(C | X | N)) | (c ? C | X : 0) | (v & 0x80 ? N : 0)); if (v) sr &= uint16_t (~Z); if (m == 0) r[d] = (r[d] & ~0xffu) | v; else wr (at, 1, v); cyc += 2; break;
                }
                if (hi == 12) { if (sz == 1 && m == 0) std::swap (r[d], r[n]); else if (sz == 1) std::swap (r[8 + d], r[8 + n]); else if (sz == 2 && m == 1) std::swap (r[d], r[8 + n]); else bad (4); cyc += 2; break; }
                bad (4); break;
            }
            const uint32_t v = get (m, n, s), t = hi == 8 ? v | r[d] : v & r[d]; logic (t, s); if (op & 0x100) again (m, n, s, t); else r[d] = (r[d] & ~mask (s)) | (t & mask (s)); if (s == 4) cyc += 2; break;
        }
        case 9: case 13:
        {
            const bool plus = hi == 13; if (sz == 3) { const int z = (op & 0x100) ? 4 : 2; const uint32_t v = ext (get (m, n, z), z); r[8 + d] += plus ? v : 0u - v; cyc += 4; break; }
            if ((op & 0x100) && m < 2) { uint32_t a, b; if (m == 0) { a = r[n]; b = r[d]; } else { a = rd (ea (4, n, s), s); at = ea (4, d, s); b = rd (at, s); } const uint32_t t = plus ? add (b, a, s, true, true) : sub (b, a, s, true, true); if (m == 0) r[d] = (r[d] & ~mask (s)) | t; else wr (at, s, t); break; }
            const uint32_t v = get (m, n, s); if (op & 0x100) again (m, n, s, plus ? add (v, r[d], s, false, false) : sub (v, r[d], s, false, false)); else { const uint32_t t = plus ? add (r[d], v, s, false, false) : sub (r[d], v, s, false, false); r[d] = (r[d] & ~mask (s)) | t; } if (s == 4) cyc += 2; break;
        }
        case 11:
        {
            if (sz == 3) { const int z = (op & 0x100) ? 4 : 2; sub (r[8 + d], ext (get (m, n, z), z), 4, false, false, true); cyc += 2; break; }
            if (! (op & 0x100)) { sub (r[d], get (m, n, s), s, false, false, true); if (s == 4) cyc += 2; break; }
            if (m == 1) { const uint32_t a = rd (ea (3, n, s), s), b = rd (ea (3, d, s), s); sub (b, a, s, false, false, true); break; } const uint32_t v = get (m, n, s) ^ r[d]; logic (v, s); again (m, n, s, v); if (s == 4) cyc += 2; break;
        }
        case 14:
        {
            if (sz == 3) { const uint32_t v = get (m, n, 2); const int c = cyc; const uint32_t t = shift (op >> 9 & 3, op & 0x100, v, 1, 2); cyc = c; again (m, n, 2, t); break; }
            const int c = (op & 0x20) ? int (r[d] & 63) : d ? d : 8; const uint32_t v = shift (op >> 3 & 3, op & 0x100, r[n], c, s); r[n] = (r[n] & ~mask (s)) | v; break;
        }
        case 10: bad (10); break;
        default: bad (11); break;
    }
    return cyc;
}
}
