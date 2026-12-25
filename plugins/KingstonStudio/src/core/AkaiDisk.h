// Discos de Akai S1000 / S3000 (imagenes .iso de CD-ROM): programas y muestras, leidos del archivo del usuario cuando hacen falta
#pragma once
#include "core/Samples.h"
#include <cstdio>

namespace kingston
{
struct AkaiProgram { Sample sound; bool drums = false, oneShot = false; int filter = 99, attack = 0, decay = 80, sustain = 99, release = 20; };   // valores 0-99 del primer grupo de teclas

class AkaiDisk
{
public:
    struct Entry { std::string volume, name; int part = 0; bool program = false, s3000 = false; uint32_t size = 0; uint16_t block = 0; uint32_t sector = 0; };      // sector: archivo WAV de un CD-ROM corriente
    static std::shared_ptr<AkaiDisk> open (const std::string& path, const std::string& label);    // nada si no es un disco de Akai
    ~AkaiDisk();
    const std::vector<Entry>& entries() const { return list; }
    const std::string& label() const { return name; }
    bool program (const std::string& volume, const std::string& prog, AkaiProgram& out);
    bool sample (const std::string& volume, const std::string& smp, Sample& out);
private:
    struct Part { uint64_t at = 0; std::vector<uint16_t> fat; };
    struct Raw { std::vector<float> x; float rate = 44100, base = 44100, root = 60;      // base: la velocidad de la que parte la afinacion de los programas. La maquina toca todo a 44,1 kHz y la correccion de cada muestra ya va en su tono
                int start = 0, loopStart = -1, loopEnd = 0; };
    std::FILE* f = nullptr; std::string name; std::vector<Part> parts; std::vector<Entry> list;
    bool wavDisc(); bool wav (const Entry& e, Raw& r);
    bool block (uint64_t at, uint8_t* to);
    std::vector<uint8_t> read (const Entry& e);
    const Entry* find (const std::string& v, const std::string& n, bool prog) const;
    bool raw (const std::string& v, const std::string& n, Raw& r);
};

// todos los discos que se han encontrado; los sonidos se llaman "AKAI/VOLUMEN/PROGRAMA" y las muestras sueltas "AKAI/VOLUMEN/~MUESTRA" ("@+3" al final la sube tres semitonos)
class AkaiLibrary
{
public:
    void add (std::shared_ptr<AkaiDisk> d) { disks.push_back (std::move (d)); }
    const std::vector<std::shared_ptr<AkaiDisk>>& all() const { return disks; }
    static bool isAkai (const std::string& s) { return s.rfind ("AKAI/", 0) == 0; }
    bool load (const std::string& source, Sample& out, AkaiProgram* info = nullptr) const;
private:
    std::vector<std::shared_ptr<AkaiDisk>> disks;
};
}
