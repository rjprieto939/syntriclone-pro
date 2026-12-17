#include "cpu/Mc68302.h"
#include <algorithm>
#include <cstdio>

namespace asr10
{
void Mc68302::reset()
{
    barValid = false;
    base = 0;
    bar = 0xBFFF;
    scr = 0x0F000000;
    mem.fill (0);
    gimr = ipr = imr = isr = 0;
    extIrq.fill (false);
    timers = {};
    wrr = 0xFFFF; wcn = 0;
    scc = {};
    cs = {};
    // tras el reset CS0 decodifica todo el mapa (arranque desde la EPROM)
    cs[0].br = 0x0001;   // base 0, activo
    cs[0].orr = 0x0000;  // sin mascara: toda la memoria
    pacnt = paddr = padat = pbcnt = pbddr = pbdat = 0;
    cr = spmode = simask = simode = 0;
}

// ---------------------------------------------------------------- registros de sistema (BAR / SCR)
uint8_t Mc68302::readSys8 (uint32_t a)
{
    switch (a)
    {
        case 0xF2: return (uint8_t) (bar >> 8);
        case 0xF3: return (uint8_t) bar;
        case 0xF4: return (uint8_t) (scr >> 24);
        case 0xF5: return (uint8_t) (scr >> 16);
        case 0xF6: return (uint8_t) (scr >> 8);
        case 0xF7: return (uint8_t) scr;
        default: return 0;
    }
}

void Mc68302::writeSys8 (uint32_t a, uint8_t v)
{
    switch (a)
    {
        case 0xF2: bar = (uint16_t) ((bar & 0x00FF) | (v << 8)); break;
        case 0xF3: bar = (uint16_t) ((bar & 0xFF00) | v); break;
        case 0xF4: scr = (scr & 0x00FFFFFF) | ((uint32_t) v << 24); break;
        case 0xF5: scr = (scr & 0xFF00FFFF) | ((uint32_t) v << 16); break;
        case 0xF6: scr = (scr & 0xFFFF00FF) | ((uint32_t) v << 8); break;
        case 0xF7: scr = (scr & 0xFFFFFF00) | v; break;
        default: break;
    }
    if (a == 0xF2 || a == 0xF3)
    {
        base = (uint32_t) (bar & 0x0FFF) << 12;
        barValid = (bar & 0x0FFF) != 0x0FFF;
    }
}

// ---------------------------------------------------------------- selectores de chip
int Mc68302::chipSelectFor (uint32_t a) const
{
    a &= 0xFFFFFF;
    for (int i = 0; i < 4; ++i)
    {
        const auto& c = cs[(size_t) i];
        if ((c.br & 1) == 0) continue;
        const uint32_t mask = (uint32_t) (c.orr & 0x1FFC) << 11;
        if (((a ^ csBase (i)) & mask & 0xFFE000) == 0) return i;
    }
    return -1;
}

// ---------------------------------------------------------------- acceso
uint8_t Mc68302::read8 (uint32_t a)
{
    const uint32_t off = (a - base) & 0xFFF;
    if (off == 0x860) return (uint8_t) cr;   // registro de comandos del CP (8 bits)
    if (off == 0x80E) return (uint8_t) idma.csr;   // CSR del IDMA: registro de 8 bits en direccion par (bit 0 DONE)
    if (off >= 0x800)
    {
        const uint16_t w = regRead16 (off & ~1u);
        return (off & 1) ? (uint8_t) w : (uint8_t) (w >> 8);
    }
    return mem[off];
}

void Mc68302::write8 (uint32_t a, uint8_t v)
{
    const uint32_t off = (a - base) & 0xFFF;
    if (off == 0x860) { regWrite16 (0x860, v); return; }
    if (off == 0x80E) { idma.csr &= (uint8_t) ~v; return; }   // escribir 1 borra
    if (off >= 0x800)
    {
        // registros de eventos de 8 bits: escribir 1 borra
        if (off == 0x849 || off == 0x859) { timers[off == 0x849 ? 0 : 1].ter &= (uint8_t) ~v; return; }
        if (off == 0x888 || off == 0x898 || off == 0x8A8) { scc[(off - 0x888) / 0x10].scce &= (uint8_t) ~v; return; }
        const uint16_t old = regRead16 (off & ~1u);
        // en los registros "escribir 1 borra" un acceso de byte solo toca su mitad
        if (off == 0x814 || off == 0x815 || off == 0x818 || off == 0x819)
        {
            const uint16_t m = (off & 1) ? v : (uint16_t) (v << 8);
            if (off < 0x816) ipr &= (uint16_t) ~m; else isr &= (uint16_t) ~m;
            return;
        }
        const uint16_t w = (off & 1) ? (uint16_t) ((old & 0xFF00) | v) : (uint16_t) ((old & 0x00FF) | (v << 8));
        regWrite16 (off & ~1u, w);
        return;
    }
    mem[off] = v;
}

uint16_t Mc68302::read16 (uint32_t a)
{
    const uint32_t off = (a - base) & 0xFFE;
    if (off >= 0x800) return regRead16 (off);
    return dpr16 (off);
}

void Mc68302::write16 (uint32_t a, uint16_t v)
{
    const uint32_t off = (a - base) & 0xFFE;
    if (off >= 0x800)
    {
        if (off == 0x860) { regWrite16 (0x860, (uint16_t) (v >> 8)); return; }
        if (off == 0x814) { ipr &= (uint16_t) ~v; return; }
        if (off == 0x818) { isr &= (uint16_t) ~v; return; }
        if (off == 0x848 || off == 0x858) { timers[off == 0x848 ? 0 : 1].ter &= (uint8_t) ~v; return; }
        if (off == 0x888 || off == 0x898 || off == 0x8A8) { scc[(off - 0x888) / 0x10].scce &= (uint8_t) ~(v >> 8); return; }
        regWrite16 (off, v);
        return;
    }
    setDpr16 (off, v);
}

uint16_t Mc68302::regRead16 (uint32_t off)
{
    switch (off)
    {
        case 0x802: return idma.cmr;
        case 0x804: return (uint16_t) (idma.sapr >> 16); case 0x806: return (uint16_t) idma.sapr;
        case 0x808: return (uint16_t) (idma.dapr >> 16); case 0x80A: return (uint16_t) idma.dapr;
        case 0x80C: return idma.bcr;
        case 0x80E: return (uint16_t) ((idma.csr & 0xFF) << 8);
        case 0x812: return gimr;
        case 0x814: return ipr;
        case 0x816: return imr;
        case 0x818: return isr;
        case 0x81E: return pacnt;
        case 0x820: return paddr;
        case 0x822: { uint16_t in = readPortA ? readPortA() : 0xFFFF; return (uint16_t) ((padat & paddr) | (in & ~paddr)); }
        case 0x824: return pbcnt;
        case 0x826: return pbddr;
        case 0x828: { uint16_t in = readPortB ? readPortB() : 0xFFFF; return (uint16_t) ((pbdat & pbddr) | (in & ~pbddr)); }
        case 0x830: return cs[0].br; case 0x832: return cs[0].orr;
        case 0x834: return cs[1].br; case 0x836: return cs[1].orr;
        case 0x838: return cs[2].br; case 0x83A: return cs[2].orr;
        case 0x83C: return cs[3].br; case 0x83E: return cs[3].orr;
        case 0x840: return timers[0].tmr; case 0x842: return timers[0].trr; case 0x844: return timers[0].tcr;
        case 0x846: return timers[0].tcn; case 0x848: return timers[0].ter;
        case 0x84A: return wrr; case 0x84C: return wcn;
        case 0x850: return timers[1].tmr; case 0x852: return timers[1].trr; case 0x854: return timers[1].tcr;
        case 0x856: return timers[1].tcn; case 0x858: return timers[1].ter;
        case 0x860: return (uint16_t) (cr << 8);
        case 0x8B0: return spmode; case 0x8B2: return simask; case 0x8B4: return simode;
        default: break;
    }
    if (off >= 0x880 && off < 0x8B0)
    {
        auto& s = scc[(off - 0x880) / 0x10];
        switch (off & 0xF)
        {
            case 0x2: return s.scon;
            case 0x4: return s.scm;
            case 0x6: return s.dsr;
            case 0x8: return (uint16_t) (s.scce << 8);
            case 0xA: return (uint16_t) (s.sccm << 8);
            case 0xC: return (uint16_t) (s.sccs << 8);
            default: return 0;
        }
    }
    return (uint16_t) (mem[off] << 8 | mem[off + 1]);
}

void Mc68302::regWrite16 (uint32_t off, uint16_t v)
{
    mem[off] = (uint8_t) (v >> 8);
    mem[off + 1] = (uint8_t) v;
    switch (off)
    {
        case 0x802:
            idma.cmr = v;
            if (log) log ("IDMA CMR " + std::to_string (v));
            // REQG 00/01 = peticiones internas: el IDMA copia memoria a memoria por su cuenta (el OS lo usa al
            // samplear para pasar cada bufer del SCC a la memoria de muestras). ~4 ciclos por byte de bus.
            if ((v & 1) && ((v >> 10) & 2) == 0) idmaInternalWait = 16 + idma.bcr * 4;
            return;
        case 0x804: idma.sapr = (idma.sapr & 0xFFFF) | ((uint32_t) v << 16); return;
        case 0x806: idma.sapr = (idma.sapr & 0xFFFF0000) | v; return;
        case 0x808: idma.dapr = (idma.dapr & 0xFFFF) | ((uint32_t) v << 16); return;
        case 0x80A: idma.dapr = (idma.dapr & 0xFFFF0000) | v; return;
        case 0x80C: idma.bcr = v; return;
        case 0x80E: idma.csr &= (uint16_t) ~(v >> 8); return;   // escribir 1 borra los bits de estado
        case 0x812: gimr = v; return;
        case 0x816: if (log) log ("IMR " + std::to_string (v)); imr = v; return;
        case 0x81E: if (log) log ("PACNT " + std::to_string (v)); pacnt = v; return;
        case 0x820: paddr = v; return;
        case 0x822: padat = v; if (writePortA) writePortA ((uint16_t) (v & paddr)); return;
        case 0x824: if (log) log ("PBCNT " + std::to_string (v)); pbcnt = v; return;
        case 0x826: pbddr = v; return;
        case 0x828: pbdat = v; if (writePortB) writePortB ((uint16_t) (v & pbddr)); return;
        case 0x830: cs[0].br = v; return; case 0x832: cs[0].orr = v; return;
        case 0x834: cs[1].br = v; return; case 0x836: cs[1].orr = v; return;
        case 0x838: cs[2].br = v; return; case 0x83A: cs[2].orr = v; return;
        case 0x83C: cs[3].br = v; return; case 0x83E: cs[3].orr = v; return;
        case 0x840: if (log) log ("TMR1 " + std::to_string (v)); timers[0].tmr = v; if ((v & 1) == 0) timers[0].tcn = 0; return;
        case 0x842: timers[0].trr = v; return;
        case 0x846: timers[0].tcn = 0; return;   // escribir reinicia el contador
        case 0x84A: wrr = v; return;
        case 0x84C: wcn = 0; return;
        case 0x850: if (log) log ("TMR2 " + std::to_string (v)); timers[1].tmr = v; if ((v & 1) == 0) timers[1].tcn = 0; return;
        case 0x852: timers[1].trr = v; return;
        case 0x856: timers[1].tcn = 0; return;
        case 0x860:
            v &= 0xFF;
            cr = (uint16_t) (v & ~1u);   // el procesador de comunicaciones atiende el comando al instante
            if (v & 0x80) { scc = {}; }
            else if ((v & 1) != 0)
            {
                const int ch = (v >> 1) & 3;   // canal
                const int op = (v >> 4) & 3;
                if (ch < 3 && op == 0) { scc[(size_t) ch].txIndex = 0; }   // STOP/RESTART TX
            }
            return;
        case 0x8B0: spmode = v; return;
        case 0x8B2: simask = v; return;
        case 0x8B4: simode = v; return;
        default: break;
    }
    if (off >= 0x880 && off < 0x8B0)
    {
        auto& s = scc[(off - 0x880) / 0x10];
        switch (off & 0xF)
        {
            case 0x2: s.scon = v; break;
            case 0x4: s.scm = v; break;
            case 0x6: s.dsr = v; break;
            case 0xA: s.sccm = (uint8_t) (v >> 8); break;
            default: break;
        }
    }
}

// ---------------------------------------------------------------- IDMA
bool Mc68302::idmaTransfer (uint8_t* data, int len, bool toMemory)
{
    // CMR (manual del MC68302): bit 0 STR, 1 RST, 3-2 BT, 5-4 DSIZE, 7-6 SSIZE, 8 DAPI, 9 SAPI, 11-10 REQG,
    // 12 INTE, 13 INTN, 14 ECO. El sistema programa 0x0D51: DREQ externo, destino que avanza, bytes.
    if ((idma.cmr & 1) == 0 || idma.bcr == 0) return false;
    const bool sapi = (idma.cmr & 0x200) != 0, dapi = (idma.cmr & 0x100) != 0;
    for (int i = 0; i < len && idma.bcr > 0; ++i)
    {
        if (toMemory) { if (busWrite8) busWrite8 (idma.dapr & 0xFFFFFF, data[i]); if (dapi) ++idma.dapr; }
        else { data[i] = busRead8 ? busRead8 (idma.sapr & 0xFFFFFF) : 0; if (sapi) ++idma.sapr; }
        --idma.bcr;
    }
    if (idma.bcr == 0)
    {
        idma.csr |= 0x01;   // DONE
        idma.cmr &= (uint16_t) ~1u;
        raise (IDMA);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- interrupciones
void Mc68302::raise (int source)
{
    ipr |= (uint16_t) (1u << source);
}

void Mc68302::setExternalIrq (int level, bool on)
{
    if (level > 0 && level < 8) extIrq[(size_t) level] = on;
}

int Mc68302::pendingLevel() const
{
    int lvl = 0;
    for (int l = 7; l > 0; --l)
        if (extIrq[(size_t) l]) { lvl = l; break; }
    if ((ipr & imr) != 0)
        lvl = lvl > 4 ? lvl : 4;
    return lvl;
}

int Mc68302::acknowledge (int level)
{
    const int vbase = gimr & 0xE0;
    if (level == 4 && (ipr & imr) != 0)
    {
        for (int b = 15; b >= 0; --b)
            if ((ipr & imr) & (1u << b))
            {
                ipr &= (uint16_t) ~(1u << b);
                isr |= (uint16_t) (1u << b);
                ++ackCount[b];
                return vbase | b;
            }
    }
    // IRQ externas: con IVx = 0 el IMP pone el vector (base | 0x11 / 0x16 / 0x17); con IVx = 1 lo pone el dispositivo
    const bool internalVec = (level == 7 && ! (gimr & 0x4000)) || (level == 6 && ! (gimr & 0x2000)) || (level == 1 && ! (gimr & 0x1000));
    if (internalVec) return vbase | (level == 7 ? 0x17 : level == 6 ? 0x16 : 0x11);
    return 24 + level;   // autovector
}

// ---------------------------------------------------------------- temporizadores y SCC
void Mc68302::tick (int cycles)
{
    stepTimer (0, cycles);
    stepTimer (1, cycles);
    for (int i = 0; i < 3; ++i) stepScc (i, cycles);
    if (idmaInternalWait >= 0 && (idmaInternalWait -= cycles) < 0)
    {
        idmaInternalWait = -1;
        if ((idma.cmr & 1) && idma.bcr > 0)
        {
            const bool sapi = (idma.cmr & 0x200) != 0, dapi = (idma.cmr & 0x100) != 0;
            if (log) log ("IDMA interno " + std::to_string (idma.sapr) + " -> " + std::to_string (idma.dapr) + " bytes " + std::to_string (idma.bcr));
            while (idma.bcr > 0)
            {
                const uint8_t b = busRead8 ? busRead8 (idma.sapr & 0xFFFFFF) : 0;
                if (busWrite8) busWrite8 (idma.dapr & 0xFFFFFF, b);
                if (sapi) ++idma.sapr;
                if (dapi) ++idma.dapr;
                --idma.bcr;
            }
            idma.csr |= 0x01;   // DONE
            idma.cmr &= (uint16_t) ~1u;
            raise (IDMA);
        }
    }
}

void Mc68302::stepTimer (int i, int cycles)
{
    auto& t = timers[(size_t) i];
    if ((t.tmr & 1) == 0) return;
    const int iclk = (t.tmr >> 1) & 3;
    if (iclk == 0 || iclk == 3) return;   // parado o reloj externo (TIN) no conectado
    const double div = (iclk == 2 ? 16.0 : 1.0) * (double) (((t.tmr >> 8) & 0xFF) + 1);
    t.acc += cycles / div;
    while (t.acc >= 1.0)
    {
        const int step = (int) std::min (t.acc, 65536.0);
        t.acc -= step;
        const uint32_t before = t.tcn;
        uint32_t after = before + (uint32_t) step;
        if (before < t.trr && after >= t.trr)
        {
            t.ter |= 2;   // REF
            if (t.tmr & 0x10) raise (i == 0 ? Timer1 : Timer2);
            if (t.tmr & 0x08) after = after - t.trr - 1;   // reinicio al llegar a la referencia
        }
        t.tcn = (uint16_t) after;
    }
}

void Mc68302::serialIn (int i, uint8_t b)
{
    if (i >= 0 && i < 3) scc[(size_t) i].rxFifo.push_back (b);
}

void Mc68302::stepScc (int i, int cycles)
{
    auto& s = scc[(size_t) i];
    if ((s.scm & 3) != 1)
    {
        // modo sincrono / transparente con reloj externo: la placa analogica envia el audio del conversor
        if ((s.scm & 0x8) == 0) return;
        const uint32_t pr = 0x400 + (uint32_t) i * 0x100;
        s.syncAcc += cycles * syncBytesPerSecond / clockHz;
        while (s.syncAcc >= 1.0)
        {
            s.syncAcc -= 1.0;
            const uint32_t bd = pr + (uint32_t) s.rxIndex * 8;
            uint16_t st = dpr16 (bd);
            if ((st & 0x8000) == 0)   // sin buffer libre: el byte se pierde (evento BSY)
            {
                if ((s.scce & 0x04) == 0) { s.scce |= 0x04; if (s.sccm & 0x04) raise (i == 0 ? SCC1 : i == 1 ? SCC2 : SCC3); }
                continue;
            }
            // El receptor lleva su posicion en la RAM de parametros: puntero interno de datos (+$88, largo) y
            // cuenta interna de bytes que faltan (+$8C). El OS lee el puntero para saber donde empieza una
            // grabacion de Audio Track y acorta la cuenta para alinear los buferes izquierdo (SCC1) y derecho
            // (SCC2), asi que se mantienen vivos aqui y el bufer se cierra cuando la cuenta llega a cero. El SDMA
            // escribe palabras (la muestra entera de 16 bits), asi que el puntero que se ve siempre es par.
            if (s.rxPos == 0)
            {
                const uint16_t mrblr = dpr16 (pr + 0x82);
                setDpr16 (pr + 0x88, dpr16 (bd + 4));
                setDpr16 (pr + 0x8A, dpr16 (bd + 6));
                setDpr16 (pr + 0x8C, mrblr == 0 ? 1 : mrblr);
            }
            uint32_t ptr = ((uint32_t) dpr16 (pr + 0x88) << 16 | dpr16 (pr + 0x8A)) & 0xFFFFFF;
            uint16_t left = dpr16 (pr + 0x8C);
            const uint32_t start = ((uint32_t) dpr16 (bd + 4) << 16 | dpr16 (bd + 6)) & 0xFFFFFF;
            if (ptr < start || ptr > start + 0xFFFF)   // (estado guardado antes de llevar el puntero en +$88)
            {
                const uint16_t mrblr = std::max<uint16_t> (1, dpr16 (pr + 0x82));
                ptr = start + (uint32_t) (s.rxPos & ~1);
                left = (uint16_t) std::max (1, (int) mrblr - (s.rxPos & ~1));
            }
            const bool low = (s.rxPos & 1) != 0;   // segundo byte de la palabra
            if (busWrite8) busWrite8 (ptr + (low ? 1u : 0u), syncSource ? syncSource (i, low ? 1 : 0) : 0);
            bool close = false;
            uint32_t len = 0;
            if (! low)
            {
                s.rxPos = (int) (ptr - start) + 1;
                if (left <= 1) { close = true; len = ptr - start + 1; }
            }
            else
            {
                ptr += 2;
                left = left >= 2 ? (uint16_t) (left - 2) : 0;
                setDpr16 (pr + 0x88, (uint16_t) (ptr >> 16));
                setDpr16 (pr + 0x8A, (uint16_t) ptr);
                setDpr16 (pr + 0x8C, left);
                s.rxPos = std::max (2, (int) (ptr - start));
                if (left == 0) { close = true; len = ptr - start; }
            }
            if (close)
            {
                setDpr16 (bd + 2, (uint16_t) len);
                s.rxPos = 0;
                st &= (uint16_t) ~0x8000;
                setDpr16 (bd, st);
                if (st & 0x1000) { s.scce |= 0x01; if (s.sccm & 0x01) raise (i == 0 ? SCC1 : i == 1 ? SCC2 : SCC3); }
                s.rxIndex = (st & 0x2000) ? 0 : (s.rxIndex + 1) & 7;
            }
        }
        return;
    }
    const uint32_t pr = 0x400 + (uint32_t) i * 0x100;
    // duracion de un caracter: 10 bits, baudios = clk / ((CD+1) * 16) (DIV4 divide otra vez entre 4)
    const double cd = (double) (((s.scon >> 1) & 0x7FF) + 1) * ((s.scon & 1) ? 4.0 : 1.0);
    const double charCycles = std::max (32.0, cd * 16.0 * 10.0);
    s.txAcc += cycles;
    while (s.txAcc >= charCycles)
    {
        s.txAcc -= charCycles;
        // ---- transmision: un byte del BD listo
        if (s.scm & 0x4)
        {
            const uint32_t bd = pr + 0x40 + (uint32_t) s.txIndex * 8;
            uint16_t st = dpr16 (bd);
            if (st & 0x8000)
            {
                const uint16_t len = dpr16 (bd + 2);
                const uint32_t ptr = (uint32_t) dpr16 (bd + 4) << 16 | dpr16 (bd + 6);
                // se envia el buffer entero de una vez (los SCC del IMP lo hacen por DMA)
                for (uint16_t k = 0; k < len; ++k)
                {
                    const uint8_t b = busRead8 ? busRead8 (ptr + k) : 0;
                    if (onSerialOut) onSerialOut (i, b);
                }
                st &= (uint16_t) ~0x8000;
                setDpr16 (bd, st);
                s.scce |= 0x02;   // TX
                if ((st & 0x1000) && (s.sccm & 0x02)) raise (i == 0 ? SCC1 : i == 1 ? SCC2 : SCC3);
                s.txIndex = (st & 0x2000) ? 0 : (s.txIndex + 1) & 7;
            }
        }
        // ---- recepcion: un byte al BD vacio
        if ((s.scm & 0x8) && ! s.rxFifo.empty())
        {
            const uint32_t bd = pr + (uint32_t) s.rxIndex * 8;
            uint16_t st = dpr16 (bd);
            if (st & 0x8000)
            {
                const uint32_t ptr = (uint32_t) dpr16 (bd + 4) << 16 | dpr16 (bd + 6);
                const uint16_t mrblr = dpr16 (pr + 0x82);
                if (busWrite8) busWrite8 (ptr + (uint32_t) s.rxPos, s.rxFifo.front());
                s.rxFifo.pop_front();
                const uint16_t len = (uint16_t) ++s.rxPos;
                // se cierra el buffer al llenarse o cuando no llegan mas bytes (fin de mensaje)
                if (len >= (mrblr == 0 ? 1 : mrblr) || s.rxFifo.empty())
                {
                    setDpr16 (bd + 2, len);
                    s.rxPos = 0;
                    st &= (uint16_t) ~0x8000;
                    setDpr16 (bd, st);
                    s.scce |= 0x01;   // RX
                    if ((st & 0x1000) && (s.sccm & 0x01)) raise (i == 0 ? SCC1 : i == 1 ? SCC2 : SCC3);
                    s.rxIndex = (st & 0x2000) ? 0 : (s.rxIndex + 1) & 7;
                }
            }
        }
    }
}
}
