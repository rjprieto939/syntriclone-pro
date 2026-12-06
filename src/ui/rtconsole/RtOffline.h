#pragma once
#include "ui/rtconsole/RtConsoleView.h"

namespace syntri::rtui
{
    /** Render offline de la consola (mezcla impresa con todo su sonido). stems[i] a la frecuencia sr.
        onlyChannel >= 0: solo ese canal con su cadena y envios (sin mute ni fader master), como Retracker. */
    juce::AudioBuffer<float> renderMix (const ConsoleModel&, const std::vector<std::shared_ptr<juce::AudioBuffer<float>>>& stems,
                                        const std::vector<bool>& mono, double sr, int onlyChannel = -1,
                                        std::function<bool (float)> progress = {});

    /** MATCH de Retracker: EQ de 10 bandas + ganancia para acercar la mezcla a la referencia. */
    struct MatchResult { std::vector<std::pair<float, float>> bands; float gainDb = 0, mixLoud = 0, refLoud = 0; };
    MatchResult matchReference (const juce::AudioBuffer<float>& mix, double mixSr, const juce::AudioBuffer<float>& ref, double refSr, float strength = 0.7f);

    bool writeWav24 (const juce::AudioBuffer<float>&, double sr, const juce::File&);
}
