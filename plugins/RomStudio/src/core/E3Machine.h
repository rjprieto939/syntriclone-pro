#pragma once
// Emulator III: placa segun su manual de servicio (mapa, pag. 70-73) y el esqueleto de MAME (emu3, BSD-3, AJR)
#include "Ns32016.h"
#include "E3Audio.h"
#include <array>
#include <deque>
#include <functional>
#include <string>
#include <vector>
namespace e3
{
using ns32::u8; using ns32::u16; using ns32::u32;
struct Lcd { std::array<u8, 128> dd {}; std::array<u8, 64> cg {}; u8 ac = 0; bool cgMode = false, on = false, inc = true, cursor = false, blink = false; uint32_t serial = 0; void command (u8); void data (u8); u8 read() { const u8 v = cgMode ? cg[ac & 63] : dd[ac & 127]; next(); return v; } void next() { ac = (u8) ((ac + (inc ? 1 : -1)) & 127); } std::string row (int) const; };
struct Pit { struct C { u16 reload = 0, count = 0, latch = 0; u8 mode = 0, rw = 3; bool wlo = true, rlo = true, latched = false, run = false; double left = 0; bool out = false; } c[3]; void write (int, u8); u8 read (int); int step (int n, double ticks); };
// disquetera de 800 KB (80 x 2 x 10 x 512) detras de un WD1772
struct Fdc { std::vector<u8> disk; u8 status = 0, track = 0, sector = 1, data = 0, head = 0; int side = 0, pos = 0, len = 0, wait = 0; bool irq = false, motor = false, writing = false, dirty = false, readAddr = false; u8 buf[512] {}; u8 pending = 0, turn = 0; int dir = 1; bool secBase = false, onIndex = false, typeOne = true; int index = 0; u8 last = 0; bool multi = false; std::function<void (const char*, u32)> log; void write (int r, u8); u8 read (int r); void step (int cycles); void finish (u8); };
struct ScsiDisk { std::function<bool (uint64_t, u8*, size_t)> read; std::function<bool (uint64_t, const u8*, size_t)> write; uint64_t blocks = 0; bool cd = false; };
struct Scsi { std::array<ScsiDisk, 8> dev; u8 odr = 0, icr = 0, mode = 0, tcr = 0, selEn = 0; bool irq = false, dmaRun = false; int target = -1, phase = -1; bool bsy = false, req = false; std::vector<u8> cmd, buf; size_t at = 0; u8 stat = 0; uint32_t writeLba = 0; u8 sense = 0; int reqWait = 0, own = 7, count = 0; bool acked = false; void write (int, u8); u8 read (int); u8 dmaRead(); void dmaWrite (u8); void step (int); void ack(); void take (u8); void run(); void toPhase (int); void choose(); std::function<void (const std::string&)> log; };
// Z85C30: solo lo que usa el sistema (canal A: MIDI)
struct Scc { struct C { u8 wr[16] {}; int reg = 0; std::deque<u8> rx; bool txIp = false, txBusy = false; int txLeft = 0; } c[2]; bool irq = false; void control (int ch, u8); u8 status (int ch); void data (int ch, u8); u8 take (int ch); void step (int); void update(); u8 pending() const; std::vector<u8> out; };
class Machine
{
public:
    Machine(); // arrancada del disquete, el sistema cree que su disco propio es el 0 y SAVE BANK falla: se le dice cual es (variable del sistema 2.42)
    void systemDrive (int id) { if (ram[0x13d17] == 0) ram[0x13d17] = (u8) id; } bool loadBoot (const std::vector<u8>& rom32k); void reset(); void run (int cycles); ns32::Ns32016 cpu; Lcd lcd; Pit pit; Fdc fdc; Scc scc; Scsi scsi; std::vector<u8> ram, sound; u16 leds = 0; u8 misc = 0; std::function<void (const std::string&)> log; int logMax = 400; std::function<void (u8)> serial; uint64_t cycles = 0;
    std::array<u32, 64> rf {}; std::array<u16, 16> pitch {}; std::array<u8, 16> pitchHi {}; u16 pitchHalf = 0; Audio audio; void next (float* out); static constexpr int kOut = Audio::kOut; void type (int code, int waitAfterMs = 60); void button (int code, bool down); void note (int key, int vel); bool typing() const { return ! typed.empty() || typeWait > 0; } void stopTyping() { typed.clear(); typeWait = 0; } bool calm() const; void save (std::vector<u8>&) const; bool load (const std::vector<u8>&); std::vector<float> inL, inR; double inRate = 48000; /* lo que entra por SAMPLE IN */ std::array<u16, 80> cv {}; std::array<u16, 16> adc {}; u8 mux = 0; std::deque<u8> scan; bool scanIrq = false; int scanGap = 0; u8 extra = 0; void scanPush (u8 v) { scan.push_back (v); }
private:
    u8 read (u32); void write (u32, u8); void irqs(); u8 latch() const; bool tg = false, st = false; std::vector<u8> rom; void say (const char*, u32, u32); u32 scanBits = 0; int scanCount = 0; double acc = 0; int at = 8; std::array<float, 8 * Audio::kOut> chunk {}; struct Typed { int code; bool down; int wait; }; std::deque<Typed> typed; int typeWait = 0, reads = 0; uint64_t lastRead = 0, inAt = 0; int16_t held[2] {}; template <typename F> void each (F&);
};
}
