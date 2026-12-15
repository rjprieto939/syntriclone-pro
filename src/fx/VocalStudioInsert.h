#pragma once
#include <JuceHeader.h>

namespace syntri::fx
{
    /** VocalStudio Pro (cadena vocal completa) como efecto nativo de XStudio: mismo motor y frontal que el VST3. */
    std::unique_ptr<juce::AudioPluginInstance> makeVocalStudio();
}
