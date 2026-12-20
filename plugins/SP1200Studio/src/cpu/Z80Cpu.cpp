#define CHIPS_IMPL
#include "z80.h"

#include "Z80Cpu.h"

namespace sp1200
{
struct Z80Cpu::Impl { z80_t cpu; };

Z80Cpu::Z80Cpu (Bus& b) : bus (b), impl (new Impl()) { reset(); }
Z80Cpu::~Z80Cpu() { delete impl; }

void Z80Cpu::reset()
{
    pins = z80_init (&impl->cpu);
    cycleCount = 0;
}

uint16_t Z80Cpu::pc() const noexcept { return impl->cpu.pc; }
bool Z80Cpu::halted() const noexcept { return (pins & Z80_HALT) != 0; }

uint64_t Z80Cpu::run (uint64_t cycles)
{
    for (uint64_t i = 0; i < cycles; ++i)
    {
        bus.tick();
        if (irq || bus.irqLine()) pins |= Z80_INT; else pins &= ~Z80_INT;
        if (nmi) pins |= Z80_NMI; else pins &= ~Z80_NMI;
        pins = z80_tick (&impl->cpu, pins);
        if (pins & Z80_MREQ)
        {
            const uint16_t addr = Z80_GET_ADDR (pins);
            if (pins & Z80_RD)      { Z80_SET_DATA (pins, bus.memRead (addr)); }
            else if (pins & Z80_WR) { bus.memWrite (addr, Z80_GET_DATA (pins)); }
        }
        else if (pins & Z80_IORQ)
        {
            const uint16_t port = Z80_GET_ADDR (pins);
            if (pins & Z80_M1)      { Z80_SET_DATA (pins, bus.interruptVector()); }   // reconocimiento de interrupcion
            else if (pins & Z80_RD) { Z80_SET_DATA (pins, bus.ioRead (port)); }
            else if (pins & Z80_WR) { bus.ioWrite (port, Z80_GET_DATA (pins)); }
        }
        if (pins & Z80_RETI) bus.onReti();
        ++cycleCount;
    }
    return cycles;
}

} // namespace sp1200
