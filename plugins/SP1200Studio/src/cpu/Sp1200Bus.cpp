#include "cpu/Sp1200Bus.h"

#include <algorithm>

namespace sp1200
{
void Sp1200Bus::loadRom (const std::vector<uint8_t>& r)
{
    rom.fill (0xff);
    std::copy_n (r.begin(), std::min<size_t> (r.size(), rom.size()), rom.begin());
}

uint8_t Sp1200Bus::memRead (uint16_t addr)
{
    return addr < kRomSize ? rom[addr] : ram[addr];
}

void Sp1200Bus::memWrite (uint16_t addr, uint8_t v)
{
    if (addr >= kRomSize)
        ram[addr] = v;
}

uint8_t Sp1200Bus::ioRead (uint16_t port)
{
    ++ioReads[uint8_t (port)];
    return 0xff;
}

void Sp1200Bus::ioWrite (uint16_t port, uint8_t v)
{
    ++ioWrites[uint8_t (port)];
    auto& vals = ioWriteValues[uint8_t (port)];
    if (vals.size() < 16)
        vals.push_back (v);
}

} // namespace sp1200
