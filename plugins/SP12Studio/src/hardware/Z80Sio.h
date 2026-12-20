// Z80 SIO (2 canales) - lo necesario para la SP-12: MIDI (canal A) y cinta/sincronia (canal B).
#pragma once
#include <cstdint>
#include <deque>
#include <vector>

namespace sp12
{
class Z80Sio
{
public:
    void reset();
    void writeControl (int ch, uint8_t v);
    uint8_t readControl (int ch);
    void writeData (int ch, uint8_t v);
    uint8_t readData (int ch);
    void receive (int ch, uint8_t byte);         // byte que llega por la entrada (MIDI IN)
    std::vector<uint8_t> txA;                     // lo que la maquina manda por MIDI OUT

    bool pending() const;
    uint8_t acknowledge();
    bool reti();

private:
    struct Channel
    {
        uint8_t wr[8] {};
        int pointer = 0;
        std::deque<uint8_t> rx;
        bool rxIrq = false;
        bool txIrq = false;
    } c[2];
    int serving = -1;
    uint8_t vectorFor (int ch, int kind) const;
    int pendingKind (int& ch) const;
};
}
