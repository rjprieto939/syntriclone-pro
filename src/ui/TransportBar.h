#pragma once
#include "core/AudioEngine.h"
#include "ui/Theme.h"

namespace syntri
{
    /** Boton de transporte con icono dibujado (play, stop, record...). */
    class IconButton : public juce::Button
    {
    public:
        enum class Icon { play, stop, pause, record, loop, toStart, toEnd, rewind, forward, playToEnd,
                          zoomIn, zoomOut, zoomFull, zoomSel, zoomVIn, zoomVOut };

        IconButton (const juce::String& name, Icon i, juce::Colour& c);
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;

    private:
        Icon icon;
        juce::Colour& themeColour;   // referencia al color del tema: cambia con el
        juce::Colour colour() const { return themeColour; }
    };

    /** Pantalla LCD grande del tiempo (estilo Cool Edit). */
    class TimeDisplay : public juce::Component
    {
    public:
        void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
        void setState (const juce::String& s) { if (s != state) { state = s; repaint(); } }
        void paint (juce::Graphics&) override;

    private:
        juce::String text { "0:00.000" }, state;
    };

    /** Cuadro Begin/End/Length para seleccion y vista. */
    class RangeDisplay : public juce::Component
    {
    public:
        void setValues (juce::String selB, juce::String selE, juce::String selL,
                        juce::String viewB, juce::String viewE, juce::String viewL);
        void paint (juce::Graphics&) override;

    private:
        juce::StringArray v { "", "", "", "", "", "" };
    };

    /** Medidor de nivel horizontal estereo de alta precision (Peak + RMS, retencion de picos, clip). */
    class LevelMeter : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
    {
    public:
        explicit LevelMeter (AudioEngine&);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        AudioEngine& engine;
        float peakDb[2] { -96.0f, -96.0f }, rmsDb[2] { -96.0f, -96.0f }, holdDb[2] { -96.0f, -96.0f };
        int holdTicks[2] {};
        bool clip[2] {};
        static constexpr float minDb = -72.0f;
        void timerCallback() override;
        float dbToX (float db, float width) const;
    };

    /** Barra de transporte + zoom + tiempo + rangos. */
    class TransportBar : public juce::Component, private juce::Timer
    {
    public:
        TransportBar (juce::ApplicationCommandManager&, AudioEngine&);
        void resized() override;
        void paint (juce::Graphics&) override;

        TimeDisplay timeDisplay;
        RangeDisplay rangeDisplay;
        juce::Rectangle<int> groupT, groupZ, groupR;
        std::function<void()> onTick;
        void setLoopState (bool on) { loopBtn.setToggleState (on, juce::dontSendNotification); }

    private:
        juce::ApplicationCommandManager& commands;
        AudioEngine& engine;
        IconButton stopBtn, playBtn, pauseBtn, playEndBtn, loopBtn, toStartBtn, rewBtn, fwdBtn, toEndBtn, recBtn;
        IconButton zInBtn, zOutBtn, zFullBtn, zSelBtn, zVInBtn, zVOutBtn;
        juce::OwnedArray<juce::Component> spacers;
        void bind (IconButton&, int commandID);
        void timerCallback() override;
    };
}
