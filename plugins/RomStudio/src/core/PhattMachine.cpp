#include "PhattMachine.h"
#include "ProteusKernels.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace rom90
{
// en que registros del chip H (dos chips de 16) vive cada voz del G: las pares en uno y las impares en el otro, una posicion por detras
static int slotOf (int voice) { return ((voice / 2 + 15) & 15) | (voice & 1) << 4; }
static const std::array<int, 32>& voiceOf() { static const auto t = [] { std::array<int, 32> r {}; for (int v = 0; v < 32; ++v) r[size_t (slotOf (v))] = v; return r; }(); return t; }

PhattMachine::PhattMachine()
{
    cpu.read8 = [this] (uint32_t a) { return r8 (a); }; cpu.read16 = [this] (uint32_t a) { return r16 (a); }; cpu.write8 = [this] (uint32_t a, uint8_t v) { w8 (a, v); }; cpu.write16 = [this] (uint32_t a, uint16_t v) { w16 (a, v); };
    cpu.acknowledge = [this] (int) { const int i = top (waiting & mask); if (i < 0) return 0x18; waiting &= uint8_t (~(1 << i)); serving |= uint8_t (1 << i); irqs(); return 0x41 + i; };
}
bool PhattMachine::loadSystem (const std::vector<uint8_t>& h, const std::vector<uint8_t>& l)
{
    if (h.size() != 0x40000 || l.size() != 0x40000) return false; os.resize (0x80000); for (size_t i = 0; i < 0x40000; ++i) { os[i * 2] = h[i]; os[i * 2 + 1] = l[i]; } reset(); return true;
}
bool PhattMachine::loadWaves (const std::vector<uint8_t>& d) { if (d.size() != 0x800000) return false; waves.resize (0x400000); for (size_t i = 0; i < waves.size(); ++i) waves[i] = int16_t (d[i * 2] << 8 | d[i * 2 + 1]); return true; }
void PhattMachine::reset() { control = 0; lamps = 0; mask = waiting = serving = 0; regs.fill (0); voices = {}; filters = {}; tones = {}; for (int v = 0; v < 32; ++v) design (v); lcd.reset(); rx.clear(); sent.clear(); rxWait = txWait = adcWait = dial = dialWait = midiGlow = 0; ms = eng = debt = 0; shown = -1; if (ready()) cpu.reset(); }
void PhattMachine::irqs() { cpu.irq (top (waiting & mask) > top (serving) ? 1 : 0); }
//--- la misma placa de la Proteus: 600081/83 pantalla, 6000c1 luces, 600102 control y fila de botones, 600107 y 116 MIDI, 10d mascara de interrupciones, 10f las borra, 112 dial, 113 botones; 800000 chip G; a00000 chip H
uint8_t PhattMachine::r8 (uint32_t a)
{
    a &= 0xffffff; if (a < 0x80000) return os[a]; if (a >= 0xff0000) return ram[a & 0xffff]; if (a >= 0x800000 && a < 0x800400) { const uint16_t v = sndRead ((a & 0x3ff) >> 1); return a & 1 ? uint8_t (v) : uint8_t (v >> 8); } if (a >= 0xa00000 && a < 0xa10000) { const uint16_t v = filterRead (a); return a & 1 ? uint8_t (v) : uint8_t (v >> 8); }
    switch (a)
    {
        case 0x600081: return lcd.read (0); case 0x600083: return lcd.read (1); case 0x60010d: return mask; case 0x60010f: return serving; case 0x600112: return uint8_t (0xf9 | (phase & 3) << 1); case 0x600116: return rxByte;
        case 0x600113: { const int row = control & 3; const int bits = row == 1 ? held & 7 : row == 2 ? held >> 3 & 3 : 0; return uint8_t (0xff & ~bits); } default: return 0xff;
    }
}
uint16_t PhattMachine::r16 (uint32_t a)
{
    a &= 0xffffff; if (a < 0x80000) return uint16_t (os[a] << 8 | os[a + 1]); if (a >= 0xff0000) return uint16_t (ram[a & 0xffff] << 8 | ram[(a + 1) & 0xffff]); if (a >= 0x800000 && a < 0x800400) return sndRead ((a & 0x3ff) >> 1); if (a >= 0xa00000 && a < 0xa10000) return filterRead (a);
    if (a == 0x600110) return 0x1fff; return uint16_t (r8 (a) << 8 | r8 (a + 1));      // 110: el mando de volumen, que aqui es analogico: siempre al maximo
}
void PhattMachine::w8 (uint32_t a, uint8_t v)
{
    a &= 0xffffff; if (a >= 0xff0000) { ram[a & 0xffff] = v; return; } if (a >= 0xa00000 && a < 0xa10000) { filterWrite (a & ~1u, uint16_t (v << 8 | v), a & 1 ? 0xff : 0xff00); return; }
    switch (a) { case 0x600081: lcd.write (0, v); return; case 0x600083: lcd.write (1, v); return; case 0x6000c1: lamps = v; return; case 0x600107: sent.push_back (v); txWait = 13; return; case 0x600109: adcWait = 40; return; case 0x60010d: mask = v; irqs(); return; case 0x60010f: serving &= v; irqs(); return; default: return; }
}
void PhattMachine::w16 (uint32_t a, uint16_t v) { a &= 0xffffff; if (a >= 0xff0000) { ram[a & 0xffff] = uint8_t (v >> 8); ram[(a + 1) & 0xffff] = uint8_t (v); return; } if (a >= 0x800000 && a < 0x800400) { sndWrite ((a & 0x3ff) >> 1, v); return; } if (a >= 0xa00000 && a < 0xa10000) { filterWrite (a, v, 0xffff); return; } if (a == 0x600102) control = v; }
//--- a toda velocidad y sin sonido
void PhattMachine::boot() { float o[6]; silent = true; for (int i = 0; i < 9 * 39294; ++i) { tick (o); if ((i & 1023) == 0 && preset() >= 0) break; } for (int i = 0; i < 6000; ++i) tick (o); silent = false; }
void PhattMachine::factoryMemory()
{
    // las dos teclas de CURSOR al encender abren el diagnostico; un paso atras en el dial da la 13, y ENTER la confirma dos veces
    float o[6]; auto run = [&] (double s) { for (long i = 0; i < long (s * kRate); ++i) tick (o); }; silent = true; ram.fill (0); reset(); key (Left, true); key (Right, true); run (2); key (Left, false); key (Right, false); run (0.6);
    for (int i = 0; i < 16 && line (1).rfind ("13", 0) != 0; ++i) { turn (1); run (0.4); } for (int i = 0; i < 2; ++i) { key (Enter, true); run (0.08); key (Enter, false); run (0.5); } run (3); reset(); boot();
}
std::string PhattMachine::line (int y) const { std::string s; for (int i = 0; i < 16; ++i) { const uint8_t c = lcd.ddram[size_t ((y ? 0x40 : 0) + i)]; s += c >= 32 && c < 127 ? char (c) : c == 0 ? ' ' : '?'; } return s; }
int PhattMachine::preset() const { const auto a = line (0), b = line (1); if (a[0] != 'C' || a.find ("Vol") == std::string::npos) return -1; int n = 0; for (size_t i = 0; i < 3; ++i) { if (b[i] < '0' || b[i] > '9') return -1; n = n * 10 + b[i] - '0'; } // el numero de banco es un caracter dibujado por el sistema: 0 a 4
    static constexpr uint8_t digit[5][3] = { { 0x08, 0x14, 0x14 }, { 0x08, 0x18, 0x08 }, { 0x1c, 0x04, 0x1c }, { 0x1c, 0x04, 0x0c }, { 0x14, 0x14, 0x1c } }; const uint8_t c = lcd.ddram[0x43]; if (c < 16) for (int k = 0; k < 5; ++k) if (std::equal (digit[k], digit[k] + 3, &lcd.cgram[size_t (c & 7) * 8])) return n + k * 128;
    return n;
}
std::string PhattMachine::presetName (int n) const { if (! ready() || n < 0 || n >= kPresets) return {}; const size_t at = n < 256 ? 0x355b8 + size_t (n) * 132 : 0x24db8 + size_t (n - 256) * 132; std::string s; for (size_t i = 0; i < 12; ++i) { const uint8_t c = os[at + i]; s += c >= 32 && c < 127 ? char (c) : ' '; } while (! s.empty() && s.back() == ' ') s.pop_back(); return s; }
void PhattMachine::goTo (int n) { n = std::clamp (n, 0, kPresets - 1); for (int b : { 0xb0, 0, 0, 0xb0, 32, n >> 7, 0xc0, n & 127 }) midi (uint8_t (b)); }
int PhattMachine::sounding() const { int n = 0; for (auto& v : voices) n += v.level > 0; return n; }
//--- chip G
static uint32_t gainOf (uint16_t l) { const uint32_t e = l >> 9 & 7, m = l & 0x1ff; return e ? (0x200 | m) << (e - 1) : m; }
void PhattMachine::step (Voice& v)
{
    const bool back = v.pitch >> 17 & 1; const int32_t whole = int32_t (v.pitch << 14) >> 26; const uint32_t p = uint32_t (v.frac & 0xfff) + (v.pitch & 0xfff); v.frac = p & 0xfff; v.addr = (v.addr + uint32_t (whole) + (p >> 12)) & 0xffffff;
    if (back ? v.addr < v.loopEnd && v.loopEnd < v.loopStart : v.addr > v.loopEnd && v.loopEnd >= v.loopStart) v.addr = (v.addr - (v.loopEnd - v.loopStart)) & 0xffffff;
}
int32_t PhattMachine::sample (const Voice& v) const
{
    const auto* k = KERNELS[v.pitch >> 21 & 7]; const int32_t f = v.frac & 0xfff; int64_t acc = 0;
    for (int j = 0; j < 8; ++j) { const int32_t u = j <= 3 ? ((3 - j) << 12) + f : ((j - 3) << 12) - f, a = u >> 7, w = u & 127, k1 = a < 128 ? k[a + 1] : 0; acc += int64_t (waves[(v.addr + 1 + uint32_t (j)) & 0x3fffff]) * (k[a] + (((k1 - k[a]) * w) >> 7)); }
    return std::clamp (int32_t (acc >> 16), -65536, 65535);
}
uint16_t PhattMachine::sndRead (uint32_t o) { if ((o & 15) == 12) { auto& v = voices[o >> 4]; const auto d = waves.empty() ? uint16_t (0) : uint16_t (waves[(v.addr + 4) & 0x3fffff]); if (v.pitch >> 18 & 1) step (v); return d; } return regs[o]; }
void PhattMachine::sndWrite (uint32_t o, uint16_t d)
{
    regs[o] = d; const uint32_t n = o >> 4, r = o & 15; auto& v = voices[n]; auto l = [&] (uint32_t w) { return uint32_t (regs[n * 16 + w]) << 16 | regs[n * 16 + w + 1]; };
    switch (r) { case 0: case 1: v.addr = l (0) & 0xffffff; v.frac = 0; break; case 2: case 3: v.pitch = l (2); break; case 4: case 5: v.env = l (4); if (r == 5 && v.env >> 9 & 1) v.level = v.env >> 12 & 0xfff; break; case 8: case 9: v.loopStart = l (8) & 0xffffff; break; case 10: case 11: v.loopEnd = ~l (10) & 0xffffff; break; default: break; }
}
//--- chip H. Por voz: +00 +10 +20 polos y +04 +14 +24 ceros de cada seccion (dos posiciones del corte), +08..+0e la vacian, +30/32 volumen ya, +3c corte ya, +3e y +7c corte al que va, +70/72 volumen al que va, +7b salidas (0-2 y 3-5) y modos
float PhattMachine::level (float code)      // la tabla medida en el chip: 16 codigos por octava y recta al final; aqui el codigo puede llevar decimales
{
    code = std::clamp (code, 0.0f, 255.0f); const float c = code + 1; if (c >= 224) return (c - 192) * 4096; const int e = int (c) >> 4; return e ? (c - float (e * 16) + 16) * float (1 << (e - 1)) : c;
}
uint16_t PhattMachine::filterRead (uint32_t a) const
{
    const auto& f = filters[size_t ((a >> 12 & 1) << 4 | (a >> 7 & 15))]; const uint32_t r = a & 0x7e; switch (r) { case 0x34: return uint16_t (f.gain[0] * 256); case 0x36: return uint16_t (f.gain[1] * 256); case 0x3a: case 0x7a: return uint16_t (f.flags << 8 | f.flags); default: return f.w[r >> 1]; }
}
void PhattMachine::filterWrite (uint32_t a, uint16_t v, uint16_t m)
{
    const int s = int ((a >> 12 & 1) << 4 | (a >> 7 & 15)); auto& f = filters[size_t (s)]; const uint32_t r = a & 0x7e; auto& w = f.w[r >> 1]; w = uint16_t ((w & ~m) | (v & m)); const uint8_t hi = uint8_t (w >> 8), any = uint8_t (m & 0xff ? v & 0xff : v >> 8);
    if (r < 0x30) { if ((r & 15) >= 8) { auto& q = tones[size_t (voiceOf()[size_t (s)])].s[r >> 4]; q.z1 = q.z2 = 0; } return; }
    switch (r)
    {
        case 0x30: case 0x32: { const int i = r == 0x32; f.gain[i] = f.gainTo[i] = hi; if (hi == 0) tones[size_t (voiceOf()[size_t (s)])].vol[i] = 0; break; } case 0x3c: f.cut = hi; break; case 0x3e: case 0x7c: f.cutTo = any; break;
        case 0x70: f.gainTo[0] = any; break; case 0x72: f.gainTo[1] = any; break; case 0x7a: if (m & 0xff) f.flags = uint8_t (v); break; default: break;
    }
}
// coeficientes de una voz; el corte y el paso a 1/D los lleva la posicion de dos voces antes (el chip va en cadena)
void PhattMachine::design (int voice)
{
    const auto& f = filters[size_t (slotOf (voice))]; auto& before = filters[size_t (slotOf ((voice + 30) & 31))]; auto& t = tones[size_t (voice)]; const float x = before.cut / 255.0f; const bool open = before.flags & 0x80;
    auto pair = [&] (size_t at, float& f2, float& b2) { const uint16_t p = f.w[at], q = f.w[at + 1]; auto mix = [x] (int a, int b) { return float (a) + float (b - a) * x; }; b2 = level (mix (p >> 8, q >> 8)) / 262144.0f; f2 = level (mix (p & 255, q & 255)) / 65536.0f; };
    for (size_t i = 0; i < 3; ++i)
    {
        float f2, b2; auto& s = t.s[i]; pair (i * 8, f2, b2); s.g = i == 0 || ! open ? f2 : 1.0f; s.a1 = 2 - f2 - b2; s.a2 = 1 - b2; pair (i * 8 + 2, f2, b2); if (i == 2 && (f.flags & 0x40)) { t.gain = f2; f2 = b2 = 1; } else if (i == 2) t.gain = 1; s.b1 = 2 - f2 - b2; s.b2 = 1 - b2;
    }
}
void PhattMachine::tick (float* o)
{
    for (debt += 10000000.0 / kRate; debt > 0;) debt -= cpu.step();
    if ((ms += 1000.0 / kRate) >= 1) { ms -= 1; raise (0); } if ((eng += engineHz / kRate) >= 1) { eng -= 1; raise (1); }
    if (dialWait > 0) --dialWait; else if (dial != 0) { static constexpr uint8_t order[4] = { 0, 1, 3, 2 }; int i = 0; while (order[i] != phase) ++i; i = (i + (dial > 0 ? 1 : 3)) & 3; phase = order[i]; dial += dial > 0 ? -1 : 1; dialWait = std::abs (dial) > 8 ? 220 : 800; raise (2); }
    if (adcWait > 0 && --adcWait == 0) raise (3); if (midiGlow > 0) --midiGlow; if (rxWait > 0) --rxWait; else if (! rx.empty() && ! (waiting >> 6 & 1)) { rxByte = rx.front(); rx.pop_front(); rxWait = 12; if (rxByte < 0xf8) midiGlow = 1500; raise (6); } if (txWait > 0 && --txWait == 0) raise (5);
    for (int i = 0; i < 6; ++i) o[i] = 0; ++turnNow; const bool dsp = ! silent && ! waves.empty();
    if (dsp) for (int n = turnNow & 7; n < 32; n += 8)
    {
        // cada 8 muestras: corte y volumen se acercan a donde los manda el sistema (que los cambia unas 200 veces por segundo)
        auto& f = filters[size_t (slotOf (n))]; auto& t = tones[size_t (n)]; f.cut += (f.cutTo - f.cut) * 0.10f; for (int i = 0; i < 2; ++i) { f.gain[i] += (f.gainTo[i] - f.gain[i]) * 0.10f; if (std::abs (f.gain[i] - f.gainTo[i]) < 0.02f) f.gain[i] = f.gainTo[i]; const float to = f.gain[i] < 0.5f ? 0.0f : level (f.gain[i]) / 262144.0f; t.volStep[i] = (to - t.vol[i]) / 8; }
        design (n);
    }
    for (int n = 0; n < 32; ++n)
    {
        auto& v = voices[size_t (n)]; const uint16_t to = v.env >> 12 & 0xfff; if (v.level != to) { const int32_t rate = int32_t (v.env << 23) >> 23, d = rate ? std::abs (rate) : 1; int32_t q = v.level; q = q < to ? std::min<int32_t> (q + d, to) : std::max<int32_t> (q - d, to); v.level = uint16_t (q); }
        if (dsp)
        {
            auto& t = tones[size_t (n)]; float x = v.level ? float ((int64_t (sample (v)) * gainOf (v.level)) >> 16) : 0.0f; const bool rings = v.level || std::abs (t.s[0].z1) + std::abs (t.s[1].z1) + std::abs (t.s[2].z1) > 0.01f;
            if (rings)
            {
                for (auto& s : t.s) { const float w = std::clamp (s.g * x + s.a1 * s.z1 - s.a2 * s.z2, -65536.0f, 65535.0f); x = w - s.b1 * s.z1 + s.b2 * s.z2; s.z2 = s.z1; s.z1 = w; }
                x *= t.gain; const uint8_t out = filters[size_t (slotOf (n))].flags; const int l = out & 7, r = out >> 3 & 7; o[l < 6 ? l : l - 6] += x * t.vol[0]; o[r < 6 ? r : r - 6] += x * t.vol[1];
            }
            t.vol[0] += t.volStep[0]; t.vol[1] += t.volStep[1];
        }
        if (! (v.pitch >> 18 & 1)) step (v);
    }
    const float g = volume.load(), k = g * g * 0.6f / 32768.0f; for (int i = 0; i < 6; ++i) { const float x = o[i] * k; dc[i] = x - dcIn[i] + 0.9995f * dc[i]; dcIn[i] = x; o[i] = std::abs (dc[i]) < 1e-9f ? (dc[i] = 0) : dc[i]; }
}
}
