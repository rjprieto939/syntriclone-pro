#pragma once
// Sala completa: barra "Studio Bridge" (carpeta de EPROM/OS, encendido, disco del sistema, estado) + panel.
#include "gui/Asr10Panel.h"

namespace asr10
{
    class Asr10Studio : public juce::Component, private juce::Timer
    {
    public:
        explicit Asr10Studio (Asr10Host&);
        ~Asr10Studio() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        Asr10Panel& getPanel() { return panel; }
        /** Arranca con la carpeta guardada (si la hay). */
        void autoStart();
        void chooseFolder();

    private:
        Asr10Host& host;
        Asr10Panel panel;
        juce::TextButton folderBtn { "Carpeta EPROM / OS..." }, powerBtn { "Encender / reiniciar" };
        juce::ComboBox diskBox;
        juce::Label status, hint;
        std::unique_ptr<juce::FileChooser> chooser;
        void refresh();
        void timerCallback() override;
    };
}
