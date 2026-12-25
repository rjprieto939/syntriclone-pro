// Presets originales leidos de las ROM del usuario. Nada de esto viaja en el programa: sin la ROM, la lista no aparece.
#pragma once
#include "core/Samples.h"

namespace kingston
{
struct RomFile { std::string name; std::vector<uint8_t> data; };
struct RomPreset { std::string machine; Patch patch; };
// reconoce cada archivo por su contenido (da igual la carpeta) y anade sonidos reales al banco y presets a la lista
void readMachineRoms (const std::vector<RomFile>& files, SampleBank& bank, std::vector<RomPreset>& presets);
// true si un archivo ya lo entiende readMachineRoms (no hay que tratarlo como PCM suelto)
bool isMachineRom (const RomFile& f);
// programas de fabrica del M1 y M1EX (volcado .syx): 100 programas con sus ajustes y sus kits de bateria. Los nombres de las ondas salen de su sistema (files).
// Las ondas estan en otras ROM: suena el Piano 16' si esta y, en lo demas, la grabacion o el modelo mas parecido. Devuelve cuantos anadio.
int readM1Programs (const std::vector<uint8_t>& syx, const std::vector<RomFile>& files, SampleBank& bank, std::vector<RomPreset>& presets);
// timbre modelado que mejor corresponde a un nombre de instrumento ("Tenor Sax" -> "MODELO/Saxo")
std::string modelFor (const std::string& instrumentName);
std::string m1WaveFor (const std::string& multisound);                        // el sonido de la Kingston mas cercano a un multisonido de la M1
}
