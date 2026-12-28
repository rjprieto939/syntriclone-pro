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
}
