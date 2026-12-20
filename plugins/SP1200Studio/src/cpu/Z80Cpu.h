// SP1200-Studio - CPU Z-80A (3,3 MHz en la SP-1200, manual de servicio p. 43).
// Envoltura del nucleo de floooh/chips (z80.h, licencia zlib): exacto a nivel de ciclo de reloj,
// con las senales del bus en cada ciclo. El bus (memoria, E/S, vector de interrupcion) lo pone Bus.
#pragma once

#include <cstdint>

namespace sp1200
{
class Bus
{
public:
    virtual ~Bus() = default;
    virtual uint8_t memRead (uint16_t addr) = 0;
    virtual void memWrite (uint16_t addr, uint8_t v) = 0;
    virtual uint8_t ioRead (uint16_t port) = 0;
    virtual void ioWrite (uint16_t port, uint8_t v) = 0;
    // Modo 2 del Z80 (lo usan el CTC y el SIO): byte de vector que pone el periferico en el bus.
    virtual uint8_t interruptVector() { return 0xff; }
    // Linea /INT (los perifericos Z80 en cadena) y aviso de RETI para que liberen su interrupcion.
    virtual bool irqLine() { return false; }
    virtual void onReti() {}
    // Se llama una vez por ciclo de reloj (temporizadores de los perifericos).
    virtual void tick() {}
};

class Z80Cpu
{
public:
    static constexpr double kClockHz = 3.3e6;   // Z-80A a 3,3 MHz (pagina 43 del manual de servicio)

    explicit Z80Cpu (Bus& bus);
    ~Z80Cpu();

    void reset();
    // Ejecuta 'cycles' ciclos de reloj (T-states). Devuelve los ciclos ejecutados.
    uint64_t run (uint64_t cycles);
    void setIrq (bool asserted) noexcept { irq = asserted; }
    void setNmi (bool asserted) noexcept { nmi = asserted; }

    uint16_t pc() const noexcept;
    uint64_t totalCycles() const noexcept { return cycleCount; }
    bool halted() const noexcept;

private:
    Bus& bus;
    struct Impl;
    Impl* impl;
    uint64_t pins = 0;
    uint64_t cycleCount = 0;
    bool irq = false, nmi = false;
};

} // namespace sp1200
