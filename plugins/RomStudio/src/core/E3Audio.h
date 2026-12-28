#pragma once
// Emulator III: 16 canales de sonido (microcontrolador de direcciones, F-chip y CEM3387), segun su manual de servicio (pag. 91-96)
#include <array>
#include <cstdint>
#include <vector>
namespace e3
{
class Machine;
struct Channel { double phase = 0; float h[4] {}, z[2][4] {}, x3[3] {}, vca = 0, pan = 0, fc = 0, q = 0, ex = 0; bool stopped = false; };
struct Audio
{
    std::array<Channel, 16> ch; double clock = 20.0e6; float volume = 1; float cutShift = 0, resShift = 0; static constexpr int kOut = 26;      // mezcla L/R, 16 salidas y 4 grupos estereo de 4 canales
    void render (std::array<uint32_t, 64>& rf, const std::array<uint16_t, 16>& pitch, const std::array<uint16_t, 80>& cv, const std::vector<uint8_t>& ram, float* out, int n);
};
}
