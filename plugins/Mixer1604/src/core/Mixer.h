// Consola 1604: 16 canales, 4 subgrupos, 6 auxiliares, 4 retornos estereo y sala de control. Ecualizador y corte de graves
// calculados con los componentes del esquema (manual de servicio, hoja del canal). 0 dBu = 0 VU de la grabadora.
#pragma once
#include "core/Netlist.h"
#include <atomic>
#include <memory>

namespace desk
{
constexpr int kChannels = 16; constexpr float kUnit = 0.2f, kRail = 2.47f;      // 0 dBu; tope de los operacionales con +-16 V
float faderGain (float position);        // 0-1 -> ganancia, con la escala impresa (+10, U, -5, -10 ... infinito)
float faderPlace (float gain); float trimGain (float turn);      // linea: -15 a +45 dB, U en el centro
constexpr float kUnityFader = 0.749f;

struct Strip { float gain = 0.5f, aux[4] {}, high = 0.5f, mid = 0.5f, freq = 0.5f, low = 0.5f, pan = 0.5f, fader = kUnityFader; bool pre = false, shift = false, cut = false, mute = false, solo = false, to12 = false, to34 = false, toMain = true; };
struct Setup
{
    std::array<Strip, kChannels> ch; float auxMaster[2] { 0.5f, 0.5f }, ret[4] { 0.5f, 0.5f, 0.5f, 0.5f }, toMonitor[2] {}, room = 0.5f, tapeIn = 0.5f, soloLevel = 0.5f, sub[4] { kUnityFader, kUnityFader, kUnityFader, kUnityFader }, main = kUnityFader;
    bool auxSolo[2] {}, retToSubs = false, ret34 = false, retRoomOnly = false, retSolo = false, roomTape = false, room12 = false, room34 = false, roomMain = true, tapeToMain = false, afl = false, subL[4] {}, subR[4] {};
    float echoTime = 0.375f, echoRepeat = 0.4f, echoTone = 0.5f, plateTime = 0.5f, plateTone = 0.5f, chorusRate = 0.3f, chorusDepth = 0.5f, roomTime = 0.4f;
};
struct Outs { float *main[2] {}, *room[2] {}, *sub[4] {}; };
class Effects;
class Mixer
{
public:
    Mixer(); ~Mixer(); void prepare (double sr, int block); void set (const Setup&);
    // in[c]: entrada del canal o nullptr; direct[c]: salida directa (tras el fader); tapeL/R: entrada de cinta estereo o nullptr
    void process (const float* const* in, float* const* direct, const Outs&, const float* tapeL, const float* tapeR, int n);
    float level (int side) const { return meters[(size_t) side].load(); }                 // dBu, medidor maestro (lo que hay en la sala de control)
    float channel (int c) const { return levels[(size_t) c].load(); } bool overload (int c) const { return over[(size_t) c].load(); } bool anySolo() const { return solo.load(); }
    static Filter lowCut (double sr); static Filter middle (double sr, double amount, double freq); static Filter ends (double sr, double high, double low);
private:
    struct Chan { Filter cut, mid, ends; float g = 0, f = 0, l = 0, r = 0, high = -1, middle = -1, freq = -1, low = -1, vu = 0; int hot = 0; bool idle = true; std::array<float, 4> a {}; };
    double sr = 48000; Setup s; std::array<Chan, kChannels> ch; std::vector<float> bus[18]; std::unique_ptr<Effects> fx; std::array<float, 4> subG {}; float mainG = 1, vuL = 0, vuR = 0; bool fresh = true; unsigned seed = 5;
    std::array<std::atomic<float>, 2> meters {}; std::array<std::atomic<float>, kChannels> levels {}; std::array<std::atomic<bool>, kChannels> over {}; std::atomic<bool> solo { false };
};
}
