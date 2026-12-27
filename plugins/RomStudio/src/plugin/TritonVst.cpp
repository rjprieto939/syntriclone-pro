// La Triton como VST3, con sus seis salidas (L/R y las individuales 1-2 y 3-4)
#include <JuceHeader.h>
#include "RomProcessors.h"
#include "plugin/RomWaves.h"
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(); juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return romwaves::make (romwaves::Triton).release(); }
