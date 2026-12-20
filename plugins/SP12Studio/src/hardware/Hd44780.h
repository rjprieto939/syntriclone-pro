// Controlador de LCD alfanumerico HD44780 (2 lineas de 16) - implementacion propia.
#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace sp12
{
class Hd44780
{
public:
    void reset();
    void command (uint8_t v);
    void data (uint8_t v);
    uint8_t status() const { return uint8_t (address & 0x7f); }   // nunca ocupado
    uint8_t readData();
    std::string line (int row) const;     // 16 caracteres tal como se ven
    bool displayOn() const { return (control & 4) != 0; }
    int cursorAddress() const { return address; }
    bool cursorOn() const { return (control & 2) != 0; }
    std::array<uint8_t, 128> ddram {};
    std::array<uint8_t, 64> cgram {};
    uint32_t serial = 0;                  // cambia cada vez que algo visible cambia

private:
    int address = 0;
    bool toCgram = false;
    bool increment = true;
    uint8_t control = 0;
    int shift = 0;
};
}
