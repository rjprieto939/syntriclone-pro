// Intel 8097BH (MCS-96): el procesador de la U-110. Las instrucciones son las de MAME (mcs96, BSD-3, Olivier Galibert), generadas de su tabla; temporizadores, HSO, puerto serie, A/D e
// interrupciones siguen el mismo modelo, reducido a lo que usa la maquina y sin estado comun entre instancias.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>

namespace rom90
{
class Mcs96
{
public:
    std::function<uint8_t (uint16_t)> read; std::function<void (uint16_t, uint8_t)> write; std::function<void (uint16_t, uint16_t)> write16;   // el bus externo tiene 16 bits en el chip de sonido
    std::function<int (int)> analog;                             // entrada A/D de 10 bits
    uint8_t p0 = 0, p1in = 0xff, p1 = 0xff, p2 = 0xc1;
    void reset(); void run (uint64_t until) { while (clock < until) { if (clock >= event) update(); step(); } }
    void extint() { if (! (ioc1 & 2)) irq (0x80); } void hsi0() { irq (0x10); } void midi (uint8_t b) { if (rx.empty()) rxAt = std::max (rxAt, clock); rx.push_back (b); event = 0; } size_t midiWaiting() const { return rx.size(); }
    uint64_t clock = 0; uint16_t pc() const { return PPC; } std::array<uint8_t, 256> reg {}; std::function<void (uint8_t)> sent;
private:
    enum { F_ST = 0x0100, F_I = 0x0200, F_C = 0x0800, F_VT = 0x1000, F_V = 0x2000, F_N = 0x4000, F_Z = 0x8000 }; enum { STATE_FETCH = 0x200, STATE_FETCH_NOIRQ = 0x201 };
    using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using s64 = int64_t; using u64 = uint64_t; template <typename T> static u32 BIT (T v, unsigned n) { return u32 (v >> n) & 1; }
    int inst_state = STATE_FETCH; uint8_t pending_irq = 0; uint16_t PC = 0x2080, PPC = 0, PSW = 0, OP1 = 0; uint8_t OP2 = 0, OP3 = 0, OPI = 0; uint32_t TMP = 0; bool irq_requested = false, m_long_index = false;
    struct Hso { uint8_t command = 0; uint16_t time = 0; uint64_t at = 0; bool on = false; }; std::array<Hso, 8> cam {}; uint64_t event = 0, base2 = 0, adAt = 0, txAt = 0, rxAt = 0, overflow = 0; std::deque<uint8_t> rx;
    uint8_t ios0 = 0, ios1 = 0, ioc0 = 0, ioc1 = 1, sbuf = 0, txByte = 0, spcon = 0, spstat = 0, hsoCommand = 0; uint16_t adResult = 0, hsoTime = 0;
    void step() { const uint64_t c = clock; do_exec_full(); do_exec_full(); if (clock == c) next (4); } void update(); void irq (uint8_t b) { pending_irq |= b; check_irq(); } void check_irq() { irq_requested = (PSW & pending_irq & 0xff) != 0 && (PSW & F_I); }
    uint64_t until (int timer, uint16_t value) const; uint16_t timer (int n) const { return uint16_t ((clock - (n == 2 ? base2 : 0)) / 24); } uint8_t ioRead (uint8_t); void ioWrite (uint8_t, uint8_t); void ad (int channel);
    void next (int c) { clock += uint64_t (3 * c); inst_state = STATE_FETCH; } void next_noirq (int c) { clock += uint64_t (3 * c); inst_state = STATE_FETCH_NOIRQ; } uint8_t read_pc() { return read (PC++); }
    uint8_t reg_r8 (uint8_t a) { return a >= 0x18 ? reg[a] : ioRead (a); } uint16_t reg_r16 (uint8_t a) { a &= 0xfe; if (a >= 0x18) return uint16_t (reg[a] | reg[size_t (a) + 1] << 8); const uint8_t l = ioRead (a); return uint16_t (l | ioRead (uint8_t (a + 1)) << 8); }
    void reg_w8 (uint8_t a, uint8_t v) { if (a >= 0x18) reg[a] = v; else ioWrite (a, v); } void reg_w16 (uint8_t a, uint16_t v) { a &= 0xfe; if (a >= 0x18) { reg[a] = uint8_t (v); reg[size_t (a) + 1] = uint8_t (v >> 8); } else { ioWrite (a, uint8_t (v)); ioWrite (uint8_t (a + 1), uint8_t (v >> 8)); } }
    uint8_t any_r8 (uint16_t a) { return a < 0x100 ? reg_r8 (uint8_t (a)) : read (a); } uint16_t any_r16 (uint16_t a) { a &= 0xfffe; if (a < 0x100) return reg_r16 (uint8_t (a)); const uint8_t l = read (a); return uint16_t (l | read (uint16_t (a + 1)) << 8); }
    void any_w8 (uint16_t a, uint8_t v) { if (a < 0x100) reg_w8 (uint8_t (a), v); else write (a, v); } void any_w16 (uint16_t a, uint16_t v) { a &= 0xfffe; if (a < 0x100) reg_w16 (uint8_t (a), v); else write16 (a, v); }
    uint8_t addb (uint8_t a, uint8_t b, int c); uint16_t addw (uint16_t a, uint16_t b, int c); uint8_t subb (uint8_t a, uint8_t b, int c); uint16_t subw (uint16_t a, uint16_t b, int c);
    uint8_t do_addb (uint8_t a, uint8_t b) { return addb (a, b, 0); } uint16_t do_add (uint16_t a, uint16_t b) { return addw (a, b, 0); } uint8_t do_subb (uint8_t a, uint8_t b) { return subb (a, b, 0); } uint16_t do_sub (uint16_t a, uint16_t b) { return subw (a, b, 0); }
    uint8_t do_addcb (uint8_t a, uint8_t b) { return addb (a, b, PSW & F_C ? 1 : 0); } uint16_t do_addc (uint16_t a, uint16_t b) { return addw (a, b, PSW & F_C ? 1 : 0); } uint8_t do_subcb (uint8_t a, uint8_t b) { return subb (a, b, PSW & F_C ? 0 : 1); } uint16_t do_subc (uint16_t a, uint16_t b) { return subw (a, b, PSW & F_C ? 0 : 1); }
    void set_nz8 (uint8_t v) { PSW &= uint16_t (~(F_N | F_V | F_Z | F_C)); if (! v) PSW |= F_Z; else if (int8_t (v) < 0) PSW |= F_N; } void set_nz16 (uint16_t v) { PSW &= uint16_t (~(F_N | F_V | F_Z | F_C)); if (! v) PSW |= F_Z; else if (int16_t (v) < 0) PSW |= F_N; }
    enum class shift_type { LOGICAL_RIGHT, LEFT, ARITHMETIC_RIGHT }; u32 shift (u32 value, unsigned width, unsigned count, shift_type kind);
#include "Mcs96Decl.inc"
};
}
