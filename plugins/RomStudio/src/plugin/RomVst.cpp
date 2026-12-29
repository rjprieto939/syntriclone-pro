// Una maquina clasica como VST3: cual, lo dice ROM_MACHINE (M1, TR-707, HR-16, MPC60, Proteus, U-110 o DX100)
#include <JuceHeader.h>
#include "RomProcessors.h"
#include "plugin/RomWaves.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(); juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return romwaves::make (romwaves::ROM_MACHINE).release(); }
