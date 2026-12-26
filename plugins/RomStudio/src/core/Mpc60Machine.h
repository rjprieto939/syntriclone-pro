// Akai / Linn MPC60: su sistema original (1.12 o 2.12) sobre un 80186, el chip de voces L4003 de 12 bits a 40 kHz, su pantalla de 240 x 64 y su disquetera.
// Mapa y chip de voces: driver mpc60 y l4003 de MAME (BSD-3, R. Belmont y AJR). El procesador del panel no hace falta: solo manda mensajes serie, y aqui se generan los mismos.
#pragma once
#include "I186.h"
#include <atomic>
#include <deque>
#include <string>
#include <vector>

namespace rom90
{
class Mpc60Machine
{
public:
    static constexpr double kRate = 40000.0; static constexpr int kClock = 10000000, kSectors = 10;
    Mpc60Machine(); bool loadSystem (const std::vector<uint8_t>& ic2, const std::vector<uint8_t>& ic3, const std::vector<uint8_t>& ic4, const std::vector<uint8_t>& ic5); bool ready() const { return os.size() == 0x40000; } bool version112() const { return v112; } void reset(); void tick (float* lr);
    void panel (uint8_t a, uint8_t b, uint8_t c) { for (uint8_t v : { a, b, c }) uart[0].rx.push_back (v); } void key (int code, bool down) { panel (0x90, uint8_t (code), down ? 0x7f : 0); } void pad (int n, int velocity) { panel (0x90, uint8_t (n), uint8_t (velocity)); } void wheel (int steps) { for (; steps > 0; --steps) panel (0xe0, 0, 0); for (; steps < 0; ++steps) panel (0xe0, 0x7f, 0x7f); }
    void stepOne() { const int c = cpu.step(); chips.advance (c); serial (c); fdcAdvance (c); } std::deque<uint8_t> midiOut[2];      // lo que sale por sus conectores MIDI OUT
    void midi (int input, uint8_t b) { uart[2 + (input & 1)].rx.push_back (b); }
    // pantalla: 240 x 64 puntos, un bit cada uno
    std::array<std::array<uint8_t, 30>, 64> screen (bool blink = false) const; std::string text (int row) const; uint32_t lcdSerial = 0; bool led (int n) const { return leds >> n & 1; }
    std::vector<uint8_t> snapshot(); bool restore (const std::vector<uint8_t>&);       // la maquina entera tal como esta: memoria, sonidos y disquete
    bool busy() const { return fdc.phase != 0 || ! fdc.cmd.empty(); }
    std::vector<uint8_t> disk; bool diskIn = false, diskChanged = false; int diskActivity = 0;       // imagen de 800 KB (80 pistas, 2 caras, 10 sectores de 512)
    std::atomic<float> volume { 1.0f }; float input = 0;   // entrada para samplear, -1 a 1
    X86 cpu { false }; I186 chips { cpu }; std::vector<uint8_t> dram; std::array<uint8_t, 0x800> nvram {}; std::vector<int16_t> sound; std::function<void (const char*, uint32_t, uint32_t)> trace;
    struct Voice { uint32_t start = 0, pos = 0, frac = 0; int step = 0, volume = 0xffff, target = 0xffff, rate = 0, acc = 0, dest = 0; int32_t state = 0; uint8_t send = 0, l = 0, r = 0; }; std::array<Voice, 16> voices {};  int cursorCell() const { return lcd.mode & 12 ? (lcd.cursor - lcd.start) & 2047 : -1 - lcd.mode; }
private:
    struct Uart { std::deque<uint8_t> rx; uint8_t data = 0, command = 0, mode = 0xf0; bool full = false, first = true; int rxWait = 0, txWait = 0, txNext = -1; } uart[4]; void serial (int cycles); void uartWrite (int n, int reg, uint8_t v); uint8_t uartRead (int n, int reg);
    uint16_t in (uint16_t, bool); void out (uint16_t, uint16_t, bool); void voiceWrite (uint16_t reg); std::vector<uint8_t> os; bool v112 = false; template <typename A> void state (A& a); uint16_t chipData = 0, chipControl = 0; uint16_t leds = 0, adc = 0; bool adcReady = false; float clickLevel = 0; int clickAt = 1200; uint8_t portC = 0; int debt = 0;
    struct Lcd { std::array<uint8_t, 2048> ram {}; uint8_t ir = 0, mode = 0, hp = 6, vp = 8, hn = 40, nx = 64, cp = 8, out = 0; uint16_t start = 0, cursor = 0; } lcd; void lcdData (uint8_t);
    struct Fdc { std::vector<uint8_t> cmd, res; size_t at = 0; int need = 0, phase = 0, wait = 0, pos = 0, len = 0, c = 0, h = 0, r = 0, n = 2, eot = 0, op = 0; bool irq = false, seekDone = false, mt = false, ending = false; uint8_t pcn = 0, st0 = 0, st1 = 0, st2 = 0, buf[1024] {}; } fdc; void fdcWrite (uint8_t); uint8_t fdcRead(); void fdcStart(); void fdcEnd (uint8_t st0, uint8_t st1); void fdcAdvance (int cycles); bool fdcSector (bool store); uint8_t fdcDma (bool write, uint8_t v); void fdcStop();
};
}
