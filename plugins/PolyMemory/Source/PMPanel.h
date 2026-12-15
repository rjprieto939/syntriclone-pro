#pragma once
#include "PMHost.h"
#include <set>

namespace pm
{
    /** Panel frontal completo: laterales de madera, panel oscuro con marco de aluminio y sus modulos
        (controladores, System Controller con display rojo de 7 segmentos y alfanumerico + teclado
        numerico, Modulation, Oscillators 1-2-3, Mixer, Filter/Amplifier, Outputs), riel de madera con la
        placa del nombre, ruedas de pitch y modulacion y teclado de 61 teclas. Todo vectorial. */
    class Panel : public juce::Component, private juce::Timer
    {
    public:
        explicit Panel (Host&);
        ~Panel() override;
        static constexpr int baseW = 1700, baseH = 700;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress&) override;
        bool keyStateChanged (bool isKeyDown) override;

    private:
        enum Kind { knob, toggle, cycle, bit, key, action };
        struct Ctl
        {
            Kind kind; int param = -1; int bitMask = 0;
            juce::Point<float> c; float r = 16;
            juce::String label, action;
            juce::Colour led { 0xffff2a1a };
        };
        Host& host;
        std::vector<Ctl> ctls;
        int drag = -1; float dragStart = 0; int hover = -1;
        // teclado y ruedas
        int keyHeld = -1, octave = 0;
        float pitchWheel = 0, modWheel = 0;
        int wheelDrag = 0; float wheelStart = 0;
        std::set<int> pcKeys;
        // programador
        juce::String entry;           // digitos tecleados
        bool storeMode = false;
        juce::String message; juce::uint32 messageUntil = 0;
        juce::uint32 tuneFlash = 0;

        void build();
        void add (Kind k, const char* param, float x, float y, const char* label, float r = 16, int bitMask = 0);
        void addAction (const char* action, float x, float y, const char* label, float r = 11);
        int hitCtl (juce::Point<float>) const;
        int keyAt (juce::Point<float>) const;
        float norm (const Ctl&) const;
        bool lit (const Ctl&) const;
        void press (int index);
        void keypad (const juce::String& action);
        void say (const juce::String& s, int ms = 1600) { message = s; messageUntil = juce::Time::getMillisecondCounter() + (juce::uint32) ms; }
        void timerCallback() override;
        void showBankMenu();
        juce::String valueText (const Ctl&) const;
        // dibujo
        void drawWood (juce::Graphics&, juce::Rectangle<float>, bool vertical) const;
        void drawModule (juce::Graphics&, juce::Rectangle<float>, const juce::String& title) const;
        void drawKnob (juce::Graphics&, const Ctl&, bool hot) const;
        void drawButton (juce::Graphics&, const Ctl&, bool on, bool down) const;
        void drawSevenSeg (juce::Graphics&, juce::Rectangle<float>, const juce::String& digits) const;
        void drawAlpha (juce::Graphics&, juce::Rectangle<float>, const juce::String& text) const;
        void drawKeyboard (juce::Graphics&) const;
        void drawWheels (juce::Graphics&) const;
        juce::Rectangle<float> keyRect (int index, bool& black) const;
        static constexpr int numKeys = 61, lowNote = 36;
        static constexpr float kbX = 252, kbY = 402, kbW = 1408, kbH = 270;
        int pressedKey = -1;
    };

    class Editor : public juce::AudioProcessorEditor
    {
    public:
        Editor (juce::AudioProcessor&, Host&);
        void resized() override;
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colours::black); }
    private:
        Panel panel;
        juce::ComponentBoundsConstrainer constrainer;
    };
}
