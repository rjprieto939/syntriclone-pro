#include "core/Sp12Machine.h"
#include <cstdio>
#include <fstream>
#include <iterator>
static std::vector<uint8_t> load (const char* p) { std::ifstream f (p, std::ios::binary); return std::vector<uint8_t> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>()); }
int main (int argc, char** argv)
{
    sp12::Sp12Machine m; m.loadRoms (load (argv[1]), load (argv[2])); m.reset();
    m.run ((uint64_t) (3.3e6 * 3));
    m.logWrites = true;
    m.run ((uint64_t) (3.3e6 * 0.03));
    int n = 0;
    for (auto& [p, v] : m.writeLog) if (p == 0x88 || p == 0x8c || p == 0x90 || p == 0xc0) { std::printf ("%02X=%02X ", p, v); if (++n % 12 == 0) std::printf ("\n"); if (n > 120) break; }
    std::printf ("\n");
}
