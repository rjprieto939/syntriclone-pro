// Ondas para el Proteus/1 cuando faltan sus 8 ROM de sonido: la tabla de su sistema dice que instrumento, nota y bucle va en cada direccion; aqui se rellena cada hueco con otra
// grabacion del mismo instrumento, afinada y con su bucle en el sitio exacto. Las ondas de armonicos ("Oct 1" a "Oct 7") se calculan con los armonicos que da el manual.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace rom90
{
// name: sonido pedido; key: tecla en la que mas se usa; note: nota a la que suena leida a 39062,5 Hz (tone) o semitonos respecto a su velocidad natural (golpes); out: tantas muestras como mida
using ProteusSource = std::function<bool (const std::string& name, float key, float note, bool tone, std::vector<float>& out)>;
bool makeProteusWaves (const std::vector<uint8_t>& os, const ProteusSource& source, std::vector<int16_t>& out, const std::function<bool()>& cancelled = {});
}
