#pragma once
// Korg TRITON: SH7043 (SH-2 a 28 MHz) con el sistema original, segun el manual de servicio.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <utility>
#include <vector>
#include "TritonFx.h"

namespace rom90
{
class Sh2Board
{
public:
    static constexpr int kClock = 28000000;
    uint32_t r[16] {}, pc = 0, pr = 0, gbr = 0, vbr = 0, mach = 0, macl = 0, sr = 0xf0; uint64_t cycles = 0;
    std::vector<uint8_t> rom, flash, dram; std::array<uint8_t, 0x1000> chip {};
    Sh2Board(); virtual ~Sh2Board() = default;
    void resetCpu(); void run (int n);          // n ciclos
    uint8_t rd8 (uint32_t a); uint16_t rd16 (uint32_t a); uint32_t rd32 (uint32_t a);
    void wr8 (uint32_t a, uint8_t v); void wr16 (uint32_t a, uint16_t v); void wr32 (uint32_t a, uint32_t v);
    bool sleeping = false; int badOps = 0;
    std::function<void (uint32_t)> trace; std::function<void (const char*, uint32_t, uint32_t, int)> log;
    uint32_t callLo = 1, callHi = 0; virtual void called (uint32_t) {}
protected:
    // bus exterior (cs2 y cs3)
    virtual uint8_t busR (uint32_t) { return 0xff; } virtual void busW (uint32_t, uint8_t) {} virtual uint16_t busR16 (uint32_t a) { return (uint16_t) (busR (a) << 8 | busR (a + 1)); } virtual void busW16 (uint32_t a, uint16_t v) { busW (a, (uint8_t) (v >> 8)); busW (a + 1, (uint8_t) v); }
    virtual uint32_t portAIn() { return 0xffffffff; } virtual uint16_t portEIn() { return 0xffff; } virtual uint16_t portBIn() { return 0xffff; }
    virtual void portAOut (uint32_t) {} virtual void portEOut (uint16_t) {} virtual uint16_t adc (int) { return 0; } virtual void sciOut (int, uint8_t) {}
    void irqPin (int n, bool low) { const uint8_t m = (uint8_t) (0x80 >> n); const bool was = (pins & m) != 0; if (low) pins |= m; else pins &= (uint8_t) ~m; if (low && ! was && (icr & m)) isr |= m; dirty = true; }
    void nmi() { nmiPending = true; dirty = true; }
    void sciIn (int c, uint8_t b) { sci[c].rx.push_back (b); }
    virtual void slice (int) {}
    void flashReset() { fstate = 0; fstatus = 0; }
    bool flashDirty = false;
    bool dmaSingle (int ch, bool toMemory, uint8_t& v);      // DREQ externo, un byte por peticion
    template <typename F> void coreState (F&& f) { f (r, sizeof r); for (uint32_t* p : { &pc, &pr, &gbr, &vbr, &mach, &macl, &sr }) f (p, 4); f (&cycles, 8); f (chip.data(), chip.size()); f (&sleeping, sizeof sleeping); f (io.data(), io.size()); f (&pins, 1); f (&isr, 1); f (&icr, 2); f (&fstate, 4); f (&fstatus, 4); f (mtu, sizeof mtu); f (&tstr, 1); f (cmt, sizeof cmt); f (&cmstr, 2); f (cmtPre, sizeof cmtPre); for (auto& s : sci) { f (&s.smr, 1); f (&s.brr, 1); f (&s.scr, 1); f (&s.tdr, 1); f (&s.ssr, 1); f (&s.rdr, 1); f (&s.txLeft, 4); f (&s.rxLeft, 4); f (&s.sending, sizeof s.sending); f (&s.shift, 1); } f (&adLeft, 4); f (adr, sizeof adr); dirty = true; }
private:
    std::array<uint8_t, 0x800> io {}; uint8_t pins = 0, isr = 0; uint16_t icr = 0; bool dirty = true, nmiPending = false, hold = false; int fstate = 0, fstatus = 0;
    struct Mtu { uint8_t tcr = 0, tier = 0, tsr = 0; uint16_t cnt = 0, tgr[4] {}; int pre = 0; } mtu[5]; uint8_t tstr = 0; uint16_t cmt[2][3] {}, cmstr = 0; int cmtPre[2] {};
    struct Sci { uint8_t smr = 0, brr = 0xff, scr = 0, tdr = 0xff, ssr = 0x84, rdr = 0; int txLeft = 0, rxLeft = 0; bool sending = false; uint8_t shift = 0; std::deque<uint8_t> rx; } sci[2];
    int adLeft = 0; uint32_t adr[8] {};
    uint8_t ioR (uint32_t a); void ioW (uint32_t a, uint8_t v); uint16_t ioR16 (uint32_t a); void ioW16 (uint32_t a, uint16_t v); void ioW32 (uint32_t a, uint32_t v);
    void flashW (uint32_t a, uint32_t v); uint32_t flashR (uint32_t a); void tick (int n); void dma (int ch); void dmaSoft(); bool pending (int& vec, int& level); void except (int vec, int level); uint32_t exec (uint16_t op); void op (uint16_t o); void delay (uint32_t target); bool mtuInt (int c, int b) const { return (mtu[c].tsr & mtu[c].tier & (1 << b)) != 0; } int ipr (int w, int sh) const { return (io[0x348 + (size_t) w * 2] << 8 | io[0x349 + (size_t) w * 2]) >> sh & 15; } uint32_t reg32 (int o) const { return (uint32_t) io[(size_t) o] << 24 | (uint32_t) io[(size_t) o + 1] << 16 | (uint32_t) io[(size_t) o + 2] << 8 | io[(size_t) o + 3]; } void put32 (int o, uint32_t v) { for (int i = 0; i < 4; ++i) io[(size_t) (o + i)] = (uint8_t) (v >> (24 - 8 * i)); }
    uint16_t fetch (uint32_t a); int byteTime (const Sci& s) const { return std::max (1, 32 << (2 * (s.smr & 3))) * (s.brr + 1) * 10; }
};

// HD63266F (familia 765) con un disco de 720K o 1,44M en memoria
struct Fdc
{
    static std::vector<uint8_t> makeDisk (const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files, std::vector<std::string>& skipped); static std::vector<std::pair<std::string, std::vector<uint8_t>>> list (const std::vector<uint8_t>& image);
    std::vector<uint8_t> disk; bool protectedDisk = false, changed = true, written = false; uint8_t drive = 0; int cyl = 0;
    std::vector<uint8_t> cmd, res; enum Phase { Idle, Exec, Result } phase = Idle; int seek = 0, need = 1, wait = 0, op = 0, c = 0, h = 0, s = 0, eot = 0, pos = 0, left = 0; bool irq = false, reading = false, format = false; uint8_t st0 = 0, st1 = 0, st2 = 0; std::vector<uint8_t> ids;
    int spt() const { return disk.size() > 800000 ? 18 : 9; } void reset() { cmd.clear(); res.clear(); phase = Idle; irq = false; st0 = 0xc0; } uint8_t status() const { return (uint8_t) (phase == Idle ? (cmd.empty() ? 0x80 : 0x90) : phase == Result ? 0xd0 : 0x10); }
    uint8_t read(); void write (uint8_t v); void start(); void finish (uint8_t s0, uint8_t s1 = 0, uint8_t s2 = 0); size_t offset() const { return (size_t) ((c * 2 + h) * spt() + s - 1) * 512; } bool nextSector();
};
// Un TGL96: 64 voces a 48 kHz (posicion, filtro de 4 polos o paso bajo + paso alto, amplitud con rampas y panorama)
struct TglChip
{
    struct Ramp { float now = 0, to = 0, step = 0; void tick() { if (now < to) now = std::min (to, now + step); else if (now > to) now = std::max (to, now - step); } };
    struct Voice { bool on = false, twelve = false; double pos = 0; Ramp f, h, k, g, amp, pan, s1, s2; float z[4] {}, hz[2] {}, last = 0; int bus = 0; };
    std::array<Voice, 64> v; static constexpr int kBuses = 16; void write (std::array<uint16_t, 0x100>& r, int voice, uint32_t reg, uint16_t x); void start (int i, const std::array<uint16_t, 0x100>& r);
    // out: kBuses*2 canales entrelazados + 2 envios estereo
    void render (float* mix, int n, std::array<std::array<uint16_t, 0x100>, 64>& regs, const std::array<std::vector<int16_t>, 8>& wave, uint64_t& active);
};
std::vector<int16_t> unpackPcm (const std::vector<uint8_t>& rom);      // 12 bytes = 8 muestras de 12 bits, en cuatro zonas
class TritonMachine : public Sh2Board
{
public:
    std::array<uint8_t, 9600> lcd {}; std::vector<uint8_t> lcdRam; std::array<uint16_t, 0x10000> tgl {}; std::array<uint16_t, 256> eeprom {}; uint32_t pa = 0; uint16_t pe = 0; std::deque<uint8_t> toHost; std::vector<uint8_t> fromHost, midiOut; std::array<uint16_t, 8> an {}; std::array<uint64_t, 2> active {}; std::array<std::array<std::array<uint16_t, 0x100>, 64>, 2> vreg {}; std::array<std::vector<uint8_t>, 8> pcm;      // pcm: bancos 0-3 RAM, 4-5 ROM interna, 6-7 EXB
    std::array<std::deque<uint32_t>, 2> readQ; std::array<uint64_t, 2> readMask {}; std::array<TglChip, 2> chip2 {}; std::array<std::vector<int16_t>, 8> wave; void loadPcm (int bank, std::vector<uint8_t> d) { wave[(size_t) bank] = unpackPcm (d); pcm[(size_t) bank] = std::move (d); }
    // efectos: ranuras 0-1 MFX, 3-7 IFX1-5
    struct FxSlot { uint32_t table = 0, entry = 0; float level = 0; bool none = true; int type = -1; std::unique_ptr<FxUnit> unit; bool on = false, chain = false; float pan = 0.5f, s1 = 0, s2 = 0; int bus = 0; std::vector<uint8_t> last; }; std::array<FxSlot, 8> slot; std::array<EqBand, 3> meq; float ret[2] { 0, 0 }; double tempo = 120; std::vector<uint32_t> fxEntry; uint32_t fxBase = 0; int fxWait = 0; std::vector<float> mixBuf, bl, br; void runFx (FxSlot&, size_t n); int fxResets = 0;
    void findEffects(); void called (uint32_t pc) override; void refreshFx(); std::string text (uint32_t a) { std::string t; for (int i = 0; i < 40; ++i) { const auto c = (char) rd8 (a + (uint32_t) i); if (c == 0) break; t += c; } return t; }
    void audio (float* six, int n);      // n <= 256, 48 kHz
    static constexpr int kMix = (TglChip::kBuses + 2) * 2; void renderVoices (float* mix, int n) { for (size_t c = 0; c < 2; ++c) chip2[c].render (mix, n, vreg[c], wave, active[c]); } void trigger (int chip, uint64_t mask); void readPcm (int c); uint16_t pcmWord (int b, uint32_t w) const { const auto& p = pcm[(size_t) (b & 7)]; return (size_t) w * 2 + 1 < p.size() ? (uint16_t) (p[w * 2] << 8 | p[w * 2 + 1]) : (uint16_t) 0xffff; } uint8_t lcdc[32] {}; Fdc fdc;
    std::function<void (uint8_t)> onScu;
    // lo que haria una mano: botones, tactil, rueda y potenciometros, con sus pausas
    enum Pot { Knob2 = 4, Knob3 = 5, Value = 10, Knob1 = 11, Gate = 12, Knob4 = 13, Tempo = 14, Velocity = 15 }; enum Button { Exit = 3, N4 = 4, N0 = 5, BankC = 6, Pause = 7, Menu = 11, N5 = 12, Hold = 13, BankD = 14, Rew = 15, SongPlay = 16, Seq = 17, Combi = 18, Minus = 19, N6 = 20, Enter = 21, BankE = 22, Ff = 23, Global = 64, Sampling = 65, Prog = 66, N7 = 67, N1 = 68, Locate = 69, BankF = 70, BankA = 71, Compare = 72, Disk = 73, RtControl = 74, N8 = 75, N2 = 76, Rec = 77, BankG = 78, BankB = 79, Dec = 80, Inc = 81, N9 = 83, N3 = 84, Start = 85, Arp = 86 };
    void press (int code, bool down) { panel ({ down ? 0x31 : 0x40, code }); } void turn (int steps) { for (; steps != 0;) { const int k = std::clamp (steps, -40, 40); steps -= k; panel ({ 0x50, k & 127 }); } } void pot (int n, float v) { panel ({ n & 15, (int) (std::clamp (v, 0.0f, 1.0f) * 255) }); }
    void touch (float x, float y, int phase) { auto raw = [] (float v) { return std::clamp ((int) (8 + v * 240 + 0.5f), 0, 255); }; panel ({ phase == 0 ? 0x11 : phase == 1 ? 0x13 : 0x12, raw (x), raw (y) }); }
    struct Step { int wait; int kind; float a, b; }; std::deque<Step> script; int scriptWait = 0;      // kind: 0 boton, 1 toque
    void type (int code, int after = 60) { script.push_back ({ after, 0, (float) code, 0 }); } void tapAt (int x, int y, int after = 60) { script.push_back ({ after, 1, x / 319.0f, y / 239.0f }); } void sound (int bank, int number, bool combi); bool busy() const { return ! script.empty(); }
    std::array<uint32_t, 2> led {}; bool lamp (int n) const { return (led[(size_t) (n >> 5 & 1)] >> (n & 31) & 1) != 0; } double ledAt = 0; int ledArg = 0;
    void loadSystem (const std::array<std::vector<uint8_t>, 6>& parts); void saveState (std::vector<uint8_t>& out) const; bool loadState (const std::vector<uint8_t>& in); std::vector<uint8_t> memory() const; bool setMemory (const std::vector<uint8_t>& m); uint32_t lcdSerial = 0;
    void nextAudio (float* c) { if (at >= kBlock) { run (kCycles + ((turnBlock++ % 3) != 0 ? 1 : 0)); audio (outs.data(), kBlock); at = 0; } for (int i = 0; i < 6; ++i) c[i] = outs[(size_t) (at * 6 + i)]; ++at; } static constexpr int kBlock = 32, kCycles = 18666; std::array<float, kBlock * 6> outs {}; int at = kBlock, turnBlock = 0;
    std::string soundName (int bank, int number, bool combi);
    TritonMachine(); void reset(); void midi (uint8_t b) { sciIn (0, b); } void panel (std::initializer_list<int> b) { for (int x : b) toHost.push_back ((uint8_t) x); }
protected:
    uint8_t busR (uint32_t a) override; void busW (uint32_t a, uint8_t v) override; uint16_t busR16 (uint32_t a) override; void busW16 (uint32_t a, uint16_t v) override; uint32_t portAIn() override; uint16_t portEIn() override; void portAOut (uint32_t) override; void portEOut (uint16_t) override; uint16_t adc (int c) override { return an[(size_t) c]; } void sciOut (int c, uint8_t b) override { if (c == 0) midiOut.push_back (b); } void slice (int n) override;
private:
    int eeBits = 0; uint32_t eeIn = 0; uint32_t eeOut = 0; int eeLeft = 0; bool eeDo = true, eeWr = false, eeSck = false, eeCs = false; int scuMode = 0; uint8_t scuCmd = 0, scuRx = 0; bool scuHas = false; int scuWait = 0, scanLeft = 0, scuTx = 0; void eeprom93 (bool cs, bool sck, bool di); void scuIrq();
};
}
