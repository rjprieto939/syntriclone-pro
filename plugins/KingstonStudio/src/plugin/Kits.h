// Los kits del usuario (Documentos\XStudio\Kits XStudio: sus sonidos por categorias y kits.json): los lee y dice que sonido hace de cada parte de un riddim. Los sonidos son suyos y no vienen con el programa
#pragma once
#include <juce_core/juce_core.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <string>
#include <vector>
#include "../../../RomStudio/src/core/EmuBank.h"
#include "../core/Project.h"
#include "../core/Samples.h"

namespace kits
{
struct Pad { int pad = 0; std::string role, name; juce::String category; juce::File file; float root = 0, bpm = 0, bars = 0, seconds = 0, gain = 1; bool is (const char* r) const { return role == r; } bool starts (const char* r) const { return role.rfind (r, 0) == 0; } };
struct Kit { std::string name, about; std::vector<Pad> pads; const Pad* find (std::initializer_list<const char*> roles) const; };
juce::File folder(); const std::vector<Kit>& all(); void rescan(); juce::StringArray names();
std::shared_ptr<const emu::Sample> load (const Pad&);                       // en mono y a su frecuencia
//--- con que sonidos se hacen los riddims: los originales, el kit recomendado para cada uno o uno fijo
enum { Original = -1, Recommended = -2 }; int choice(); void choose (int); int recommended (int riddim); int kitFor (int riddim); std::string tag (int kit);
const Pad* match (const Kit&, int channel, const std::string& source, float note, double seconds);      // el sonido del kit que sustituye a ese del riddim; nada si no tiene uno parecido
void addMenus (juce::PopupMenu&, bool samples, std::function<void (int kit)> load, std::function<void()> changed = {});      // al principio del menu RIDDIMS: con que sonidos se hacen y cargar un kit solo
//--- en la Kingston: "KIT/<kit>/<sonido>"
bool sample (const std::string& source, kingston::Sample&); std::string source (const Kit&, const Pad&); kingston::Patch patch (const Kit&, const Pad&);
void dress (kingston::Project&, int kit); void project (kingston::Project&, int kit);      // el riddim con ese kit; el kit solo, un sonido por canal
}
