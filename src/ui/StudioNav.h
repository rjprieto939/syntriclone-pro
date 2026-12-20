#pragma once
#include <JuceHeader.h>

namespace syntri
{
    /** Barra de navegacion del estudio: las cuatro salas del flujo de trabajo (Produccion / Grabacion /
        Edicion / Stems IA) como selector de hardware, boton para volver a la sala anterior y una
        bombilla piloto analogica (roja = grabando, verde = reproduciendo). */
    class StudioNav : public juce::Component, private juce::Timer
    {
    public:
        enum Section { crear = 0, multipista, onda, xtraker, asr, xs12, numSections };
        StudioNav();
        ~StudioNav() override;
        void setSection (int s) { if (s != section) { section = s; repaint(); } }
        int getSection() const { return section; }
        void setCanGoBack (bool b) { if (b != canBack) { canBack = b; repaint(); } }
        std::function<void (int)> onSection;
        std::function<void()> onBack;
        /** 0 apagada, 1 reproduciendo (verde), 2 grabando (roja). */
        std::function<int()> lampState;
        /** Zona libre a la derecha de los botones (para otros controles de la barra). */
        juce::Rectangle<int> getFreeArea() const { return freeArea; }

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;

        static juce::String sectionName (int s);
        static void drawLamp (juce::Graphics&, juce::Rectangle<float>, int state, float glow);

    private:
        int section = 0, hover = -1, pressed = -1;
        bool canBack = false;
        int lamp = 0; float glow = 0, pulse = 0;
        std::array<juce::Rectangle<int>, numSections> btn;
        juce::Rectangle<int> backBtn, lampArea, freeArea;
        void timerCallback() override;
        int hit (juce::Point<int>) const;
    };

    /** Sonido de bienvenida propio de XStudio (se sintetiza al abrir; unos 2 segundos). */
    class WelcomeChime
    {
    public:
        /** Genera el sonido a la frecuencia indicada (estereo). */
        static juce::AudioBuffer<float> render (double sampleRate);
    };
}
