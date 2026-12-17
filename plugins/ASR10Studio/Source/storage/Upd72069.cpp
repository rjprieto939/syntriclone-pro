#include "storage/Upd72069.h"
#include <cstring>

namespace asr10
{
namespace
{
    constexpr int sectorCycles = 3000;   // tiempo de un sector (aprox.; el hardware tarda ~10 ms)
    constexpr int seekCycles = 2000;
}

void Upd72069::reset()
{
    phase = Phase::command;
    cmd.clear(); res.clear(); resPos = 0;
    nonDma = true; intPending = false; dmaRequest = false;
    pcn = 0; seekEnded = false; execDelay = 0;
    motorOn = false;
}

int Upd72069::lengthFor (uint8_t o)
{
    switch (o & 0x1F)
    {
        case 0x02: case 0x05: case 0x06: case 0x09: case 0x0C: case 0x11: case 0x16: case 0x19: case 0x1D: return 9;
        case 0x03: case 0x0F: return 3;
        case 0x04: case 0x07: case 0x0A: case 0x12: return 2;
        case 0x0D: return 6;
        case 0x13: return 4;
        default: return 1;   // 0x08 sense int, 0x0E dumpreg, 0x10 version, 0x14 lock, invalido
    }
}

uint8_t Upd72069::readMsr()
{
    uint8_t m = 0;
    switch (phase)
    {
        case Phase::command: m = 0x80 | (cmd.empty() ? 0 : 0x10); break;
        case Phase::result: m = 0xD0; break;
        case Phase::exec:
            m = 0x10;
            if (nonDma)
            {
                m |= 0x20;
                if (execDelay <= 0 && (writing ? bufPos < bufLen : bufPos < bufLen)) m |= 0x80 | (writing ? 0 : 0x40);
            }
            break;
    }
    if (execDelay > 0 && (op == 0x07 || op == 0x0F)) m |= 0x01;   // unidad 0 buscando
    return m;
}

void Upd72069::setResult (std::initializer_list<uint8_t> v)
{
    res.assign (v.begin(), v.end());
    resPos = 0;
    phase = res.empty() ? Phase::command : Phase::result;
}

uint8_t Upd72069::readFifo()
{
    if (phase == Phase::result)
    {
        intPending = false;
        const uint8_t v = resPos < res.size() ? res[resPos++] : 0xFF;
        if (resPos >= res.size()) { phase = Phase::command; cmd.clear(); }
        return v;
    }
    if (phase == Phase::exec && nonDma && ! writing && execDelay <= 0 && bufPos < bufLen)
    {
        intPending = false;
        const uint8_t v = secBuf[(size_t) bufPos++];
        if (bufPos >= bufLen)
        {
            if (! nextSector()) finishRw();
            else intPending = true;
        }
        return v;
    }
    return 0xFF;
}

void Upd72069::writeAux (uint8_t v)
{
    // comandos auxiliares del 72069: arranque de reloj, standby, motores, modo interno, reset
    if (v == 0x36) { reset(); return; }
    if (v == 0x35) return;   // (sin resultado: el sistema la manda al pasar al SCSI y no lee respuesta)
    if ((v & 0x0F) == 0x0E) motorOn = (v & 0x10) != 0;
    if (log) log ("aux");
    setResult ({ 0x80 });
}

void Upd72069::writeFifo (uint8_t v)
{
    if (phase == Phase::exec && nonDma && writing && bufPos < bufLen)
    {
        secBuf[(size_t) bufPos++] = v;
        intPending = false;
        if (bufPos >= bufLen)
        {
            if (op == 0x0D)
            {
                // formateo: 4 bytes por sector (C, H, R, N) -> se rellena el sector con el byte D
                if (auto* s = disk.sector (secBuf[0], secBuf[1], secBuf[2])) { std::memset (s, formatFill, 512); disk.dirty = true; }
                if (++formatCount >= formatSectors) finishRw(); else { bufPos = 0; bufLen = 4; intPending = true; }
            }
            else
            {
                if (auto* s = disk.sector (c, head, r)) { std::memcpy (s, secBuf.data(), 512); disk.dirty = true; }
                if (! nextSector()) finishRw(); else { bufPos = 0; intPending = true; }
            }
        }
        return;
    }
    if (phase != Phase::command) return;
    if (cmd.empty()) cmdLen = lengthFor (v);
    cmd.push_back (v);
    if ((int) cmd.size() >= cmdLen) startCommand();
}

void Upd72069::startCommand()
{
    op = cmd[0] & 0x1F;
    const int drive = cmd.size() > 1 ? (cmd[1] & 3) : 0;
    head = cmd.size() > 1 ? (cmd[1] >> 2) & 1 : 0;
    switch (op)
    {
        case 0x03:   // SPECIFY
            srt = cmd[1] >> 4;
            nonDma = (cmd[2] & 1) != 0;
            cmd.clear();
            return;
        case 0x04:   // SENSE DRIVE STATUS
        {
            uint8_t st3 = (uint8_t) (drive | (head << 2) | 0x08);   // TS (dos caras)
            if (pcn == 0) st3 |= 0x10;
            if (drive == 0 && disk.inserted()) st3 |= 0x20;
            if (disk.writeProtected || ! disk.inserted()) st3 |= 0x40;
            setResult ({ st3 });
            return;
        }
        case 0x07:   // RECALIBRATE
        case 0x0F:   // SEEK
        {
            const int target = op == 0x07 ? 0 : cmd[2];
            pcn = target;
            st0Seek = (uint8_t) (0x20 | drive | (head << 2));
            if (drive != 0) st0Seek |= 0x48;   // solo hay una unidad
            execDelay = seekCycles;
            phase = Phase::exec;
            cmd.clear();
            return;
        }
        case 0x08:   // SENSE INTERRUPT STATUS
            if (seekEnded) { seekEnded = false; intPending = false; setResult ({ st0Seek, (uint8_t) pcn }); }
            else setResult ({ 0x80 });
            return;
        case 0x10: setResult ({ 0x90 }); return;   // VERSION (controlador mejorado)
        case 0x12: case 0x13: cmd.clear(); return; // PERPENDICULAR / CONFIGURE
        case 0x14: setResult ({ (uint8_t) ((cmd[0] & 0x80) ? 0x10 : 0x00) }); return;   // LOCK
        case 0x0E: setResult ({ (uint8_t) pcn, 0, 0, 0, (uint8_t) (srt << 4), (uint8_t) (nonDma ? 1 : 0), 0x12, 0, 0, 0 }); return;
        case 0x0A:   // READ ID
        {
            activity = 400000;
            if (! disk.inserted()) { setResult ({ (uint8_t) (0x48 | drive | (head << 2)), 0x01, 0, (uint8_t) pcn, (uint8_t) head, 0, 2 }); intPending = true; return; }
            setResult ({ (uint8_t) (drive | (head << 2)), 0, 0, (uint8_t) pcn, (uint8_t) head, 0, 2 });
            intPending = true;
            return;
        }
        case 0x05: case 0x06: case 0x09: case 0x0C: case 0x16: case 0x0D:
        {
            activity = 400000;
            mt = (cmd[0] & 0x80) != 0;
            writing = op == 0x05 || op == 0x09 || op == 0x0D;
            st0 = (uint8_t) (drive | (head << 2)); st1 = st2 = 0;
            if (! disk.inserted() || drive != 0)
            {
                st0 |= 0x48;   // terminacion anormal, unidad no lista
                setResult ({ st0, 0, 0, (uint8_t) pcn, (uint8_t) head, 0, 2 });
                intPending = true;
                return;
            }
            if (writing && disk.writeProtected)
            {
                setResult ({ (uint8_t) (st0 | 0x40), 0x02, 0, (uint8_t) pcn, (uint8_t) head, 0, 2 });
                intPending = true;
                return;
            }
            if (op == 0x0D)
            {
                formatSectors = cmd[3];
                formatFill = cmd[5];
                formatCount = 0;
                c = pcn; r = 0; n = cmd[2];
                bufPos = 0; bufLen = 4;
                phase = Phase::exec;
                execDelay = sectorCycles;
                if (! nonDma && dmaTransfer)
                {
                    std::vector<uint8_t> ids ((size_t) formatSectors * 4);
                    dmaTransfer (ids.data(), (int) ids.size(), false);
                    for (int k = 0; k < formatSectors; ++k)
                        if (auto* s = disk.sector (ids[(size_t) k * 4], ids[(size_t) k * 4 + 1], ids[(size_t) k * 4 + 2])) std::memset (s, formatFill, 512);
                    disk.dirty = true;
                    formatCount = formatSectors;
                }
                return;
            }
            c = cmd[2]; head = cmd[3] & 1; r = cmd[4]; n = cmd[5]; eot = cmd[6];
            bufPos = 0; bufLen = 512;
            phase = Phase::exec;
            execDelay = sectorCycles;
            if (! writing)
            {
                if (auto* s = disk.sector (c, head, r)) std::memcpy (secBuf.data(), s, 512);
                else { st0 |= 0x40; st1 |= 0x04; finishRw(); }
            }
            return;
        }
        default:
            setResult ({ 0x80 });   // comando invalido
            return;
    }
}

bool Upd72069::nextSector()
{
    if (r >= eot)
    {
        if (mt && head == 0) { head = 1; r = 0; }
        else { st1 |= 0x80; return false; }   // EN: fin de cilindro (se termina por TC normalmente)
    }
    else ++r;
    bufPos = 0;
    execDelay = sectorCycles / 4;
    if (! writing)
    {
        if (auto* s = disk.sector (c, head, r)) std::memcpy (secBuf.data(), s, 512);
        else { st0 |= 0x40; st1 |= 0x04; return false; }
    }
    return true;
}

void Upd72069::finishRw()
{
    // con TC (fin de cuenta del DMA) la terminacion es normal aunque no se llegue al EOT
    if ((st1 & 0x80) && ! nonDma) st1 &= (uint8_t) ~0x80;
    if (st1 & 0x80) st0 |= 0x40;
    int rc = c, rh = head, rr = r + 1;
    if (rr > eot && op != 0x0D) { rr = 0; if (mt && rh == 0) rh = 1; else ++rc; }
    setResult ({ st0, st1, st2, (uint8_t) rc, (uint8_t) rh, (uint8_t) rr, (uint8_t) n });
    intPending = true;
    execDelay = 0;
}

void Upd72069::tick (int cycles)
{
    if (activity > 0) activity -= cycles;
    if (phase != Phase::exec || execDelay <= 0) return;
    execDelay -= cycles;
    if (execDelay > 0) return;
    if (op == 0x07 || op == 0x0F)
    {
        seekEnded = true;
        intPending = true;
        phase = Phase::command;
        return;
    }
    if (op == 0x0D)
    {
        if (formatCount >= formatSectors) finishRw();
        else if (nonDma) intPending = true;
        return;
    }
    if (nonDma) { intPending = true; return; }   // la CPU lee/escribe el FIFO
    // DMA: un sector por vez; si el DMA llega al final de su cuenta (TC) se termina.
    // El sistema puede armar el IDMA despues de mandar el comando: mientras tanto DRQ queda pedido y se espera
    // (si nadie lo atiende en ~0,5 s se termina con "overrun", como el chip)
    if (dmaReady && ! dmaReady())
    {
        dmaRequest = true;
        execDelay = 2000;
        if (++dmaWait > 4000) { st0 |= 0x40; st1 |= 0x10; dmaWait = 0; dmaRequest = false; finishRw(); }
        return;
    }
    dmaWait = 0;
    dmaRequest = false;
    bool more = true;
    if (dmaTransfer)
    {
        if (writing)
        {
            more = dmaTransfer (secBuf.data(), 512, false);
            if (auto* s = disk.sector (c, head, r)) { std::memcpy (s, secBuf.data(), 512); disk.dirty = true; }
        }
        else more = dmaTransfer (secBuf.data(), 512, true);
    }
    if (! more) { finishRw(); return; }
    if (! nextSector()) finishRw();
}
}
