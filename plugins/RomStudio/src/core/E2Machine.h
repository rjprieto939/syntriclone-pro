#pragma once
// Emulator II: dos Z80 (principal y escaner), segun su manual de servicio y el esqueleto de MAME (emu2, BSD-3, AJR)
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace e2
{
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t;
class Cpu { public: Cpu(); ~Cpu(); void reset(); u16 pc() const; std::vector<u8> save() const; void load (const u8*); static size_t size(); private: friend class Machine; struct Impl; std::unique_ptr<Impl> p; };
// cadena de interrupciones: indice menor = mas prioridad
struct Bits { u32 b = 0; struct Ref { u32& b; u32 m; void operator= (int v) { b = v ? b | m : b & ~m; } operator bool() const { return (b & m) != 0; } }; Ref operator[] (size_t i) { return { b, 1u << i }; } };
struct Chain { Bits pend, serv; std::array<u8, 16> vec {}; bool line() const { return (pend.b & (serv.b != 0 ? (serv.b & (0u - serv.b)) - 1 : ~0u)) != 0; } u8 ack() { if (! line()) return 0xff; const u32 m = pend.b & (0u - pend.b); pend.b &= ~m; serv.b |= m; size_t i = 0; while ((m >> i & 1) == 0) ++i; return vec[i]; } void reti() { serv.b &= serv.b - 1; } };
struct Ctc { struct C { u8 ctl = 3, tc = 0; int count = 256, pre = 0; bool want = false, run = false; } c[4]; u8 vec = 0; Chain* chain = nullptr; int base = 0; void write (int, u8); u8 read (int i) const { return (u8) c[i].count; } int step (int clocks); void trigger (int); void zero (int); std::function<void (int)> zc; };
struct Dma { u8 r[8] {}; u32 a = 0, b = 0, la = 0, lb = 0; int len = 0, left = 0; bool on = false, done = false, ie = false; u8 ctl = 0; std::deque<u8> want; int seq = 0; u8 wr0 = 0, wr1 = 0, wr2 = 0, wr3 = 0, wr4 = 0, wr5 = 0, vec = 0, mask = 0x7f, base = 0; int readAt = 0; std::vector<int> params; void write (u8); u8 read(); bool aToB() const { return wr0 & 4; } };
struct Lcd2 { std::array<u8, 80> dd {}; int ac = 0; bool cg = false; std::array<u8, 64> cgram {}; uint32_t serial = 0; bool on = true, cursor = false, blink = false; void command (u8); void data (u8); };
struct Voice2 { double phase = 0; float now = 0, prev = 0, vca = 0, z[4] {}, lp[2][2] {}; };
class Machine
{
public:
    Machine(); bool loadRom (const std::vector<u8>& main21, const std::vector<u8>& scan31); void insert (std::vector<u8> d) { disk = std::move (d); diskIn = true; } void reset(); void run (int clocks);      // relojes de 4 MHz
    std::vector<u8> ram, disk, sram, scanRam; bool diskIn = false, dirty = false; Lcd2 lcd; std::array<u8, 3> leds { 255, 255, 255 }; std::array<u8, 8> adc {}; std::array<u8, 20> keyRow {}; std::array<u8, 4> swRow {}; void button (int number, bool down); void key (int k, int vel);
    std::function<void (const std::string&)> log; int logMax = 0; uint64_t clocks = 0; std::array<u8, 256> cv {}; u8 cvSel = 0; std::array<u16, 9> tone {}; std::array<u32, 32> rf {}; std::deque<u8> midiIn; std::vector<u8> midiOut; u16 pcMain() const { return cm.pc(); } u16 pcScan() const { return cs.pc(); } u8 seg[4] {}; Chain mc, sc; Ctc mctc, sctc; Dma dma;
    static constexpr int kOut = 10; void render (float* out, int n); std::array<Voice2, 8> voice; float volume = 1, cutShift = 0; std::function<void (int, u8)> onIo; void next (float* out); void type (int code, int waitAfterMs = 60); bool typing() const { return ! typed.empty() || typeWait > 0; } std::string row (int) const; void save (std::vector<u8>&) const; bool load (const std::vector<u8>&); std::vector<float> in; double inRate = 48000; /* SAMPLE IN */ bool calm() const { return diskWait <= 0 && typed.empty(); }
private:
    int at = 8; std::array<float, 80> chunk {}; struct Typed { int code; bool down; int wait; }; std::deque<Typed> typed; float typeWait = 0; uint64_t lastRead = 0, inAt = 0; template <bool Main> void clock(); template <typename F> void each (F&); u8 fetch (int); double acc = 0; Cpu cm, cs; std::vector<u8> romM, romS; bool segReset = true; u8 mRead (u16), sRead (u16), mIn (u16), sIn (u16); void mWrite (u16, u8), sWrite (u16, u8), mOut (u16, u8), sOut (u16, u8); void say (const char*, int, int); void diskOp(); int diskWait = 0; u8 diskCode = 0x80;
    struct Pio { u8 vecA = 0, vecB = 0, modeA = 3, modeB = 3, dirA = 0xff, dirB = 0xff, outA = 0xff, outB = 0xff, maskB = 0xff, ctlA = 0, ctlB = 0; bool wantDirA = false, wantDirB = false, wantMask = false, ieA = false, ieB = false; } pm, ps; void pioCtl (Pio&, bool b, u8 v, Chain&, int ia, int ib);
    u8 toScan = 0, toMain = 0; bool scanFull = false, mainFull = false; bool scanReady = false, mainReady = false; u8 sioReg[2] {}, sioWr[2][8] {}; struct { u8 lo[9] {}; bool half[9] {}; u8 ctl[9] {}; } pit; u8 usMode = 0, usCmd = 0; int usModeN = 0; bool usRx = false; u8 usData = 0; int usWait = 0, usTx = 0; int scanGap = 0, stall = 0; u8 uc[4] {}; int adcCh = 0, adcWait = 0; struct Pend { int k, at; bool on; }; std::vector<Pend> keysDue;
};
}
