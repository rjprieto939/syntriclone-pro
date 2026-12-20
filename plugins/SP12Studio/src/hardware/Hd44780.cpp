#include "hardware/Hd44780.h"

namespace sp12
{
void Hd44780::reset() { ddram.fill (0x20); cgram.fill (0); address = 0; toCgram = false; increment = true; control = 0; shift = 0; ++serial; }

void Hd44780::command (uint8_t v)
{
    if (v & 0x80) { address = v & 0x7f; toCgram = false; }
    else if (v & 0x40) { address = v & 0x3f; toCgram = true; }
    else if (v & 0x20) {}                                     // function set
    else if (v & 0x10) { if (v & 0x08) shift += (v & 0x04) ? 1 : -1; else address = (address + ((v & 0x04) ? 1 : -1)) & 0x7f; }
    else if (v & 0x08) control = v & 7;
    else if (v & 0x04) increment = (v & 2) != 0;
    else if (v & 0x02) { address = 0; shift = 0; toCgram = false; }
    else if (v & 0x01) { ddram.fill (0x20); address = 0; shift = 0; increment = true; toCgram = false; }
    ++serial;
}

void Hd44780::data (uint8_t v)
{
    if (toCgram) { cgram[address & 0x3f] = v; address = (address + (increment ? 1 : -1)) & 0x3f; }
    else { ddram[address & 0x7f] = v; address = (address + (increment ? 1 : -1)) & 0x7f; }
    ++serial;
}

uint8_t Hd44780::readData()
{
    uint8_t v;
    if (toCgram) { v = cgram[address & 0x3f]; address = (address + (increment ? 1 : -1)) & 0x3f; }
    else { v = ddram[address & 0x7f]; address = (address + (increment ? 1 : -1)) & 0x7f; }
    return v;
}

std::string Hd44780::line (int row) const
{
    std::string s;
    for (int i = 0; i < 16; ++i)
    {
        const uint8_t ch = ddram[(size_t) ((row ? 0x40 : 0) + ((i + shift) & 0x3f))];
        s += (ch >= 32 && ch < 127) ? char (ch) : (ch < 8 ? char ('0' + ch) : '?');
    }
    return s;
}
}
