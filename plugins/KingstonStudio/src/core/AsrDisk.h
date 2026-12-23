// Instrumentos de los disquetes del ASR-10: los carga el sistema original en la placa emulada (sus EPROM, su sistema, su
// OTTO y su procesador de efectos), se tocan nota a nota y se guardan como muestras. Nada viaja en el programa.
#pragma once
#include "core/Samples.h"
#include <functional>

namespace kingston
{
struct AsrRegion { std::string name; int lo = 0, hi = 0, key = 60; };          // un golpe de un kit
struct AsrInstrument { std::string name; bool kit = false; std::vector<AsrRegion> regions; Sample sample; };
// instrumentos del directorio de una imagen de disquete (.img de 1,6 MB o de 800 KB), sin cargarlos
std::vector<AsrInstrument> asrDirectory (const std::vector<uint8_t>& image);
// disks[0] arranca la maquina. step: texto y 0..1, false cancela. ready: cada instrumento terminado
bool bakeAsr (const std::vector<uint8_t>& romHi, const std::vector<uint8_t>& romLo, const std::vector<std::vector<uint8_t>>& disks, const std::vector<std::string>& skip,
              const std::function<bool (const std::string&, double)>& step, const std::function<void (AsrInstrument&&)>& ready, std::string& error);
}
