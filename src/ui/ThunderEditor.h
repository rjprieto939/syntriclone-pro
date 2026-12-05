#pragma once
#include "seq/Sequencer.h"
#include "seq/ThunderDrum.h"
#include "ui/Theme.h"

namespace syntri
{
    /** Panel de la TRUENO DS-4 con el aspecto de la caja de ritmos original (estilo Perkons HD-01):
        frontal negro, 4 columnas de voz con mandos numerados 0-10 e interruptores ALGO / MODE / VCF,
        columnas BBD y MASTER, seccion de tempo, rejilla de 4x16 pasos con LED, teclas de voz y
        seccion de modulacion. Los modificadores (SHIFT, LAST, RATCHET, ODDS...) se enganchan con
        un clic para poder usarse con el raton. Nombre y diseno propios, sin logotipos de marca. */
    class ThunderEditor : public juce::Component, private juce::Timer
    {
    public:
        ThunderEditor (seq::SequencerEngine&, int channel);
        ~ThunderEditor() override;
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress&) override;
        std::function<void()> onChanged;
        std::function<void (int, float)> onParamMoved;

        /** Modificadores del panel (publicos para las pruebas). */
        enum Mod { none = 0, shift, last, clear, shuffle, pattern, kit, mod, ratchet, odds1, odds2, prob };
        Mod activeMod = none;
        /** Pulsa una celda de la rejilla (fila = voz, columna = paso) con el modificador activo. */
        void gridClick (int row, int col, bool alt, bool right);
        int selRow = -1, selCol = -1;   // paso seleccionado para parameter locks
        std::array<int, 4> modDest { 0, 0, 0, 0 };

    private:
        seq::SequencerEngine& engine;
        int channel;
        seq::ThunderDrum* td = nullptr;
        struct Knob { std::unique_ptr<juce::Slider> s; int param = -1; int voice = -1; int vp = -1; juce::String label; bool big = false; };
        std::vector<std::unique_ptr<Knob>> knobs;
        struct Switch { int param = -1; int positions = 3; juce::Rectangle<int> r; juce::String title; juce::StringArray legends; };
        std::vector<Switch> switches;
        struct Btn { Mod mod = none; juce::String id, label; juce::Rectangle<int> r; };
        std::vector<Btn> buttons;
        std::unique_ptr<juce::Slider> tempoKnob;
        juce::ComboBox presetBox;
        juce::TextButton savePresetBtn { "Guardar kit..." }, deletePresetBtn { "Borrar" };
        void rebuildPresetBox();
        juce::Rectangle<int> panelArea, gridArea, keysArea, modLed, waveArea;
        std::array<juce::Rectangle<int>, 4> voiceCols, keyRects;
        juce::Rectangle<int> bbdCol, masterCol, tempoArea, modArea;
        int pressedKey = -1;
        juce::String flash; int flashTicks = 0;

        void addKnob (int param, const juce::String& label, int voice = -1, int vp = -1, bool big = false);
        void knobMoved (Knob&);
        juce::Rectangle<int> cellRect (int row, int col) const;
        void buttonClick (const Btn&);
        void refresh();
        void timerCallback() override;
        void say (const juce::String& s) { flash = s; flashTicks = 30; }
    };
}
