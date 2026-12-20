// XS-12 Turbo - busca en la carpeta del usuario (o dentro de sus .zip) las EPROM del sistema y las
// ROM de sonidos de la SP-12 Turbo. Nunca se incluyen en el programa ni en el repositorio.
#pragma once

#include <JuceHeader.h>

#include <array>
#include <vector>

struct Sp12RomSet
{
    std::vector<uint8_t> a, b;                 // EPROM del sistema (16 KB + 8 KB)
    std::array<std::vector<uint8_t>, 4> ms;    // sonidos: 8 bits altos
    std::array<std::vector<uint8_t>, 2> ls;    // sonidos: 4 bits bajos
    juce::StringArray found, missing;
    bool systemOk() const { return a.size() == 16384 && b.size() == 8192; }
    bool soundsOk() const;
    juce::String report() const;

    static Sp12RomSet scan (const juce::File& folder);
};
