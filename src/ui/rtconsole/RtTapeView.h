#pragma once
#include "fx/rtconsole/RtTape.h"
#include "ui/rtconsole/RtWidgets.h"
#include <set>

/** Frontal de la RETRACKER RT-8 (como en Retracker): marca, pantalla VFD con el contador
    HH:MM:SS:FF, estado y medidores de 8 pistas, transporte (REW, FFWD, STOP, PLAY, REC), SET y
    LOCATE 1-4, AUTO PLAY / AUTO RTN / AUTO REC / DIGITAL IN, las 8 pistas (REC ENABLE, fuente, nivel,
    paneo), los ajustes (PITCH, WARMTH, maquina, calidad, NR, INPUT, CLOCK, DITHER, MONITOR) y las salidas. */
namespace syntri::rtui
{
    struct TapeHooks
    {
        std::function<void()> play, pause;
        std::function<void (double)> seek;
        std::function<double()> position, length;
        std::function<bool()> isPlaying;
        std::function<juce::StringArray()> sourceValues, sourceNames;   // fuentes que se pueden grabar
        std::function<void (juce::uint64)> hold;                       // pistas de la cinta que no deben sonar mientras se graban
        std::function<void (const std::set<int>&)> tracksRecorded;     // guardar lo grabado y llevarlo a la consola
        std::function<void()> toConsole, mixdown, toDaw;
        std::function<void (const std::set<int>&)> erase;
        std::function<void()> changed;                                 // guardar los ajustes
        std::function<void (const juce::String&, bool)> message;
    };

    class TapeUnit : public juce::Component, private juce::Timer
    {
    public:
        TapeUnit (rtc::TapeMachine&, rtc::TapeSettings&, TapeHooks);
        ~TapeUnit() override;
        void rebuild();
        void paint (juce::Graphics&) override;
        void resized() override;
        static constexpr int preferredHeight = 268;
        void setRec (bool on);
        void applySettings();

    private:
        class Vfd;
        rtc::TapeMachine& tm;
        rtc::TapeSettings& ts;
        TapeHooks hooks;
        std::unique_ptr<Vfd> vfd;
        juce::OwnedArray<juce::Component> items;
        std::array<Switch*, 8> armBtns {};
        Switch* setBtn = nullptr;
        juce::String state = "stop";
        int shuttle = 0;
        double returnTo = 0, shuttleSpeed = 4;
        juce::uint32 lastT = 0, preroll = 0;
        bool setLoc = false;
        std::array<float, 8> meters {}, holds {};
        std::array<juce::uint32, 8> clips {};
        void timerCallback() override;
        void tapePlay();
        void tapeStop();
        void tapeShuttle (int dir);
        void tapeLocate (int i);
        template <typename T> T* add (T* c, int x, int y, int w, int h) { items.add (c); addAndMakeVisible (c); c->setBounds (x, y, w, h); return c; }
    };
}
