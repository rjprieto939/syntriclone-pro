// SP1200-Studio - archivos del usuario: EPROM del sistema y disco del sistema operativo.
// Se identifican por SHA1 y CRC32; nunca se copian al repositorio ni a los paquetes.
//
// La EPROM de la SP-1200 (8 KB, "SP-1200 REV B") solo contiene el arranque, las pruebas de servicio y
// el guardado en cinta/MidiDisk: al encender muestra "Loading Software / Insert Diskette" y carga el
// sistema operativo desde el disquete. Por eso hacen falta las dos cosas: la EPROM y el disco del OS.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sp1200
{
struct RomInfo
{
    std::filesystem::path path;
    size_t size = 0;
    uint32_t crc32 = 0;
    std::string sha1;            // en hexadecimal
    std::string identified;      // nombre conocido, o vacio
    bool isSp1200Boot = false;
    bool isOtherMachine = false; // por ejemplo, EPROM o sonidos de la SP-12
};

struct RomSet
{
    std::vector<RomInfo> roms;
    std::vector<std::filesystem::path> diskImages;   // .img / .hfe (disco del sistema y de sonidos)
    const RomInfo* boot() const;
    bool hasOsDisk() const { return ! diskImages.empty(); }
    bool complete() const { return boot() != nullptr && hasOsDisk(); }
    std::string summary() const;

    static RomSet scan (const std::filesystem::path& folder);
    static uint32_t crc32 (const uint8_t* d, size_t n);
    static std::string sha1 (const uint8_t* d, size_t n);
};

} // namespace sp1200
