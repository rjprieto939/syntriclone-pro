// Arranca el sistema de la SP-12 Turbo sin interfaz y muestra el LCD y la E/S.
// uso: sp12_probe A.bin B.bin [segundos]
#include "core/Sp12Machine.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

static std::vector<uint8_t> load (const char* p)
{
    std::ifstream f (p, std::ios::binary);
    return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
}

int main (int argc, char** argv)
{
    if (argc < 3) return 1;
    sp12::Sp12Machine m;
    if (! m.loadRoms (load (argv[1]), load (argv[2]))) { std::printf ("EPROM de tamano incorrecto\n"); return 1; }
    m.reset();
    const double secs = argc > 3 ? std::atof (argv[3]) : 2.0;
    for (double t = 0; t < secs; t += 0.25)
    {
        m.run ((uint64_t) (m.clockHz() * 0.25));
        std::printf ("t=%.2f PC=%04X  [%s] [%s]\n", t + 0.25, m.cpu.pc(), m.lcd.line (0).c_str(), m.lcd.line (1).c_str());
    }
    for (auto& [p, n] : m.ioWrites) std::printf ("OUT %02X x%d\n", p, n);
    for (auto& [p, n] : m.ioReads) std::printf ("IN  %02X x%d\n", p, n);
}
