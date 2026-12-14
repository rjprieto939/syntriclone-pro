#pragma once
#include <JuceHeader.h>
#include "seq/MixAssistant.h"

namespace syntri
{
    /** Ventana del ASISTENTE DE MEZCLA: analiza, muestra la propuesta canal por canal y la aplica
        (o la deshace dejando todo como estaba). */
    class MixAssistantComponent : public juce::Component
    {
    public:
        struct Hooks
        {
            std::function<std::vector<seq::MixSuggestion>()> analyse;
            /** Aplica: volumen y paneo, EQ, compresion, limitador en el master. */
            std::function<void (const std::vector<seq::MixSuggestion>&, bool volPan, bool eq, bool comp, bool master)> apply;
            std::function<bool()> undo;   // devuelve false si no hay nada que deshacer
        };
        explicit MixAssistantComponent (Hooks);
        void paint (juce::Graphics&) override;
        void resized() override;
        void runAnalysis();
        const std::vector<seq::MixSuggestion>& getSuggestions() const { return sugs; }

    private:
        Hooks hooks;
        std::vector<seq::MixSuggestion> sugs;
        juce::TextButton analyseBtn { "ANALIZAR LA MEZCLA" }, applyBtn { "APLICAR" }, undoBtn { "DESHACER" };
        juce::ToggleButton volPan { "Volumen y paneo" }, eq { "EQ" }, comp { "Compresion" }, master { "Limitador en el master" };
        juce::Label status;
        juce::ListBox list;
        struct Model : juce::ListBoxModel
        {
            MixAssistantComponent* w = nullptr;
            int getNumRows() override { return (int) w->sugs.size(); }
            void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool sel) override;
        } model;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixAssistantComponent)
    };
}
