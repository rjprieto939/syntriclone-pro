#include "Dx100Machine.h"
#include "ymfm/ymfm_opm.h"

namespace rom90
{
struct Dx100Machine::Fm final : public ymfm::ymfm_interface { ymfm::ym2164 chip { *this }; };
Dx100Machine::Dx100Machine() : fm (std::make_unique<Fm>())
{
    keys.fill (0xff);
    cpu.read = [this] (uint16_t a) { return rd (a); }; cpu.write = [this] (uint16_t a, uint8_t v) { wr (a, v); };
    cpu.in2 = [this] { return uint8_t (0x08 | (pedal ? 0x40 : 0)); };
    cpu.out2 = [this] (uint8_t v) { led = ! (v & 1); };
    cpu.in6 = [this] { return uint8_t ((p6 & 0x6f) | (adcBusy <= 0 ? 0x10 : 0)); }; cpu.out6 = [this] (uint8_t v) { p6 = v; };
    cpu.in5 = [this] { return p6 & 0x20 ? uint8_t (0) : keys[p6 & 15]; };
    cpu.setSerialByteCycles (int (7159090.0 / 8 / 3125));
}
Dx100Machine::~Dx100Machine() = default;
bool Dx100Machine::loadRom (const std::vector<uint8_t>& os) { if (os.size() != 0x8000) return false; rom = os; reset(); return true; }
static constexpr size_t kVoices = 19872, kVoiceSize = 67;
void Dx100Machine::lend (int v)
{
    static_assert (kVoiceSize <= 128); if (! ready() || v < 0 || v > 191) return; giveBack(); auto* d = nvram.data() + 23 * kVoiceSize; std::copy (d, d + kVoiceSize, kept.begin()); keptAt = nvram[0x739 + 95]; lent = true;
    for (size_t i = 0; i < kVoiceSize; ++i) d[i] = rom[kVoices + size_t (v) * kVoiceSize + i]; nvram[0x739 + 95] = 23; nvram[0x72f] = nvram[0x730] = nvram[0x731] = 1; for (uint8_t b : { 0xc0, 0, 0xc0, 119 }) cpu.serialIn (b);      // si ya esta en la D24 no la vuelve a leer: antes, otra
}
void Dx100Machine::giveBack() { if (! lent) return; lent = false; std::copy (kept.begin(), kept.begin() + kVoiceSize, nvram.begin() + 23 * kVoiceSize); nvram[0x739 + 95] = keptAt; }
std::string Dx100Machine::voiceName (int v) const { std::string s; if (ready() && v >= 0 && v < 192) for (size_t i = 0; i < 10; ++i) s += char (rom[kVoices + size_t (v) * kVoiceSize + 57 + i]); while (! s.empty() && s.back() == ' ') s.pop_back(); return s; }
void Dx100Machine::factoryMemory()
{
    nvram.fill (0); for (size_t i = 0; i < 24 * kVoiceSize; ++i) nvram[i] = rom[kVoices + i]; for (size_t i = 0; i < 96; ++i) nvram[0x739 + i] = uint8_t (i);
    nvram[0x72e] = 64;                                           // afinacion maestra al centro
    nvram[0x72f] = nvram[0x730] = nvram[0x731] = nvram[0x734] = 1; // MIDI, cambios de programa, OMNI y sistema exclusivo
    nvram[0x717] = 2; nvram[0x71c] = 1; nvram[0x71e] = 50;       // PITCH BEND 2 semitonos, pedal, rueda de modulacion
}
void Dx100Machine::reset() { p6 = 0; adcBusy = 0; debt = 0; lcd.reset(); fm->chip.reset(); cpu.reset(); }
uint8_t Dx100Machine::rd (uint16_t a)
{
    if (a >= 0x8000) return rom[size_t (a - 0x8000)]; if (a >= 0x0800 && a < 0x1000) return nvram[size_t (a - 0x800)]; if (a >= 0x1000 && a < 0x1800) return work[size_t (a - 0x1000)];
    if (a == 0x2000 || a == 0x2001) return lcd.read (a & 1); if (a == 0x2800) return adc; if (a == 0x3800 || a == 0x3801) return fm->chip.read (a & 1); return 0;
}
void Dx100Machine::wr (uint16_t a, uint8_t v)
{
    if (a >= 0x0800 && a < 0x1000) nvram[size_t (a - 0x800)] = v; else if (a >= 0x1000 && a < 0x1800) work[size_t (a - 0x1000)] = v;
    else if (a == 0x2000 || a == 0x2001) lcd.write (a & 1, v); else if (a == 0x3000) { adcNext = analog[v & 7]; adcBusy = 64; } else if (a == 0x3800 || a == 0x3801) fm->chip.write (a & 1, v);
}
void Dx100Machine::tick (float* lr)
{
    for (debt += 16; debt > 0;) { const int n = cpu.step(); debt -= n; if (adcBusy > 0 && (adcBusy -= n) <= 0) adc = adcNext; }
    ymfm::ym2164::output_data o; fm->chip.generate (&o); lr[0] = float (o.data[0]) / 32768.0f; lr[1] = float (o.data[1]) / 32768.0f;
}
std::string Dx100Machine::text() const { std::string s; for (int i = 0; i < 16; ++i) { const uint8_t c = lcd.ddram[size_t (i < 8 ? i : 0x40 + i - 8)]; s += c >= 32 && c < 127 ? char (c) : ' '; } return s; }
}
