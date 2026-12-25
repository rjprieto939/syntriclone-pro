#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace rom90
{
// Controlador de pantalla HD44780, lo que usan estas maquinas
struct Lcd44780
{
    std::array<uint8_t, 128> ddram {}; std::array<uint8_t, 64> cgram {}; bool on = false, cursor = false, blink = false; uint32_t serial = 0;
    void reset() { ddram.fill (' '); cgram.fill (0); on = false; ac = 0; cg = false; inc = 1; ++serial; }
    void write (bool data, uint8_t v)
    {
        ++serial; if (data) { if (cg) cgram[ac & 63] = v; else ddram[ac & 127] = v; move (inc); return; }
        if (v & 0x80) { cg = false; ac = v & 127; } else if (v & 0x40) { cg = true; ac = v & 63; } else if (v & 0x20) {} else if (v & 0x10) { if (! (v & 8)) move (v & 4 ? 1 : -1); } else if (v & 8) { on = v & 4; cursor = v & 2; blink = v & 1; }
        else if (v & 4) inc = v & 2 ? 1 : -1; else if (v & 2) { cg = false; ac = 0; } else if (v & 1) { ddram.fill (' '); cg = false; ac = 0; inc = 1; }
    }
    uint8_t read (bool data) { if (! data) return uint8_t (ac & 127); const uint8_t v = cg ? cgram[ac & 63] : ddram[ac & 127]; move (inc); return v; }
    std::string text() const { std::string s; for (int r : { 0, 0x40 }) for (int i = 0; i < 16; ++i) { const auto c = ddram[(size_t) (r + i)]; s += c >= 32 && c < 127 ? (char) c : (char) 32; } return s; }
    int address() const { return cg ? -1 : ac; }
private:
    void move (int d) { ac = (ac + d) & 127; if (! cg) { if (ac == 0x28) ac = 0x40; else if (ac == 0x68) ac = 0; else if (ac == 0x3f) ac = 0x27; else if (ac == 0x7f) ac = 0x67; } }
    int ac = 0, inc = 1; bool cg = false;
};
}
