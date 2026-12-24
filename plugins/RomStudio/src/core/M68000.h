// MC68000, una clase por maquina (sin datos globales: pueden correr varias a la vez en hilos distintos).
// Comprobado instruccion a instruccion contra Musashi. Los ciclos salen de los accesos al bus mas los de cada operacion.
#pragma once
#include <cstdint>
#include <functional>
#include <utility>

namespace rom90
{
class M68000
{
public:
    std::function<uint8_t (uint32_t)> read8; std::function<uint16_t (uint32_t)> read16; std::function<void (uint32_t, uint8_t)> write8; std::function<void (uint32_t, uint16_t)> write16;
    std::function<int (int)> acknowledge;                        // nivel -> vector
    void reset(); int step(); void irq (int level) { pending = level; }
    uint32_t r[16] {}, pc = 0, other = 0; uint16_t sr = 0x2700; bool stopped = false; uint32_t illegal = 0;      // r[0-7] datos, r[8-15] direcciones; other = la pila que no esta en uso
private:
    enum { C = 1, V = 2, Z = 4, N = 8, X = 16 };
    uint32_t rd (uint32_t a, int s); void wr (uint32_t a, int s, uint32_t v); uint16_t fetch() { const uint16_t v = read16 (pc & 0xffffff); pc += 2; cyc += 4; return v; } uint32_t fetch32() { const uint32_t h = fetch(); return h << 16 | fetch(); }
    uint32_t imm (int s) { return s == 4 ? fetch32() : s == 1 ? fetch() & 0xffu : fetch(); } uint32_t index (uint32_t base); uint32_t ea (int mode, int reg, int s); uint32_t get (int mode, int reg, int s); void put (int mode, int reg, int s, uint32_t v); void again (int mode, int reg, int s, uint32_t v);
    static uint32_t mask (int s) { return s == 1 ? 0xffu : s == 2 ? 0xffffu : 0xffffffffu; } static uint32_t msb (int s) { return s == 1 ? 0x80u : s == 2 ? 0x8000u : 0x80000000u; } static uint32_t ext (uint32_t v, int s) { return s == 1 ? uint32_t (int32_t (int8_t (v))) : s == 2 ? uint32_t (int32_t (int16_t (v))) : v; }
    void logic (uint32_t v, int s) { sr = uint16_t ((sr & ~15) | ((v & msb (s)) ? N : 0) | ((v & mask (s)) == 0 ? Z : 0)); } uint32_t add (uint32_t d, uint32_t s, int z, bool x, bool sticky); uint32_t sub (uint32_t d, uint32_t s, int z, bool x, bool sticky, bool keepX = false);
    bool cond (int c) const; void push (uint32_t v) { r[15] -= 4; wr (r[15], 4, v); } void push16 (uint16_t v) { r[15] -= 2; wr (r[15], 2, v); } uint32_t pop() { const uint32_t v = rd (r[15], 4); r[15] += 4; return v; }
    void setSr (uint16_t v); void trap (int vector); uint32_t shift (int type, bool left, uint32_t v, int n, int s); uint32_t at = 0; int cyc = 0, pending = 0; uint32_t opPc = 0;
};
}
