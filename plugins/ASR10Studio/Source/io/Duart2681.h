#pragma once
#include "core/StateIO.h"
// DUART SCN2681 (canal A: MIDI a 31250 baudios, canal B: enlace serie con el controlador de panel y teclado)
// Registros en bytes impares: 0xFC4801 + 2 * n.
#include <array>
#include <cstdint>
#include <deque>
#include <functional>

namespace asr10
{
    class Duart2681
    {
    public:
        void reset();
        uint8_t read (int reg);
        void write (int reg, uint8_t v);
        void tick (int cpuCycles);   // reloj de CPU 16 MHz
        bool irq() const { return (isr & imr) != 0; }
        uint8_t vector() const { return ivr; }
        uint8_t getImr() const { return imr; }
        uint8_t getIsr() const { return isr; }
        uint8_t getAcr() const { return acr; }

        void receive (int ch, uint8_t b) { chan[(size_t) ch].rx.push_back (b); }
        void enablePanelReceiver() { chan[1].rxEnabled = true; }
        bool receiverOn (int ch) const { return chan[(size_t) ch].rxEnabled; }
        size_t receiveQueued (int ch) const { return chan[(size_t) ch].rx.size(); }
        uint64_t midiDropped = 0;     // bytes de MIDI perdidos con el receptor apagado (diagnostico)
        uint64_t rxDelivered[2] = {}; // bytes que la CPU ha leido de cada receptor (diagnostico)
        /** Entradas IP0..IP6 (en la placa: IP0 cambio de disco, IP2 disco de alta densidad). */
        void setInputs (uint8_t ip);
        uint8_t inputs() const { return ipState; }
        std::function<void (int ch, uint8_t)> onTransmit;
        std::function<uint8_t()> inputPort;          // IP0..IP5
        std::function<void (uint8_t)> outputPort;     // OP0..OP7 (activos en bajo en el chip)
        uint8_t opBits() const { return op; }

        void serialize (StateIO& s)
        {
            s.tag (0x32363831);
            s.all (acr, isr, imr, ivr, opcr, op, ipState, ipDelta, ctur, ctlr, counter, counterRunning, ctAcc, ctHalf);
            for (auto& c : chan) { s.all (c.mr1, c.mr2, c.csr, c.sr, c.mrPtr2, c.txEnabled, c.rxEnabled, c.rxHold, c.txByte, c.txHold, c.txCount, c.rxCount); s.deq (c.rx); }
        }
    private:
        struct Channel
        {
            uint8_t mr1 = 0, mr2 = 0, csr = 0, sr = 0x0C;
            bool mrPtr2 = false, txEnabled = false, rxEnabled = false;
            std::deque<uint8_t> rx;
            int rxHold = -1;            // dato visible en RHR
            int txByte = -1;            // en el registro de desplazamiento
            int txHold = -1;            // en el registro de espera (THR)
            double txCount = 0.0, rxCount = 0.0;
        };
        std::array<Channel, 2> chan {};
        uint8_t acr = 0, isr = 0, imr = 0, ivr = 0x0F, opcr = 0, op = 0, ipState = 0, ipDelta = 0;
        uint16_t ctur = 0, ctlr = 0, counter = 0;
        bool counterRunning = false;
        double ctAcc = 0.0;
        bool ctHalf = false;
        static constexpr double x1Hz = 4000000.0;   // cristal del 2681 en el ASR-10
        void updateStatus (int ch);
        double charCycles (int ch) const;
    };
}
