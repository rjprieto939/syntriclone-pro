// Ondas para la M1 cuando faltan sus 8 ROM de sonido (IC36 a IC43): su sistema (rev. 19) dice que multisonido, nota y bucle va en cada direccion;
// aqui se rellena cada hueco con una grabacion del mismo instrumento, afinada y con su bucle en el sitio exacto. Las 23 ondas DWGS se calculan.
#pragma once
#include "ProteusWaves.h"

namespace rom90
{
// los sonidos se piden como "M1/" + el nombre que les da la M1 ("M1/Piano", "M1/Kick 1"...), a 39062,5 Hz como en las demas maquinas
bool makeM1Waves (const std::vector<uint8_t>& os, const ProteusSource& source, std::vector<int16_t>& out, const std::function<bool()>& cancelled = {});
std::vector<std::string> m1Multisounds (const std::vector<uint8_t>& os);
}
