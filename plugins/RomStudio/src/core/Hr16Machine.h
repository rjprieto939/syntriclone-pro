// Caja de ritmos de 1987, 16 bits y 47 kHz: su sistema original sobre el 8031 y su chip de sonido DM3AG.
// Mapa de memoria y teclado segun MAME (BSD-3); las ordenes del chip (afinacion, volumen, panorama, tambor) se dedujeron para XStudio del propio sistema.
#pragma once
#include "Lcd44780.h"
#include "Mcs51.h"
#include <atomic>
#include <string>
#include <vector>

namespace rom90
{
class Hr16Machine
{
public:
    static constexpr double kRate = 6000000.0 / 128;             // 46 875 Hz
    Hr16Machine(); bool loadRoms (const std::vector<uint8_t>& os, const std::vector<uint8_t>& u15, const std::vector<uint8_t>& u16);
    void factoryMemory(); bool ready() const { return rom.size() == 0x8000; } void reset(); void tick (float* lr);      // una muestra; lr[2..3] = salida 2
    void key (int column, int bit, bool down) { if (down) keys[size_t (column)] &= uint8_t (~(1 << bit)); else keys[size_t (column)] |= uint8_t (1 << bit); }
    void strike (float strength) { piezo = int (strength * 255); piezoLeft = int (kRate * 0.045); }                 // el sensor de fuerza de los pads
    std::string line (int y) const; bool led (int bit) const { return ! (leds >> bit & 1); } uint8_t ledByte() const { return leds; }
    std::atomic<int> slider { 128 }; Lcd44780 lcd; Mcs51 cpu; std::array<uint8_t, 0x8000> nvram {}; uint32_t hits = 0; uint16_t newHits = 0;
private:
    struct Voice { bool on = false; double pos = 0, inc = 1; int shift = 8; int at = 0; float a = 0, b = 0, level = 0, l = 0, r = 0; bool out2 = false; };
    float fetch (Voice& v); void command(); std::vector<uint8_t> rom, pcm; std::array<uint8_t, 6> keys; std::array<Voice, 16> voices {}; std::array<uint8_t, 5> cmd {}; int count = 0; uint32_t age = 0; uint8_t matrix = 0xff, leds = 0xff, dac = 0; int piezo = 0, piezoLeft = 0; double debt = 0; double lp[4] {}, hp[4] {};
};
}
