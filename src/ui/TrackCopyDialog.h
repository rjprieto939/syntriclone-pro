#pragma once
#include "seq/Sequencer.h"
#include "ui/Theme.h"

namespace syntri
{
    class CreateView;

    /** Copiar pistas (canales) del patron actual a otro patron o a uno nuevo, eligiendo cuales. */
    class TrackCopyDialog : public juce::Component
    {
    public:
        TrackCopyDialog (seq::SequencerEngine&, CreateView&);
        void resized() override;
        void paint (juce::Graphics& g) override { g.fillAll (theme::background); }

        /** Copia las pistas elegidas de 'from' a 'to' (anadir o reemplazar); devuelve las notas copiadas. */
        static int copyTracks (seq::SequencerEngine&, int from, int to, const std::vector<int>& channels, bool replace, bool withAutomation);

    private:
        seq::SequencerEngine& engine;
        CreateView& owner;
        juce::Label title, targetLbl { {}, "Copiar a:" };
        juce::OwnedArray<juce::ToggleButton> checks;
        std::vector<int> channelOf;
        juce::ComboBox target, mode;
        juce::ToggleButton withAuto { "Incluir la automatizacion de esas pistas" };
        juce::TextButton all { "Todas" }, none { "Ninguna" }, doCopy { "Copiar" }, cancel { "Cancelar" };
        void close();
    };
}
