// Lo que el 80186 lleva dentro ademas del procesador: 3 temporizadores, 2 canales DMA y controlador de interrupciones (puertos FF20-FFFF)
#pragma once
#include "X86.h"
#include <cstdint>

namespace rom90
{
class I186
{
public:
    explicit I186 (X86& c) : cpu (c) { cpu.acknowledge = [this] { return take(); }; }
    std::function<uint16_t (uint16_t, bool)> in; std::function<void (uint16_t, uint16_t, bool)> out;      // puertos de la maquina
    void reset(); uint16_t read (uint16_t port); void write (uint16_t port, uint16_t v);
    void line (int n, bool on) { if (on == bool (lines >> n & 1)) return; if (on) { lines |= uint8_t (1 << n); request |= uint16_t (16 << n); } else { lines &= uint8_t (~(1 << n)); request &= uint16_t (~(16 << n)); } update(); }
    void drq (int ch, bool on) { dma[ch].drq = on; }             // los traslados van en advance()
    void advance (int cycles); double timer1Clock = 0;           // pulsos de TMRIN1 por ciclo
    struct Timer { uint16_t count = 0, a = 0, b = 0, control = 0; } timer[3]; uint16_t inService = 0; template <typename A> void state (A& a) { a (timer); a (inService); a (dma); a (request); a (priority); a (tcu); a (dmaCon); a (ext); a (lines); a (timers); a (prescale); a (t1); }
private:
    X86& cpu; struct Dma { uint32_t src = 0, dst = 0; uint16_t count = 0, control = 0; bool drq = false; } dma[2]; uint16_t request = 0, priority = 7, tcu = 15, dmaCon[2] = { 15, 15 }, ext[4] = { 15, 15, 15, 15 }; uint8_t lines = 0, timers = 0; int prescale = 0; double t1 = 0;
    void bump (int n); void transfer (int ch); void update(); int take(); int best (int& bit) const; int con (int bit) const { return bit == 0 ? tcu : bit < 4 ? dmaCon[bit - 2] : ext[bit - 4]; }
};
}
