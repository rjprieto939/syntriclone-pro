#pragma once
#include "ui/Theme.h"

namespace syntri
{
    namespace seq { class SequencerEngine; }

    /** Panel COLORES: tema de toda la aplicacion, colores de los pasos, del canal (o pad) elegido y de las notas del rack. */
    class ColourPanel : public juce::Component
    {
    public:
        ColourPanel (seq::SequencerEngine&, juce::String channelName);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        /** Se abre junto al boton, dentro de la aplicacion. */
        static void show (seq::SequencerEngine&, const juce::String& channelName, juce::Component& button);

        /** Pone el tema y los colores guardados; con refresh, repinta toda la aplicacion. */
        static void load();
        static void apply (int skin);
    private:
        seq::SequencerEngine& engine;
        juce::String channel;
        int target = 0;   // 0 canal elegido, 1 pasos, 2 acentos
        juce::Rectangle<int> skinRect (int) const, targetRect (int) const, swatch (int) const, noteRect (int) const, resetRect() const;
        juce::Colour targetColour (int) const;
    };
}
