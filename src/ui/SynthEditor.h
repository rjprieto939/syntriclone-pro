#pragma once
#include "seq/Sequencer.h"
#include "seq/NativeSynths.h"
#include "ui/Theme.h"

namespace syntri
{
    /** Editor visual de los sintes nativos: perillas por secciones, preajustes y boton para probar. */
    class SynthEditor : public juce::Component, private juce::Timer
    {
    public:
        SynthEditor (seq::SequencerEngine&, int channel);
        void paint (juce::Graphics&) override;
        void resized() override;
        std::function<void()> onChanged;
        /** Movimiento de un parametro por el usuario (indice, valor normalizado 0..1) para grabar automatizacion. */
        std::function<void (int, float)> onParamMoved;

    private:
        seq::SequencerEngine& engine;
        int channel;
        seq::ParamInstrument* synth;
        struct Ctl
        {
            int index;
            std::unique_ptr<juce::Slider> knob;
            std::unique_ptr<juce::ComboBox> combo;
            std::unique_ptr<juce::Label> label;
        };
        struct Group { juce::String name; std::vector<int> ctls; juce::Rectangle<int> area; };
        std::vector<std::unique_ptr<Ctl>> ctls;
        std::vector<Group> groups;
        juce::ComboBox presetBox;
        juce::TextButton prevBtn { "<" }, nextBtn { ">" }, initBtn { "Init" }, saveBtn { "Guardar preset..." }, deleteBtn { "Borrar" };
        void rebuildPresetList();
        class AuditionButton : public juce::TextButton
        {
        public:
            using juce::TextButton::TextButton;
            std::function<void (bool)> onPress;
            void buttonStateChanged() override
            {
                const bool down = isDown();
                if (down != was) { was = down; if (onPress) onPress (down); }
            }
        private:
            bool was = false;
        };
        AuditionButton playBtn { juce::CharPointer_UTF8 ("\xe2\x96\xb6 Probar (mantener)") };
        juce::ComboBox noteBox;
        void refreshFromSynth();
        int slotRows (const Group&) const;
        void selectPreset (int idx);
        void timerCallback() override;
        static constexpr int knobW = 78, knobH = 84;
    };
}
