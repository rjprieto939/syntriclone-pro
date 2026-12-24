#include "Tr707Machine.h"
#include <algorithm>
#include <cmath>

namespace rom90
{
namespace
{
constexpr double kPi = 3.14159265358979323846, K = 1e3, M = 1e6, u = 1e-6, pF = 1e-12, VCC = 5, VBE = 0.6;
constexpr double par (double a, double b) { return a * b / (a + b); }
constexpr double kEgC[8] = { 0.047 * u, 0.047 * u, 0.047 * u, 0.047 * u, 0.047 * u, 1 * u, 0.047 * u, 0.047 * u };      // bombo, caja, toms, charles, aro, palmada
constexpr double kEgR[8] = { 4.7 * M, 2.2 * M, 4.7 * M, 4.7 * M, 4.7 * M, 4.7 * M, 2.2 * M, 4.7 * M };
constexpr double kCymR[2] = { 470 * K, par (470 * K, 2.2 * M) };
constexpr int kVoiceMix[8] = { 0, 1, 2, 3, 4, 7, 5, 6 };         // de voz del multiplexor a canal de mezcla
constexpr double kLeft[10] = { 22, 33, 22, 33, 47, 33, 33, 47, 33, 22 }, kRight[10] = { 22, 33, 47, 33, 22, 33, 33, 22, 22, 47 };
constexpr double kBpf[10][4] = {
    { par (10 * K, 22 * K), 33 * K, 0.01 * u, 1 * u }, { par (2.2 * K, 22 * K), 33 * K, 470 * pF, 1 * u }, { par (4.7 * K, 22 * K), 47 * K, 0.01 * u, 1 * u }, { par (4.7 * K, 22 * K), 47 * K, 0.01 * u, 1 * u }, { par (4.7 * K, 22 * K), 47 * K, 0.01 * u, 1 * u },
    { 22 * K, 47 * K, 470 * pF, 0.01 * u }, { 22 * K, 33 * K, 470 * pF, 0.01 * u }, { 22 * K, 22 * K, 470 * pF, 0.01 * u }, { 10 * K, 22 * K, 470 * pF, 0.01 * u }, { 10 * K, 22 * K, 470 * pF, 0.01 * u } };
double dacV (double eg, int data) { const double in = eg - VBE, ref = VCC / (12 * K) + in / (2.2 * K); return in - 4.4 * K * (data / 256.0 * ref) - 2 * VBE; }
double audioPot (double x) { return (std::pow (81.0, x) - 1) / 80; }     // potenciometro logaritmico ideal
constexpr double kC10 = 0.047 * u, kFix = 47 * K + 200 * K * 0.38; const double kLn = std::log (5 / 2.1);
}
void Tr707Machine::Bq::band (double fc, double q, double gain) { const double k = std::tan (kPi * fc / kRate), n = 1 / (1 + k / q + k * k); b0 = k / q * n * gain; b2 = -b0; a1 = 2 * (k * k - 1) * n; a2 = (1 - k / q + k * k) * n; }

Tr707Machine::Tr707Machine()
{
    for (auto& v : level) v = 1.0f; for (auto& v : tune) v = 0.5f; for (auto& v : decay) v = 0.5f; for (auto& v : fx) v = 0.0f; lit.fill (-100000); pos.fill (0x1fff); cym.fill (0x8000); decaySeen.fill (-1);
    cpu.read = [this] (uint16_t a) { return rd (a); }; cpu.write = [this] (uint16_t a, uint8_t v) { wr (a, v); };
    cpu.in2 = [] { return uint8_t (0x08); }; cpu.out2 = [this] (uint8_t v) { port2 (v); }; cpu.in5 = [] { return uint8_t (0x0e | 0x20 | 0x40); };       // cartucho puesto (P54 a masa), sin cable de sincronia
    cpu.in6 = [this] { return p6; }; cpu.out6 = [this] (uint8_t v) { p6 = v; ledScan(); clockLine(); }; cpu.setSerialByteCycles (320);
    for (size_t i = 0; i < Voices; ++i) { const auto& c = kBpf[i]; const double x = std::sqrt (c[0] * c[1] * c[2] * c[3]), y = c[0] * c[2] + c[1] * c[3] + c[0] * c[3]; bpf[i].band (1 / (2 * kPi * x), x / y, c[1] * c[3] / y); }
    { const double r1 = 1 * K, r2 = 47 * K, c1 = 10 * u, c2 = 0.01 * u, x = std::sqrt (r1 * r2 * c1 * c2), y = r1 * c1 + r2 * c2 + r2 * c1; for (auto& o : out) o.band (1 / (2 * kPi * x), x / y, r2 * c1 / y); }
    static constexpr int len[4] = { 3121, 3677, 4339, 5021 }; for (int i = 0; i < 4; ++i) room[i].assign (size_t (len[i]), 0.0f);
}
bool Tr707Machine::loadRoms (const std::vector<uint8_t>& o, const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const std::vector<uint8_t>& c, const std::vector<uint8_t>& r)
{
    if (o.size() != 0x4000 || a.size() != 0x8000 || b.size() != 0x8000 || c.size() != 0x8000 || r.size() != 0x8000) return false;
    voices = a; voices.insert (voices.end(), b.begin(), b.end()); cymbal[0] = c; cymbal[1] = r; os = o;
    // memoria nueva: los 64 patrones (y los del cartucho) con sus 16 pasos, como sale de fabrica; en blanco cada uno mediria un solo paso
    auto fresh = [] (uint8_t* m) { if (m[0xe00] == 0x70 && m[0xe01] == 0x7a) return; m[0xe00] = 0x70; m[0xe01] = 0x7a; for (int i = 0; i < 64; ++i) m[0xe40 + i] = 0x0f; };
    fresh (nvram.data()); fresh (cartridge.data()); fresh (cartridge.data() + 0x1000); reset(); return true;
}
void Tr707Machine::reset()
{
    p6 = 0xff; leds = 0; lcdHalf = false; segs.fill (false); triggers = 0x3ff; ffQ = false; started = false; restart = -1; tempoLeft = 0; accV = 0; accQ = accClear = false; accSeen = -1; pendingClocks = 0; debt = 0; for (auto& e : eg) e = {}; for (auto& e : cymEg) e = {}; hat = {}; decaySeen.fill (-1); pos.fill (0x1fff); cym.fill (0x8000);
    decays(); hatEg(); cpu.reset();
}
uint8_t Tr707Machine::rd (uint16_t a)
{
    if (a >= 0x8000) return os[size_t (a & 0x3fff)];
    switch (a >> 12)
    {
        case 0: if (a >= 0x800) { bool on[4]; for (int i = 0; i < 4; ++i) on[i] = ! (p6 >> i & 1); if ((on[2] || on[3]) && (keys[2] & keys[3])) on[2] = on[3] = true; uint8_t v = 0; for (size_t i = 0; i < 4; ++i) if (on[i]) v |= keys[i]; return v; } return 0;
        case 1: lcdHalf = false; return 0;
        case 2: return nvram[size_t (a & 0xfff)];
        case 3: return cartridge[size_t (cartBank << 12 | (a & 0xfff))];
        case 6: wr (a, 0); return 0;
        default: return 0;
    }
}
void Tr707Machine::wr (uint16_t a, uint8_t v)
{
    switch (a >> 12)
    {
        case 1: lcdData (v); break;
        case 2: nvram[size_t (a & 0xfff)] = v; break;
        case 3: cartridge[size_t (cartBank << 12 | (a & 0xfff))] = v; break;
        case 4: leds = v; ledScan(); break;
        case 5: accentLevel = VCC * (v & 0x3f) / 63.0 - VBE; break;
        case 6: cartBank = a >> 10 & 1; trigger (a & 0x3ff); break;
        case 7: bassVar = v & 1; snareVar = v >> 1 & 1; rimVar = v >> 6 & 1; clapVar = v >> 7 & 1; hatClosed = v & 0x20; hatEg(); break;
        default: break;
    }
}
void Tr707Machine::ledScan() { for (int r = 0; r < 4; ++r) if (! (p6 >> r & 1)) for (int c = 0; c < 6; ++c) if (leds >> c & 1) lit[size_t (r * 6 + c)] = now; }
void Tr707Machine::lcdSeg (int com, int seg, bool on)
{
    if (com > 3 || seg > 50) return; int at = -1;
    static constexpr int text[7][2] = { { 0, 44 }, { 0, 40 }, { 3, 46 }, { 2, 46 }, { 3, 49 }, { 2, 49 }, { 1, 49 } }, tri[10][2] = { { 0, 48 }, { 1, 48 }, { 2, 48 }, { 3, 48 }, { 3, 47 }, { 2, 47 }, { 1, 47 }, { 0, 47 }, { 0, 46 }, { 1, 46 } };
    if (seg == 50) at = 170 + 3 - com;
    else if (seg < 40) { const int j = seg / 2 % 10, b = seg < 20 ? 0 : 8; at = j * 16 + (seg & 1 ? b + 4 + 3 - com : b + com); }
    else
    {
        for (int i = 0; i < 7; ++i) if (text[i][0] == com && text[i][1] == seg) at = 174 + i;
        for (int i = 0; i < 10; ++i) if (tri[i][0] == com && tri[i][1] == seg) at = 160 + i;
        if (at < 0 && seg < 46) { const int d3 = (45 - seg) / 2, odd = seg & 1; static constexpr int s1[4] = { 0, 5, 6, 4 }, s0[4] = { -1, 1, 2, 3 }; const int q = odd ? s1[com] : s0[com]; if (q >= 0) at = 181 + d3 * 7 + q; }
    }
    if (at >= 0) segs[size_t (at)] = on;
}
void Tr707Machine::lcdData (uint8_t v)
{
    if (! lcdHalf && (v & 0xc0) == 0xc0) return; lcdWord = uint16_t (lcdWord << 8 | v); lcdHalf = ! lcdHalf; if (lcdHalf) return; const uint16_t w = lcdWord;
    if (w >> 14 == 0) { if (lcdMode == 3 && (w >> 8 & 31) <= 25) { int bit = 7; for (int s = 0; s < 2; ++s) for (int c = 0; c < 4; ++c) lcdSeg (c, (w >> 8 & 31) * 2 + s, w >> bit-- & 1); } }
    else if (w >> 14 == 1) lcdSeg (w >> 8 & 3, w & 63, w >> 13 & 1);
    else if (w >> 14 == 2 && ! (w >> 12 & 1)) { lcdMode = w & 3; lcdBlank = w >> 2 & 1; }
}
std::string Tr707Machine::digits() const
{
    static constexpr int font[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f }; std::string s;
    for (int i = 0; i < 3; ++i) { int m = 0; for (int k = 0; k < 7; ++k) if (digit (i, k)) m |= 1 << k; char c = m == 0 ? ' ' : '?'; for (int k = 0; k < 10; ++k) if (font[k] == m) c = char ('0' + k); if (m == 0x27) c = '7'; if (m == 0x40) c = '-'; s += c; } return s;
}
//--- tempo
double Tr707Machine::bpm() const { return 60 / ((kFix + 1 * M * audioPot (1 - double (tempo.load()))) * kC10 * kLn) / 48; }
void Tr707Machine::setBpm (double b) { const double r = 60 / (std::clamp (b, 30.0, 400.0) * 48) / (kC10 * kLn) - kFix, x = std::clamp (r / (1 * M), 0.0, 1.0); tempo = float (std::clamp (1 - std::log (x * 80 + 1) / std::log (81.0), 0.0, 1.0)); }
void Tr707Machine::clockLine() { cpu.setTin ((p6 >> 4 & 1) && ! ffQ); }
void Tr707Machine::port2 (uint8_t v)
{
    const uint8_t old = p2; p2 = v;
    if ((v & 4) && ! (old & 4) && ! accClear) accQ = true;       // empieza a medir el mando de acento
    if ((old & 0x80) && ! (v & 0x80)) { ffQ = false; clockLine(); restart = int (0.01 * u * 1 * M * kLn * kRate); started = true; } else if (! (old & 0x80) && (v & 0x80)) started = false;
}
//--- disparos y envolventes
void Tr707Machine::decays()
{
    for (size_t i = 0; i < 8; ++i) { const float q = decay[size_t (kVoiceMix[i])].load(); egR[i] = kEgR[i] * std::pow (12.0, (double (q) - 0.5) * 2); if (triggers >> i & 1) eg[i].set (egR[i], kEgC[i], 0); }
    for (size_t i = 0; i < 2; ++i) if (triggers >> (8 + i) & 1) cymEg[i].set (kCymR[i] * std::pow (6.0, (double (decay[8 + i].load()) - 0.5) * 2), 1 * u, 0);
    hatEg(); for (size_t i = 0; i < Voices; ++i) decaySeen[i] = decay[i].load();
}
void Tr707Machine::hatEg()
{
    double r = par (220 * K, 1 * M); if (hatClosed) r = par (r, 10 * K); r += 4.7 * K; r *= std::pow (6.0, (double (decay[Hat].load()) - 0.5) * 2);
    if (hatOn) hat.set (par (100, r), 1 * u, VCC * r / (100 + r)); else hat.set (r, 1 * u, 0);
}
void Tr707Machine::trigger (uint16_t t)
{
    if (t == triggers) return; const uint16_t old = triggers; triggers = t; double c = 0, inv = 0;
    for (size_t i = 0; i < 8; ++i) if (! (t >> i & 1)) { c += kEgC[i]; inv += 1 / egR[i]; if (old >> i & 1) pos[i] = 0; }
    for (size_t i = 0; i < 2; ++i) if (! (t >> (8 + i) & 1)) { c += 1 * u; inv += 1 / kCymR[i]; }
    const double r = inv > 0 ? 1 / inv : 1, tv = accentLevel * r / (100 + r);
    for (size_t i = 0; i < 8; ++i) if (! (t >> i & 1)) { eg[i].set (par (100, r), c, tv); const auto m = size_t (kVoiceMix[i]); if (old >> i & 1) { punch[m] = 1; ++hits; newHits |= uint16_t (1 << m); } } else eg[i].set (egR[i], kEgC[i], 0);
    hatOn = ! (t >> 5 & 1); hatEg();
    for (size_t i = 0; i < 2; ++i) if (! (t >> (8 + i) & 1)) { cymEg[i].set (par (100, r), c, tv); if (old >> (8 + i) & 1) { ++hits; newHits |= uint16_t (1 << (8 + i)); } } else { cymEg[i].set (kCymR[i] * std::pow (6.0, (double (decay[8 + i].load()) - 0.5) * 2), 1 * u, 0); if (! (old >> (8 + i) & 1)) cym[i] = 0; }
}
void Tr707Machine::hit (int v, bool second, float strength)
{
    const double keep = accentLevel; accentLevel = VCC * (0.18 + 0.82 * double (std::clamp (strength, 0.0f, 1.0f))) - VBE; int bit = 0;
    switch (v) { case Bass: bassVar = second; bit = 0; break; case Snare: snareVar = second; bit = 1; break; case Hat: hatClosed = second; bit = 5; break; case Rim: rimVar = second; bit = 6; break; case Clap: clapVar = second; bit = 7; break; case Crash: bit = 8; break; case Ride: bit = 9; break; default: bit = v; break; }
    trigger (0x3ff); trigger (uint16_t (0x3ff & ~(1 << bit))); hitLeft = 100; accentLevel = keep;
}
// SHUFFLE: alarga la primera semicorchea de cada par y acorta la segunda (medio pulso = 1/48 de negra; 12 por semicorchea)
double Tr707Machine::period() { const double t = (kFix + 1 * M * audioPot (1 - double (tempo.load()))) * kC10 * kLn, s = double (shuffle.load()) * 0.5; return t * (half < 12 ? 1 + s : 1 - s); }
//--- un paso del contador de direcciones (200 kHz): cada voz lee su muestra una vez cada 8
void Tr707Machine::counters()
{
    static constexpr int step8[8] = { 2, 2, 0, 1, 1, 1, 2, 2 };  // cuantas direcciones avanza cada voz por vuelta (los toms medio y agudo, una cada dos)
    const auto v = size_t (active); const auto m = size_t (kVoiceMix[v]); int at = std::min (0x1fff, int (pos[v])); if (v == 0) at = (at & 0x1ffe) | bassVar; else if (v == 1) at = (at & 0x1ffe) | snareVar; else if (v == 6) at = (at & 0x1ffe) | rimVar; else if (v == 7) at = (at & 0x1ffe) | clapVar;
    dac[v] = -1 + voices[v << 13 | size_t (at)] / 128.0;
    const double f = tune[m].load() == 0.5f ? 1.0 : std::pow (2.0, (double (tune[m].load()) - 0.5) * 2), n = v >= 2 && v <= 4 ? 0.5 : double (step8[v]); if (pos[v] < 0x1fff) pos[v] = std::min (8191.0, pos[v] + n * f);
    if (active == 3) for (size_t i = 0; i < 2; ++i) if (cym[i] < 0x8000) { cymDac[i] = VCC * (cymbal[i][size_t (cym[i])] >> 2) / 64.0; const float q = tune[8 + i].load(); cym[i] += q == 0.5f ? 1.0 : std::pow (2.0, (double (q) - 0.5) * 2); }
    active = (active + 1) & 7;
}
void Tr707Machine::tick (float* lr)
{
    now += 1; const double dt = 1 / kRate;
    for (debt += 10; debt > 0;) debt -= cpu.step();
    // reloj de tempo
    if (restart >= 0 && --restart < 0) { ffQ = true; clockLine(); half = 0; tempoLeft = period(); clockGap = 0; if (following && hostRuns && pendingClocks > 0) --pendingClocks; }
    if (following && hostRuns && started) { if (restart < 0 && ++clockGap > 150) { if (! ffQ && clockGap > 300) { ffQ = true; clockLine(); } else if (ffQ && pendingClocks > 0) { --pendingClocks; ffQ = false; clockLine(); clockGap = 0; } } }
    else if ((tempoLeft -= dt) <= 0) { half = (half + 1) % 24; tempoLeft += period(); ffQ = ! ffQ; clockLine(); }
    // mando de acento: descarga de un condensador
    if (const float a = accent.load(); a != accSeen) { accSeen = a; const double q = 50 * K * a, r = 1 * K + 50 * K * 0.45 + (q > 0 ? par (30 * K, q) : 0); accK = 1 - std::exp (-dt / (r * 0.27 * u)); }
    accV += ((accQ ? 0 : VCC) - accV) * accK; if (accQ && accV <= 2.1) { accClear = true; accQ = false; } if (accClear && accV >= 2.7) accClear = false; cpu.setIrq2 (! accQ);
    if (hitLeft > 0 && --hitLeft == 0) trigger (0x3ff);
    counters(); counters(); if ((now & 1023) == 0) for (size_t i = 0; i < Voices; ++i) if (decay[i].load() != decaySeen[i]) { decays(); break; }

    std::array<double, Voices> x; static const double scale = -((dacV (VCC, 0) - dacV (VCC, 255)) / 2) / VCC;
    for (size_t i = 0; i < 8; ++i) x[size_t (kVoiceMix[i])] = dac[i] * eg[i].next() * scale;
    { const double in = x[Hat] * 220 / 10220; hatHp += (in - hatHp) * (1 - std::exp (-dt / (10220 * 1 * u))); x[Hat] = (in - hatHp) * -0.0084 * 4.7 * K * hat.next() / VCC; }
    static const double kHp = 1 - std::exp (-dt / (22470 * 1 * u)), kLp = 1 - std::exp (-dt / (1 * K * 0.01 * u)), kHi = 1 - std::exp (-2 * kPi * 2500 * dt);
    for (size_t i = 0; i < 2; ++i) { const double in = cymDac[i] * 470 / 22470; cymHp[i] += (in - cymHp[i]) * kHp; x[8 + i] = (in - cymHp[i]) * -0.0043 * 10 * K * cymEg[i].next() / VCC; }
    double l = 0, r = 0, send = 0;
    for (size_t i = 0; i < Voices; ++i)
    {
        double y = bpf[i].next (x[i]);
        if (i == Bass && attack.load() > 0) { y *= 1 + attack.load() * 2.5 * punch[i]; } punch[i] *= 0.9985;
        if (const float s = i == Snare ? snappySd.load() : i == Hat ? snappyHh.load() : 0.0f; s > 0) { hi[i] += (y - hi[i]) * kHi; y += (y - hi[i]) * s * 1.6; }
        y *= -50 * K / kBpf[i][1] * level[i].load(); lp[i] += (y - lp[i]) * kLp; l -= lp[i] * 50 / kLeft[i]; r -= lp[i] * 50 / kRight[i]; send += lp[i] * fx[i].load();
    }
    // sala pequena para los mandos FX
    double rl = 0, rr = 0; { double q[4], sum = 0; for (int i = 0; i < 4; ++i) { auto& b = room[i]; q[i] = b[size_t (roomAt) % b.size()]; roomLp[i] += (q[i] - roomLp[i]) * 0.35; q[i] = roomLp[i]; sum += q[i]; } for (int i = 0; i < 4; ++i) room[i][size_t (roomAt) % room[i].size()] = float (send * 0.5 + (q[i] - sum * 0.5) * 0.9); roomAt = (roomAt + 1) & 0x3fffffff; rl = q[0] - q[2]; rr = q[1] - q[3]; }
    l += rl; r += rr;
    for (auto [v, i] : { std::pair { &l, 0 }, std::pair { &r, 1 } }) { dc[i] += (*v - dc[i]) * 3e-6; *v = out[i].next ((*v - dc[i]) * volume.load()) * 0.2; }
    lr[0] = float (l); lr[1] = float (r);
}
}
