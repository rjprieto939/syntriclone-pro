// Un riddim listo para pasarlo al formato propio de cada maquina: sus partes (16 canales fijos), su cancion y las muestras que usa
#pragma once
#include "EmuBank.h"
#include <map>
namespace rid
{
enum { Kick = 0, Snare, Clap, Hat, OpenHat, Perc, Rolls, Shout, Bass, Skank, Skank2, Organ, Horns, Lead, Colour, Strings, kChannels };
constexpr int kBeat = 192, kBar = 768;                          // tics de la Kingston
struct Note { int tick = 0, len = 0, note = 60, vel = 100; };
struct Part { std::string name; int bars = 4; std::array<std::vector<Note>, kChannels> n; };
struct Score { std::string name, style; double bpm = 96; float swing = 50; bool swing8 = false; std::vector<Part> parts; std::vector<std::pair<int, int>> song; std::array<std::string, kChannels> source, label; std::array<float, kChannels> gain {}; int kit = -1; };      // kit: el del usuario con el que se hace (-1, con los sonidos originales)
bool read (const std::string& json, Score&);
// lo que suena por un canal: una o varias muestras con su raiz y su tramo de teclas; fixed = golpe (no se afina)
struct Voice { emu::Sample s; int root = 60, lo = 0, hi = 127; float gain = 1; bool fixed = false, own = false; };      // own: de un kit del usuario
struct Kit { std::array<std::vector<Voice>, kChannels> v; };
// el tono que de verdad suena en una muestra, en teclas (con decimales): se busca cerca de su raiz y a una o dos octavas
double pitchOf (const emu::Sample&, double root); void sustain (Score&, const Kit&);      // los golpes duran lo que dura su muestra
// el tic de una nota con el swing puesto (en tics de la Kingston) y pasado a la rejilla de la maquina (ppq); quantum = paso de su correccion, 0 = sin corregir
int swung (const Score&, int tick); int grid (const Score&, const Part&, int channel, int ppq); int place (const Score&, int tick, int ppq, int quantum);
// deja la muestra en mono, a otra frecuencia y recortada, con su final suave
emu::Sample fit (const emu::Sample&, int rate, double seconds, float gain = 1, double semitones = 0); double longest (const Score&, int channel); std::pair<int, int> range (const Score&, int channel);
//--- Emulator III: banco completo (presets, muestras, segmentos y cancion) y disco con ese banco
struct Emu3Song { std::vector<uint8_t> bytes; std::array<uint32_t, 100> segment {}, song {}; uint32_t pages = 0; };
Emu3Song emu3Song (const Score&, const std::array<int, 16>& presetOfTrack, const std::array<uint8_t, 16>& level, const std::array<int, kChannels>& trackOf);
std::vector<uint8_t> emu3Bank (const std::string& name, const std::vector<emu::Preset>&, const std::vector<emu::Sample>&, const Emu3Song&, int number); std::vector<uint8_t> emu3Disk (const std::vector<uint8_t>& bank, const std::string& name, int number);
//--- Emulator II: un disquete con el riddim: 8 pistas (la bateria en un solo preset), las 10 partes y la cancion entera
std::vector<uint8_t> emu2Riddim (const std::vector<uint8_t>& system, const Score&, const Kit&, std::vector<std::string>& presetNames);
std::vector<uint8_t> emu3Riddim (const Score&, const Kit&);       // todo junto: el banco del riddim
//--- cajas de ritmos y MPC, que no afinan por nota: cada golpe, cada nota del bajo y cada acorde, ya mezclado, en su propia muestra
struct Chop { std::string name; emu::Sample s; int channel = 0, key = 0; float gain = 1; bool drum = false; }; struct ChopHit { int tick, chop, vel, len; };
struct Chopped { std::vector<Chop> chops; std::vector<std::vector<ChopHit>> parts; }; Chopped chop (const Score&, const Kit&, int rate, int most, double seconds); const char* channelName (int);
//--- para las que leen MIDI estandar: una pista por canal, con su banco, programa, volumen y panorama
struct SmfTrack { std::string name; int channel = 0, msb = -1, lsb = -1, program = 0, volume = 100, pan = 64; std::vector<Note> notes; }; std::vector<uint8_t> smf (const std::string& name, double bpm, int bars, const std::vector<SmfTrack>&, int ppq);
//--- M1: sus 10 canciones de 8 pistas, escritas en su memoria (48 tics por negra, 4400 pasos en total)
struct M1Song { std::string name; int bars = 4, next = -1; double bpm = 120; std::array<int, 8> program {}, volume {}, pan { 5, 5, 5, 5, 5, 5, 5, 5 }; std::array<uint8_t, 25> fx {}; std::array<std::vector<Note>, 8> track; };      // los compases que se repiten van a sus 100 patrones
 bool m1Write (std::vector<uint8_t>& ram, const std::vector<M1Song>&);
//--- MPC60: el archivo ALL_SEQS.ALL (secuencias de 96 tics por negra, pistas con nombre, mezcla y cancion)
struct Hit { int at, track, sound, vel, variation, len; }; struct Mpc60Seq { std::string name; int bars = 2; double bpm = 120; std::vector<std::string> tracks; std::vector<Hit> hits; std::array<uint8_t, 32> level {}, pan {}; };
std::vector<uint8_t> mpc3000All (const std::vector<Mpc60Seq>&, const std::vector<std::pair<int, int>>& song, const std::array<int, 64>& level);      // en ella el sonido del golpe es su nota (35-98) y el nivel va por nota
std::vector<uint8_t> mpc60All (const std::vector<Mpc60Seq>&, const std::vector<std::pair<int, int>>& song);
}
