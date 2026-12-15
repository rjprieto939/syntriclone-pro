#pragma once
#include "ChromaHost.h"

namespace chroma
{
    /** Frontal de ChromaSuite: chasis crema, perillas de colores por modulo, LED y lista de efectos de cada
        modulo, banda negra con SECONDARY / GESTURE / FX SETUP / COPY-SAVE y matriz de puntos, logotipo,
        pantalla de 4 barras y dos footswitches (TAP-CAPTURE y BYPASS-PRESETS). Vectorial y redimensionable. */
    class Face : public juce::Component, private juce::Timer
    {
    public:
        explicit Face (Host&);
        ~Face() override;
        static constexpr int baseW = 660, baseH = 800;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;

        bool secondary = false, fxSetup = false, presetMode = false;

    private:
        Host& host;
        struct Knob { juce::String primary, secondary; juce::Point<float> c; float r; juce::Colour cap; int module; };
        std::vector<Knob> knobs;
        int dragKnob = -1; float dragStart = 0; float dragValue = 0;
        int hoverKnob = -1;
        // zonas de clic
        enum Hit { none, knob, moduleLed, effectRow, secBtn, gestureBtn, setupBtn, saveBtn, footL, footR, presetName, display };
        struct HitInfo { Hit kind = none; int index = -1; int sub = -1; };
        HitInfo pressed;
        juce::uint32 pressTime = 0;
        bool holdFired = false;
        std::vector<int> orderEntry;       // FX SETUP: modulos pulsados en orden
        juce::uint32 tapFlash = 0, saveFlash = 0;
        juce::String toast; juce::uint32 toastUntil = 0;

        HitInfo hitTest (juce::Point<float>) const;
        int paramForKnob (int k) const;
        float norm (int param) const;
        void setNorm (int param, float n);
        void timerCallback() override;
        void holdAction (const HitInfo&);
        void clickAction (const HitInfo&, const juce::MouseEvent&);
        void showPresetMenu();
        void showSaveMenu();
        void showSetupMenu();
        void say (const juce::String& s) { toast = s; toastUntil = juce::Time::getMillisecondCounter() + 1800; }
        juce::Rectangle<float> moduleBox (int m) const;
        juce::Point<float> ledPos (int m) const;
        void drawKnob (juce::Graphics&, const Knob&, float value, bool hot) const;
        juce::String valueText (int param) const;
    };

    class Editor : public juce::AudioProcessorEditor
    {
    public:
        Editor (juce::AudioProcessor&, Host&);
        void resized() override;
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1c1c1e)); }
    private:
        Face face;
        juce::ComponentBoundsConstrainer constrainer;
    };

    juce::Colour effectColour (int index);
    juce::Colour moduleColour (int module);
}
