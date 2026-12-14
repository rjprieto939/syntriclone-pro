#pragma once
#include <JuceHeader.h>
#include "core/PitchDetect.h"

namespace syntri
{
    /** AFINADOR: escucha una entrada de la tarjeta y muestra la nota, los cents y la frecuencia.
        Funciona en todos los modos (Onda, Multipista y Crear) porque lee la entrada directamente. */
    class TunerComponent : public juce::Component, private juce::Timer
    {
    public:
        explicit TunerComponent (juce::StringArray inputNames);
        ~TunerComponent() override;
        void paint (juce::Graphics&) override;
        void resized() override;

        /** Analiza un bloque (tambien lo usan las pruebas). */
        void analyse (const float* x, int n, double sr);
        double getHz() const { return shownHz; }
        double getCents() const { return shownCents; }
        int getMidi() const { return shownMidi; }

    private:
        juce::ComboBox input, instrument;
        juce::Slider refA;
        juce::Label refLabel { {}, "La4 =" };
        std::vector<float> buf;
        long long lastPos = -1;
        double shownHz = 0, shownCents = 0, level = 0, clarity = 0;
        int shownMidi = -1, holdFrames = 0;
        std::vector<double> recent;
        void timerCallback() override;
        juce::Array<int> stringsFor (int instrumentIndex) const;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerComponent)
    };
}
