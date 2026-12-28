#pragma once
// Emulator II: arma un disco de la II (voces, presets y muestras) a partir de un banco de la III o de grabaciones propias
#include "EmuBank.h"
#include <cstdint>
#include <string>
#include <vector>
namespace e2
{
struct Bank2 { std::string name; std::vector<int> presets; };      // un disco: presets del banco original que caben juntos
std::vector<Bank2> plan (const emu::Bank& vintageBank);            // reparte el banco en discos de 512 KB
std::vector<uint8_t> makeDisk (const std::vector<uint8_t>& system, const emu::Bank& vintageBank, const Bank2&);
}
