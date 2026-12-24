#include "D50Data.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

namespace xs50
{
//==============================================================================
bool PcmRom::loadPcm (const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, std::string& error)
{
    std::vector<uint8_t> all;
    auto half = [] (const std::vector<uint8_t>& r) -> std::vector<uint8_t>
    {
        if (r.size() == 262144) return r;
        if (r.size() == 524288 && std::equal (r.begin(), r.begin() + 262144, r.begin() + 262144))
            return std::vector<uint8_t> (r.begin(), r.begin() + 262144);
        return {};
    };
    if (b.empty() && a.size() == 524288 && ! std::equal (a.begin(), a.begin() + 262144, a.begin() + 262144))
        all = a;   // las dos ROM en un solo archivo
    else
    {
        const auto ha = half (a), hb = half (b);
        if (ha.empty() || hb.empty()) { error = "Las ROM de PCM deben ser IC30 (A) e IC29 (B), de 256 o 512 KB"; return false; }
        all = ha;
        all.insert (all.end(), hb.begin(), hb.end());
    }
    samples.assign (all.size() / 2, 0.0f);
    for (size_t i = 0; i < samples.size(); ++i)
    {
        const uint32_t e = all[i * 2], o = all[i * 2 + 1];
        const uint32_t mag = (((o >> 6) & 1u) << 13) | ((e & 0x7fu) << 6) | (o & 0x3fu);
        const float v = (float) std::exp2 (((double) mag - 16383.0) / 1024.0);
        samples[i] = (e & 0x80u) ? -v : v;
    }
    return true;
}

bool PcmRom::loadProgram (const std::vector<uint8_t>& program, std::string& error)
{
    static const char* kFirst = "MarmbaVibes Xylo1 ";
    const auto it = std::search (program.begin(), program.end(), kFirst, kFirst + std::strlen (kFirst));
    if (program.size() < 0x8000 || it == program.end()) { error = "No es el sistema del D-50 (no encuentro la tabla de sonidos)"; return false; }
    const size_t base = (size_t) (it - program.begin());
    if (base + 0x380 + 100 > program.size()) { error = "Sistema del D-50 incompleto"; return false; }
    waves.clear();
    for (int i = 0; i < 100; ++i)
    {
        PcmWave w;
        w.name.assign ((const char*) &program[base + (size_t) i * 6], 6);
        while (! w.name.empty() && w.name.back() == ' ') w.name.pop_back();
        const uint8_t code = program[base + 0x300 + (size_t) i];
        const uint8_t st = program[base + 0x380 + (size_t) i];
        w.loop = (code & 8) != 0;
        w.length = 0x800u << (code & 7);
        w.start = (uint32_t) (st - 0x40) * 0x800u;
        if (st < 0x40 || w.start + w.length > 262144) { error = "Tabla de sonidos del D-50 no valida"; waves.clear(); return false; }
        waves.push_back (w);
    }
    // version
    version = "D-50";
    for (size_t i = 0; i + 16 < program.size(); ++i)
        if (std::memcmp (&program[i], "D-50    Ver ", 12) == 0) { version = "D-50 " + std::string ((const char*) &program[i + 8], 8); break; }
    return true;
}

//==============================================================================
static const char kChars[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz1234567890-";

char Patch::decode (uint8_t c) { return kChars[c & 63]; }
uint8_t Patch::encode (char c)
{
    const char* p = std::strchr (kChars, c);
    return (p != nullptr && c != 0) ? (uint8_t) (p - kChars) : 0;
}
std::string Patch::name() const
{
    std::string s;
    for (int i = 0; i < 18; ++i) s += decode (get (PATCH, pc::name + i));
    return s;
}
void Patch::setName (const std::string& s)
{
    for (int i = 0; i < 18; ++i) at (PATCH, pc::name + i) = encode (i < (int) s.size() ? s[(size_t) i] : ' ');
}
std::string Patch::toneName (bool upper) const
{
    std::string s;
    for (int i = 0; i < 10; ++i) s += decode (get (upper ? UCOM : LCOM, tc::name + i));
    return s;
}
void Patch::setToneName (bool upper, const std::string& s)
{
    for (int i = 0; i < 10; ++i) at (upper ? UCOM : LCOM, tc::name + i) = encode (i < (int) s.size() ? s[(size_t) i] : ' ');
}

//==============================================================================
std::vector<Patch> parseSysex (const std::vector<uint8_t>& syx, std::string& info)
{
    // junta todos los DT1 del D-50 en una memoria por direccion (direcciones de 3 x 7 bits)
    std::map<uint32_t, uint8_t> mem;
    size_t i = 0;
    int messages = 0;
    while (i < syx.size())
    {
        if (syx[i] != 0xF0) { ++i; continue; }
        size_t end = i + 1;
        while (end < syx.size() && syx[end] != 0xF7) ++end;
        if (end >= syx.size()) break;
        // F0 41 dev 14 12 a1 a2 a3 data... sum F7
        if (end - i >= 10 && syx[i + 1] == 0x41 && syx[i + 3] == 0x14 && (syx[i + 4] == 0x12 || syx[i + 4] == 0x42))
        {
            uint32_t addr = ((uint32_t) syx[i + 5] << 14) | ((uint32_t) syx[i + 6] << 7) | syx[i + 7];
            for (size_t k = i + 8; k + 1 < end; ++k) mem[addr++] = syx[k];
            ++messages;
        }
        i = end + 1;
    }
    std::vector<Patch> out;
    auto grab = [&] (uint32_t base, Patch& p)
    {
        int found = 0;
        for (uint32_t k = 0; k < 448; ++k)
        {
            const auto f = mem.find (base + k);
            if (f != mem.end()) { p.d[k] = f->second; ++found; }
        }
        return found == 448;
    };
    const uint32_t bankBase = 2u << 14;   // 02 00 00: memoria de patches 1-64
    for (int n = 0; n < 64; ++n)
    {
        Patch p;
        if (grab (bankBase + (uint32_t) n * 448, p)) out.push_back (p);
    }
    if (out.empty())
    {
        Patch p;
        if (grab (0, p)) out.push_back (p);   // patch en edicion (00 00 00)
    }
    info = std::to_string (out.size()) + " patches (" + std::to_string (messages) + " mensajes)";
    return out;
}

static void appendDt1 (std::vector<uint8_t>& out, int dev, uint32_t addr, const uint8_t* data, size_t n)
{
    out.push_back (0xF0); out.push_back (0x41); out.push_back ((uint8_t) (dev & 0x0f)); out.push_back (0x14); out.push_back (0x12);
    const uint8_t a[3] = { (uint8_t) ((addr >> 14) & 0x7f), (uint8_t) ((addr >> 7) & 0x7f), (uint8_t) (addr & 0x7f) };
    int sum = a[0] + a[1] + a[2];
    for (auto v : a) out.push_back (v);
    for (size_t k = 0; k < n; ++k) { out.push_back (data[k] & 0x7f); sum += data[k] & 0x7f; }
    out.push_back ((uint8_t) ((128 - (sum & 127)) & 127));
    out.push_back (0xF7);
}

std::vector<uint8_t> buildBankSysex (const std::vector<Patch>& bank, int dev)
{
    std::vector<uint8_t> flat;
    for (size_t n = 0; n < 64; ++n)
    {
        const Patch p = n < bank.size() ? bank[n] : Patch {};
        flat.insert (flat.end(), p.d.begin(), p.d.end());
    }
    std::vector<uint8_t> out;
    const uint32_t base = 2u << 14;
    for (size_t off = 0; off < flat.size(); off += 256)
        appendDt1 (out, dev, base + (uint32_t) off, &flat[off], std::min<size_t> (256, flat.size() - off));
    return out;
}

std::vector<uint8_t> buildPatchSysex (const Patch& p, int dev)
{
    std::vector<uint8_t> out;
    for (size_t off = 0; off < 448; off += 64) appendDt1 (out, dev, (uint32_t) off, &p.d[off], 64);
    return out;
}

//==============================================================================
static const char* kKF[] = { "-1", "-1/2", "-1/4", "0", "1/8", "1/4", "3/8", "1/2", "5/8", "3/4", "7/8", "1", "5/4", "3/2", "2", "s1", "s2" };
static const char* kNotes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
static std::string note (int midi) { return std::string (kNotes[((midi % 12) + 12) % 12]) + std::to_string (midi / 12 - 1); }
static std::string sgn (int v) { return (v > 0 ? "+" : "") + std::to_string (v); }

int paramMax (int block, int off)
{
    if (block == UP1 || block == UP2 || block == LP1 || block == LP2)
    {
        switch (off)
        {
            case pp::coarse: return 72;  case pp::fine: return 100; case pp::pitchKF: return 16; case pp::lfoMode: return 3;
            case pp::penvMode: return 2; case pp::bendMode: return 2; case pp::waveform: return 1; case pp::pcmWave: return 99;
            case pp::pwVelo: case pp::pwAfter: case pp::tvfBiasLevel: case pp::tvfAfter: case pp::tvaAfter: return 14;
            case pp::pwLfoSel: case pp::tvfLfoSel: case pp::tvaLfoSel: return 5;
            case pp::tvfReso: return 30; case pp::tvfKF: return 14; case pp::tvfBiasPoint: case pp::tvaBiasPoint: return 127;
            case pp::tvfEnvDepthKF: case pp::tvfEnvTimeKF: case pp::tvaVeloFollow: case pp::tvaTimeKF: return 4;
            case pp::tvfEnd: case pp::tvaEnd: return 1;
            case pp::tvaBiasLevel: return 12;
            default: return 100;
        }
    }
    if (block == UCOM || block == LCOM)
    {
        if (off < 10) return 63;
        switch (off)
        {
            case tc::structure: return 6; case tc::penvVelo: return 2; case tc::penvTimeKF: return 4;
            case tc::penvT1: case tc::penvT2: case tc::penvT3: case tc::penvT4: return 50;
            case tc::lfo1Wave: case tc::lfo2Wave: case tc::lfo3Wave: return 3;
            case tc::lfo1Sync: return 2; case tc::lfo2Sync: case tc::lfo3Sync: return 1;
            case tc::eqLowFreq: return 15; case tc::eqLowGain: case tc::eqHighGain: return 24; case tc::eqHighFreq: return 21; case tc::eqHighQ: return 8;
            case tc::chorusType: return 7; case tc::partialMute: return 3;
            default: return 100;
        }
    }
    if (off < 18) return 63;
    switch (off)
    {
        case pc::keyMode: return 8; case pc::splitPoint: return 60; case pc::portaMode: case pc::holdMode: return 2;
        case pc::uKeyShift: case pc::lKeyShift: return 48; case pc::benderRange: return 12; case pc::afterBend: return 24;
        case pc::outputMode: return 3; case pc::reverbType: return 31; case pc::chaseMode: return 2;
        case pc::midiTxCh: case pc::midiSepRxCh: return 16;
        default: return 100;
    }
}

std::string paramText (int block, int off, int v)
{
    static const char* lfoSel[] = { "+1", "-1", "+2", "-2", "+3", "-3" };
    static const char* lfoWave[] = { "TRI", "SAW", "SQU", "RND" };
    static const char* lowF[] = { "63", "74", "88", "105", "125", "150", "175", "210", "250", "300", "350", "420", "500", "600", "700", "840" };
    static const char* hiF[] = { "250", "300", "350", "420", "500", "600", "700", "840", "1.0k", "1.2k", "1.4k", "1.7k", "2.0k", "2.4k", "2.8k", "3.4k",
                                 "4.0k", "4.8k", "5.7k", "6.7k", "8.0k", "9.5k" };
    static const char* hiQ[] = { "0.3", "0.5", "0.7", "1.0", "1.4", "2.0", "3.0", "4.2", "6.0" };
    static const char* chorus[] = { "Chorus 1", "Chorus 2", "Flanger 1", "Flanger 2", "FB Chorus", "Tremolo", "Cho Trem", "Dimension" };
    static const char* keyMode[] = { "Whole", "Dual", "Split", "Separate", "Whole-S", "Dual-S", "Split-US", "Split-LS", "Separ-S" };
    auto bias = [] (int b) { return std::string (b < 64 ? "<" : ">") + note ((b & 63) + 33); };
    if (block == UP1 || block == UP2 || block == LP1 || block == LP2)
    {
        switch (off)
        {
            case pp::coarse: return note (v + 24);
            case pp::fine: return sgn (v - 50);
            case pp::pitchKF: return kKF[std::clamp (v, 0, 16)];
            case pp::lfoMode: { static const char* t[] = { "OFF", "(+)", "(-)", "A&L" }; return t[std::clamp (v, 0, 3)]; }
            case pp::penvMode: { static const char* t[] = { "OFF", "(+)", "(-)" }; return t[std::clamp (v, 0, 2)]; }
            case pp::bendMode: { static const char* t[] = { "OFF", "KF", "NORM" }; return t[std::clamp (v, 0, 2)]; }
            case pp::waveform: return v ? "SAW" : "SQU";
            case pp::pcmWave: return std::to_string (v + 1);
            case pp::pwVelo: case pp::pwAfter: case pp::tvfBiasLevel: case pp::tvfAfter: case pp::tvaAfter: return sgn (v - 7);
            case pp::pwLfoSel: case pp::tvfLfoSel: case pp::tvaLfoSel: return lfoSel[std::clamp (v, 0, 5)];
            case pp::tvfKF: return kKF[std::clamp (v, 0, 14)];
            case pp::tvfBiasPoint: case pp::tvaBiasPoint: return bias (v);
            case pp::tvfEnd: case pp::tvaEnd: return v ? "100" : "0";
            case pp::tvaVelo: return sgn (v - 50);
            case pp::tvaBiasLevel: return std::to_string (v - 12);
            default: return std::to_string (v);
        }
    }
    if (block == UCOM || block == LCOM)
    {
        if (off < 10) return std::string (1, Patch::decode ((uint8_t) v));
        switch (off)
        {
            case tc::structure: return std::to_string (v + 1);
            case tc::penvL0: case tc::penvL1: case tc::penvL2: case tc::penvSus: case tc::penvEnd: return sgn (v - 50);
            case tc::lfo1Wave: case tc::lfo2Wave: case tc::lfo3Wave: return lfoWave[std::clamp (v, 0, 3)];
            case tc::lfo1Sync: { static const char* t[] = { "OFF", "ON", "KEY" }; return t[std::clamp (v, 0, 2)]; }
            case tc::lfo2Sync: case tc::lfo3Sync: return v ? "ON" : "OFF";
            case tc::eqLowFreq: return lowF[std::clamp (v, 0, 15)];
            case tc::eqLowGain: case tc::eqHighGain: return sgn (v - 12);
            case tc::eqHighFreq: return hiF[std::clamp (v, 0, 21)];
            case tc::eqHighQ: return hiQ[std::clamp (v, 0, 8)];
            case tc::chorusType: return chorus[std::clamp (v, 0, 7)];
            case tc::partialMute: { static const char* t[] = { "--", "-2", "1-", "12" }; return t[std::clamp (v, 0, 3)]; }
            default: return std::to_string (v);
        }
    }
    if (off < 18) return std::string (1, Patch::decode ((uint8_t) v));
    switch (off)
    {
        case pc::keyMode: return keyMode[std::clamp (v, 0, 8)];
        case pc::splitPoint: return note (v + 36);
        case pc::portaMode: case pc::holdMode: { static const char* t[] = { "U", "L", "UL" }; return t[std::clamp (v, 0, 2)]; }
        case pc::uKeyShift: case pc::lKeyShift: return sgn (v - 24);
        case pc::uFine: case pc::lFine: return sgn (v - 50);
        case pc::afterBend: return sgn (v - 12);
        case pc::outputMode: case pc::reverbType: return std::to_string (v + 1);
        case pc::chaseMode: { static const char* t[] = { "UL", "ULL", "ULU" }; return t[std::clamp (v, 0, 2)]; }
        case pc::midiTxCh: return v == 0 ? "BAS" : std::to_string (v);
        case pc::midiSepRxCh: return v == 0 ? "OFF" : std::to_string (v);
        case pc::midiTxProg: return v == 0 ? "OFF" : std::to_string (v);
        default: return std::to_string (v);
    }
}
} // namespace xs50
