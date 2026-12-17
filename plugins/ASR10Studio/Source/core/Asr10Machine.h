#pragma once
#include "core/StateIO.h"
#include <deque>
#include <mutex>
// La placa del ASR-10: MC68302 + EPROM del sistema + DRAM + perifericos externos (OTTO ES5506, ESP ES5510,
// controlador de disquete uPD72069, SCSI, panel/VFD). El mapa se va completando leyendo el firmware.
#include "cpu/Mc68302.h"
#include "io/Duart2681.h"
#include "io/Kpc.h"
#include "storage/Upd72069.h"
#include "storage/ScsiBus.h"
#include "sound_es5506/Es5506.h"
#include "dsp_es5510/Es5510.h"
#include <atomic>
#include <map>
#include <mutex>
#include <vector>

namespace asr10
{
    class Asr10Machine
    {
    public:
        Asr10Machine();
        ~Asr10Machine();

        /** EPROM alta (bytes pares) y baja (impares), 128 KB cada una. */
        bool loadRoms (const std::vector<uint8_t>& hi, const std::vector<uint8_t>& lo, std::string& error);
        void reset();
        /** Ejecuta ciclos de CPU (16 MHz). */
        void run (int cycles);

        uint32_t pc() const;
        uint64_t totalCycles() const { return cycles; }

        // acceso de bus (los llama el nucleo 68000)
        uint8_t read8 (uint32_t a);
        void write8 (uint32_t a, uint8_t v);
        uint16_t read16 (uint32_t a);
        void write16 (uint32_t a, uint16_t v);
        int intAck (int level);

        Mc68302 imp;
        Duart2681 duart;
        Kpc kpc;
        Upd72069 fdc;
        // reloj del OTTO = 30,4762 MHz / 2: con 32 voces da 29.762 Hz, la frecuencia de reproduccion del ASR-10
        // (con 16 MHz todo sonaba ~80 cents alto respecto a la afinacion del instrumento cargado)
        Es5506 otto { 15238095, 6 };   // 6 canales de salida: 0-2 al ESP, 3-5 directos (AUX 1-3)
        Es5510 esp;              // procesador de efectos (canales 1-3 del OTTO entran por su serie)
        bool espEnabled = true;
        uint32_t ottoIrqCount = 0;
        /** Entradas analogicas (A/D del OTTO, 10 bits a la izquierda de 16): 0 pitch, 1 patch select,
            2 rueda de modulacion, 3 volumen, 4 pedal, 5 Data Entry, 6 bateria, 7 referencia (800). */
        std::array<std::atomic<uint16_t>, 8> analog {};
        /** Audio generado (estereo, a la frecuencia del OTTO). Lo lee el hilo de audio. */
        int readAudio (float* left, float* right, int maxFrames);
        /** Una trama de las 4 salidas estereo: [0,1] principal, [2..7] AUX 1-3 (solo las separadas; las
            demas van sumadas a la principal, como sin el expansor de salidas). Devuelve false si no hay. */
        bool readFrame (float* out8);
        static constexpr int frameStride = 8;
        /** Salidas AUX 1-3 (canales 3-5 del OTTO, sin efectos) por separado en vez de sumadas a la principal. */
        std::atomic<bool> auxSeparate[3] { { false }, { false }, { false } };
        /** Frecuencia del conversor A/D. Es la misma trama del OTTO (su puerto serie da el LRCLK del codec): con
            los efectos de "31 VOICES AT 30 KHZ" 32 voces = 29,76 kHz; con los de "23 VOICES AT 44 KHZ" 24 voces.
            Comprobado con el sistema original: en los dos modos pone la frecuencia de la voz grabada a 1,0 en la
            raiz, asi que solo con A/D = salida del OTTO un La 440 sampleado vuelve a 440. */
        double adcRate() const { return adc.load(); }
        /** Entrada de sampleo (estereo a adcRate). Un solo escritor. */
        void pushInput (const float* left, const float* right, int numFrames);
        float inputPeak() const { return inPeak.load(); }   // para los LED SIGNAL/PEAK del panel
        int audioRate() const { return otto.sampleRate(); }
        /** MIDI IN real del ASR-10 (canal A del DUART), al ritmo del cable (31250 baudios). Hilo-seguro. */
        void midiIn (const uint8_t* data, int len);
        /** Muestras de audio (por canal) esperando en el bufer de salida. */
        int audioAvailable() const { return (int) ((ringW.load (std::memory_order_acquire) - ringR.load (std::memory_order_acquire)) / (uint32_t) frameStride); }
        /** MIDI OUT del ASR-10: cada byte que sale por el canal A del DUART, con el ciclo de reloj en que salio. */
        std::function<void (uint8_t, uint64_t cycle)> onMidiOut;
        int fdcIrqLevel = 1;   // linea de interrupcion del controlador de disquete
        /** SCSI (opcion SP-3): WD33C93 en $FC5000. Sin ningun disco conectado la placa no esta (lee 0xFF). */
        Wd33c93 scsi;
        /** Botones que no van por el micro del panel sino a pines del 68302 (activos a nivel bajo):
            Audio Track A/B -> PB5/PB6; Patch Select izquierdo/derecho -> PB10/PB11 (el flanco de bajada
            interrumpe y el OS lee el pin). Sus luces: PA5/PA6 = A/B SELECTED (amarillo), PA11/PA12 = SOURCE
            MONITOR (rojo). */
        void audioTrackButton (int i, bool down) { if (i >= 0 && i < 2) audioButton[(size_t) i] = down; }
        void patchSelect (int i, bool down);
        bool audioTrackLed (int n) const   // 0/1 = SELECTED A/B, 2/3 = SOURCE MONITOR A/B
        {
            static const int bit[4] = { 5, 6, 11, 12 };
            return ((imp.paddr >> bit[n]) & 1) && ! ((imp.padat >> bit[n]) & 1);
        }
        uint64_t inputReads = 0;
        /** CS1 (RAM de solo escritura de la placa: mapa de paginas del OTTO), donde el OS la haya puesto. */
        static constexpr uint32_t cs1Base() { return 0xFF6000u; }   // el OS la decodifica en $FF6000-$FF7FFF   // muestras pedidas por los SCC (depuracion)
        std::atomic<bool> audioButton[2] { { false }, { false } }, patchButton[2] { { false }, { false } };
        bool scsiFitted() const { for (auto& t : scsi.target) if (t) return true; return false; }
        std::function<void (int level, int vector)> onInterrupt;
        uint32_t watchAddr = 0xFFFFFFFF;   // depuracion: se avisa al escribir aqui (direccion de DRAM)
        std::function<void (uint32_t addr, uint8_t v)> onWatch;   // depuracion
        std::function<void (uint32_t addr, bool write, uint8_t v)> onDeviceAccess;   // depuracion
        std::vector<uint8_t> rom, dram;

        // registro de accesos a zonas aun no emuladas (para la ingenieria inversa)
        struct Unknown { uint32_t firstPc = 0; uint32_t reads = 0, writes = 0; uint8_t lastWrite = 0; };
        std::map<uint32_t, Unknown> unknown;
        bool traceUnknown = true;
        std::array<uint32_t, 4096> pcRing {};   // ultimas instrucciones (depuracion)
        uint32_t pcRingPos = 0;
        std::function<void (uint32_t)> onInstruction;
        std::function<uint8_t (uint32_t, int& handled)> extRead;   // perifericos externos (por direccion)
        std::function<bool (uint32_t, uint8_t)> extWrite;
        void setRamSize (int megabytes);
        /** Estado completo de la placa (CPU, DRAM, 68302, DUART, panel, disquetera y disco, OTTO, ESP). */
        std::vector<uint8_t> saveState();
        bool loadState (const std::vector<uint8_t>& data);
        uint32_t ramMask = 0x1FFFFF;

    private:
        uint64_t cycles = 0;
        double ottoAcc = 0.0;
        int espPos = 0;   // instrucciones del ESP ya ejecutadas en la trama actual
        int espLen = 160; // largo del programa (instrucciones por trama), medido en la trama anterior
        bool ottoIrq = false;
        std::vector<int32_t> ottoTmp;
        uint32_t lastDiskSerial = 0;
        bool diskChangeLevel = false;
        std::vector<float> ring;   // tramas de 8: principal L/R y AUX 1-3 L/R
        std::atomic<uint32_t> ringW { 0 }, ringR { 0 };
        void runOtto (int cycles);
        std::vector<int16_t> inRing = std::vector<int16_t> (1 << 17);   // estereo intercalado
        std::atomic<uint32_t> inW { 0 };
        uint32_t inR[2] = { 0, 0 };
        int inPhase[2] = { 0, 0 };
        int16_t inCur[2] = { 0, 0 };
        std::atomic<float> inPeak { 0.0f };
        std::atomic<double> adc { 29761.9 };
        std::mutex midiLock;
        std::deque<uint8_t> midiQueue;
        uint64_t nextMidiByte = 0;
        uint8_t inputByte (int scc, int bytePos);
        std::vector<uint8_t> cpuContext;
        bool romValid = false;
        void noteUnknown (uint32_t a, bool write, uint8_t v);
        void stateAll (StateIO& s);
        bool deviceRead (uint32_t a, uint8_t& v);
        bool deviceWrite (uint32_t a, uint8_t v);
    };
}
