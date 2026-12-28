// Los riddims en las maquinas de muestreo que no viven en RomStudio: el disco de la MPC3000 (que ella carga sola al encender), la SP-12 Turbo y la ASR-10
#pragma once
#include <juce_core/juce_core.h>
#include "../../../RomStudio/src/core/RiddimKit.h"
namespace romwaves
{
struct SamplerRiddim { rid::Score score; rid::Chopped chops; };
bool samplerRiddim (int index, int rate, int most, double seconds, double longest, SamplerRiddim&);      // golpes, notas de bajo y acordes, cada uno una muestra
bool mpc3000Riddim (int index, const juce::File& disk, juce::String& message);
}
