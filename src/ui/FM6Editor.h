#pragma once
#include "seq/Sequencer.h"
#include "seq/FM6Synth.h"
#include "ui/Theme.h"

namespace syntri
{
    /** Panel del FM-6 con aspecto de sinte FM de hardware: pantalla LCD con el preset y el diagrama
        del algoritmo, navegador de presets por categorias y 6 tiras de operador (ratio, desafinacion,
        nivel, envolvente ADSR con grafica, velocidad) mas la seccion global (feedback, LFO, modo...). */
    class FM6Editor : public juce::Component, private juce::Timer
    {
    public:
        FM6Editor (seq::SequencerEngine&, int channel);
        ~FM6Editor() override { setLookAndFeel (nullptr); }
        void paint (juce::Graphics&) override;
        void resized() override;
        std::function<void()> onChanged;
        std::function<void (int, float)> onParamMoved;

    private:
        seq::SequencerEngine& engine;
        int channel;
        seq::FM6Synth* fm = nullptr;
        struct Knob { int param; std::unique_ptr<juce::Slider> s; std::unique_ptr<juce::Label> l; };
        std::vector<std::unique_ptr<Knob>> knobs;
        juce::ComboBox categoryBox, presetBox, monoBox;
        juce::TextButton prevBtn { "<" }, nextBtn { ">" }, algDown { "-" }, algUp { "+" }, saveBtn { "Guardar" }, delBtn { "Borrar" }, playBtn { "Probar" };
        std::vector<juce::String> presetNames;
        juce::Rectangle<int> lcdArea, algArea, opArea, globalArea;
        std::array<juce::Rectangle<int>, 6> opRows, envAreas, meterAreas;

        Knob* addKnob (const juce::String& id, const juce::String& label, bool vertical = false);
        void rebuildPresets();
        void selectPreset (const juce::String& name);
        void refresh();
        void timerCallback() override;
        void drawAlgorithm (juce::Graphics&, juce::Rectangle<int>) const;
    };
}
