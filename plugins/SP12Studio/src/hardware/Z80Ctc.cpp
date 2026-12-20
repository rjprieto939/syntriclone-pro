#include "hardware/Z80Ctc.h"

namespace sp12
{
void Z80Ctc::reset()
{
    for (auto& ch : c) ch = Channel();
    vector = 0;
    serving = -1;
}

void Z80Ctc::write (int n, uint8_t v)
{
    auto& ch = c[n & 3];
    if (ch.waitingConstant)
    {
        ch.constant = v;
        ch.waitingConstant = false;
        ch.counter = v ? v : 256;
        ch.prescale = 0;
        // en modo temporizador arranca solo si no espera disparo (bit 3 = 0)
        ch.running = (ch.control & 0x40) != 0 || (ch.control & 0x08) == 0;
        return;
    }
    if ((v & 1) == 0)
    {
        if (n == 0) vector = v & 0xf8;
        return;
    }
    ch.control = v;
    if (v & 0x02) { ch.running = false; ch.irq = false; }
    if ((v & 0x80) == 0) ch.irq = false;
    if (v & 0x04) ch.waitingConstant = true;
}

uint8_t Z80Ctc::read (int n) const { return uint8_t (c[n & 3].counter & 0xff); }

void Z80Ctc::zero (int n)
{
    auto& ch = c[n];
    ch.counter = ch.constant ? ch.constant : 256;
    if (ch.control & 0x80) ch.irq = true;
    if (onZeroCount && n < 3) onZeroCount (n);
    // Reloj del secuenciador de la SP-12: ZC/TO1 dispara el canal 2 y ZC/TO2 dispara el canal 1. El canal 1
    // cuenta 4 periodos gruesos, el canal 2 anade el ajuste fino del tempo y su interrupcion es el tic.
    if (n == 1) trigger (2);
    else if (n == 2) trigger (1);
}

void Z80Ctc::tick()
{
    for (int n = 0; n < 4; ++n)
    {
        auto& ch = c[n];
        if (! ch.running || (ch.control & 0x40)) continue;   // parado o en modo contador
        const int pre = (ch.control & 0x20) ? 256 : 16;
        if (++ch.prescale >= pre)
        {
            ch.prescale = 0;
            if (--ch.counter <= 0) zero (n);
        }
    }
}

void Z80Ctc::trigger (int n)
{
    auto& ch = c[n & 3];
    if (ch.waitingConstant) return;
    if (ch.control & 0x40)
    {
        if (--ch.counter <= 0) zero (n & 3);
    }
    else if (! ch.running && (ch.control & 0x08))
        ch.running = true;
}

bool Z80Ctc::pending() const
{
    if (serving >= 0) return false;
    for (auto& ch : c) if (ch.irq) return true;
    return false;
}

uint8_t Z80Ctc::acknowledge()
{
    for (int n = 0; n < 4; ++n)
        if (c[n].irq) { c[n].irq = false; serving = n; return uint8_t (vector | (n << 1)); }
    return 0xff;
}

bool Z80Ctc::reti()
{
    if (serving < 0) return false;
    serving = -1;
    return true;
}
}
