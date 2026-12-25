// Escuchar una cancion separada en pistas: golpes con su momento exacto, notas del bajo y de los instrumentos, tonalidad, swing, partes, y
// huellas de timbre para buscar sonidos parecidos
#pragma once
#include "core/Samples.h"
#include <array>
#include <string>
#include <vector>

namespace kingston
{
enum HitKind { HitKick, HitSnare, HitHat, HitOpen, HitTom, kHitKinds };
struct SongHit { double time = 0; int kind = 0; float level = 1; };                   // segundos; level 0-1 dentro de su clase
struct SongNote { double start = 0, end = 0; int note = 60; float level = 1; };
struct SongPart { int bar = 0, bars = 0; std::string name; };
struct SongMap
{
    double bpm = 0, start = 0; int bars = 0; float swing = 50; int tonic = 0; bool minor = false; float keySure = 0; std::vector<SongHit> hits; std::vector<SongPart> parts; std::string error;
};
using Mono = std::vector<float>;
// drums obligatoria. bpm y compas: los de riddimFromRecord
SongMap mapSong (const Mono& drums, const Mono& bass, const Mono& other, const Mono& voice, double rate, double bpm, double start);
std::vector<SongNote> hearBass (const Mono& x, double rate);
std::vector<SongNote> hearChords (const Mono& x, double rate);      // hasta cuatro notas a la vez

// huella de un golpe: 24 bandas en 4 momentos. La de un sonido con nota: 24 bandas de media, brillo y caida
struct HitPrint { std::array<float, 96> v {}; float decay = 0, peak = 0; bool good = false; };
HitPrint printHit (const float* x, size_t n, double rate);
float distance (const HitPrint&, const HitPrint&);
struct TonePrint { std::array<float, 14> harm {}; float fall = 0, rms = 0; bool good = false; };
TonePrint printTone (const float* x, size_t n, double rate, double hz);                // armonicos 1-14 y lo que cae en 0,3 s
float distance (const TonePrint&, const TonePrint&);
struct BandPrint { std::array<float, 24> v {}; bool good = false; }; BandPrint printBands (const float* x, size_t n, double rate); float distance (const BandPrint&, const BandPrint&);
double pitchOf (const float* x, size_t n, double rate, double lo, double hi);         // Hz, o 0
Mono songHitRef (const Mono& drums, double rate, const SongMap&, int kind, HitPrint& print, float& peak);      // el golpe mas limpio de esa clase y la huella media
}
