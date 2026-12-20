// Prueba del secuenciador: graba pads con REC+RUN y comprueba que se reproducen.
#include "core/Sp12Machine.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
static std::vector<uint8_t> load (const char* p) { std::ifstream f (p, std::ios::binary); return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()); }
int main (int argc, char** argv)
{
    sp12::Sp12Machine m; m.loadRoms (load (argv[1]), load (argv[2]));
    const std::string d (argv[3]);
    std::vector<uint8_t> ms[4] = { load ((d + "/SP12MS1.bin").c_str()), load ((d + "/SP12MS2.bin").c_str()), load ((d + "/SP12MS3.bin").c_str()), load ((d + "/SP12MS4.bin").c_str()) };
    std::vector<uint8_t> ls[2] = { load ((d + "/SP12LS12.bin").c_str()), load ((d + "/SP12LS34.bin").c_str()) };
    m.loadSoundRoms (ms, ls);
    m.reset(); m.run ((uint64_t) (3.3e6 * 2.6));
    auto run = [&] (double s) { m.run ((uint64_t) (3.3e6 * s)); };
    auto press = [&] (int r, int b, double hold = 0.1) { m.keyRows[r] |= uint8_t (1 << b); run (hold); m.keyRows[r] &= uint8_t (~(1 << b)); run (0.2); };
    std::stringstream ss (argv[4]); std::string q;
    while (std::getline (ss, q, ';'))
    {
        if (q[0] == 'w') { run (std::atof (q.c_str() + 1)); continue; }
        if (q[0] == 'c') { m.ioWrites.clear(); continue; }
        if (q[0] == 'p') { std::printf ("[%s|%s] voz=%d 8C=%02X 90=%02X\n", m.lcd.line (0).c_str(), m.lcd.line (1).c_str(), m.ioWrites[0x94], m.led8c, m.led90); continue; }
        if (q[0] == 'h') { m.keyRows[q[1] - '0'] |= uint8_t (1 << (q[3] - '0')); run (0.1); continue; }
        if (q[0] == 'u') { m.keyRows[q[1] - '0'] &= uint8_t (~(1 << (q[3] - '0'))); run (0.1); continue; }
        press (q[0] - '0', q[2] - '0');
    }
}
