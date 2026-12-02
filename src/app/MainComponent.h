#pragma once
#include "core/AudioEngine.h"
#include "core/WaveDocument.h"
#include "ui/WaveformView.h"
#include "ui/MultitrackView.h"
#include "ui/TransportBar.h"

namespace syntri
{
    class StatusBar : public juce::Component
    {
    public:
        void setTexts (const juce::StringArray& t) { if (t != texts) { texts = t; repaint(); } }
        void paint (juce::Graphics&) override;

    private:
        juce::StringArray texts;
    };

    class MainComponent : public juce::Component,
                          public juce::ApplicationCommandTarget,
                          public juce::MenuBarModel,
                          private juce::ChangeListener
    {
    public:
        explicit MainComponent (juce::ApplicationCommandManager&);
        ~MainComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        // ApplicationCommandTarget
        juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
        void getAllCommands (juce::Array<juce::CommandID>&) override;
        void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
        bool perform (const InvocationInfo&) override;

        // MenuBarModel
        juce::StringArray getMenuBarNames() override;
        juce::PopupMenu getMenuForIndex (int index, const juce::String& name) override;
        void menuItemSelected (int, int) override {}

        void openFile (const juce::File&);
        /** Pregunta si hay cambios sin guardar y luego ejecuta 'then'. */
        void confirmDiscard (std::function<void()> then);

        std::function<void (const juce::String&)> onTitleChanged;

    private:
        juce::ApplicationCommandManager& commands;
        juce::AudioFormatManager formatManager;
        AudioEngine engine;
        WaveDocument doc;
        std::unique_ptr<juce::ApplicationProperties> props;

        juce::MenuBarComponent menuBar;
        juce::TextButton waveModeBtn { "Onda" }, multiModeBtn { "Multipista" }, spectralBtn { "Espectral" };
        WaveformView waveView;
        MultitrackView multiView;
        TransportBar transport;
        LevelMeter meter;
        StatusBar status;
        juce::TooltipWindow tooltips { this, 600 };
        std::unique_ptr<juce::FileChooser> chooser;

        bool multitrackMode = false;
        bool loopMode = false;
        juce::int64 pausedAt = -1;

        // Portapapeles interno
        juce::AudioBuffer<float> clipboard;
        double clipboardRate = 44100.0;

        void setMultitrackMode (bool);
        void updateTitle();
        void updateStatus();
        void onTick();
        void changeListenerCallback (juce::ChangeBroadcaster*) override;

        // Archivo
        void doOpen();
        void doSaveAs();
        void saveTo (const juce::File&, int bitDepth);
        void addRecentFile (const juce::File&);

        // Transporte
        void doPlay (bool toEnd);
        void doStop();
        void doRecord();
        void finishRecording (const juce::Array<juce::File>&);

        void showAudioSettings();
        void showAbout();
        void showShortcuts();

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
