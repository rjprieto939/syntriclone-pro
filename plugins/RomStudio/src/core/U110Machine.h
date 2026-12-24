// Roland U-110: su sistema original (2.00 / 2.03) sobre un 8097BH y su chip PCM de 32 voces.
// MAME tiene esta maquina sin sonido y sin panel. El mapa sale de su manual de servicio; del chip (MB87419/87420), MAME (roland_lp, BSD-3, Valley Bell) da las direcciones, los bucles y el formato
// de las ondas, y lo demas (rampas de volumen, su interrupcion, coro, tremolo y reparto a las 6 salidas) se ha deducido de lo que escribe y espera leer su propio sistema.
#pragma once
#include "Lcd44780.h"
#include "Mcs96.h"
#include <atomic>
#include <string>
#include <vector>

namespace rom90
{
class U110Machine
{
public:
    enum Key { Left = 0, Edit, Part, Right, Dec, Inc, Keys }; static constexpr double kRate = 34000.0, kClock = 12.0e6; static constexpr uint32_t kSpace = 1u << 22; static constexpr double kFull = 31 << 21;
    U110Machine(); bool loadSystem (const std::vector<uint8_t>& rom); bool ready() const { return os.size() == 0x10000; } void reset(); void tick (float* lr);
    // ondas: 4 MB de direcciones, con las 4 ROM internas y las 4 tarjetas en huecos de 512 KB alternos (interna 0, tarjeta 1, interna 1...). chip = volcado tal cual, con sus lineas cruzadas
    std::vector<uint8_t> wave; std::vector<int16_t> pcm; bool originalWaves = false; void loadChip (int slot, const std::vector<uint8_t>& dump); void clearWaves(); void card (int n, bool in) { if (in) cards &= uint8_t (~(1 << n)); else cards |= uint8_t (1 << n); } bool hasCard (int n) const { return ! (cards >> n & 1); }
    static int16_t decode (int8_t); static uint32_t unscramble (uint32_t a); static uint8_t unscrambleData (uint8_t d);
    void key (int k, bool down) { if (down) keys &= uint8_t (~(1 << k)); else keys |= uint8_t (1 << k); } void midi (uint8_t b) { cpu.midi (b); } std::string line (int y) const; bool midiLed() const { return ! (cpu.p2 & 0x40); } int leds() const { return led; }
    std::atomic<float> volume { 1.0f }; Mcs96 cpu; Lcd44780 lcd; std::array<uint8_t, 0x2000> work {}, patches {}; const std::vector<uint8_t>& rom() const { return os; }
    struct Ramp { double amount = 0; int level() const; float gain() const { return float (amount / kFull); } uint8_t target = 0, rate = 0; bool busy = false; uint16_t last = 0; uint64_t when = 0; }; struct Voice { bool on = false; int dir = 1; uint32_t addr = 0, start = 0; uint16_t bank = 0, step = 0, end = 0, loop = 0; int16_t base = 0; float gain = 0; Ramp vol; }; std::array<Voice, 32> voices {}; Ramp chorus, tremolo; uint8_t effect = 0; std::array<uint8_t, 16> route {};
    std::function<void (bool, uint16_t, uint16_t)> trace;
private:
    uint8_t rd (uint16_t); void wr (uint16_t, uint8_t); void chipWrite (int reg, uint16_t v, bool wide); void ramp (Ramp&, uint16_t); void run (Ramp&, double scale, int id); void enable (int first, uint16_t mask); uint16_t inside (int kind, int voice) const; void next(); static double amp (int level);
    std::vector<uint8_t> os; uint8_t keys = 0x3f, cards = 0x0f, led = 3; int select = 0, asked = 0, kind = 0, slotOf[32] = {}; uint64_t waiting = 0, lcdAt = 0; bool line0 = false; double debt = 0; std::vector<float> fx; size_t fxAt = 0; float hp[2] = {};
};
}
