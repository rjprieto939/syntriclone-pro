#pragma once
#include <JuceHeader.h>

namespace syntri::fx
{
    /** ChromaSuite (multiefecto de 4 modulos) como insert nativo de XStudio: mismo motor y mismo frontal
        que el VST3 ChromaSuite (plugins/ChromaSuite). */
    std::unique_ptr<juce::AudioPluginInstance> makeChromaSuite();
}
