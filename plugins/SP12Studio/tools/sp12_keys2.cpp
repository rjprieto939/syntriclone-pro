// Prueba teclas en distintos estados: uso sp12_keys2 A B "fila,bit;fila,bit..." (prefijo) "fila,bit..." (a probar)
#include "core/Sp12Machine.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
static std::vector<uint8_t> load (const char* p) { std::ifstream f (p, std::ios::binary); return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()); }
static void press (sp12::Sp12Machine& m, int r, int b) { m.keyRows[r] = uint8_t (1 << b); m.run ((uint64_t) (3.3e6 * 0.1)); m.keyRows[r] = 0; m.run ((uint64_t) (3.3e6 * 0.3)); }
static std::vector<std::pair<int,int>> parse (const std::string& s) { std::vector<std::pair<int,int>> v; std::stringstream ss (s); std::string t; while (std::getline (ss, t, ';')) if (! t.empty()) v.push_back ({ t[0] - '0', t[2] - '0' }); return v; }
int main (int argc, char** argv)
{
    auto a = load (argv[1]), b = load (argv[2]);
    auto prefix = parse (argv[3]), tests = parse (argv[4]);
    for (auto [r, bt] : tests)
    {
        sp12::Sp12Machine m; m.loadRoms (a, b);
        if (const char* sd = std::getenv ("SP12_SOUNDS"))
        {
            const std::string d (sd);
            std::vector<uint8_t> ms[4] = { load ((d + "/SP12MS1.bin").c_str()), load ((d + "/SP12MS2.bin").c_str()), load ((d + "/SP12MS3.bin").c_str()), load ((d + "/SP12MS4.bin").c_str()) };
            std::vector<uint8_t> ls[2] = { load ((d + "/SP12LS12.bin").c_str()), load ((d + "/SP12LS34.bin").c_str()) };
            if (! m.loadSoundRoms (ms, ls)) std::printf ("ROM de sonido de tamano incorrecto\n");
        }
        m.reset();
        if (const char* sl = std::getenv ("SP12_SLIDERS")) m.sliders.fill ((uint8_t) std::atoi (sl)); m.run ((uint64_t) (3.3e6 * 2.6));
        for (auto [pr, pb] : prefix) press (m, pr, pb);
        const auto l0 = m.lcd.line (0) + "|" + m.lcd.line (1); const int l8 = m.led8c, l9 = m.led90;
        m.ioWrites.clear();
        m.logWrites = true; m.writeLog.clear();
        press (m, r, bt);
        if (std::getenv ("SP12_VOICES"))
        {
            for (auto [pp, vv] : m.writeLog) if ((pp >= 0x80 && pp <= 0x87) || pp == 0x94 || pp == 0x98 || pp == 0x9c) std::printf ("%02X=%02X ", pp, vv);
            std::printf ("\n");
        }
        std::printf ("%d,%d: antes [%s] despues [%s|%s] 8C %02X->%02X 90 %02X->%02X voz=%d\n", r, bt, l0.c_str(), m.lcd.line (0).c_str(), m.lcd.line (1).c_str(), l8, m.led8c, l9, m.led90, m.ioWrites[0x94]);
    }
}
