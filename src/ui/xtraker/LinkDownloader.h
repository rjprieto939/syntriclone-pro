#pragma once
#include <JuceHeader.h>

namespace syntri
{
    /** AudioConverter dentro de XStudio: descarga el audio de un enlace (YouTube y los sitios que admite
        yt-dlp) en alta calidad, quita patrocinios, intros y outros con SponsorBlock y lo abre en el
        editor de onda. Usa el motor incluido (yt-dlp + FFmpeg), sin ventanas externas. */
    class LinkDownloader : public juce::Component, private juce::Timer
    {
    public:
        LinkDownloader();
        ~LinkDownloader() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        /** Al terminar: abrir el archivo (editor de onda) o mandarlo a Xtraker. */
        std::function<void (const juce::File&)> onOpenInWave, onOpenInXtraker;
        void start (const juce::String& url);

    private:
        juce::TextEditor url;
        juce::TextButton pasteBtn { "Pegar" }, folderBtn { "Carpeta..." }, downloadBtn { "DESCARGAR" }, cancelBtn { "Cancelar" },
                         waveBtn { "ABRIR EN ONDA" }, xtrakerBtn { "ABRIR EN XTRAKER" }, showBtn { "Mostrar archivo" };
        juce::ComboBox format;
        juce::ToggleButton sponsor { "Quitar patrocinios, intros y outros (SponsorBlock)" }, autoOpen { "Abrir en Onda al terminar" };
        juce::Label status, folderLabel;
        juce::File folder, result;
        int callId = -1;
        float pct = 0.0f;
        std::unique_ptr<juce::FileChooser> chooser;
        void timerCallback() override { repaint(); }
        void setBusy (bool);
    };
}
