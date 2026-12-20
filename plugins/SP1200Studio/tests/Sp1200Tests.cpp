// SP1200-Studio - pruebas del nucleo.
//  1. El Z80 ejecuta un programa propio (suma en un bucle y escribe en un puerto) con los ciclos exactos.
//  2. Con SP1200_ROMS=carpeta: identifica la EPROM por SHA1, la arranca en el mapa provisional y lista
//     los puertos de E/S que usa (para mapearlos contra el esquema en la fase 2).
#include "cpu/Sp1200Bus.h"
#include "hardware/RomSet.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

using namespace sp1200;
static int failures = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FALLO: %s (linea %d)\n", #c, __LINE__); ++failures; } } while (0)

int main()
{
    // 1. programa propio: LD B,10 / LD A,0 / bucle: ADD A,3 / DJNZ bucle / OUT (0x42),A / HALT
    {
        Sp1200Bus bus;
        bus.loadRom ({ 0x06, 0x0a, 0x3e, 0x00, 0xc6, 0x03, 0x10, 0xfc, 0xd3, 0x42, 0x76 });
        Z80Cpu cpu (bus);
        cpu.run (400);
        CHECK (bus.ioWrites[0x42] == 1 && bus.ioWriteValues[0x42][0] == 30);
        CHECK (cpu.halted());
        // ciclos: LD B,n 7 + LD A,n 7 + 10 x ADD 7 + 9 x DJNZ 13 + DJNZ final 8 + OUT 11 = 220: a los 219 aun no hay OUT
        Sp1200Bus b2;
        b2.loadRom ({ 0x06, 0x0a, 0x3e, 0x00, 0xc6, 0x03, 0x10, 0xfc, 0xd3, 0x42, 0x76 });
        Z80Cpu c2 (b2);
        c2.run (216);
        CHECK (b2.ioWrites.count (0x42) == 0);
        c2.run (8);
        CHECK (b2.ioWrites[0x42] == 1);
        std::printf ("Z80: OUT 0x42 = %d tras %llu ciclos\n", bus.ioWriteValues[0x42][0], (unsigned long long) cpu.totalCycles());
    }

    // 2. EPROM del usuario
    if (const char* dir = std::getenv ("SP1200_ROMS"))
    {
        const auto set = RomSet::scan (dir);
        std::printf ("%s", set.summary().c_str());
        if (auto* b = set.boot())
        {
            std::ifstream f (b->path, std::ios::binary);
            std::vector<uint8_t> d ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
            Sp1200Bus bus;
            bus.loadRom (d);
            Z80Cpu cpu (bus);
            cpu.run ((uint64_t) (Z80Cpu::kClockHz * 0.5));   // medio segundo de maquina
            std::printf ("EPROM arrancada: PC=%04X tras %llu ciclos\n", cpu.pc(), (unsigned long long) cpu.totalCycles());
            for (auto& [port, n] : bus.ioWrites)
            {
                std::printf ("  OUT %02X x%d:", port, n);
                for (auto v : bus.ioWriteValues[port]) std::printf (" %02X", v);
                std::printf ("\n");
            }
            for (auto& [port, n] : bus.ioReads) std::printf ("  IN  %02X x%d\n", port, n);
            CHECK (! bus.ioWrites.empty());
        }
    }
    std::printf (failures ? "%d fallos\n" : "Pruebas de la SP-1200 correctas\n", failures);
    return failures ? 1 : 0;
}
