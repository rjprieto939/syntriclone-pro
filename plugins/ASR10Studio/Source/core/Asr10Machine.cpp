#include "core/Asr10Machine.h"
#include <algorithm>
#include <cmath>
extern "C" {
#include "m68k.h"
}

namespace asr10
{
namespace
{
    // Musashi es de una sola instancia: la maquina activa se cambia con su contexto bajo un cerrojo
    std::recursive_mutex cpuLock;
    Asr10Machine* active = nullptr;
}
}

extern "C" {
unsigned int m68k_read_memory_8 (unsigned int a) { return asr10::active->read8 (a & 0xFFFFFF); }
unsigned int m68k_read_memory_16 (unsigned int a) { return asr10::active->read16 (a & 0xFFFFFF); }
unsigned int m68k_read_memory_32 (unsigned int a) { a &= 0xFFFFFF; return (unsigned) asr10::active->read16 (a) << 16 | asr10::active->read16 ((a + 2) & 0xFFFFFF); }
void m68k_write_memory_8 (unsigned int a, unsigned int v) { asr10::active->write8 (a & 0xFFFFFF, (uint8_t) v); }
void m68k_write_memory_16 (unsigned int a, unsigned int v) { asr10::active->write16 (a & 0xFFFFFF, (uint16_t) v); }
void m68k_write_memory_32 (unsigned int a, unsigned int v) { a &= 0xFFFFFF; asr10::active->write16 (a, (uint16_t) (v >> 16)); asr10::active->write16 ((a + 2) & 0xFFFFFF, (uint16_t) v); }
unsigned int m68k_read_disassembler_8 (unsigned int a) { return m68k_read_memory_8 (a); }
unsigned int m68k_read_disassembler_16 (unsigned int a) { return m68k_read_memory_16 (a); }
unsigned int m68k_read_disassembler_32 (unsigned int a) { return m68k_read_memory_32 (a); }
int asr_m68k_int_ack (int level) { return asr10::active->intAck (level); }
void asr_m68k_instr_hook (unsigned int pc) { auto* m = asr10::active; m->pcRing[m->pcRingPos++ & 4095] = pc; if (m->onInstruction) m->onInstruction (pc); }
}

namespace asr10
{
Asr10Machine::Asr10Machine()
{
    setRamSize (16);   // maquina ampliada a 16 MB (el maximo del original)
    imp.busRead8 = [this] (uint32_t a) { return read8 (a & 0xFFFFFF); };
    imp.busWrite8 = [this] (uint32_t a, uint8_t v) { write8 (a & 0xFFFFFF, v); };
    // PB3 = LRCLK (reloj de palabra del conversor, 44.1 kHz) que llega de la placa analogica
    imp.readPortB = [this] {
        const uint64_t half = (cycles + (uint64_t) m68k_cycles_run()) * 88200ull / Mc68302::clockHz;
        return (uint16_t) (0xFFF7 | ((half & 1) ? 0x0008 : 0));
    };
    // OTTO: memoria de muestras = la DRAM (banco = bits 22-23), IRQ en PB9, A/D por el multiplexor de PB0-2
    otto.readMemory = [this] (int bank, uint32_t w) {
        // la memoria de muestras es la misma DRAM del 68000: palabra del OTTO * 2 = byte. Comprobado con un
        // instrumento cargado por el OS original: sus voces usan BS=1 y apuntan al bufer donde lo dejo el DMA,
        // asi que BS=1 es el primer bloque de 4 MB (BS=0 el segundo, 3 y 2 los siguientes)
        const uint32_t a = ((((uint32_t) bank ^ 1u) << 22) | (w << 1)) & ramMask;
        return (uint16_t) (dram[a] << 8 | dram[(a + 1) & ramMask]);
    };
    otto.irqCb = [this] (int on) {
        if (on && ! ottoIrq) { imp.raise (Mc68302::PB9); ++ottoIrqCount; }   // flanco de bajada en PB9
        ottoIrq = on != 0;
    };
    otto.readPort = [this] { return (uint16_t) (analog[(size_t) (imp.pbdat & 7)].load() >> 6); };
    const uint16_t defaults[8] = { 0x7fc0, 0x0000, 0xffc0, 0xccc0, 0xffc0, 0xffc0, 0x7fc0, 0x5540 };
    for (int i = 0; i < 8; ++i) analog[(size_t) i] = defaults[i];
    ring.assign (1 << 16, 0.0f);
    fdc.dmaTransfer = [this] (uint8_t* d, int len, bool toMem) { return imp.idmaTransfer (d, len, toMem); };
    fdc.dmaReady = [this] { return imp.idmaArmed(); };
    duart.onTransmit = [this] (int ch, uint8_t b) {
        if (ch == 1) kpc.fromBoard (b);
        else if (onMidiOut) onMidiOut (b);
    };
}

Asr10Machine::~Asr10Machine()
{
    std::lock_guard<std::recursive_mutex> g (cpuLock);
    if (active == this) active = nullptr;
}

bool Asr10Machine::loadRoms (const std::vector<uint8_t>& hi, const std::vector<uint8_t>& lo, std::string& error)
{
    if (hi.size() != lo.size() || hi.empty() || hi.size() > 0x80000)
    {
        error = "Las EPROM alta y baja deben medir lo mismo (128 KB cada una en la ROM 1.5b).";
        return false;
    }
    rom.assign (hi.size() * 2, 0);
    for (size_t i = 0; i < hi.size(); ++i)
    {
        rom[i * 2] = hi[i];       // bits 15-8
        rom[i * 2 + 1] = lo[i];   // bits 7-0
    }
    romValid = true;
    return true;
}

void Asr10Machine::setRamSize (int mb)
{
    // 2 MB de serie; ampliable a 4, 8 o 16 MB (SIMM). La DRAM se ve repetida cada "mb".
    mb = mb >= 16 ? 16 : mb >= 8 ? 8 : mb >= 4 ? 4 : 2;
    dram.assign ((size_t) mb << 20, 0);
    ramMask = ((uint32_t) mb << 20) - 1;
}

void Asr10Machine::reset()
{
    std::lock_guard<std::recursive_mutex> g (cpuLock);
    imp.reset();
    duart.reset();
    kpc.reset();
    fdc.reset();
    otto.reset();
    esp.reset();
    ottoAcc = 0.0;
    std::fill (dram.begin(), dram.end(), 0);
    unknown.clear();
    cycles = 0;
    active = this;
    m68k_init();
    m68k_set_cpu_type (M68K_CPU_TYPE_68000);
    m68k_pulse_reset();
    cpuContext.resize (m68k_context_size());
    m68k_get_context (cpuContext.data());
}

uint32_t Asr10Machine::pc() const
{
    std::lock_guard<std::recursive_mutex> g (cpuLock);
    if (active == this) return m68k_get_reg (nullptr, M68K_REG_PC);
    return m68k_get_reg ((void*) cpuContext.data(), M68K_REG_PC);
}

void Asr10Machine::run (int n)
{
    if (! romValid) return;
    std::lock_guard<std::recursive_mutex> g (cpuLock);
    if (active != this)
    {
        if (active != nullptr) m68k_get_context (active->cpuContext.data());
        active = this;
        m68k_set_context (cpuContext.data());
    }
    const int slice = 64;
    int done = 0;
    while (done < n)
    {
        const int lvl = imp.pendingLevel();
        m68k_set_irq ((unsigned) lvl);
        const int c = m68k_execute (slice);
        imp.tick (c);
        duart.tick (c);
        while (kpc.hasOutput()) duart.receive (1, kpc.popOutput());
        fdc.tick (c);
        runOtto (c);
        // IP0 = pulso de indice de la disquetera (300 rpm: cada 200 ms, ~3 ms de ancho) con motor y disco;
        // IP2 = sensor de disco de alta densidad
        const bool spinning = fdc.motorOn && fdc.disk.inserted();
        const uint64_t rev = Mc68302::clockHz / 5;
        const bool index = spinning && (cycles % rev) < (uint64_t) (Mc68302::clockHz / 333);
        duart.setInputs ((uint8_t) ((index ? 0x01 : 0x00) | (fdc.disk.highDensity() && fdc.disk.inserted() ? 0x04 : 0x00)));
        imp.setExternalIrq (6, duart.irq());   // DUART en IRQ6 (vector propio, IVR)
        if (fdcIrqLevel > 0) imp.setExternalIrq (fdcIrqLevel, fdc.irq());
        done += c;
        cycles += (uint64_t) c;
    }
    m68k_get_context (cpuContext.data());
}

int Asr10Machine::intAck (int level)
{
    // IRQ6 = DUART: con IV6 = 0 el 68302 pone su vector (base | 0x16); con IV6 = 1, el IVR de la DUART
    if (level == 6 && duart.irq() && (imp.pendingLevel() == 6) && (imp.getGimr() & 0x2000) != 0)
    {
        if (onInterrupt) onInterrupt (level, duart.vector());
        return duart.vector();
    }
    const int v = imp.acknowledge (level);
    if (onInterrupt) onInterrupt (level, v);
    m68k_set_irq ((unsigned) imp.pendingLevel());
    return v;
}

void Asr10Machine::noteUnknown (uint32_t a, bool write, uint8_t v)
{
    if (! traceUnknown) return;
    auto& u = unknown[a];
    if (u.reads + u.writes == 0) u.firstPc = m68k_get_reg (nullptr, M68K_REG_PPC);
    if (write) { ++u.writes; u.lastWrite = v; } else ++u.reads;
}

// ---------------------------------------------------------------- mapa de memoria
uint8_t Asr10Machine::read8 (uint32_t a)
{
    if (imp.isSysReg (a)) return imp.readSys8 (a);
    if (imp.inRange (a)) return imp.read8 (a);
    const int c = imp.chipSelectFor (a);
    if (c == 0 && ! rom.empty())
        return rom[(a - imp.csBase (0)) % rom.size()];
    if (c < 0 || c == 1) return dram[a & ramMask];   // DRAM (y CS1: RAM estatica de la placa en 0xFF6000)
    { uint8_t dv = 0; if (deviceRead (a, dv)) return dv; }
    if (extRead)
    {
        int handled = 1;
        const uint8_t v = extRead (a, handled);
        if (handled) return v;
    }
    noteUnknown (a, false, 0);
    return 0x00;
}

void Asr10Machine::write8 (uint32_t a, uint8_t v)
{
    if (imp.isSysReg (a)) { imp.writeSys8 (a, v); return; }
    if (imp.inRange (a)) { imp.write8 (a, v); return; }
    const int c = imp.chipSelectFor (a);
    if (c == 0) return;   // EPROM
    if (c < 0 || c == 1) { if ((a & ramMask) == watchAddr && onWatch) onWatch (a, v); dram[a & ramMask] = v; return; }
    if (deviceWrite (a, v)) return;
    if (extWrite && extWrite (a, v)) return;
    noteUnknown (a, true, v);
}

void Asr10Machine::runOtto (int c)
{
    ottoAcc += (double) c * otto.sampleRate() / Mc68302::clockHz;
    int n = (int) ottoAcc;
    if (n <= 0) return;
    ottoAcc -= n;
    const int ch = otto.channels() * 2;
    ottoTmp.resize ((size_t) (n * ch));
    otto.generate_samples (ottoTmp.data(), n);
    // como la "bomba" de la familia: canal 0 del OTTO = salida auxiliar directa; canales 1-3 entran al ESP
    // (FX1, FX2, seco) y el ESP devuelve la mezcla con efectos por ser6/ser7
    const uint32_t mask = (uint32_t) ring.size() - 1;
    uint32_t w = ringW.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        const int32_t* f = ottoTmp.data() + (size_t) (i * ch);
        float l, r;
        if (espEnabled)
        {
            for (int k = 0; k < 6 && k + 2 < ch; ++k) esp.ser_w (k, (int16_t) std::clamp (f[k + 2] >> 4, -32768, 32767));
            // PA4 del 68302 es la linea /HALT del ESP: el OS la baja (y escribe "halt enable") mientras descarga y
            // verifica el microcodigo; si el ESP siguiera corriendo cambiaria sus GPR y la verificacion fallaria
            const bool espHalt = (imp.paddr & 0x10) != 0 && (imp.padat & 0x10) == 0;
            if (! espHalt) esp.run_once();
            l = (float) esp.ser_r (6) + (float) (f[0] >> 4);
            r = (float) esp.ser_r (7) + (float) (f[1] >> 4);
        }
        else
        {
            l = r = 0;
            for (int k = 0; k < otto.channels(); ++k) { l += (float) (f[k * 2] >> 4); r += (float) (f[k * 2 + 1] >> 4); }
        }
        ring[w & mask] = l * (1.0f / 32768.0f);
        ring[(w + 1) & mask] = r * (1.0f / 32768.0f);
        w += 2;
    }
    if (w - ringR.load() > mask) ringR = w - mask + 1;   // nadie lee: se descarta lo viejo
    ringW.store (w, std::memory_order_release);
}

int Asr10Machine::readAudio (float* left, float* right, int maxFrames)
{
    const uint32_t mask = (uint32_t) ring.size() - 1;
    uint32_t r = ringR.load (std::memory_order_relaxed) & ~1u;
    const uint32_t w = ringW.load (std::memory_order_acquire);
    int n = 0;
    while (n < maxFrames && w - r >= 2)
    {
        left[n] = ring[r & mask];
        right[n] = ring[(r + 1) & mask];
        r += 2; ++n;
    }
    ringR.store (r, std::memory_order_release);
    return n;
}

bool Asr10Machine::deviceRead (uint32_t a, uint8_t& v)
{
    if (a >= 0xFC3000 && a < 0xFC3200)
    {
        const uint32_t off = (a - 0xFC3001) >> 1;
        if (off == 0x16)
        {
            // el ESP real recorre su programa sin parar (~3.3 M instrucciones/s); aqui se ejecuta entero en cada
            // muestra, asi que el contador de programa visible se deduce del instante dentro de la muestra
            const uint64_t now = cycles + (uint64_t) m68k_cycles_run();
            const double perSample = (double) Mc68302::clockHz / otto.sampleRate();
            v = (uint8_t) ((uint32_t) (std::fmod ((double) now, perSample) / perSample * 160.0) % 160);
        }
        else v = (a & 1) ? esp.host_r (off) : 0xFF;
        if (onDeviceAccess) onDeviceAccess (a, false, v);
        return true;
    }
    if (a >= 0xFC2000 && a < 0xFC2080)
    {
        v = (a & 1) ? otto.read ((a - 0xFC2001) >> 1) : 0xFF;
        return true;
    }
    if (a >= 0xFC4000 && a < 0xFC4010)
    {
        v = (a & 2) ? fdc.readFifo() : fdc.readMsr();
        if (onDeviceAccess) onDeviceAccess (a, false, v);
        return true;
    }
    if (a >= 0xFC4800 && a < 0xFC4820)
    {
        if ((a & 1) == 0) { v = 0xFF; return true; }
        v = duart.read ((int) ((a - 0xFC4801) >> 1));
        return true;
    }
    return false;
}

bool Asr10Machine::deviceWrite (uint32_t a, uint8_t v)
{
    if (a >= 0xFC3000 && a < 0xFC3200)
    {
        if (onDeviceAccess) onDeviceAccess (a, true, v);
        if (a & 1) esp.host_w ((a - 0xFC3001) >> 1, v);
        return true;
    }
    if (a >= 0xFC2000 && a < 0xFC2080)
    {
        if (onDeviceAccess) onDeviceAccess (a, true, v);
        if (a & 1) otto.write ((a - 0xFC2001) >> 1, v);
        return true;
    }
    if (a >= 0xFC4000 && a < 0xFC4010)
    {
        if (onDeviceAccess) onDeviceAccess (a, true, v);
        if (a & 2) fdc.writeFifo (v); else fdc.writeAux (v);
        return true;
    }
    if (a >= 0xFC4800 && a < 0xFC4820)
    {
        if (onDeviceAccess) onDeviceAccess (a, true, v);
        if (a & 1) duart.write ((int) ((a - 0xFC4801) >> 1), v);
        return true;
    }
    return false;
}

uint16_t Asr10Machine::read16 (uint32_t a)
{
    if (imp.inRange (a) && ! imp.isSysReg (a)) return imp.read16 (a);
    return (uint16_t) (read8 (a) << 8 | read8 (a + 1));
}

void Asr10Machine::write16 (uint32_t a, uint16_t v)
{
    if (imp.inRange (a) && ! imp.isSysReg (a)) { imp.write16 (a, v); return; }
    write8 (a, (uint8_t) (v >> 8));
    write8 (a + 1, (uint8_t) v);
}
}
