#include "hardware/Z80Sio.h"

namespace sp12
{
void Z80Sio::reset() { c[0] = Channel(); c[1] = Channel(); serving = -1; }

void Z80Sio::writeControl (int n, uint8_t v)
{
    auto& ch = c[n & 1];
    if (ch.pointer == 0)
    {
        ch.pointer = v & 7;
        const int cmd = (v >> 3) & 7;
        if (cmd == 3) { const auto keep = ch.wr[2]; ch = Channel(); ch.wr[2] = keep; }   // reset del canal
        if (cmd == 5) ch.txIrq = false;                                                  // reset Tx int pending
        if (cmd == 7 && serving >= 0) serving = -1;                                      // return from int (canal A)
        if (ch.pointer != 0) return;
        return;
    }
    ch.wr[ch.pointer] = v;
    if (ch.pointer == 2) c[1].wr[2] = c[0].wr[2] = v;    // el vector es comun
    ch.pointer = 0;
}

uint8_t Z80Sio::readControl (int n)
{
    auto& ch = c[n & 1];
    const int reg = ch.pointer;
    ch.pointer = 0;
    if (reg == 2 && n == 1) return c[1].wr[2];
    if (reg == 1) return 0x01;                              // todo enviado
    return uint8_t ((ch.rx.empty() ? 0 : 0x01) | 0x04 | 0x20 | 0x08);   // Rx disponible, Tx vacio, CTS, DCD
}

void Z80Sio::writeData (int n, uint8_t v)
{
    if ((n & 1) == 0) txA.push_back (v);
    if (c[n & 1].wr[1] & 0x02) c[n & 1].txIrq = true;
}

uint8_t Z80Sio::readData (int n)
{
    auto& ch = c[n & 1];
    if (ch.rx.empty()) return 0;
    const auto v = ch.rx.front();
    ch.rx.pop_front();
    ch.rxIrq = ! ch.rx.empty() && (ch.wr[1] & 0x18) != 0;
    return v;
}

void Z80Sio::receive (int n, uint8_t b)
{
    auto& ch = c[n & 1];
    if (ch.rx.size() < 4096) ch.rx.push_back (b);
    if ((ch.wr[1] & 0x18) != 0) ch.rxIrq = true;
}

int Z80Sio::pendingKind (int& n) const
{
    for (n = 0; n < 2; ++n)
    {
        if (c[n].rxIrq) return 2;
        if (c[n].txIrq) return 0;
    }
    return -1;
}

bool Z80Sio::pending() const { int n; return serving < 0 && pendingKind (n) >= 0; }

uint8_t Z80Sio::vectorFor (int n, int kind) const
{
    const uint8_t base = c[1].wr[2];
    if ((c[1].wr[1] & 0x04) == 0) return base;             // sin "status affects vector"
    const int code = (n == 0 ? 4 : 0) | kind;               // A: 4-7, B: 0-3 (0 Tx, 1 ext, 2 Rx, 3 especial)
    return uint8_t ((base & 0xf1) | (code << 1));
}

uint8_t Z80Sio::acknowledge()
{
    int n;
    const int kind = pendingKind (n);
    if (kind < 0) return 0xff;
    if (kind == 2) c[n].rxIrq = false; else c[n].txIrq = false;
    serving = n;
    return vectorFor (n, kind);
}

bool Z80Sio::reti()
{
    if (serving < 0) return false;
    serving = -1;
    return true;
}
}
