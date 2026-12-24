// Ondas y tonos para la U-110 cuando faltan sus 4 ROM de sonido. Alli no solo van las ondas: tambien la tabla de muestras y los 99 tonos (nombre, zonas, envolventes). Aqui se vuelven a montar en
// su mismo formato: que instrumento va en cada numero se sabe por sus 64 patches de fabrica (que si estan en el sistema) y por la lista de tonos de la U-20, su sucesora.
#pragma once
#include "ProteusWaves.h"

namespace rom90
{
// wave: tablas (4 MB de direcciones); pcm: ondas ya sumadas
bool makeU110Waves (const ProteusSource& source, std::vector<uint8_t>& wave, std::vector<int16_t>& pcm, const std::function<bool()>& cancelled = {});
const char* u110ToneName (int n);                                // 0 a 98
}
