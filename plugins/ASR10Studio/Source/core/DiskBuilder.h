#pragma once
// Disquetes del ASR-10 hechos con WAV/MP3: una maquina propia (las mismas EPROM y el mismo sistema) arranca
// sin tiempo real, formatea un disquete en blanco, samplea cada sonido por su entrada como un usuario y guarda
// cada instrumento con SAVE INSTRUMENT. Asi los archivos los escribe el sistema operativo original y el disco
// se carga en la maquina real o en el XS-10 exactamente igual que uno hecho en el ASR-10.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace asr10
{
    struct DiskBuilder
    {
        struct Sound
        {
            std::string name;          // nombre del archivo (para el informe)
            std::vector<float> mono;   // muestras -1..1
            double rate = 44100.0;
        };
        /** progress (texto, 0..1): devolver false cancela. log: pantallas paso a paso (depuracion). */
        static bool build (const std::vector<uint8_t>& romHi, const std::vector<uint8_t>& romLo,
                           const std::vector<uint8_t>& osDisk, const std::vector<Sound>& sounds,
                           std::vector<uint8_t>& image, std::string& report,
                           const std::function<bool (const std::string&, double)>& progress = {},
                           const std::function<void (const std::string&)>& log = {});
        /** Segundos de sonido que caben por instrumento (memoria basica del ASR-10, mono a ~30 kHz). */
        static constexpr double maxSecondsPerSound = 30.0;
        static constexpr int maxSounds = 8;
    };
}
