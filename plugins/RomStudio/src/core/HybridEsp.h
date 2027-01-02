// Los efectos de la ASR-10 con sus propios programas: el chip de efectos (ES5510, el nucleo de MAME que ya usa la XS-10) ejecuta el microcodigo del sistema del usuario.
// El banco "efectos-asr10.bin" se saca de su disco de sistema con tools/asrfx (no va en el repositorio): por efecto, el estado del chip recien cargado y, por
// parametro y valor, lo que el sistema escribe en sus registros. Sin banco, la MPC HYBRID usa los efectos de HybridFx.cpp.
#pragma once
#include "../../../common/Resample.h"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace asr10 { class Es5510; }
namespace hybrid
{
struct EspBank
{
    struct Param { int lo = 0, hi = 0, home = 0; std::vector<uint8_t> reg; std::vector<int32_t> value; };      // value[(v - lo) * reg.size() + i]
    struct Joint { int a = 0, b = 0, loA = 0, hiA = 0, loB = 0, hiB = 0; std::vector<uint8_t> reg; std::vector<int32_t> value; };      // dos parametros que mandan en los mismos registros
    struct Effect { std::string name; int rate = 29762; std::vector<uint8_t> state; std::vector<Param> params; std::vector<Joint> joints; };
    std::map<std::string, Effect> effects; bool load (const std::vector<uint8_t>&); const Effect* find (const std::string& n) const { const auto it = effects.find (n); return it == effects.end() ? nullptr : &it->second; }
};
std::shared_ptr<const EspBank>& espBank();      // el cargado, para todos los efectos (se pone antes de crear la maquina)

class EspUnit
{
public:
    EspUnit(); ~EspUnit();
    void choose (const EspBank::Effect*); bool active() const { return fx != nullptr; } void set (const std::vector<int>& values, int only = -1); void clear();
    void process (const float* bus, float* out);      // bus: 1L 1R 2L 2R 3L 3R a 44,1 kHz; lo que sale ya lleva el sonido directo, como en la ASR
    static constexpr int kLatency = 64;      // los dos conversores de frecuencia: la mezcla directa se retrasa lo mismo
private:
    void frame (float* out2); const EspBank::Effect* fx = nullptr; std::shared_ptr<const EspBank> keep; std::unique_ptr<asr10::Es5510> chip; xstudio::Resample<6> down; xstudio::Resample<2> up; bool same = false; std::array<std::array<float, 6>, 16> fifo {}; int in = 0, have = 0; std::vector<int> now; std::array<float, 2 * kLatency> late {}; int lateAt = 0, lateBy = 0;
    void write (int reg, int32_t v);
};
}
