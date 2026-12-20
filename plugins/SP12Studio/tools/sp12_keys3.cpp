// Pulsa una tecla y mira LEDs (8C/90) y LCD durante 1,5 s
#include "core/Sp12Machine.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
static std::vector<uint8_t> load (const char* p) { std::ifstream f (p, std::ios::binary); return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()); }
int main (int argc, char** argv)
{
    auto a = load (argv[1]), b = load (argv[2]);
    std::stringstream ss (argv[3]); std::string t;
    while (std::getline (ss, t, ';'))
    {
        const int r = t[0] - '0', bt = t[2] - '0';
        sp12::Sp12Machine m; m.loadRoms (a, b);
        if (const char* sd = std::getenv ("SP12_SOUNDS"))
        {
            const std::string d (sd);
            std::vector<uint8_t> ms[4] = { load ((d + "/SP12MS1.bin").c_str()), load ((d + "/SP12MS2.bin").c_str()), load ((d + "/SP12MS3.bin").c_str()), load ((d + "/SP12MS4.bin").c_str()) };
            std::vector<uint8_t> ls[2] = { load ((d + "/SP12LS12.bin").c_str()), load ((d + "/SP12LS34.bin").c_str()) };
            m.loadSoundRoms (ms, ls);
        }
        m.reset(); m.run ((uint64_t) (3.3e6 * 2.6));
        auto press = [&] (int rr, int bb) { m.keyRows[rr] = uint8_t (1 << bb); m.run ((uint64_t) (3.3e6 * 0.1)); m.keyRows[rr] = 0; m.run ((uint64_t) (3.3e6 * 0.3)); };
        if (argc > 4) { std::stringstream ps (argv[4]); std::string q; while (std::getline (ps, q, ';')) { if (q == "w") m.run ((uint64_t) (3.3e6 * 2.5)); else press (q[0] - '0', q[2] - '0'); } }
        std::set<int> s8c, s90; std::set<std::string> lcd;
        m.keyRows[r] = uint8_t (1 << bt);
        for (int i = 0; i < 30; ++i)
        {
            if (i == 2) m.keyRows[r] = 0;
            m.run ((uint64_t) (3.3e6 * 0.05));
            s8c.insert (m.led8c); s90.insert (m.led90); lcd.insert (m.lcd.line (0) + "|" + m.lcd.line (1));
        }
        std::printf ("%d,%d: 8C{", r, bt); for (int v : s8c) std::printf ("%02X ", v); std::printf ("} 90{"); for (int v : s90) std::printf ("%02X ", v); std::printf ("}");
        for (auto& l : lcd) std::printf (" [%s]", l.c_str()); std::printf ("\n");
    }
}
