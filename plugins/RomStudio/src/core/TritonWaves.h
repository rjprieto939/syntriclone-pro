// Ondas para la TRITON cuando falta su ROM interna de 32 MB: las tablas del propio sistema dicen que sonido, raiz, afinacion y bucle va en cada direccion;
// aqui se rellena cada hueco con el sonido mas parecido que haya (la tarjeta EXB-PCM01 del usuario, las grabaciones y modelos de la Kingston) o con ondas calculadas.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace rom90
{
using ToneSource = std::function<bool (const std::string& name, float key, float note, bool tone, std::vector<float>& out)>;      // la misma de ProteusWaves.h
bool makeTritonWaves (const std::vector<uint8_t>& flash, const std::vector<uint8_t>& exbRaw, const std::vector<int16_t>& exb, const ToneSource& source, std::vector<int16_t>& bank4, std::vector<int16_t>& bank5, const std::function<bool (float)>& progress);
}
