#pragma once
#include "seq/Sequencer.h"
#include "seq/OB8Synth.h"
#include "ui/Theme.h"

namespace syntri
{
    /** Panel del OB-8 con aspecto de sinte analogico de los 80: frontal negro con laterales de
        madera, secciones serigrafiadas (LFO, VCO 1, VCO 2, filtro, envolventes, Page 2), mandos,
        interruptores con LED y pantalla de LED rojos con el preset. Diseno propio. */
    class OB8Editor : public juce::Component, private juce::Timer
    {
    public:
        OB8Editor (seq::SequencerEngine&, int channel);
        ~OB8Editor() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        std::function<void()> onChanged;
        std::function<void (int, float)> onParamMoved;

    private:
        seq::SequencerEngine& engine;
        int channel;
        seq::OB8Synth* ob = nullptr;
        struct Ctl
        {
            int param = -1;
            std::unique_ptr<juce::Slider> knob;
            std::unique_ptr<juce::TextButton> sw;
            std::unique_ptr<juce::ComboBox> combo;
            std::unique_ptr<juce::Label> label;
            juce::Component* comp() const { return knob ? (juce::Component*) knob.get() : sw ? (juce::Component*) sw.get() : (juce::Component*) combo.get(); }
        };
        struct Section { juce::String title; std::vector<std::unique_ptr<Ctl>> ctls; juce::Rectangle<int> area; int row = 0; };
        std::vector<std::unique_ptr<Section>> sections;
        juce::ComboBox categoryBox, presetBox;
        juce::TextButton prevBtn { "<" }, nextBtn { ">" }, saveBtn { "Guardar" }, delBtn { "Borrar" }, playBtn { "Probar" };
        std::vector<juce::String> presetNames;
        juce::Rectangle<int> headerArea, displayArea;

        void addSection (const juce::String& title, int row, std::initializer_list<std::pair<const char*, const char*>> ids);
        void rebuildPresets();
        void selectPreset (const juce::String& name);
        void refresh();
        void audition();
        void timerCallback() override;
    };
}
