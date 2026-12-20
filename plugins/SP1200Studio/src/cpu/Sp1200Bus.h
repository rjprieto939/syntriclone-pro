// SP1200-Studio - bus del Z80: EPROM de 8 KB, 64 KB de RAM dinamica y puertos de E/S.
//
// Fase 1: mapa PROVISIONAL para poder arrancar la EPROM y registrar que puertos usa. La EPROM esta en
// 0x0000 (ahi salta el Z80 al encender) y el resto es RAM. El reparto real de 0x0000-0xFFFF entre la
// EPROM y los 64 KB de RAM lo decide una PAL (manual p. 43) y se tomara del esquema en la fase 2.
#pragma once

#include "cpu/Z80Cpu.h"

#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace sp1200
{
class Sp1200Bus final : public Bus
{
public:
    static constexpr int kRomSize = 8192;

    void loadRom (const std::vector<uint8_t>& rom);

    uint8_t memRead (uint16_t addr) override;
    void memWrite (uint16_t addr, uint8_t v) override;
    uint8_t ioRead (uint16_t port) override;
    void ioWrite (uint16_t port, uint8_t v) override;

    // Registro de E/S (descubrimiento): puerto (8 bits bajos) -> numero de lecturas / escrituras.
    std::map<uint8_t, int> ioReads, ioWrites;
    std::map<uint8_t, std::vector<uint8_t>> ioWriteValues;   // primeros valores escritos en cada puerto

private:
    std::array<uint8_t, kRomSize> rom {};
    std::array<uint8_t, 65536> ram {};
};

} // namespace sp1200
