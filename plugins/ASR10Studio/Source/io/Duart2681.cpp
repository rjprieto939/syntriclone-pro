#include <cmath>
#include "io/Duart2681.h"
#include <algorithm>

namespace asr10
{
void Duart2681::reset()
{
    chan = {};
    acr = isr = imr = opcr = op = 0;
    ipState = ipDelta = 0;
    ivr = 0x0F;
    ctur = ctlr = counter = 0;
    counterRunning = false;
    ctAcc = 0.0; ctHalf = false;
}

double Duart2681::charCycles (int ch) const
{
    // la velocidad exacta depende del reloj de baudios de la placa; MIDI y el enlace del panel van a 31250
    (void) ch;
    return 16000000.0 / 31250.0 * 10.0;
}

void Duart2681::setInputs (uint8_t ip)
{
    const uint8_t changed = (uint8_t) ((ip ^ ipState) & 0x0F);
    if (changed)
    {
        ipDelta |= changed;
        if (acr & changed) isr |= 0x80;   // interrupcion por cambio en IP0-IP3 (si ACR lo permite)
    }
    ipState = ip;
}

void Duart2681::updateStatus (int ch)
{
    auto& c = chan[(size_t) ch];
    c.sr = (uint8_t) (c.sr & ~0x0F);
    if (c.rxHold >= 0) c.sr |= 0x01;               // RxRDY
    if (c.rx.size() >= 2) c.sr |= 0x02;            // FFULL (aprox.)
    if (c.txEnabled && c.txHold < 0) c.sr |= 0x04;                    // TxRDY: THR libre
    if (c.txEnabled && c.txHold < 0 && c.txByte < 0) c.sr |= 0x08;    // TxEMT: todo enviado
    const uint8_t txBit = ch == 0 ? 0x01 : 0x10, rxBit = ch == 0 ? 0x02 : 0x20;
    isr = (uint8_t) ((isr & ~(txBit | rxBit)) | ((c.sr & 0x04) ? txBit : 0) | ((c.sr & 0x01) ? rxBit : 0));
}

uint8_t Duart2681::read (int reg)
{
    const int ch = reg >= 8 && reg < 12 ? 1 : 0;
    auto& c = chan[(size_t) ch];
    switch (reg)
    {
        case 0: case 8: { const uint8_t v = c.mrPtr2 ? c.mr2 : c.mr1; c.mrPtr2 = true; return v; }
        case 1: case 9: updateStatus (ch); return c.sr;
        case 3: case 11:
        {
            const uint8_t v = c.rxHold >= 0 ? (uint8_t) c.rxHold : 0;
            if (c.rxHold >= 0) ++rxDelivered[ch];
            c.rxHold = -1;
            updateStatus (ch);
            return v;
        }
        case 4: { const uint8_t v = (uint8_t) ((ipDelta << 4) | (ipState & 0x0F)); ipDelta = 0; isr &= (uint8_t) ~0x80; return v; }   // IPCR
        case 5: updateStatus (0); updateStatus (1); return isr;
        case 6: return (uint8_t) (counter >> 8);
        case 7: return (uint8_t) counter;
        case 12: return ivr;
        case 13: return (uint8_t) (inputPort ? inputPort() : (0x80 | ipState));
        case 14: counterRunning = true; counter = (uint16_t) (ctur << 8 | ctlr); return 0xFF;   // arranca el contador
        case 15: counterRunning = false; isr &= (uint8_t) ~0x08; return 0xFF;                   // lo para
        default: return 0xFF;
    }
}

void Duart2681::write (int reg, uint8_t v)
{
    const int ch = reg >= 8 && reg < 12 ? 1 : 0;
    auto& c = chan[(size_t) ch];
    switch (reg)
    {
        case 0: case 8: if (c.mrPtr2) c.mr2 = v; else { c.mr1 = v; c.mrPtr2 = true; } break;
        case 1: case 9: c.csr = v; break;
        case 2: case 10:
        {
            if (v & 0x01) c.rxEnabled = true;
            if (v & 0x02) c.rxEnabled = false;
            if (v & 0x04) c.txEnabled = true;
            if (v & 0x08) c.txEnabled = false;
            switch ((v >> 4) & 7)
            {
                case 1: c.mrPtr2 = false; break;                         // reset MR pointer
                // reset del receptor: se vacia la FIFO. En el canal B (enlace con el micro del panel) los bytes
                // que el panel aun no ha mandado esperan a que el receptor vuelva a estar activo (el micro del
                // panel espera): el OS reinicia ese receptor al empezar a grabar (RECORD + PLAY) y, si se
                // perdia la liberacion de RECORD, creia que seguia pulsado e ignoraba los botones siguientes.
                case 2: c.rxEnabled = false; c.rxHold = -1; if (ch == 0) { midiDropped += c.rx.size(); c.rx.clear(); } break;
                case 3: c.txEnabled = false; c.txByte = c.txHold = -1; break;   // reset transmisor
                case 4: c.sr &= 0x0F; break;                             // reset errores
                default: break;
            }
            updateStatus (ch);
            break;
        }
        case 3: case 11:
            if (c.txEnabled)
            {
                if (c.txByte < 0) { c.txByte = v; c.txCount = 0.0; }
                else c.txHold = v;
                updateStatus (ch);
            }
            break;
        case 4: acr = v; break;
        case 5: imr = v; break;
        case 6: ctur = v; break;
        case 7: ctlr = v; break;
        case 12: ivr = v; break;
        case 13: opcr = v; break;
        case 14: op |= v; if (outputPort) outputPort (op); break;              // poner bits OP
        case 15: op &= (uint8_t) ~v; if (outputPort) outputPort (op); break;   // borrar bits OP
        default: break;
    }
}

void Duart2681::tick (int cycles)
{
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& c = chan[(size_t) ch];
        const double cc = charCycles (ch);
        if (c.txByte >= 0)
        {
            c.txCount += cycles;
            if (c.txCount >= cc)
            {
                const uint8_t b = (uint8_t) c.txByte;
                c.txByte = c.txHold;
                c.txHold = -1;
                c.txCount = 0.0;
                if (onTransmit) onTransmit (ch, b);
            }
        }
        if (ch == 0 && ! c.rxEnabled && ! c.rx.empty()) { midiDropped += c.rx.size(); c.rx.clear(); }   // MIDI con el receptor apagado: se pierde
        if (c.rxHold < 0 && ! c.rx.empty() && c.rxEnabled)
        {
            c.rxCount += cycles;
            if (c.rxCount >= cc)
            {
                c.rxCount = 0.0;
                c.rxHold = c.rx.front();
                c.rx.pop_front();
            }
        }
        updateStatus (ch);
    }
    // contador/temporizador: ACR[6:4] elige el reloj (X1, o X1/16). En el ASR-10 el X1 del 2681 es de
    // 4 MHz (como en el SD-1 de la misma familia). En modo temporizador la salida es una onda cuadrada de
    // periodo 2 x (CTUR:CTLR) y ISR[3] se activa una vez por ciclo de la onda (hoja de datos del SCN2681):
    // con el valor que programa el OS (2000) da la base de tiempo de 1 kHz del sistema y del secuenciador.
    // En modo contador cuenta una sola vez hasta cero.
    const int mode = (acr >> 4) & 7;
    const double clk = mode == 6 ? x1Hz : (mode == 7 || mode == 3) ? x1Hz / 16.0 : 0.0;
    const bool timerMode = (acr & 0x40) != 0;
    if (clk > 0.0 && (counterRunning || timerMode))
    {
        ctAcc += cycles * (clk / 16000000.0);
        const uint16_t preset = (uint16_t) (ctur << 8 | ctlr);
        while (ctAcc >= 1.0)
        {
            const double step = std::floor (std::min (ctAcc, (double) (counter == 0 ? 1 : counter)));   // pasos enteros: no perder la fraccion
            ctAcc -= step;
            if (counter <= (uint16_t) step)
            {
                counter = preset;
                if (timerMode) { ctHalf = ! ctHalf; if (! ctHalf) isr |= 0x08; }   // un aviso por ciclo completo
                else { isr |= 0x08; counterRunning = false; }
            }
            else counter = (uint16_t) (counter - (uint16_t) step);
        }
    }
}
}
