#include "Hr16Machine.h"
#include <cmath>

namespace rom90
{
Hr16Machine::Hr16Machine()
{
    keys.fill (0xff); cpu.code = [this] (uint16_t a) { return rom[size_t (a & 0x7fff)]; };
    cpu.readX = [this] (uint16_t a) -> uint8_t { if (a >= 0x8000) return nvram[size_t (a & 0x7fff)]; if (a == 0) { uint8_t d = 0xff; for (size_t i = 0; i < 6; ++i) if (! (matrix >> i & 1)) d &= keys[i]; return d; } if (a == 6 || a == 7) return lcd.read (a & 1); return 0xff; };
    cpu.writeX = [this] (uint16_t a, uint8_t v) { if (a >= 0x8000) nvram[size_t (a & 0x7fff)] = v; else if (a == 2) { cmd[size_t (count)] = v; if (++count == 5) { count = 0; command(); } } else if (a == 4) leds = v; else if (a == 6 || a == 7) lcd.write (a & 1, v); else if (a == 8) matrix = v; };
    cpu.latch = [this] (int p, uint8_t v) { if (p == 1) dac = uint8_t (~v); };
    cpu.pins = [this] (int p) -> uint8_t { if (p == 1) return 0xff; uint8_t r = 0xcf; if (! (slider.load() > dac)) r |= 0x10; if (! ((piezoLeft > 0 ? piezo : 0) > dac)) r |= 0x20; return r; };
}
bool Hr16Machine::loadRoms (const std::vector<uint8_t>& os, const std::vector<uint8_t>& u15, const std::vector<uint8_t>& u16)
{
    if (os.size() != 0x8000 || u15.size() != 0x80000 || u16.size() != 0x80000) return false; rom.resize (0x8000);
    for (size_t i = 0; i < 0x8000; ++i) { size_t l = 0; for (size_t b = 0; b < 8; ++b) if (i >> b & 1) l |= size_t (128) >> b; rom[(i & 0xff00) | l] = os[i]; }      // las 8 lineas bajas van cruzadas en la placa
    pcm = u16; pcm.insert (pcm.end(), u15.begin(), u15.end());
    // cada sonido acaba en tres marcas y el siguiente empieza en la pagina de despues; hay volcados girados 0x1100 bytes: se colocan solos
    static constexpr size_t N = 1 << 20; auto score = [&] (size_t turn) { int good = 0; for (size_t t = 0; t + 98 < 0x8000; ++t) { if (rom[t] != 0x1a || rom[t + 1] != 0xe3) continue; for (size_t i = 0; i < 40; ++i) { const size_t a = (size_t (rom[t + i * 2] << 8 | rom[t + i * 2 + 1]) * 16 + N - turn) % N; bool m = false; for (size_t k = 1; k <= 20; ++k) m = m || pcm[(a + N - k) % N] == 0x80; good += m; } break; } return good; };
    if (score (0x1100) > score (0)) { std::vector<uint8_t> t (N); for (size_t i = 0; i < N; ++i) t[(i + 0x1100) % N] = pcm[i]; pcm = std::move (t); }
    reset(); return true;
}
void Hr16Machine::factoryMemory() { nvram.fill (0); }
void Hr16Machine::reset() { count = 0; age = 0; matrix = leds = 0xff; for (auto& v : voices) v = {}; lcd.reset(); cpu.reset(); debt = 0; }
std::string Hr16Machine::line (int y) const { std::string s; for (int i = 0; i < 16; ++i) { const uint8_t c = lcd.ddram[size_t ((y ? 0x40 : 0) + i)]; s += c >= 32 && c < 127 ? char (c) : ' '; } return s; }
void Hr16Machine::command()
{
    // 16 bits: pagina de 16 bytes | 5 bits: afinacion (16 = original) | volumen: exponente y mantisa 8-15 | 3 bits: panorama, 1: salida, 4: tambor
    auto& v = voices[size_t (cmd[4] & 15)]; const int at = cmd[0] << 12 | cmd[1] << 4; if (at == 0 && cmd[3] >= 0xf0) { v.on = false; return; }
    v.on = true; v.at = at; v.pos = 0; v.shift = 8; v.inc = std::pow (2.0, ((cmd[2] & 31) - 16) / 12.0); v.level = float (cmd[3] & 15) / 16.0f * std::pow (2.0f, -float (cmd[3] >> 4)); if (cmd[3] >= 0xf0) v.level = 0;
    const float p = float (cmd[4] >> 5) / 6.0f; v.l = std::cos (p * 1.5707963f); v.r = std::sin (p * 1.5707963f); v.out2 = ! (cmd[4] & 16); v.a = fetch (v); v.b = fetch (v); ++hits; newHits |= uint16_t (1 << (cmd[4] & 15));
}
float Hr16Machine::fetch (Voice& v)      // 8 bits con signo; cada marca -128 baja un bit la escala: asi llegan a 16 bits
{
    if (! v.on || v.at >= int (pcm.size())) { v.on = false; return 0; } int s = int8_t (pcm[size_t (v.at++)]), marks = 0;
    while (s == -128) { if (++marks == 1 && v.shift > 0) --v.shift; if (marks >= 3 || v.at >= int (pcm.size())) { v.on = false; return 0; } s = int8_t (pcm[size_t (v.at++)]); } return float (s * (1 << v.shift)) / 32768.0f;
}
void Hr16Machine::tick (float* o)
{
    for (debt += 1000000.0 / kRate; debt > 0;) debt -= cpu.step(); if (piezoLeft > 0) --piezoLeft; if (++age % 40000 == 0) nvram[0x2c9] = 1;      // recibe las notas MIDI (MIDI/UTIL la trae apagada)
    float y[4] {};
    for (auto& v : voices) { if (! v.on && v.b == 0 && v.a == 0) continue; const float x = (v.a + (v.b - v.a) * float (v.pos)) * v.level; const int k = v.out2 ? 2 : 0; y[k] += x * v.l; y[k + 1] += x * v.r; for (v.pos += v.inc; v.pos >= 1; v.pos -= 1) { v.a = v.b; v.b = fetch (v); } }
    for (int i = 0; i < 4; ++i) { hp[i] += (y[i] - hp[i]) * 0.0009; o[i] = float (y[i] - hp[i]); }
}
}
