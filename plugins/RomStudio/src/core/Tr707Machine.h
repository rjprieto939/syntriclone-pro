// Caja de ritmos de 1985: su sistema original sobre el HD6303X, sus cuatro ROM de sonido y su circuito de audio (envolventes, filtros y mezcla).
// Circuito y valores de los componentes segun el controlador de MAME de m1macrophage (BSD-3).
#pragma once
#include "Hd6303.h"
#include <atomic>
#include <cmath>
#include <string>
#include <vector>

namespace rom90
{
class Tr707Machine
{
public:
    enum Mix { Bass = 0, Snare, LowTom, MidTom, HiTom, Rim, Clap, Hat, Crash, Ride, Voices };
    enum Key { Start = 16, Stop, Enter, Shift, Clear, Scale, LastStep, InstSelect, Tempo, Track, Pattern, Shuffle, GroupA, GroupB, GroupC, GroupD, Keys };   // 0-15 = teclas de paso
    static constexpr double kRate = 100000.0;
    Tr707Machine();
    // sistema (16 KB), voces IC34 e IC35, plato y ride (32 KB cada una)
    bool loadRoms (const std::vector<uint8_t>& os, const std::vector<uint8_t>& ic34, const std::vector<uint8_t>& ic35, const std::vector<uint8_t>& crash, const std::vector<uint8_t>& ride);
    bool ready() const { return os.size() == 0x4000; } void reset(); void tick (float* lr);
    void key (int k, bool down) { if (down) keys[size_t (k >> 3)] |= uint8_t (1 << (k & 7)); else keys[size_t (k >> 3)] &= uint8_t (~(1 << (k & 7))); }

    // golpe directo al circuito, con fuerza (0-1): suena en cualquier modo. voice = Mix; variant = segundo sonido (bombo 2, caja 2, cencerro, pandereta, charles cerrado)
    void hit (int voice, bool variant, float strength);

    // mandos (0-1). Los de afinacion, caida y demas no los tenia la original: en su centro suena igual que ella
    std::array<std::atomic<float>, Voices> level, tune, decay, fx; std::atomic<float> volume { 0.6f }, accent { 0.5f }, tempo { 0.5f }, shuffle { 0 }, attack { 0 }, snappySd { 0 }, snappyHh { 0 };
    double bpm() const; void setBpm (double);                    // el tempo de su perilla
    void follow (bool on) { following = on; } bool followsHost() const { return following; } void hostClock() { if (following && pendingClocks < 48) ++pendingClocks; }
    void hostStart() { pendingClocks = 0; hostRuns = true; } void hostStop() { hostRuns = false; }

    // pantalla y luces
    bool dot (int x, int y) const { return segs[size_t (y * 16 + x)]; } bool triangle (int i) const { return segs[size_t (160 + i)]; } bool track (int i) const { return segs[size_t (170 + i)]; } bool legend (int i) const { return segs[size_t (174 + i)]; } bool digit (int d, int seg) const { return segs[size_t (181 + d * 7 + seg)]; }
    std::string digits() const; bool led (int row, int col) const { return now - lit[size_t (row * 6 + col)] < 3000; }   // fila 0-3; columnas 0-3 = pasos, 4-5 = escala y grupos
    bool running() const { return started; }
    Hd6303 cpu; std::array<uint8_t, 0x1000> nvram {}; std::array<uint8_t, 0x2000> cartridge {}; uint32_t hits = 0; uint16_t newHits = 0;      // un bit por voz disparada
private:
    struct Eg { double v = 0, target = 0, k = 1; void set (double r, double c, double t) { target = t; k = 1 - std::exp (-1 / (r * c * kRate)); } double next() { return v += (target - v) * k; } };
    struct Bq { double b0 = 0, b2 = 0, a1 = 0, a2 = 0, w1 = 0, w2 = 0; void band (double fc, double q, double gain); double next (double x) { const double w = x - a1 * w1 - a2 * w2, y = b0 * w + b2 * w2; w2 = w1; w1 = w; return y; } };
    uint8_t rd (uint16_t); void wr (uint16_t, uint8_t); void trigger (uint16_t); void hatEg(); void decays(); void lcdData (uint8_t); void lcdSeg (int com, int seg, bool on); void ledScan(); void clockLine(); void port2 (uint8_t); void counters();
    std::vector<uint8_t> os, voices, cymbal[2]; std::array<uint8_t, 4> keys {}; std::array<bool, 210> segs {}; std::array<int64_t, 24> lit; int64_t now = 0;
    uint8_t p6 = 0xff, leds = 0, cartBank = 0, p2 = 0; uint16_t lcdWord = 0; bool lcdHalf = false, lcdBlank = false; int lcdMode = 0;
    // tempo y acento
    bool ffQ = false, started = false, following = false, hostRuns = false; double tempoLeft = 0; int restart = -1; int pendingClocks = 0, clockGap = 0, half = 0; double period(); double accV = 0, accK = 0; bool accQ = false, accClear = false; float accSeen = -1;
    // sonido
    uint16_t triggers = 0x3ff; double accentLevel = 0; uint8_t bassVar = 0, snareVar = 0, rimVar = 0, clapVar = 0; bool hatClosed = false, hatOn = false; int active = 0, d = 0; std::array<double, 8> pos; std::array<double, 2> cym; std::array<double, 8> dac {}; std::array<double, 2> cymDac {};
    std::array<Eg, 8> eg; std::array<Eg, 2> cymEg; Eg hat; std::array<double, 8> egR; std::array<float, Voices> decaySeen; std::array<double, Voices> lp {}, punch {}, hi {}; std::array<Bq, Voices> bpf; Bq out[2]; int hitLeft = 0; double hatHp = 0, cymHp[2] {}, dc[2] {}; int debt = 0;
    std::vector<float> room[4]; int roomAt = 0; double roomLp[4] {};
};
}
