// Sonidos de las maquinas emuladas para los riddims: cada maquina se enciende aparte, toca sus programas nota a nota y se guarda lo que
// sale por sus salidas. Solo se hace una vez; despues se leen de la carpeta de datos cuando un canal los usa.
#pragma once
#include <JuceHeader.h>
#include "core/Project.h"
#include "core/Samples.h"

namespace emu
{
enum Role { Bass, Piano, Clav, Organ, Guitar, Brass, Hit, Sax, Bell, Strings, Kit, kRoles };
struct Sound { const char* name; int machine; int program; Role role; bool mono; };      // machine: romwaves::M1...
const std::vector<Sound>& sounds();
juce::File folder();
bool ready(); bool mayRenew();                                                    // ya estan todos
bool load (const std::string& source, kingston::Sample& out);    // "EMU/M1 Organ 2", "EMU/HR-16#36" o "EMU/MPC60"
kingston::Patch patch (const Sound&);
// cambia los canales de un riddim por sonidos de las maquinas: el mismo patron y las mismas notas. seed: que maquinas le tocan
void dress (kingston::Project&, int seed);

class Baker final : public juce::Thread
{
public:
    Baker() : juce::Thread ("Kingston maquinas") {} ~Baker() override { stopThread (30000); }
    std::atomic<bool> done { false }; juce::String now() { const juce::ScopedLock l (cs); return text; } void run() override; juce::StringArray problems; std::function<void (const char*, const juce::String&)> heard;      // para las pruebas: lo que dice la pantalla en cada programa
private:
    juce::CriticalSection cs; juce::String text; void tell (const juce::String& t) { const juce::ScopedLock l (cs); text = t; } bool machine (int m);
};
}
