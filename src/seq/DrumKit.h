#pragma once
#include <JuceHeader.h>

namespace syntri::seq
{
    struct KitSound
    {
        int pad;
        juce::String name;
        juce::AudioBuffer<float> data;
    };

    /** Kit de bateria por defecto sintetizado (sin muestras de terceros): 16 sonidos en el banco A. */
    std::vector<KitSound> makeDefaultKit (double sampleRate);
}
