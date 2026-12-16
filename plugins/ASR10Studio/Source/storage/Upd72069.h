#pragma once
#include "core/StateIO.h"
// Controlador de disquete NEC uPD72069 (familia uPD765): registro de estado en A0=0 (y comandos
// auxiliares al escribir ahi), FIFO de datos en A0=1. Fases de comando, ejecucion y resultado;
// transferencia por DMA (IDMA del 68302) o por programa.
#include "storage/DiskImage.h"
#include <array>
#include <functional>
#include <vector>

namespace asr10
{
    class Upd72069
    {
    public:
        void reset();
        uint8_t readMsr();
        uint8_t readFifo();
        void writeAux (uint8_t v);
        void writeFifo (uint8_t v);
        void tick (int cpuCycles);
        bool irq() const { return intPending; }
        bool drq() const { return dmaRequest; }

        DiskImage disk;          // unidad 0
        /** DMA: el controlador entrega (lectura) o pide (escritura) un sector entero. */
        std::function<bool (uint8_t* data, int len, bool toMemory)> dmaTransfer;
        /** El canal DMA esta armado (si no, el controlador mantiene DRQ y espera, como el chip real). */
        std::function<bool()> dmaReady;
        std::function<void (const char*)> log;
        bool motorOn = false;
        int activity = 0;        // para el LED de la disquetera (decrece solo)

        void serialize (StateIO& s)
        {
            s.tag (0x46444320);
            s.all (phase, resPos, cmdLen, nonDma, intPending, dmaRequest, dmaWait, pcn, srt, seekEnded, st0Seek, execDelay, op,
                   c, h, r, n, eot, head, mt, writing, secBuf, bufPos, bufLen, st0, st1, st2, formatCount, formatSectors, formatFill,
                   motorOn, activity);
            s.vec (cmd); s.vec (res);
            disk.serialize (s);
        }
    private:
        enum class Phase { command, exec, result };
        Phase phase = Phase::command;
        std::vector<uint8_t> cmd, res;
        size_t resPos = 0;
        int cmdLen = 0;
        bool nonDma = true, intPending = false, dmaRequest = false;
        int dmaWait = 0;
        int pcn = 0, srt = 0;
        bool seekEnded = false;
        uint8_t st0Seek = 0;
        // ejecucion
        int execDelay = 0;
        int op = 0;
        int c = 0, h = 0, r = 0, n = 2, eot = 0, head = 0;
        bool mt = false, writing = false;
        std::array<uint8_t, 512> secBuf {};
        int bufPos = 0, bufLen = 0;
        uint8_t st0 = 0, st1 = 0, st2 = 0;
        int formatCount = 0, formatSectors = 0;
        uint8_t formatFill = 0;

        static int lengthFor (uint8_t op);
        void startCommand();
        void finishRw();
        bool nextSector();
        void setResult (std::initializer_list<uint8_t>);
    };
}
