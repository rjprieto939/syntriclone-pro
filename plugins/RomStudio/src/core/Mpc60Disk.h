// Disquetes de la MPC60 (FAT12 de 800 KB) con su archivo ALL_SNDS.SET, en el mismo formato que escribe el propio sistema de la maquina.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace rom90
{
// los 34 sonidos de la MPC60, en su orden
enum Mpc60Drum { HihatClosed = 0, HihatMedium, HihatOpen, Snare1, Snare2, Bass, Tom1, Tom2, Tom3, Tom4, Ride1, Ride2, Crash1, Crash2, Perc1, Perc2, Perc3, Perc4, Drum1, Drum16 = Drum1 + 15, Mpc60Drums };
struct Mpc60Sound { std::string name; int drum = 0; std::vector<float> data; };      // 40 kHz, mono
constexpr size_t kMpc60Disk = 819200, kMpc60Samples = 520000;                        // muestras que caben en un disquete
std::vector<uint8_t> mpc60Sound (const std::string& name, const std::vector<float>& data);      // un .SND suelto
std::vector<uint8_t> mpc60SoundSet (const std::vector<Mpc60Sound>&, bool flat = false, const std::vector<int>* level = nullptr);      // flat: todos al centro y al mismo volumen; level: el volumen (0-127) de cada uno de los 32
std::vector<uint8_t> mpc60Disk (const std::string& name8, const std::string& ext3, const std::vector<uint8_t>& file);      // un disquete con un solo archivo
std::vector<uint8_t> mpc60Blank();                                                   // formateado y vacio
std::vector<float> mpc60Emphasis (const std::vector<float>&);                        // el realce de su entrada, que el chip de voces deshace al tocar
}
