// XS-81 - busca el sistema y las ROM de sonido del usuario (sueltas o dentro de .zip). El sistema se reconoce
// por su contenido (CRC32), da igual como se llame el archivo; los sonidos, por el nombre del archivo.
#pragma once

#include <JuceHeader.h>

#include <array>
#include <map>
#include <vector>

struct Xs81RomSet
{
    std::vector<uint8_t> u18, u17;                         // sistema (2 x 4 KB)
    juce::String systemName;                               // "2.21 (Rev F)", "1.00 (Rev B)"...
    std::map<juce::String, std::vector<uint8_t>> sounds;   // NOMBRE (sin extension, en mayusculas) -> datos
    bool systemOk() const { return u18.size() == 4096; }

    // ROM de cada tarjeta de voz: la eleccion del usuario ("A+B" junta varias) o el kit por defecto
    std::vector<uint8_t> cardRom (int voice, const juce::String& choice, juce::String& usedName) const;
    static juce::StringArray defaultsFor (int voice);
    juce::StringArray soundNames() const;

    static Xs81RomSet scan (const juce::File& folder);
};
