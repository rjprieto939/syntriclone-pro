// Las maquinas de RomStudio fuera de la Kingston (pestanas de XStudio y programas sueltos) y las grabaciones que rellenan las ondas que faltan
#pragma once
#include <JuceHeader.h>
#include "../../../RomStudio/src/core/ProteusWaves.h"
#include "../core/Samples.h"

class RomProcessor; namespace rid { struct Score; struct Kit; } namespace emu { struct Bank; }
namespace romwaves
{
enum { M1 = 0, Tr707, Hr16, Mpc60, Proteus, U110, Dx100, Phatt, Triton, Emulator3, Emulator2, Hybrid, kMachines };
extern const char* const kIds[kMachines];
void exportMpc60Kit();                                           // los 34 sonidos de la MPC60 en WAV: con las grabaciones ya puestas (si no, saldrian todos iguales)
bool recordings();                                               // deja puestas las grabaciones; falso si no estan
bool proteusSound (const std::string& name, float key, float note, bool tone, std::vector<float>& out);
rom90::ProteusSource m1Sounds (std::shared_ptr<const kingston::Sample> piano);
std::shared_ptr<const kingston::Sample> m1Piano();
//--- los riddims de la Kingston para las otras maquinas: sus partes, y sus sonidos buscados en los discos del usuario (samplers)
juce::StringArray riddimNames(); bool riddim (int index, rid::Score&);
using EmuFinder = std::function<bool (const juce::String& bank, emu::Bank&)>;      // abre un banco de sus discos por su nombre
rid::Kit riddimKit (const rid::Score&, const EmuFinder&, int rate, double maxSeconds, const std::function<bool (int done)>& go = {});
std::array<float, 16> riddimLoudness (const rid::Score&);      // lo fuerte que suena cada canal en la Kingston
std::unique_ptr<RomProcessor> make (int machine, const juce::String& memory = " estudio");      // memory: nombre de su memoria con pila
}
