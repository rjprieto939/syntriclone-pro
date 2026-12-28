// La Emulator II como VST3, con sus diez salidas
#include <JuceHeader.h>
#include "Emulators.h"
#include "plugin/RomWaves.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(); juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return romwaves::make (romwaves::Emulator2).release(); }
