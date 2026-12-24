// E-mu Proteus/1: su sistema original (2.05) sobre un 68000 y su chip de 32 voces.
// El chip de sonido es el modelo de MAME (proteus_snd, BSD-3, Grant McNaught). La entrada y salida del modelo de 1989 no estaba en MAME: se ha deducido de su propio sistema.
#pragma once
#include "Lcd44780.h"
#include "M68000.h"
#include <array>
#include <atomic>
#include <deque>
#include <string>
#include <vector>

namespace rom90
{
class ProteusMachine
{
public:
    enum Key { Master = 0, Edit, Cursor, Enter, Keys };
    static constexpr double kRate = 39062.5;                     // muestras por segundo
    ProteusMachine();
    // sistema en dos mitades de 64 KB (alta y baja)
    bool loadSystem (const std::vector<uint8_t>& msb, const std::vector<uint8_t>& lsb);
    // las ondas: 2 M palabras de 16 bits. Si no hay ROM, wavesNeeded() dice que sonidos lee el sistema para poder poner otros en su sitio
    std::vector<int16_t> waves; bool originalWaves = false; bool loadWaves (const std::array<std::vector<uint8_t>, 8>& chips);
    bool ready() const { return os.size() == 0x20000; } void reset(); void tick (float* lr);
    void factoryMemory();                                        // su propio diagnostico 13 (Initialize): memorias del usuario vacias y ajustes de serie
    void key (int k, bool down) { if (down) keys &= uint8_t (~(1 << k)); else keys |= uint8_t (1 << k); } void turn (int steps) { dial += steps * 4; }
    void goTo (int preset) { target = preset; wait = 0; tries = 0; } int preset() const;      // elige una memoria (0-191) girando el dial hasta verla en la pantalla
    void midi (uint8_t b) { rx.push_back (b); } std::string line (int y) const;
    std::atomic<float> volume { 1.0f }; std::array<uint8_t, 0x4000> ram {}; Lcd44780 lcd; M68000 cpu; const std::vector<uint8_t>& rom() const { return os; } bool midiLed() const { return ! (control & 8); } uint32_t hits = 0; std::vector<uint8_t> sent;
    std::function<void (bool, uint32_t, uint32_t)> trace;        // accesos sin identificar, para pruebas
    struct Voice { uint32_t addr = 0, pitch = 0, env = 0, loopStart = 0, loopEnd = 0; uint16_t frac = 0, level = 0; uint8_t pan = 8; }; std::array<Voice, 32> voices {};
private:
    uint8_t r8 (uint32_t); uint16_t r16 (uint32_t); void w8 (uint32_t, uint8_t); void w16 (uint32_t, uint16_t); uint16_t sndRead (uint32_t); void sndWrite (uint32_t, uint16_t); void raise (int bit) { waiting |= uint8_t (1 << bit); irqs(); } void irqs(); static int top (int bits) { int i = -1; while (bits) { ++i; bits >>= 1; } return i; }
    static void step (Voice&); int32_t sample (const Voice&) const; std::vector<uint8_t> os; std::array<uint16_t, 512> regs {}; uint16_t config = 0, control = 0, period = 0; uint8_t mask = 0, waiting = 0, serving = 0, keys = 0x0f, phase = 0; int dial = 0, dialWait = 0, volWait = 0, rxWait = 0, txWait = 0; std::deque<uint8_t> rx; uint8_t rxByte = 0; int target = -1, wait = 0, tries = 0; void seek(); double ms = 0, eng = 0, debt = 0;
};
}
