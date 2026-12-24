#pragma once
// Sala completa: barra "Studio Bridge" (carpeta de EPROM/OS, encendido, disco del sistema, estado) + panel.
#include "gui/Asr10Panel.h"
#include "gui/Asr10Photo.h"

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
        static constexpr int barH = 66;
        Asr10Host& host;
        Asr10Panel panel;
        std::unique_ptr<juce::AudioProcessor> stub;             // solo para el panel con foto
        std::unique_ptr<xstudio::PhotoPanel> photo;
        juce::TextButton folderBtn { "Carpeta EPROM / OS..." }, powerBtn { "Reiniciar" };
        juce::ComboBox diskBox;
        juce::TextButton openDiskBtn { "Abrir disco..." }, saveDiskBtn { "Guardar disco" }, newDiskBtn { "Disco nuevo..." }, scsiBtn { "SCSI..." };
        void showScsiMenu();
        juce::TextButton sampleFileBtn { "Samplear archivo..." }, playFileBtn { "Reproducir en la entrada" };
        juce::TextButton wavBtn { "Grabar salida WAV" }, midiBtn { "Grabar MIDI OUT" };
        juce::TextButton saveProjBtn { "Guardar proyecto..." }, openProjBtn { "Abrir proyecto..." }, midiDevBtn { "Controlador MIDI..." }, makeDiskBtn { "Disco con WAV/MP3..." };
        juce::Label status, hint;
        juce::String lastDiskBuild;
        void launchChooser (const juce::String& title, const juce::String& patterns, bool save, std::function<void (const juce::File&)> done);
        std::unique_ptr<juce::FileChooser> chooser;
        void refresh();
        void timerCallback() override;
    };
}
