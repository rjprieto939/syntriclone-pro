// Paquete de sonidos del usuario (Kingston sonidos.k9p): los programas y golpes de sus discos en un solo archivo comprimido. No viene con el programa.
#pragma once
#include "core/Samples.h"
#include <cstdio>

namespace kingston
{
class SoundPack
{
public:
    struct Entry { bool oneShot = false; int zones = 0; uint64_t at = 0; uint32_t bytes = 0; };
    static std::shared_ptr<SoundPack> open (const std::string& path);      // solo lee el indice; nada si no es un paquete. Tambien lo abre pegado al final de un .exe o .vst3 (los 12 ultimos bytes: tamano y "K9PX")
    ~SoundPack();
    bool has (const std::string& name) const { return list.count (name) != 0; }
    bool load (const std::string& name, Sample& out) const;
    const std::map<std::string, Entry>& entries() const { return list; }
private:
    std::FILE* f = nullptr; uint64_t size = 0, base = 0; std::map<std::string, Entry> list;
};
}
