// E-mu Planet Phatt: su sistema original (1.01) sobre un 68000, el chip G de 32 voces (el de la Proteus) y el chip H de filtros "Z-plane".
// Chip G: modelo de MAME (proteus_snd, BSD-3, Grant McNaught). Chip H: ecuaciones y tabla de coeficientes de emu-hchip-patent (ds10fan, MIT), medidas en un chip real,
// sobre la patente US 5,170,369 de D. Rossum. Como los usa la Planet Phatt (registros, volumen, panorama, salidas) se ha deducido de su propio sistema.
#pragma once
#include "Lcd44780.h"
#include "M68000.h"
#include <array>
#include <atomic>
#include <deque>
#include <string>
#include <vector>

namespace rom90
{
class PhattMachine
{
public:
    enum Key { Master = 0, Edit, Enter, Left, Right, Keys };
    static constexpr double kRate = 39294.6;      // con ella MASTER TUNE +00 da La 440: el sistema resta 35/4096 de octava a proposito
    static constexpr int kPresets = 640;
    PhattMachine();
    bool loadSystem (const std::vector<uint8_t>& msb, const std::vector<uint8_t>& lsb);      // dos ROM de 256 KB, alta y baja
    bool loadWaves (const std::vector<uint8_t>& image);          // 8 MB: 4 M palabras de 16 bits, la alta primero
    bool ready() const { return os.size() == 0x80000; } bool hasWaves() const { return ! waves.empty(); } void reset();
    void tick (float* six);                                      // MAIN L R, SUB 1 L R, SUB 2 L R
    void boot();                                                 // arranca a toda velocidad, sin oirse
    void factoryMemory();                                        // su propio diagnostico 13 (Initialize)
    void key (int k, bool down) { if (down) held |= 1 << k; else held &= ~(1 << k); } void turn (int steps) { dial += steps; }
    void goTo (int preset);                                      // 0-255 las del usuario, 256-639 las de la ROM
    int preset() const; std::string presetName (int n) const; std::string line (int y) const;
    void midi (uint8_t b) { rx.push_back (b); } std::vector<uint8_t> sent; bool midiLed() const { return (lamps & 8) != 0 || midiGlow > 0; } bool lamp (int k) const { return (lamps >> k & 1) != 0; }      // MASTER, EDIT y ENTER (BEATS)
    bool playing() const { return ram[0xf493] != 0; }           // BEATS en marcha (variable de su sistema)
    bool beats() const { const auto s = line (0); return s[1] == ':' && (s[0] == 'B' || s[0] == 'S'); }
    std::atomic<float> volume { 0.8f }; std::array<uint8_t, 0x10000> ram {}; Lcd44780 lcd; M68000 cpu; uint8_t lamps = 0;
    struct Voice { uint32_t addr = 0, pitch = 0, env = 0, loopStart = 0, loopEnd = 0; uint16_t frac = 0, level = 0; }; std::array<Voice, 32> voices {}; int sounding() const;
    double engineHz = 1703.6;
private:
    // una voz del chip H, tal como estan sus registros
    struct Filter { std::array<uint16_t, 64> w {}; float cut = 0, cutTo = 0, gain[2] {}, gainTo[2] {}; uint8_t flags = 0; };
    struct Section { float g = 1, a1 = 0, a2 = 0, b1 = 0, b2 = 0, z1 = 0, z2 = 0; };
    struct Tone { Section s[3]; float gain = 1, vol[2] {}, volStep[2] {}; };
    std::array<Filter, 32> filters {}; std::array<Tone, 32> tones {};
    uint8_t r8 (uint32_t); uint16_t r16 (uint32_t); void w8 (uint32_t, uint8_t); void w16 (uint32_t, uint16_t); uint16_t sndRead (uint32_t); void sndWrite (uint32_t, uint16_t); uint16_t filterRead (uint32_t) const; void filterWrite (uint32_t, uint16_t, uint16_t mask);
    void raise (int bit) { waiting |= uint8_t (1 << bit); irqs(); } void irqs(); static int top (int bits) { int i = -1; while (bits) { ++i; bits >>= 1; } return i; }
    static void step (Voice&); int32_t sample (const Voice&) const; void design (int voice); static float level (float code);
    std::vector<uint8_t> os; std::vector<int16_t> waves; std::array<uint16_t, 512> regs {}; uint16_t control = 0; uint8_t mask = 0, waiting = 0, serving = 0, phase = 0; int held = 0, dial = 0, dialWait = 0, rxWait = 0, txWait = 0, adcWait = 0, turnNow = 0, midiGlow = 0, shown = -1;
    std::deque<uint8_t> rx; uint8_t rxByte = 0; double ms = 0, eng = 0, debt = 0; bool silent = false; float dc[6] {}, dcIn[6] {};
};
}
