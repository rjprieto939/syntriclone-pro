// Intel 8031 (MCS-51): el procesador de la HR-16. Escrito para XStudio.
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <functional>

namespace rom90
{
class Mcs51
{
public:
    std::function<uint8_t (uint16_t)> code, readX; std::function<void (uint16_t, uint8_t)> writeX;
    std::function<uint8_t (int port)> pins;                      // niveles que ponen los demas en P1 y P3
    std::function<void (int port, uint8_t)> latch; std::function<void (uint8_t)> serialOut;
    void reset(); int step();                                    // ciclos de maquina (12 pulsos de reloj)
    void serialIn (uint8_t b) { rx.push_back (b); } size_t serialWaiting() const { return rx.size(); }
    std::array<uint8_t, 256> ram {}; std::array<uint8_t, 128> sfr {}; uint16_t pc = 0; uint64_t cycles = 0; uint8_t p (int n) const { return sfr[size_t (n * 16)]; }
private:
    uint8_t& S (uint8_t a) { return sfr[size_t (a & 127)]; } uint8_t& R (int n) { return ram[size_t ((S (0xd0) & 0x18) + n)]; }
    uint8_t rd (uint8_t a, bool latchOnly = false); void wr (uint8_t a, uint8_t v); bool bit (uint8_t b, bool latchOnly = false); void setBit (uint8_t b, bool v);
    uint8_t fetch() { return code (pc++); } void push (uint8_t v) { ram[++S (0x81)] = v; } uint8_t pop() { return ram[S (0x81)--]; }
    void add (uint8_t v, bool c); void subb (uint8_t v); void timers (int n); bool interrupts(); void rel (uint8_t o) { pc = uint16_t (pc + int8_t (o)); }
    int level = 0, levels[3] {}; std::deque<uint8_t> rx; int rxAt = 0, txAt = 0; bool sending = false, justReti = false;
};
}
