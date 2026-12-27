// La Planet Phatt como VST3, con sus seis salidas (Main, Sub 1 y Sub 2)
#include <JuceHeader.h>
#include "RomProcessors.h"
#include "plugin/RomWaves.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(); juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return romwaves::make (romwaves::Phatt).release(); }
