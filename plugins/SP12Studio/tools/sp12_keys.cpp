#include "core/Sp12Machine.h"
#include <cstdio>
#include <fstream>
#include <iterator>
static std::vector<uint8_t> load (const char* p) { std::ifstream f (p, std::ios::binary); return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()); }
int main (int argc, char** argv)
{
    auto a = load (argv[1]), b = load (argv[2]);
    for (int row = 0; row < 8; ++row)
        for (int bit = 3; bit < 8; ++bit)
        {
            sp12::Sp12Machine m; m.loadRoms (a, b); m.reset();
            m.run ((uint64_t) (3.3e6 * 2.6));
            const auto l0 = m.lcd.line (0), l1 = m.lcd.line (1);
            const auto leds = std::make_pair (m.led8c, m.led90);
            m.ioWrites.clear();
            m.keyRows[row] = uint8_t (1 << bit);
            m.run ((uint64_t) (3.3e6 * 0.12));
            m.keyRows[row] = 0;
            m.run ((uint64_t) (3.3e6 * 0.4));
            const int snd = m.ioWrites[0x94];
            if (snd > 4) std::printf ("fila %d bit %d: SONIDO (%d escrituras de voz) [%s]\n", row, bit, snd, m.lcd.line (0).c_str());
            else if (m.lcd.line (0) != l0 || m.lcd.line (1) != l1 || leds != std::make_pair (m.led8c, m.led90))
                std::printf ("fila %d bit %d: [%s] [%s] 8C=%02X 90=%02X\n", row, bit, m.lcd.line (0).c_str(), m.lcd.line (1).c_str(), m.led8c, m.led90);
            else
                std::printf ("fila %d bit %d: (sin cambio)\n", row, bit);
        }
}
