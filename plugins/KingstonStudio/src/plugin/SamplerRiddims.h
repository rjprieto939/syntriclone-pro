// Los riddims en las maquinas de muestreo que no viven en RomStudio: el disco de la MPC3000 (que ella carga sola al encender), la SP-12 Turbo y la ASR-10
#pragma once
#include <juce_core/juce_core.h>
#include <functional>
#include "../../../RomStudio/src/core/RiddimKit.h"
namespace romwaves
{
struct SamplerRiddim { rid::Score score; rid::Chopped chops; };
bool samplerRiddim (int index, int rate, int most, double seconds, double longest, SamplerRiddim&);      // golpes, notas de bajo y acordes, cada uno una muestra
// la memoria entera de la SP-12 Turbo (40 KB de RAM y sus 2 bancos de muestras): bateria de su ROM, 8 sonidos muestreados (4,7 s) que tocan por tonos, un segmento por parte y la cancion
bool sp12Riddim (int index, const std::vector<uint16_t>& soundMemory, std::vector<uint8_t>& memory, juce::String& message);
bool asrRiddim (int index, const std::vector<uint8_t>& romHi, const std::vector<uint8_t>& romLo, const std::vector<uint8_t>& osDisk, const std::function<bool (const char*, double)>& step, std::vector<uint8_t>& state, juce::String& message, const std::function<void (const std::string&)>& log = {});
bool mpc3000Riddim (int index, const juce::File& disk, juce::String& message);
//--- un kit del usuario, solo los sonidos, en cada maquina; where: lo que queda en cada pad, tecla o boton, para el catalogo
using Where = std::vector<std::pair<juce::String, juce::String>>;
bool mpc3000Kit (int kit, const juce::File& disk, juce::String& message, Where* where = nullptr);
emu::Sample sampledBySp12 (const emu::Sample&, double seconds);      // por su filtro de entrada, a 27,5 kHz
bool sp12Kit (int kit, std::vector<uint8_t>& memory, juce::String& message, Where* where = nullptr);      // sus 8 sonidos del banco D; segmentos y canciones se quedan como estan
bool asrKit (int kit, const std::vector<uint8_t>& romHi, const std::vector<uint8_t>& romLo, const std::vector<uint8_t>& osDisk, const std::function<bool (const char*, double)>& step, std::vector<uint8_t>& state, juce::String& message, const std::function<void (const std::string&)>& log = {}, Where* where = nullptr);
}
