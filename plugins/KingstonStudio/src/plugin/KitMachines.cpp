// Los kits del usuario en la MPC3000 y en la SP-12 Turbo (los de la ASR-10 los hace AsrRiddim.cpp y los de la MPC60, su procesador)
#include "SamplerRiddims.h"
#include "Kits.h"
#include "MpcDisk.h"
#include "../../../common/SpInput.h"
#include <set>
namespace romwaves
{
// un sonido como lo samplea la SP-12: el filtro de entrada de la placa (esquema de la SP-1200, su hermana) y 27,5 kHz; los 12 bits los pone quien lo guarda
emu::Sample sampledBySp12 (const emu::Sample& s, double seconds)
{
    auto f = rid::fit (s, s.rate, seconds); std::vector<float> x (f.l.size()); for (size_t i = 0; i < x.size(); ++i) x[i] = (float) f.l[i] / 32768; x = xstudio::sampledBySp1200 (x, f.rate, 27500); float top = 1; for (float v : x) top = std::max (top, std::abs (v)); f.l.resize (x.size()); for (size_t i = 0; i < x.size(); ++i) f.l[i] = (int16_t) std::lround (x[i] / top * 32767); f.r.clear(); f.rate = 27500; return f;
}
bool mpc3000Kit (int kit, const juce::File& disk, juce::String& message, Where* where)
{
    if (! juce::isPositiveAndBelow (kit, (int) kits::all().size())) { message = "No encuentro ese kit"; return false; } const auto& k = kits::all()[(size_t) kit]; const juce::String title (juce::CharPointer_UTF8 (k.name.c_str()));
    mpcdisk::MpcProgram g; g.name = mpcdisk::MpcDisk::cleanName (title); float top = 0.01f; for (const auto& p : k.pads) top = std::max (top, p.gain); std::set<juce::String> names;
    for (const auto& p : k.pads)
    {
        const auto s = kits::load (p); if (s == nullptr) continue; const auto f = rid::fit (*s, 44100, 6.0); mpcdisk::MpcSound z; z.name = mpcdisk::MpcDisk::cleanName (juce::String (juce::CharPointer_UTF8 (p.name.c_str()))); for (int n = 2; ! names.insert (z.name).second; ++n) z.name = z.name.substring (0, 14) + juce::String (n); z.pcm.assign (f.l.begin(), f.l.end()); for (auto& v : z.pcm) v = (int16_t) juce::roundToInt ((float) v * p.gain / top); z.volume = 100;
        g.pads.push_back ({ p.pad, (int) g.sounds.size() }); if (where != nullptr) where->push_back ({ juce::String::charToString ((juce::juce_wchar) ('A' + p.pad / 16)) + juce::String (p.pad % 16 + 1).paddedLeft ('0', 2), z.name }); g.sounds.push_back (std::move (z));
    }
    mpcdisk::MpcDisk d; disk.deleteFile(); if (! d.open (disk, message) || ! d.addProgram (g, true, message) || ! d.save (message)) return false; message = "Kit " + title + ": " + juce::String ((int) g.sounds.size()) + " sonidos en los bancos A y B"; return true;
}
// 8 sonidos en sus dos bancos de 2,38 s: lo que da caracter al kit; el resto de la bateria ya la tiene en ROM
bool sp12Kit (int kit, std::vector<uint8_t>& mem, juce::String& message, Where* where)
{
    constexpr int kRate = 27500; constexpr size_t kRam = 0xa000, kBank = 65536; if (! juce::isPositiveAndBelow (kit, (int) kits::all().size()) || mem.size() < kRam + 0x40000) { message = "No pude preparar el kit"; return false; } const auto& k = kits::all()[(size_t) kit];
    struct Pick { const kits::Pad* p = nullptr; double seconds = 0; size_t bank = 6, from = 0, len = 0; }; std::vector<Pick> v; std::set<const kits::Pad*> used; const auto take = [&] (std::initializer_list<const char*> roles, double most) { for (const auto* r : roles) for (const auto& p : k.pads) if (p.role == r && used.count (&p) == 0 && ((! p.is ("voice") && ! p.is ("fx") && ! p.is ("synth")) || p.seconds < most * 1.7)) { used.insert (&p); v.push_back ({ &p, std::min ((double) p.seconds, most) }); return; } };
    take ({ "kick" }, 0.36); take ({ "snare" }, 0.3); take ({ "clap", "snare2" }, 0.28); take ({ "hat" }, 0.14); take ({ "bass" }, 0.62); take ({ "keys", "stab", "guitar", "gstab" }, 0.45); take ({ "shout", "voice", "synth", "gstab", "fx" }, 0.5);
    // el loop: un compas que quepa en un banco; si todos son largos, medio compas del mas corto
    const kits::Pad* loop = nullptr; double bar = 1e9; for (const auto& p : k.pads) if (p.is ("loop")) { const double one = p.seconds / std::max (0.5f, p.bars); if (one < bar) { bar = one; loop = &p; } } if (loop != nullptr) v.push_back ({ loop, bar > 2.36 ? bar / 2 : bar }); else take ({ "synth", "gstab", "stab", "perc", "fx" }, 1.0);
    std::array<size_t, 2> at {}; double total = 0; for (size_t i = 0; i + 1 < v.size(); ++i) total += v[i].seconds; const double scale = std::min (1.0, 2.34 / std::max (0.1, total)); const auto word = [&mem] (size_t o, int w) { mem[kRam + o * 2] = (uint8_t) w; mem[kRam + o * 2 + 1] = (uint8_t) (w >> 8); }; for (size_t i = 0; i < kBank * 2; ++i) word (i, 0x800);
    for (size_t i = 0; i < v.size(); ++i)
    {
        auto& x = v[i]; const auto s = kits::load (*x.p); if (s == nullptr) continue; const size_t b = i + 1 == v.size() ? 1 : 0; const auto f = sampledBySp12 (*s, x.seconds * (b ? 1 : scale)); const size_t n = std::min (f.l.size(), (size_t) 65200 - std::min<size_t> (65200, at[b])); int top = 1; for (size_t q = 0; q < n; ++q) top = std::max (top, std::abs ((int) f.l[q])); x.bank = 6 + b; x.from = at[b]; x.len = n; const size_t fade = std::min (n / 6, (size_t) 300);
        for (size_t q = 0; q < n; ++q) word (b * kBank + at[b] + q, std::clamp (2048 + (int) std::lround ((double) f.l[q] / top * 2006 * (q + fade >= n ? (double) (n - 1 - q) / (double) fade : 1)), 0, 4095)); at[b] += n;
    }
    // directorio: salida y volumen, tono normal, banco, inicio y largo. Cada uno por una salida distinta
    static constexpr int out[8] = { 0, 1, 2, 3, 4, 5, 6, 7 }; float loud = 0.01f; for (const auto& x : v) loud = std::max (loud, x.p->gain); const auto put = [&mem] (int a, int w) { mem[(size_t) (a - 0x6000)] = (uint8_t) w; mem[(size_t) (a - 0x6000 + 1)] = (uint8_t) (w >> 8); };
    for (int i = 0; i < 8 && i < (int) v.size(); ++i) { const auto& x = v[(size_t) i]; if (x.len < 64) continue; const int d = 0x6c7e + (24 + i) * 10; const uint8_t mix = (uint8_t) (juce::jlimit (0, 15, juce::roundToInt ((31 - 31 * std::sqrt (x.p->gain / loud)) / 2)) << 3 | out[i]); mem[(size_t) (d - 0x6000)] = mix; mem[(size_t) (d - 0x6000 + 1)] = (uint8_t) (0x80 | x.bank); put (d + 2, (int) x.from); put (d + 4, 65536 - (int) x.len); put (d + 6, 0); put (d + 8, 0xfffd); for (int m = 0; m < 8; ++m) mem[(size_t) (0x7094 - 0x6000 + m * 32 + 24 + i)] = mix; if (where != nullptr) where->push_back ({ "D" + juce::String (i + 1), juce::String (juce::CharPointer_UTF8 (x.p->name.c_str())) }); }
    message = "Kit " + juce::String (juce::CharPointer_UTF8 (k.name.c_str())) + ": sus 8 sonidos estan en el banco D; tus segmentos y canciones siguen en su sitio"; return true;
}
}
