#pragma once
#include "ui/rtconsole/RtConsoleView.h"
#include "seq/Sequencer.h"

namespace syntri::rtui
{
    /** La consola RETRACKER como mezclador (opcional) del Channel Rack: cada canal del rack entra en su
        tira, con el mismo sonido que en Retracker. Se activa desde su ventana y se recuerda. */
    /** A quien mezcla la consola (Channel Rack del modo CREAR o pistas del Multipista). */
    struct ConsoleTarget
    {
        juce::String title, prefKey, what;
        std::function<void (rtc::Console*)> attach;
        std::function<juce::SpinLock&()> lock;
        std::function<double()> rate, tempo;
        std::function<int()> count;
        std::function<juce::String (int)> name;
        std::function<juce::Colour (int)> colour;
        std::function<bool()> playing;
        std::function<double()> position;   // segundos (automatizacion de la consola)
    };

    class RackConsoleManager : private juce::Timer
    {
    public:
        explicit RackConsoleManager (ConsoleTarget);
        RackConsoleManager (seq::SequencerEngine&, std::function<juce::String (int)> nameFor);
        ~RackConsoleManager() override;
        bool isEnabled() const { return enabled; }
        void setEnabled (bool on);
        void openWindow (juce::Component* centreAround);
        /** Modelo de mesa: "analog" (RETRACKER 16x4) o "digital" (RT-16D). Se recuerda. */
        void setDesk (const juce::String& d);
        juce::String getDesk() const { return model.desk; }
        rtc::Console& getConsole() { return console; }

    private:
        ConsoleTarget target;
        rtc::Console console;
        ConsoleModel model;
        bool enabled = false, dirty = false;
        juce::uint32 dirtyAt = 0;
        double preparedRate = 0;
        juce::Component::SafePointer<juce::Component> window;
        ConsoleView* view = nullptr;
        void syncChannels (bool force);
        void attach();
        void save();
        void timerCallback() override;
    };
}
