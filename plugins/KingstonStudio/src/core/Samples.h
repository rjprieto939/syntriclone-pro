// Banco de sonidos: modelos propios (siempre disponibles) y los archivos de la carpeta ROMs del usuario
#pragma once
#include "core/Project.h"
#include <map>
#include <memory>

namespace kingston
{
struct Zone { std::vector<float> data, side;      // side: la diferencia izquierda-derecha, si el sonido es estereo
              float rate = 44100.0f; float root = 60.0f; bool loop = false; int loopStart = 0;
              int velLo = 0, velHi = 127; float key = -1; int keyLo = -1, keyHi = 127; bool fixed = false; };      // capas de velocidad; key: la tecla que la elige si no es su raiz (juegos de percusion); keyLo-keyHi: su grupo de teclas (Akai); fixed: suena igual en todas
struct Sample { std::vector<Zone> zones; bool user = false; };

class SampleBank
{
public:
    // clave: "MAQUINA/Nombre"; no distingue mayusculas, espacios ni signos
    static std::string key (const std::string& s);
    std::shared_ptr<const Sample> find (const std::string& name) const;
    std::vector<std::string> names() const;          // nombres completos, ordenados
    void add (const std::string& name, Sample s);
    int userCount() const;
private:
    struct Entry { std::string name; std::shared_ptr<const Sample> s; };
    std::map<std::string, Entry> map;
};

const std::vector<std::string>& machines();          // subcarpetas de ROMs
const SampleBank& modeledBank();                     // se calcula una vez
// convierte un archivo de ROMs/<machine>/ en sonidos y los anade; devuelve cuantos y explica lo que hizo
// SoundFont (.sf2): cada instrumento con sus zonas, su afinacion y sus bucles. Devuelve los nombres; octave = cuantas octavas baja el instrumento respecto a sus muestras
struct Sf2Instrument { std::string name; Sample sample; int transpose = 0; };
std::vector<Sf2Instrument> readSf2 (const std::vector<uint8_t>& data);

int addRomFile (SampleBank& bank, const std::string& machine, const std::string& fileName, const std::vector<uint8_t>& data, std::string& note);
// las tres ROM del D-50 juntas (100 sonidos PCM)
bool addD50 (SampleBank& bank, const std::vector<std::vector<uint8_t>>& files);
}
