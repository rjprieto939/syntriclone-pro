#include <cctype>
#include "TritonMachine.h"
namespace rom90
{
void TritonMachine::loadSystem (const std::array<std::vector<uint8_t>, 6>& p) { static constexpr size_t at[6] = { 0, 0x8000, 0, 0xc0000, 0x1c0000, 0x2c0000 }; std::fill (flash.begin(), flash.end(), (uint8_t) 0xff); for (size_t i = 0; i < 6; ++i) { auto& to = i < 2 ? rom : flash; std::copy (p[i].begin(), p[i].begin() + (long) std::min (p[i].size(), to.size() - at[i]), to.begin() + (long) at[i]); } findEffects(); }
// lo que la maquina conserva apagada: la flash de datos (1 MB) y la EEPROM
std::vector<uint8_t> TritonMachine::memory() const { std::vector<uint8_t> v (flash.begin() + 0x300000, flash.end()); for (uint16_t e : eeprom) { v.push_back ((uint8_t) (e >> 8)); v.push_back ((uint8_t) e); } return v; }
bool TritonMachine::setMemory (const std::vector<uint8_t>& m) { if (m.size() != 0x100200) return false; std::copy (m.begin(), m.begin() + 0x100000, flash.begin() + 0x300000); for (size_t i = 0; i < 256; ++i) eeprom[i] = (uint16_t) (m[0x100000 + i * 2] << 8 | m[0x100001 + i * 2]); return true; }
namespace { struct Out { std::vector<uint8_t>& v; void operator() (const void* p, size_t n) { const auto* q = static_cast<const uint8_t*> (p); v.insert (v.end(), q, q + n); } }; struct In { const std::vector<uint8_t>& v; size_t at; bool ok = true; void operator() (void* p, size_t n) { if (at + n > v.size()) { ok = false; return; } std::memcpy (p, v.data() + at, n); at += n; } }; constexpr uint8_t kMark[8] = { 'T', 'R', 'I', 'T', 'O', 'N', '0', '1' }; }
void TritonMachine::saveState (std::vector<uint8_t>& out) const
{
    // foto completa: memoria, procesador y chips (las voces que suenan se apagan solas al volver)
    auto& m = const_cast<TritonMachine&> (*this); out.assign (kMark, kMark + 8); Out f { out }; const auto mem = memory(); f (mem.data(), mem.size()); f (dram.data(), dram.size()); f (lcd.data(), lcd.size()); f (tgl.data(), tgl.size() * 2); f (vreg.data(), sizeof vreg); f (&pa, 4); f (&pe, 2); f (&scuMode, 4); f (&scuCmd, 1); f (led.data(), 8); for (auto& s : slot) { f (&s.table, 4); f (&s.none, 1); f (&s.entry, 4); } f (&fxBase, 4); m.coreState ([&] (void* p, size_t n) { f (p, n); });
}
bool TritonMachine::loadState (const std::vector<uint8_t>& in)
{
    if (in.size() < 0x1100000 || std::memcmp (in.data(), kMark, 8) != 0) return false; reset(); In f { in, 8 }; std::vector<uint8_t> mem (0x100200); f (mem.data(), mem.size()); setMemory (mem); f (dram.data(), dram.size()); f (lcd.data(), lcd.size()); f (tgl.data(), tgl.size() * 2); f (vreg.data(), sizeof vreg); f (&pa, 4); f (&pe, 2); f (&scuMode, 4); f (&scuCmd, 1); f (led.data(), 8); for (auto& s : slot) { f (&s.table, 4); f (&s.none, 1); f (&s.entry, 4); } f (&fxBase, 4); coreState ([&] (void* p, size_t n) { f (p, n); }); ++lcdSerial; if (! f.ok) reset(); return f.ok;
}
void TritonMachine::sound (int bank, int n, bool combi)
{
    static constexpr int kBank[7] = { BankA, BankB, BankC, BankD, BankE, BankF, BankG }, kDigit[10] = { N0, N1, N2, N3, N4, N5, N6, N7, N8, N9 }; script.clear(); scriptWait = 0;
    if (! lamp (combi ? 0x01 : 0x02)) type (combi ? Combi : Prog, 260); type (Exit, 60); type (kBank[bank % 7], 160); if (n >= 100) type (kDigit[n / 100 % 10], 30); if (n >= 10) type (kDigit[n / 10 % 10], 30); type (kDigit[n % 10], 30); type (Enter, 60);
}
// nombres: los programas y combinaciones viven seguidos en la memoria de datos
std::string TritonMachine::soundName (int bank, int n, bool combi)
{
    const uint32_t size = combi ? 448 : 540, a = (combi ? 0x36b258u : 0x303e58u) + (uint32_t) (bank * 128 + n) * size; std::string t; if (a + 16 > flash.size()) return t; for (uint32_t i = 0; i < 16; ++i) { const char c = (char) flash[a + i]; t += c >= 32 && c < 127 ? c : ' '; } return t;
}

// disquete FAT12 de 1,44 MB
std::vector<uint8_t> Fdc::makeDisk (const std::vector<std::pair<std::string, std::vector<uint8_t>>>& files, std::vector<std::string>& skipped)
{
    std::vector<uint8_t> d (1474560, 0); static constexpr uint8_t boot[62] = { 0xeb, 0x3c, 0x90, 'X', 'S', 'T', 'U', 'D', 'I', 'O', ' ', 0, 2, 1, 1, 0, 2, 0xe0, 0, 0x40, 0x0b, 0xf0, 9, 0, 18, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x29, 0x26, 0x12, 0x27, 0x20, 'T', 'R', 'I', 'T', 'O', 'N', ' ', ' ', ' ', ' ', ' ', 'F', 'A', 'T', '1', '2', ' ', ' ', ' ' }; std::copy (std::begin (boot), std::end (boot), d.begin()); d[510] = 0x55; d[511] = 0xaa;
    std::vector<uint16_t> fat (2849, 0); fat[0] = 0xff0; fat[1] = 0xfff; size_t next = 2, entry = 0;
    for (auto& [name, data] : files)
    {
        const size_t need = std::max<size_t> (1, (data.size() + 511) / 512); if (next + need > fat.size() || entry >= 224) { skipped.push_back (name); continue; } uint8_t* e = &d[19 * 512 + entry++ * 32]; std::memset (e, ' ', 11); const auto dot = name.find_last_of ('.'); auto put = [] (uint8_t* to, const std::string& s, size_t n) { size_t k = 0; for (char c : s) { if (k >= n) break; const auto u = (unsigned char) c; if (std::isalnum (u) || c == '_' || c == '-') to[k++] = (uint8_t) std::toupper (u); else if (c == ' ') to[k++] = '_'; } }; put (e, name.substr (0, dot), 8); if (dot != std::string::npos) put (e + 8, name.substr (dot + 1), 3); if (e[0] == ' ') e[0] = 'X';
        e[11] = 0x20; e[24] = 0x9b; e[25] = 0x5d; e[26] = (uint8_t) next; e[27] = (uint8_t) (next >> 8); for (int i = 0; i < 4; ++i) e[28 + i] = (uint8_t) (data.size() >> (8 * i)); std::copy (data.begin(), data.end(), d.begin() + (long) ((33 + next - 2) * 512)); for (size_t i = 0; i < need; ++i) fat[next + i] = (uint16_t) (i + 1 == need ? 0xfff : next + i + 1); next += need;
    }
    for (size_t i = 0; i < fat.size(); ++i) { const size_t o = 512 + i * 3 / 2; for (size_t c = 0; c < 2; ++c) { uint8_t* p = &d[o + c * 9 * 512]; if (i & 1) { p[0] = (uint8_t) (p[0] | fat[i] << 4); p[1] = (uint8_t) (fat[i] >> 4); } else { p[0] = (uint8_t) fat[i]; p[1] = (uint8_t) (p[1] | fat[i] >> 8); } } } return d;
}
std::vector<std::pair<std::string, std::vector<uint8_t>>> Fdc::list (const std::vector<uint8_t>& d)
{
    std::vector<std::pair<std::string, std::vector<uint8_t>>> out; if (d.size() < 737280) return out; const auto w = [&] (size_t a) { return (size_t) (d[a] | d[a + 1] << 8); }; const size_t per = d[13], res = w (14), fats = d[16], roots = w (17), fatSize = w (22); if (per == 0 || fats == 0 || w (11) != 512) return out; const size_t root = (res + fats * fatSize) * 512, data = root + roots * 32;
    for (size_t i = 0; i < roots && root + i * 32 + 32 <= d.size(); ++i) { const uint8_t* e = &d[root + i * 32]; if (e[0] == 0) break; if (e[0] == 0xe5 || (e[11] & 0x18) != 0) continue; std::string n, x; for (int k = 0; k < 8; ++k) if (e[k] > 32) n += (char) e[k]; for (int k = 8; k < 11; ++k) if (e[k] > 32) x += (char) e[k]; size_t c = e[26] | (size_t) e[27] << 8, size = (size_t) e[28] | (size_t) e[29] << 8 | (size_t) e[30] << 16 | (size_t) e[31] << 24; if (size > d.size()) continue; std::vector<uint8_t> f; for (int guard = 0; f.size() < size && c >= 2 && c < 0xff0 && guard < 3000; ++guard) { const size_t a = data + (c - 2) * per * 512; if (a + per * 512 > d.size()) break; f.insert (f.end(), d.begin() + (long) a, d.begin() + (long) (a + per * 512)); const size_t o = res * 512 + c * 3 / 2; const size_t v = w (o); c = c & 1 ? v >> 4 : v & 0xfff; } f.resize (std::min (size, f.size())); out.emplace_back (x.empty() ? n : n + "." + x, std::move (f)); }
    return out;
}
}
