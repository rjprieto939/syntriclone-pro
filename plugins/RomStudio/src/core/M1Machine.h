// Korg M1: su sistema original (rev. 19) sobre un V50. Placa segun el driver korgm1 de MAME (BSD-3, Angelo Salese y AJR), que no tiene sonido.
#pragma once
#include "Lcd44780.h"
#include "M1Fx.h"
#include "X86.h"
#include <atomic>
#include <deque>
#include <string>
#include <vector>

namespace rom90
{
class M1Machine
{
public:
    static constexpr double kRate = 31250.0; static constexpr int kClock = 8000000;
    M1Machine(); bool loadSystem (const std::vector<uint8_t>& high, const std::vector<uint8_t>& low); bool ready() const { return os.size() == 0x20000; } void reset(); void tick (float* lr); void run (int cycles);
    void key (int row, int bit, bool down) { auto& r = matrix[size_t (row & 7)]; r = down ? r & uint8_t (~(1 << bit)) : r | uint8_t (1 << bit); } void midi (uint8_t b) { rx.push_back (b); }
    int release = 0, after = -1;                                 // suelta la tecla de modo y despues pide el programa
    X86 cpu { true }; std::vector<uint8_t> ram; Lcd44780 lcd; std::array<uint8_t, 8> matrix {}, analog {}; uint32_t leds = 0; std::function<void (const char*, uint32_t, uint32_t)> trace; std::vector<uint8_t> sent;
    std::vector<int16_t> pcm; bool originalWaves = false; std::atomic<float> volume { 0.8f }; const std::vector<uint8_t>& rom() const { return os; }      // 2 bancos de 1 M de muestras (4 MB): las suyas o las de makeM1Waves
    std::string text (int row) const; int mode() const { return screenMode; }     // 0 PROG, 1 COMBI, 2 SEQ
    struct Voice { uint8_t reg[40] {}; uint32_t start = 0, loop = 0, end = 0, bank = 0, pos = 0, frac = 0; bool looped = false, on = false; int level = 0, target = 0, rate = 0, cut = 0x1fff, cutTo = 0x1fff, cutRate = 0; float l = 0, r = 0, c = 0, d = 0, a = 1, b = 0, s1 = 0, s2 = 0, g = 1, y = 0; int coef = -1; }; std::array<Voice, 16> voices {}; int playing() const { int n = 0; for (auto& v : voices) n += v.on; return n; }
private:
    std::vector<uint8_t> os; std::deque<uint8_t> rx; int rxWait = 0, txWait = 0;
    uint8_t sys[16] {}; struct Timer { uint8_t mode = 0, access = 3, phase = 0, latchPhase = 0; uint16_t load = 0, latch = 0; int32_t count = 0; bool latched = false, armed = false, out = false; } timer[3]; double clock[3] {}; void timers (int cycles);
    struct Icu { uint8_t mask = 0xff, request = 0, service = 0, base = 0, lines = 0, edge = 0; int init = 0; bool single = false, need4 = false, readService = false, automatic = false; } icu; void line (int n, bool on); void update(); int take();
    struct Scu { uint8_t data = 0, mode = 0, command = 0, mask = 3; bool full = false; } scu; void serial (int cycles); uint8_t port[5] {}, direction = 0xff; uint8_t lcdBus = 0, adc = 0; int wait = 0, debt = 0, screenMode = 0, slow = 0; M1Fx fx { 31250.0f }; void keyOn (Voice&); bool lcdHalf = false;
    uint16_t in (uint16_t, bool); void out (uint16_t, uint16_t, bool); uint8_t inner (uint16_t); void inner (uint16_t, uint8_t); uint8_t inB (uint16_t); void outB (uint16_t, uint8_t); void portE (uint8_t);
};
}
