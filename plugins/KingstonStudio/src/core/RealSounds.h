// Instrumentos reales grabados (carpeta reales/): piano, guitarras, bajos, metales, vientos, cuerdas, bateria y percusion.
// Se llaman "REAL/Nombre". Cada uno se descomprime la primera vez que hace falta.
#pragma once
#include "core/Samples.h"
#include <functional>

namespace kingston
{
// quien da los archivos .k9r: el plugin los lleva dentro, las pruebas los leen de la carpeta
struct RealSource { std::vector<std::string> names; std::function<std::vector<uint8_t> (const std::string&)> read; };
void setRealSource (RealSource s);
RealSource realFolder (const std::string& path);
std::vector<std::string> realNames();                         // "REAL/Piano de Cola", y los dos juegos de percusion por notas
std::vector<float> decodeOgg (const uint8_t* data, size_t bytes);      // mono
std::shared_ptr<const Sample> realSound (const std::string& name);

// juegos por notas (mapa General MIDI): "REAL/Kit Percusion" y "REAL/Kit Bateria"
struct KitHit { int note; const char* sound; float tune, gain; };
const std::vector<KitHit>& kitHits (bool percussion);
bool kitHas (bool percussion, int note);
}
