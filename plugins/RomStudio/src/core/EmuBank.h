#pragma once
// Discos y bancos de la Emulator III / IIIX: lector propio (el formato se comprobo con los discos del usuario)
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace emu
{
struct Env { uint8_t a = 0, h = 0, d = 0, s = 127, r = 0; };
struct Zone      // una muestra dentro de un preset, con todos sus ajustes
{
    int root = 60, sample = 0; Env vca, vcf, aux; uint8_t lfoRate = 0, lfoDelay = 0, lfoVar = 0, cutoff = 255, q = 0, delay = 0, type = 0, rt = 255, flags = 0; int8_t vcfAmount = 0, auxAmount = 0, auxDest = 0;
    int8_t velAux = 0, velLevel = 0, velAttack = 0, velPitch = 0, velPan = 0, velCutoff = 0, velQ = 0, velVcfAttack = 0, velStart = 0, lfoPitch = 0, lfoVca = 0, lfoCutoff = 0, lfoPan = 0, level = 127, tune = 0, track = 0, pan = 0;
};
struct Preset { std::string name; std::array<int8_t, 12> controls {}; int bend = 2, link = 0; int priLow = 0, priHigh = 127, secLow = 0, secHigh = 127; std::array<uint8_t, 88> map {}; struct Pair { uint8_t opt1, opt2, pri, sec; }; std::vector<Pair> pairs; std::vector<Zone> zones; };
struct Sample { std::string name; int rate = 44100; bool stereo = false, loop = false, loopRelease = false; int loopStart = 0, loopEnd = 0; std::vector<int16_t> l, r; };
struct Bank { std::string name, format; std::vector<Preset> presets; std::vector<Sample> samples; };      // muestras desde la 1 (la 0 esta vacia)
struct Entry { std::string name; int number = 0; uint64_t bytes = 0; std::vector<uint32_t> clusters; };
class Disk
{
public:
    using Read = std::function<bool (uint64_t, void*, size_t)>;
    bool open (Read); const std::vector<Entry>& banks() const { return list; } bool load (const Entry&, std::vector<uint8_t>&) const;
private:
    Read read; std::vector<Entry> list; uint32_t first = 0; uint64_t cluster = 0;
};
bool parse (const std::vector<uint8_t>&, Bank&);
float cutoffHz (float v); float lfoHz (float v); float longTime (float v); float shortTime (float v);
Bank vintage (const Bank&);      // pasa un banco al formato de la II: mono, 27,7 kHz y 8 bits con compansion
}
