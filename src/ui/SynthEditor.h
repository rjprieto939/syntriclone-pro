#pragma once
#include "seq/Sequencer.h"
#include "seq/NativeSynths.h"
#include "ui/Theme.h"
#include "ui/HardwareLook.h"

namespace syntri
{
    namespace seq { class SubSynth; }

    /** Panel de los sintes y cajas de ritmos nativos con aspecto de maquina real: laterales de madera
        o metal, logo serigrafiado, pantalla (LCD, VFD o LED) con el preset y el ultimo valor tocado,
        secciones con mandos de faldon moleteado, faders con escala para envolventes y niveles,
        interruptores con LED, tornillos y un teclado para tocar. Cada maquina tiene su propia piel. */
    class SynthEditor : public juce::Component, private juce::Timer, private juce::MidiKeyboardState::Listener
    {
    public:
        SynthEditor (seq::SequencerEngine&, int channel);
        ~SynthEditor() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;
        std::function<void()> onChanged;
        /** Movimiento de un parametro por el usuario (indice, valor normalizado 0..1) para grabar automatizacion. */
        std::function<void (int, float)> onParamMoved;

        /** Acceso a los parametros: permite usar el mismo panel con cualquier sinte nativo. */
        struct Model
        {
            juce::String typeId, typeName;
            std::vector<seq::SynthParamInfo> params;
            std::function<float (int)> get;
            std::function<void (int, float)> set;
            std::function<std::vector<juce::String>()> presets;
            std::function<void (const juce::String&)> applyPreset;
            std::function<juce::String()> presetName;
            std::function<void()> init;
            std::function<juce::String (const juce::String&)> savePreset;   // vacio = no se puede
            std::function<void (const juce::String&)> deletePreset;
            std::function<bool (const juce::String&)> isUserPreset;
            const void* identity = nullptr;   // instrumento editado (para cerrar si desaparece)
            std::function<void (int, int)> playNote;   // tocar sin secuenciador (nota, velocidad; 0 = soltar)
        };
        /** Panel para el sinte sustractivo clasico (SubSynth). */
        static SynthEditor* forSubSynth (seq::SequencerEngine&, int channel, seq::SubSynth&);
        /** Panel para un sinte nativo cargado en un rack (pistas MIDI de la multipista). */
        static SynthEditor* forInstrument (seq::ParamInstrument&, std::function<void (int, int)> playNote);

    private:
        SynthEditor (seq::SequencerEngine*, int channel, Model);
        void build();
        void key (int note, int velocity);
        bool sequencerPlaying() const;
        seq::SequencerEngine* engine;
        int channel;
        Model model;
        hw::Skin skin;
        hw::Look look;
        enum class Kind { knob, fader, ledSwitch, combo };
        struct Ctl
        {
            int index;
            Kind kind;
            std::unique_ptr<juce::Slider> slider;
            std::unique_ptr<juce::ComboBox> combo;
            std::unique_ptr<juce::TextButton> sw;
            juce::String label;
            juce::Rectangle<int> labelArea;
        };
        struct Section { juce::String name; std::vector<int> ctls; juce::Rectangle<int> area; };
        std::vector<std::unique_ptr<Ctl>> ctls;
        std::vector<Section> sections;
        juce::ComboBox presetBox, noteBox;
        juce::TextButton prevBtn { "<" }, nextBtn { ">" }, initBtn { "INIT" }, saveBtn { "GUARDAR" }, deleteBtn { "BORRAR" };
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
        AuditionButton playBtn { "PROBAR" };
        juce::MidiKeyboardState keyState;
        std::unique_ptr<juce::MidiKeyboardComponent> keyboard;
        juce::Rectangle<int> headerArea, logoArea, displayArea, bodyArea, keysArea, leftCheek, rightCheek;
        juce::String lastParam;
        int lastParamIndex = -1;

        static Kind classify (const seq::SynthParamInfo&);
        juce::String valueText (int index) const;
        void moved (int index, float value, bool byUser);
        void audition();
        void rebuildPresetList();
        void refreshFromSynth();
        void selectPreset (int idx);
        int layoutBody (juce::Rectangle<int> area, bool apply);
        void timerCallback() override;
        void handleNoteOn (juce::MidiKeyboardState*, int, int note, float vel) override;
        void handleNoteOff (juce::MidiKeyboardState*, int, int note, float) override;
        static constexpr int cheekW = 26, headerH = 86, keysH = 78, rowH = 184, maxBodyW = 1180;
    };
}
