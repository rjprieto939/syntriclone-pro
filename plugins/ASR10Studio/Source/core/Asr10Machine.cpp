#include "core/Asr10Machine.h"
#include <algorithm>
#include <cmath>
extern "C" {
#include "m68k.h"
}

namespace asr10
{
    static int roundToIntF (float v) { return (int) std::lround (v); }
    static int jlimitInt (int v) { return std::clamp (v, -32768, 32767); }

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
    otto.clock24 = 16934400;      // medido: con un efecto de 44,1 el sistema 3.53 pone las voces a 29761,9/44100 de su paso
    setRamSize (16);   // maquina ampliada a 16 MB (el maximo del original)
    imp.busRead8 = [this] (uint32_t a) { return read8 (a & 0xFFFFFF); };
    imp.busWrite8 = [this] (uint32_t a, uint8_t v) { write8 (a & 0xFFFFFF, v); };
    // PB3 = LRCLK (reloj de palabra del conversor, 44.1 kHz) que llega de la placa analogica
    imp.readPortB = [this] {
        const uint64_t half = (cycles + (uint64_t) m68k_cycles_run()) * (uint64_t) (adcRate() * 2.0) / Mc68302::clockHz;
        uint16_t v = (uint16_t) (0xFFF7 | ((half & 1) ? 0x0008 : 0));
        if (ottoIrq) v &= (uint16_t) ~(1u << 9);        // IRQB del OTTO en PB9 (el OS tambien lee el nivel)
        if (audioButton[0]) v &= (uint16_t) ~(1u << 5); // Audio Track A
        if (audioButton[1]) v &= (uint16_t) ~(1u << 6); // Audio Track B
        if (patchButton[0]) v &= (uint16_t) ~(1u << 10);
        if (patchButton[1]) v &= (uint16_t) ~(1u << 11);
        return v;
    };
    // OTTO: memoria de muestras = la DRAM (banco = bits 22-23), IRQ en PB9, A/D por el multiplexor de PB0-2
    otto.readMemory = [this] (int voice, int, uint32_t w) {
        // Las direcciones de muestra del OTTO pasan por un mapa de paginas por voz que el OS escribe en CS1
        // (solo escritura, $FF7F00 + 8 * ranura): cuatro palabras, una por cada cuarto del espacio del OTTO
        // (bits 20-19 de la direccion de palabra), con el bloque de 1 MB de la DRAM que le toca. La ranura va
        // una voz por detras del numero de voz. Los bits BS del control no intervienen. Comprobado con el
        // Source Monitor del OS 3.53: la voz 1 lee en la pagina 0 de la ranura 0 (bloque 0xF) justo el bufer
        // donde el DMA del SCC1 deja la entrada ($F76600).
        const int slot = (voice + 31) & 31;
        const uint32_t base = cs1Base();
        const uint32_t o = base + 0x1F00 + (uint32_t) slot * 8 + ((w >> 19) & 3) * 2;
        const uint32_t chunk = dram[(o + 1) & ramMask] & 0xFu;
        const uint32_t a = ((chunk << 20) | ((w << 1) & 0xFFFFFu)) & ramMask;
        return (uint16_t) (dram[a] << 8 | dram[(a + 1) & ramMask]);
    };
    otto.irqCb = [this] (int on) {
        if (on && ! ottoIrq) { imp.raise (Mc68302::PB9); ++ottoIrqCount; }   // flanco de bajada en PB9
        ottoIrq = on != 0;
    };
    otto.readPort = [this] { return (uint16_t) (analog[(size_t) (imp.pbdat & 7)].load() >> 6); };
    // reposo de las entradas analogicas (10 bits): pitch en el centro, rueda de modulacion abajo, volumen
    // casi arriba (escala 0-1000 frente a la referencia 800), pedal sin pisar, Data Entry en medio, referencia 800
    const uint16_t defaults[8] = { 512, 0, 0, 980, 1023, 512, 0, 800 };
    for (int i = 0; i < 8; ++i) analog[(size_t) i] = (uint16_t) (defaults[i] << 6);
    ring.assign (1 << 18, 0.0f);
    fdc.dmaTransfer = [this] (uint8_t* d, int len, bool toMem) { return imp.idmaTransfer (d, len, toMem); };
    fdc.dmaReady = [this] { return imp.idmaArmed(); };
    imp.syncSource = [this] (int scc, int pos) { return inputByte (scc, pos); };
    imp.syncBytesPerSecond = adcRate() * 2.0;   // 16 bits por muestra y por SCC
    otto.onRateChanged = [this] (int rate) {
        adc = (double) rate;
        imp.syncBytesPerSecond = adc.load() * 2.0;
    };
    duart.onTransmit = [this] (int ch, uint8_t b) {
        if (ch == 1) kpc.fromBoard (b);
        else if (ch == 0 && onMidiOut) onMidiOut (b, cycles);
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
    scsi.reset();
    otto.reset();
    esp.reset();
    ottoAcc = 0.0;
    std::fill (dram.begin(), dram.end(), 0);
    unknown.clear();
    cycles = 0;
    // el reloj de la placa vuelve a cero: el turno del proximo byte de MIDI tambien. Si no, tras POWER o
    // Reiniciar (o al abrir un proyecto) el MIDI IN quedaba parado hasta que la placa alcanzara la hora vieja.
    nextMidiByte = 0;
    { std::lock_guard<std::mutex> ml (midiLock); midiQueue.clear(); }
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
        if (nextMidiByte > cycles + Mc68302::clockHz / 100) nextMidiByte = cycles;   // (nunca mas de un byte por delante)
        if (cycles >= nextMidiByte)   // un byte de MIDI cada 320 us (10 bits a 31250 baudios)
        {
            std::lock_guard<std::mutex> ml (midiLock);
            if (! midiQueue.empty()) { duart.receive (0, midiQueue.front()); midiQueue.pop_front(); nextMidiByte = cycles + Mc68302::clockHz * 10 / 31250; }
        }
        fdc.tick (c);
        runOtto (c);
        // IP0 = pulso de indice de la disquetera (300 rpm: cada 200 ms, ~3 ms de ancho) con motor y disco;
        // IP2 = sensor de disco de alta densidad
        const bool spinning = fdc.motorOn && fdc.disk.inserted();
        const uint64_t rev = Mc68302::clockHz / 5;
        const bool index = spinning && (cycles % rev) < (uint64_t) (Mc68302::clockHz / 333);
        // IP1 = linea DISK CHANGE de la disquetera: cambia de nivel al sacar o meter un disco; el OS mira el
        // bit de cambio del IPCR despues de cada SENSE DRIVE STATUS para releer el directorio del disco nuevo
        if (fdc.disk.changeSerial != lastDiskSerial) { lastDiskSerial = fdc.disk.changeSerial; diskChangeLevel = ! diskChangeLevel; }
        duart.setInputs ((uint8_t) ((index ? 0x01 : 0x00) | (diskChangeLevel ? 0x02 : 0x00) | (fdc.disk.highDensity() && fdc.disk.inserted() ? 0x04 : 0x00)));
        imp.setExternalIrq (6, duart.irq());   // DUART en IRQ6 (vector propio, IVR)
        // la INTRQ del WD33C93 comparte la linea de la disquetera (la rutina del OS mira cual de los dos fue)
        const bool scsiOn = scsiFitted();
        if (scsiOn) scsi.pumpDma ([this] (uint8_t* d, int len, bool toMem) { return imp.idmaTransfer (d, len, toMem); }, [this] { return imp.idmaArmed(); });
        if (fdcIrqLevel > 0) imp.setExternalIrq (fdcIrqLevel, fdc.irq() || (scsiOn && scsi.irq()));
        done += c;
        cycles += (uint64_t) c;
    }
    m68k_get_context (cpuContext.data());
}

void Asr10Machine::patchSelect (int i, bool down)
{
    if (i < 0 || i > 1 || patchButton[(size_t) i] == down) return;
    std::lock_guard<std::recursive_mutex> g (cpuLock);
    patchButton[(size_t) i] = down;
    if (down) imp.raise (i == 0 ? Mc68302::PB10 : Mc68302::PB11);   // flanco de bajada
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
    // PA4 del 68302 es la linea /HALT del ESP: el OS la baja (y escribe "halt enable") mientras descarga y
    // verifica el microcodigo; si el ESP siguiera corriendo cambiaria sus GPR y la verificacion fallaria
    const bool espHalt = (imp.paddr & 0x10) != 0 && (imp.padat & 0x10) == 0;
    ottoAcc += (double) c * otto.sampleRate() / Mc68302::clockHz;
    int n = (int) ottoAcc;
    ottoAcc -= n;
    if (n <= 0)
    {
        // dentro de la muestra: el ESP avanza su programa al ritmo real (160 instrucciones por trama), asi el
        // contador de programa que lee el sistema al cambiar de efecto es el verdadero
        if (espEnabled && ! espHalt)
        {
            // el programa ocupa la muestra entera: se reparte segun su largo (el de la trama anterior)
            const int target = (int) (ottoAcc * (double) espLen);
            if (target > espPos) espPos += esp.stepFrame (target - espPos);
        }
        return;
    }
    const int ch = otto.channels() * 2;
    ottoTmp.resize ((size_t) (n * ch));
    otto.generate_samples (ottoTmp.data(), n);
    // Cableado del ASR-10 (deducido del microcodigo que el OS carga en el ESP: lee ser0, ser2 y ser3 y escribe
    // su mezcla en ser1): canales 0-2 del OTTO entran al ESP; los canales 3-5 salen directos (sin efectos):
    // son los buses AUX 1-3 del expansor de salidas, sumados a la salida principal si no se separan
    const uint32_t mask = (uint32_t) ring.size() - 1;
    uint32_t w = ringW.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        const int32_t* f = ottoTmp.data() + (size_t) (i * ch);
        float l, r;
        if (espEnabled)
        {
            auto in = [&] (int otto, int ser) {   // ser_w: 2*ser = izquierda, 2*ser+1 = derecha
                esp.ser_w (ser * 2, (int16_t) std::clamp (f[otto * 2] >> 4, -32768, 32767));
                esp.ser_w (ser * 2 + 1, (int16_t) std::clamp (f[otto * 2 + 1] >> 4, -32768, 32767));
            };
            // fin de la trama anterior: sale su resultado y entran las muestras nuevas
            if (! espHalt)
            {
                int left = 0; while (left < 200) { const int k = esp.stepFrame (8); if (k == 0) break; left += k; }
                esp.finishFrame();
                if (espPos > 0) espLen = std::clamp (espPos + left, 8, 160);
            }
            l = (float) esp.ser_r (2);
            r = (float) esp.ser_r (3);
            in (0, 0); in (1, 2); in (2, 3);
            if (! espHalt) { esp.startFrame(); espPos = 1; }
            else espPos = 0;
        }
        else
        {
            l = r = 0;
            for (int k = 0; k < 3; ++k) { l += (float) (f[k * 2] >> 4); r += (float) (f[k * 2 + 1] >> 4); }
        }
        float aux[6] = {};
        for (int a = 0; a < 3 && a + 3 < otto.channels(); ++a)
        {
            const float al = (float) (f[(a + 3) * 2] >> 4), ar = (float) (f[(a + 3) * 2 + 1] >> 4);
            if (auxSeparate[a].load (std::memory_order_relaxed)) { aux[a * 2] = al; aux[a * 2 + 1] = ar; }
            else { l += al; r += ar; }
        }
        constexpr float k = 1.0f / 32768.0f;
        ring[w & mask] = l * k;
        ring[(w + 1) & mask] = r * k;
        for (int a = 0; a < 6; ++a) ring[(w + 2 + (uint32_t) a) & mask] = aux[a] * k;
        w += frameStride;
    }
    if (w - ringR.load() > mask) ringR = w - mask - 1 + frameStride;   // nadie lee: se descarta lo viejo
    ringW.store (w, std::memory_order_release);
}

void Asr10Machine::midiIn (const uint8_t* data, int len)
{
    std::lock_guard<std::mutex> ml (midiLock);
    for (int i = 0; i < len; ++i) midiQueue.push_back (data[i]);
    while (midiQueue.size() > 1024) midiQueue.pop_front();   // ~0,3 s a 31250 baudios: nunca un atasco de segundos
}

void Asr10Machine::pushInput (const float* left, const float* right, int numFrames)
{
    const uint32_t frames = (uint32_t) inRing.size() / 2, mask = frames - 1;
    uint32_t w = inW.load (std::memory_order_relaxed);
    float pk = inPeak.load() * 0.97f;
    for (int i = 0; i < numFrames; ++i)
    {
        inRing[(size_t) ((w & mask) * 2)] = (int16_t) jlimitInt (roundToIntF (left[i] * 32767.0f));
        inRing[(size_t) ((w & mask) * 2 + 1)] = (int16_t) jlimitInt (roundToIntF (right[i] * 32767.0f));
        pk = std::max (pk, std::max (std::abs (left[i]), std::abs (right[i])));
        ++w;
    }
    inPeak = pk;
    inW.store (w, std::memory_order_release);
}

uint8_t Asr10Machine::inputByte (int scc, int bytePos)
{
    // SCC1 = canal izquierdo, SCC2 = derecho; cada muestra llega en 16 bits, el byte alto primero. En la placa
    // real LRCLK alinea cada palabra y el SDMA escribe palabras: bytePos par = byte alto
    if (scc > 1) return 0;
    inPhase[scc] = bytePos & 1;
    if (inPhase[scc] == 0)
    {
        const uint32_t frames = (uint32_t) inRing.size() / 2, w = inW.load (std::memory_order_acquire);
        if (w - inR[scc] > frames) inR[scc] = w - frames / 2;
        ++inputReads;
        if (inR[scc] != w) { inCur[scc] = inRing[(size_t) (((inR[scc]) & (frames - 1)) * 2 + (uint32_t) scc)]; ++inR[scc]; }
        else inCur[scc] = 0;   // sin entrada: silencio
    }
    const uint8_t b = inPhase[scc] == 0 ? (uint8_t) ((uint16_t) inCur[scc] >> 8) : (uint8_t) (inCur[scc] & 0xFF);
    inPhase[scc] ^= 1;
    return b;
}

std::vector<uint8_t> Asr10Machine::saveState()
{
    std::lock_guard<std::recursive_mutex> g (cpuLock);
    if (active == this) m68k_get_context (cpuContext.data());
    std::vector<uint8_t> out;
    StateIO s (out, true);
    stateAll (s);
    return out;
}

bool Asr10Machine::loadState (const std::vector<uint8_t>& data)
{
    std::lock_guard<std::recursive_mutex> g (cpuLock);
    std::vector<uint8_t> copy = data;
    if (active == this) m68k_get_context (cpuContext.data());
    const std::vector<uint8_t> ownContext = cpuContext;   // valido en este proceso
    StateIO s (copy, false);
    stateAll (s);
    if (! s.ok || cpuContext.size() != ownContext.size()) { cpuContext = ownContext; return false; }
    // el contexto de Musashi termina con 13 punteros (tablas de ciclos y funciones de aviso): son direcciones de este
    // proceso, no del que guardo el proyecto, asi que se conservan los propios
    const size_t ptrBytes = 13 * sizeof (void*);
    std::copy (ownContext.end() - (std::ptrdiff_t) ptrBytes, ownContext.end(), cpuContext.end() - (std::ptrdiff_t) ptrBytes);
    if (active == this) m68k_set_context (cpuContext.data());
    else { if (active != nullptr) m68k_get_context (active->cpuContext.data()); active = this; m68k_set_context (cpuContext.data()); }
    ringR = ringW.load();
    duart.enablePanelReceiver();   // estados de versiones anteriores podian guardarlo apagado
    // la linea DISK CHANGE sigue como estaba (no es un cambio de disco)
    lastDiskSerial = fdc.disk.changeSerial;
    diskChangeLevel = (duart.inputs() & 0x02) != 0;
    return true;
}

void Asr10Machine::stateAll (StateIO& s)
{
    s.tag (0x58533130);   // "XS10"
    uint32_t version = 1; s.io (version);
    if (! s.saving && version != 1) { s.ok = false; return; }
    s.all (cycles, ottoAcc, espPos, espLen, ottoIrq, ramMask, inR, inPhase, inCur, nextMidiByte);
    for (auto& a : analog) { uint16_t v = a.load(); s.io (v); if (! s.saving) a = v; }
    { double d = adc.load(); s.io (d); if (! s.saving) adc = d; }
    s.vec (dram);
    s.vec (cpuContext);
    imp.serialize (s);
    duart.serialize (s);
    kpc.serialize (s);
    fdc.serialize (s);
    otto.serialize (s);
    esp.serialize (s);
    s.tag (0x46494E21);
    // seccion opcional al final (los proyectos de antes no la tienen): estado del controlador SCSI
    if (s.saving || s.pos < s.buf.size()) scsi.serialize (s);
    else scsi.setOwnIdDefault();
}

int Asr10Machine::readAudio (float* left, float* right, int maxFrames)
{
    float fr[frameStride];
    int n = 0;
    while (n < maxFrames && readFrame (fr)) { left[n] = fr[0]; right[n] = fr[1]; ++n; }
    return n;
}

bool Asr10Machine::readFrame (float* out8)
{
    const uint32_t mask = (uint32_t) ring.size() - 1;
    uint32_t r = ringR.load (std::memory_order_relaxed);
    r -= r % (uint32_t) frameStride;
    const uint32_t w = ringW.load (std::memory_order_acquire);
    if (w - r < (uint32_t) frameStride) return false;
    for (int i = 0; i < frameStride; ++i) out8[i] = ring[(r + (uint32_t) i) & mask];
    ringR.store (r + (uint32_t) frameStride, std::memory_order_release);
    return true;
}

bool Asr10Machine::deviceRead (uint32_t a, uint8_t& v)
{
    if (a >= 0xFC5000 && a < 0xFC5800)   // SCSI: $FC5001 direccion/estado auxiliar, $FC5003 dato; $FC5401 latch de ID
    {
        v = 0xFF;
        if ((a & 1) && ! (a & 0x400) && scsiFitted()) v = scsi.read ((int) ((a >> 1) & 1));
        if (onDeviceAccess) onDeviceAccess (a, false, v);
        return true;
    }
    if (a >= 0xFC3000 && a < 0xFC3200)
    {
        const uint32_t off = (a - 0xFC3001) >> 1;
        v = (a & 1) ? esp.host_r (off) : 0xFF;   // 0x16 = contador de programa real (el ESP avanza con el tiempo)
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
    if (a >= 0xFC5000 && a < 0xFC5800)
    {
        if (onDeviceAccess) onDeviceAccess (a, true, v);
        if ((a & 1) && ! (a & 0x400) && scsiFitted()) scsi.write ((int) ((a >> 1) & 1), v);
        return true;
    }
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
