#pragma once
#include "core/StateIO.h"
// Periféricos internos del Motorola MC68302 (IMP) que usa el ASR-10: registro BAR/SCR, RAM de doble
// puerto, controlador de interrupciones, temporizadores, puertos paralelos, selectores de chip y los
// SCC en modo UART con su procesador de comunicaciones (descriptores de buffer en la RAM de parametros).
// Escrito desde el manual de usuario del MC68302 (Motorola MC68302UM).
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>

namespace asr10
{
    class Mc68302
    {
    public:
        static constexpr uint32_t clockHz = 16000000;   // reloj del sistema (cristal de 16 MHz)

        void reset();
        bool inRange (uint32_t a) const { return barValid && a >= base && a < base + 0x1000; }
        uint32_t getBase() const { return base; }

        uint8_t read8 (uint32_t a);
        void write8 (uint32_t a, uint8_t v);
        uint16_t read16 (uint32_t a);
        void write16 (uint32_t a, uint16_t v);
        // registros de sistema en 0x0F0-0x0FF (BAR y SCR)
        bool isSysReg (uint32_t a) const { return a >= 0xF0 && a < 0x100; }
        uint8_t readSys8 (uint32_t a);
        void writeSys8 (uint32_t a, uint8_t v);

        /** Avanza los temporizadores y el procesador de comunicaciones. */
        void tick (int cpuCycles);
        /** Nivel de interrupcion pendiente para el 68000 (0 = ninguna). */
        int pendingLevel() const;
        /** Ciclo de reconocimiento: devuelve el vector y marca el servicio. */
        int acknowledge (int level);
        uint16_t getGimr() const { return gimr; }

        // fuentes de interrupcion internas (numero de bit en IPR/IMR/ISR)
        enum Source { Error = 0, PB8 = 1, SMC2 = 2, SMC1 = 3, Timer3 = 4, SCP = 5, Timer2 = 6, PB9 = 7,
                      SCC3 = 8, Timer1 = 9, SCC2 = 10, IDMA = 11, SDMA = 12, SCC1 = 13, PB10 = 14, PB11 = 15 };
        void raise (int source);
        uint32_t ackCount[16] = {};   // interrupciones internas atendidas por fuente (depuracion)
        uint16_t imrValue() const { return imr; }
        /** Lineas externas IRQ1/IRQ6/IRQ7 (modo normal) o IPL directas. */
        void setExternalIrq (int level, bool on);

        // ---- selectores de chip
        struct ChipSelect { uint16_t br = 0, orr = 0; };
        std::array<ChipSelect, 4> cs {};
        /** Que CS decodifica la direccion (-1 = ninguno). */
        int chipSelectFor (uint32_t a) const;
        uint32_t csBase (int i) const { return (uint32_t) (cs[(size_t) i].br & 0x1FFC) << 11; }

        // ---- IDMA (canal de DMA independiente)
        struct Idma { uint16_t cmr = 0, csr = 0; uint32_t sapr = 0, dapr = 0; uint16_t bcr = 0; };
        Idma idma;
        int idmaInternalWait = -1;   // copia memoria-memoria pendiente (REQG interno): ciclos que faltan
        /** Un dispositivo externo (DREQ) entrega/pide bytes al IDMA. Devuelve false al acabar la cuenta (TC). */
        bool idmaTransfer (uint8_t* data, int len, bool toMemory);
        bool idmaArmed() const { return (idma.cmr & 1) != 0 && idma.bcr != 0; }

        // ---- puertos paralelos
        uint16_t pacnt = 0, paddr = 0, padat = 0, pbcnt = 0, pbddr = 0, pbdat = 0;
        std::function<uint16_t()> readPortA, readPortB;     // entradas externas
        std::function<void (uint16_t)> writePortA, writePortB;

        // ---- SCC (UART): bytes que salen y que entran
        std::function<void (int scc, uint8_t)> onSerialOut;
        /** SCC en modo sincrono (audio del conversor A/D): byte siguiente que llega por la linea. */
        std::function<uint8_t (int scc, int bytePos)> syncSource;   // bytePos: posicion dentro del bufer (par = byte alto)
        double syncBytesPerSecond = 88200.0;   // 16 bits a 44.1 kHz por SCC
        void serialIn (int scc, uint8_t byte);

        std::function<void (const std::string&)> log;

        void serialize (StateIO& s)
        {
            s.tag (0x36383032);
            s.all (barValid, base, bar, scr, mem, gimr, ipr, imr, isr, extIrq, timers, wrr, wcn, cr, spmode, simask, simode,
                   cs, idma, idmaInternalWait, pacnt, paddr, padat, pbcnt, pbddr, pbdat, syncBytesPerSecond);
            for (auto& c : scc) { s.all (c.scon, c.scm, c.dsr, c.scce, c.sccm, c.sccs, c.rxIndex, c.txIndex, c.rxPos, c.txAcc, c.syncAcc); s.deq (c.rxFifo); }
        }
    private:
        bool barValid = false;
        uint32_t base = 0;
        uint16_t bar = 0xBFFF;
        uint32_t scr = 0x0F000000;
        std::array<uint8_t, 0x1000> mem {};   // RAM doble puerto + registros (copia cruda)

        uint16_t gimr = 0, ipr = 0, imr = 0, isr = 0;
        std::array<bool, 8> extIrq {};

        struct Timer
        {
            uint16_t tmr = 0, trr = 0xFFFF, tcr = 0, tcn = 0;
            uint8_t ter = 0;
            double acc = 0.0;
        };
        std::array<Timer, 2> timers {};
        uint16_t wrr = 0xFFFF, wcn = 0;

        // SCC
        struct Scc
        {
            uint16_t scon = 0, scm = 0, dsr = 0;
            uint8_t scce = 0, sccm = 0, sccs = 0;
            int rxIndex = 0, txIndex = 0, rxPos = 0;   // rxPos: bytes ya escritos en el buffer actual
            std::deque<uint8_t> rxFifo;
            double txAcc = 0.0, syncAcc = 0.0;
        };
        std::array<Scc, 3> scc {};
        uint16_t cr = 0, spmode = 0, simask = 0, simode = 0;

        uint16_t regRead16 (uint32_t off);
        void regWrite16 (uint32_t off, uint16_t v);
        void stepTimer (int i, int cycles);
        void stepScc (int i, int cycles);
        public: uint32_t rxBd (int i, int k, uint16_t* st = nullptr) const { const uint32_t bd = 0x400 + (uint32_t) i * 0x100 + (uint32_t) k * 8; if (st) *st = dpr16 (bd); return (uint32_t) dpr16 (bd + 4) << 16 | dpr16 (bd + 6); }
        uint16_t mrblr (int i) const { return dpr16 (0x400 + (uint32_t) i * 0x100 + 0x82); }
        private:
        uint16_t dpr16 (uint32_t off) const { return (uint16_t) (mem[off & 0xFFF] << 8 | mem[(off + 1) & 0xFFF]); }
        void setDpr16 (uint32_t off, uint16_t v) { mem[off & 0xFFF] = (uint8_t) (v >> 8); mem[(off + 1) & 0xFFF] = (uint8_t) v; }
    public:
        /** Acceso del procesador de comunicaciones a la memoria externa (buffers de los SCC). */
        std::function<uint8_t (uint32_t)> busRead8;
        std::function<void (uint32_t, uint8_t)> busWrite8;
    };
}
