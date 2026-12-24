// Hitachi HD6303X: procesador de la DX100 y de la TR-707. Escrito para XStudio; tiempos y registros contrastados con MAME (BSD-3).
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <functional>

namespace rom90
{
class Hd6303
{
public:
    // memoria externa (0x0100 en adelante y lo que no sea RAM ni registros internos)
    std::function<uint8_t (uint16_t)> read;
    std::function<void (uint16_t, uint8_t)> write;
    // puertos: entrada (nivel en las patillas) y salida (valor, con 1 en las patillas que son entrada)
    std::function<uint8_t()> in2, in5, in6;
    std::function<void (uint8_t)> out2, out6;
    std::function<void (uint8_t)> serialOut;                     // byte entero por MIDI OUT

    void reset();
    int step();                                                  // una instruccion: devuelve ciclos E
    void setTin (bool level);                                    // P20: captura de tiempo
    void setIrq1 (bool asserted) { irq1 = asserted; }
    void setIrq2 (bool asserted) { irq2 = asserted; }
    void setSerialByteCycles (int c) { byteCycles = c; }         // 10 bits a la velocidad del reloj serie externo
    bool serialIn (uint8_t b) { if (rx.size() > 4096) return false; rx.push_back (b); return true; }
    size_t serialWaiting() const { return rx.size(); }

    uint64_t cycles = 0; uint16_t pc = 0, sp = 0, x = 0; uint8_t a = 0, b = 0, cc = 0xd0; bool halted = false; uint32_t traps = 0;
    std::array<uint8_t, 192> ram {};                             // 0x40-0xff
private:
    uint8_t rd (uint16_t ad); void wr (uint16_t ad, uint8_t v); uint8_t io (uint8_t r); void ioW (uint8_t r, uint8_t v);
    uint16_t rd16 (uint16_t ad) { const uint8_t h = rd (ad); return uint16_t (h << 8 | rd (uint16_t (ad + 1))); }
    void wr16 (uint16_t ad, uint16_t v) { wr (ad, uint8_t (v >> 8)); wr (uint16_t (ad + 1), uint8_t (v)); }
    uint8_t fetch() { return rd (pc++); } uint16_t fetch16() { const uint16_t v = rd16 (pc); pc = uint16_t (pc + 2); return v; }
    void push (uint8_t v) { wr (sp--, v); } uint8_t pull() { return rd (++sp); }
    void push16 (uint16_t v) { push (uint8_t (v)); push (uint8_t (v >> 8)); } uint16_t pull16() { const uint8_t h = pull(); return uint16_t (h << 8 | pull()); }
    void flag (uint8_t f, bool on) { if (on) cc |= f; else cc &= uint8_t (~f); }
    void nz8 (uint8_t v) { flag (8, v & 0x80); flag (4, v == 0); } void nz16 (uint16_t v) { flag (8, v & 0x8000); flag (4, v == 0); }
    uint8_t add (uint8_t l, uint8_t r, int c); uint8_t sub (uint8_t l, uint8_t r, int c); uint16_t sub16 (uint16_t l, uint16_t r); uint16_t add16 (uint16_t l, uint16_t r);
    uint8_t rmw (int op, uint8_t v); bool branch (int c) const; void interrupt (uint16_t vector); void pushAll(); void timers (int n); uint16_t pending(); void port2();
    uint16_t frc = 0, oc1 = 0xffff, oc2 = 0xffff, icr = 0; uint8_t frcLatch = 0, tcsr = 0, tcsr2 = 0, pend1 = 0, pend2 = 0;
    uint8_t t2 = 0, tcon = 0xff, tcsr3 = 0; int t2frac = 0; bool tout3 = false;
    uint8_t rmcr = 0, trcsr = 0x20, rdr = 0, tdr = 0; bool rRdrf = false, rOrfe = false, rTdre = false; int rxAt = 0, txAt = 0, byteCycles = 320; bool sending = false; uint8_t sendByte = 0;
    uint8_t rcr = 0x7c, p2 = 0, ddr2 = 0, p6 = 0, ddr6 = 0; bool irq1 = false, irq2 = false, tin = false; std::deque<uint8_t> rx;
};
}
