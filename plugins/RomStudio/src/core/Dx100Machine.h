// Sintetizador FM de 4 operadores de 1985: su sistema 1.1 original sobre el HD6303X y el chip YM2164 (ymfm, el mismo nucleo de MAME).
// Mapa de memoria, teclado y conversor segun el controlador de MAME (BSD-3).
#pragma once
#include "Hd6303.h"
#include "Lcd44780.h"
#include <memory>
#include <string>
#include <vector>

namespace rom90
{
class Dx100Machine
{
public:
    Dx100Machine(); ~Dx100Machine();
    static constexpr double kRate = 7159090.0 / 2 / 64;          // 55 930 Hz
    bool loadRom (const std::vector<uint8_t>& os); bool ready() const { return rom.size() == 0x8000; }
    void factoryMemory();                                        // pila nueva: 24 voces internas, los 4 bancos y los ajustes de MIDI, listos para tocar
    // pone una voz de fabrica a sonar sin gastar memoria: pasa un momento por la interna 24 y por la D24, y luego se repone lo que habia
    void lend (int voice); void giveBack(); bool lent = false; std::array<uint8_t, 128> kept {}; uint8_t keptAt = 0;
    std::string voiceName (int preset) const;                    // 0-191
    void reset(); void tick (float* lr);                         // una muestra del chip
    // tecla del panel o del teclado: fila 0-15, bit 0-7
    void key (int row, int bit, bool down) { if (down) keys[size_t (row)] &= uint8_t (~(1 << bit)); else keys[size_t (row)] |= uint8_t (1 << bit); }
    void allKeysUp() { keys.fill (0xff); }
    std::array<uint8_t, 8> analog { 0x7f, 0, 0xff, 0, 0, 0x80, 0, 0 };        // afinacion, modulacion, soplo, DATA ENTRY, -, pila, alimentacion
    bool pedal = false, led = false;
    std::string text() const; Lcd44780 lcd; Hd6303 cpu; std::array<uint8_t, 0x800> nvram {}, work {};
    std::vector<uint8_t> rom;
private:
    struct Fm; std::unique_ptr<Fm> fm; std::array<uint8_t, 16> keys; uint8_t p6 = 0, adc = 0, adcNext = 0; int adcBusy = 0, debt = 0; uint8_t rd (uint16_t); void wr (uint16_t, uint8_t);
};
}
