// Los efectos de la ASR-10 exactamente como los hace ella: su sistema (las EPROM y el disco del usuario, los mismos de la XS-10) corre en un hilo aparte, carga el
// programa de cada efecto y calcula los registros de cada valor; el ES5510 (nucleo de MAME, BSD-3) ejecuta ese programa en el hilo de audio a la frecuencia de la maquina.
#pragma once
#include "HybridFx.h"
#include <functional>
#include <vector>
namespace hybrid
{
struct AsrFiles { std::vector<uint8_t> hi, lo, os; std::function<std::vector<uint8_t>()> recall; std::function<void (const std::vector<uint8_t>&)> keep; };      // recall/keep: la maquina ya arrancada, para no repetir el arranque
bool useAsr (AsrFiles);      // pone fxChips(); false si falta algo
}
