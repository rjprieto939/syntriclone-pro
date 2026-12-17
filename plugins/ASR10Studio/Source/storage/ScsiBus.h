#pragma once
// SCSI del ASR-10 (opcion SP-3): controlador WD33C93 en $FC5001 (registro de direccion / estado auxiliar) y
// $FC5003 (dato), con su INTRQ en la misma linea de interrupcion que la disquetera y los datos por el IDMA del
// 68302 (puerto de DMA compartido). Los discos son imagenes: HDn.img (disco duro, ID n), CDn.iso (CD-ROM, solo
// lectura) o cualquier imagen grande en el primer ID libre.
#include <array>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace asr10
{
    class ScsiTarget
    {
    public:
        enum Kind { Disk, CdRom };
        static std::unique_ptr<ScsiTarget> open (const std::string& path, Kind kind, std::string& err);
        ~ScsiTarget();
        /** Ejecuta un CDB. Para los comandos que reciben datos se llama primero con dataOut = nullptr y devuelve
            en needOut cuantos bytes espera; despues otra vez con los datos. Devuelve el byte de estado SCSI. */
        uint8_t execute (const uint8_t* cdb, const std::vector<uint8_t>* dataOut, std::vector<uint8_t>& dataIn, uint32_t& needOut);
        Kind kind = Disk;
        std::string path;
        bool readOnly = false;
        uint32_t blockSize = 512;
        uint64_t bytes = 0;
        uint32_t reads = 0, writes = 0;   // bloques (para la luz y las pruebas)
    private:
        std::FILE* f = nullptr;
        uint8_t senseKey = 0, asc = 0;
        uint8_t fail (uint8_t key, uint8_t code) { senseKey = key; asc = code; return 0x02; }   // CHECK CONDITION
        uint64_t blocks() const { return bytes / blockSize; }
    };

    class Wd33c93
    {
    public:
        void reset();
        uint8_t read (int reg);              // 0 = estado auxiliar, 1 = registro apuntado
        void write (int reg, uint8_t v);     // 0 = direccion de registro, 1 = registro apuntado
        bool irq() const { return (aux & auxInt) != 0; }
        /** Llamado por la placa: si hay una fase de datos por DMA, la mueve por el IDMA del 68302. */
        void pumpDma (const std::function<bool (uint8_t*, int, bool)>& idma, const std::function<bool()>& armed);
        bool busy() const { return phase != Idle; }

        std::array<std::unique_ptr<ScsiTarget>, 8> target;
        int hostId = 7;
        std::function<void (const std::string&)> log;   // depuracion
        uint32_t activity = 0;

        template <class S> void serialize (S& s)
        {
            s.tag (0x53435349);   // "SCSI"
            int ph = (int) phase;
            s.all (regs, addr, aux, pos, count, sel, cdb, ph, statusByte);
            s.deq (pending);
            s.vec (buf);
            phase = (Phase) ph;
        }
        /** Estado sin seccion SCSI (proyecto antiguo): el ID propio que el sistema programa al arrancar (3). */
        void setOwnIdDefault() { reset(); regs[0x00] = 0x03; }

    private:
        enum { auxInt = 0x80, auxLci = 0x40, auxBsy = 0x20, auxCip = 0x10, auxDbr = 0x01 };
        enum Phase : int { Idle = 0, DataIn = 1, DataOut = 2 };
        std::array<uint8_t, 32> regs {};
        uint8_t addr = 0, aux = 0, statusByte = 0;
        std::deque<uint8_t> pending;          // estados de interrupcion en cola (SCSI STATUS = registro 0x17)
        std::vector<uint8_t> buf;
        uint32_t pos = 0, count = 0;
        int sel = -1;
        std::array<uint8_t, 12> cdb {};
        Phase phase = Idle;

        bool dmaMode() const { return (regs[0x01] & 0xE0) != 0; }   // CONTROL: modo de DMA
        void setCount (uint32_t n) { count = n; regs[0x12] = (uint8_t) (n >> 16); regs[0x13] = (uint8_t) (n >> 8); regs[0x14] = (uint8_t) n; }
        void interrupt (uint8_t code);
        void nextInterrupt();
        void updateDbr();
        void command (uint8_t c);
        void selectAndTransfer();
        void dataOutComplete();
        void complete (uint8_t status);
        uint8_t dataRead();
        void dataWrite (uint8_t v);
    };
}
