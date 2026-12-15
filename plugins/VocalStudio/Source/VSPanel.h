#pragma once
#include "VSHost.h"

namespace vs
{
    /** Interfaz de VocalStudio Pro como equipo real de estudio: una unidad maestra arriba (presets, VU de
        entrada y salida, afinador, analizador, controles globales y, en Standalone, beat y grabador) y dos
        racks de 19" con una unidad por modulo, en el orden de la cadena. Cada unidad tiene su frontal:
        orejas con tornillos, POWER (bypass), SOLO, flechas para reordenar, perillas, VU de aguja o LEDs. */
    class Panel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
    {
    public:
        explicit Panel (Host&);
        ~Panel() override;
        static constexpr int baseW = 1360, baseH = 1080;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseMove (const juce::MouseEvent&) override;
        bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
        void filesDropped (const juce::StringArray&, int, int) override;

    private:
        enum Kind { knob, stepKnob, toggle, choice, button };
        struct Ctl { Kind kind; int param = -1; juce::String action, label; juce::Point<float> c; float r = 16; int style = 0; int module = -1; };
        Host& host;
        std::vector<Ctl> ctls;
        std::array<juce::Rectangle<float>, numModules> unitRect;
        int drag = -1, hover = -1; float dragStart = 0;
        juce::String toast; juce::uint32 toastUntil = 0;
        // analizador
        juce::dsp::FFT fft { 11 };
        std::vector<float> fftIn = std::vector<float> (4096), specAvg = std::vector<float> (1024, -100.0f), ring = std::vector<float> (2048);
        int ringPos = 0;
        // VU (balisticas)
        float vuIn = -60, vuOut = -60;
        std::array<float, numModules> grVu {};
        // aprendizaje de la voz
        bool learning = false; juce::AudioBuffer<float> learnBuf; int learnPos = 0;

        void layout();
        void addUnitControls (int module, juce::Rectangle<float> r);
        int hitCtl (juce::Point<float>) const;
        float norm (const Ctl&) const;
        void setNorm (const Ctl&, float n);
        void press (const Ctl&, const juce::MouseEvent&);
        void action (const juce::String& a, int module);
        void timerCallback() override;
        void say (const juce::String& s) { toast = s; toastUntil = juce::Time::getMillisecondCounter() + 2200; }
        void loadReference (const juce::File&);
        void applyReference();
        void showPresetMenu();
        void savePreset();
        void showSlotMenu (int slot);
        juce::String valueText (const Ctl&) const;
        // dibujo
        void drawHeader (juce::Graphics&);
        void drawRack (juce::Graphics&, juce::Rectangle<float>);
        void drawUnit (juce::Graphics&, int module);
        void drawKnob (juce::Graphics&, const Ctl&, bool hot) const;
        void drawToggle (juce::Graphics&, const Ctl&, bool on) const;
        void drawVu (juce::Graphics&, juce::Rectangle<float>, float value, bool gr, const juce::String& label) const;
        void drawLeds (juce::Graphics&, juce::Rectangle<float>, float grDb) const;
        void drawTuner (juce::Graphics&, juce::Rectangle<float>, bool big) const;
        void drawSpectrum (juce::Graphics&, juce::Rectangle<float>) const;
        void drawMatchCurve (juce::Graphics&, juce::Rectangle<float>) const;
    };

    class Editor : public juce::AudioProcessorEditor
    {
    public:
        Editor (juce::AudioProcessor&, Host&);
        void resized() override;
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff111214)); }
    private:
        Panel panel;
        juce::ComponentBoundsConstrainer constrainer;
    };
}
