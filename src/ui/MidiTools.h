#pragma once
#include "core/ControlSurface.h"
#include "seq/Sequencer.h"
#include "ui/Theme.h"
#include <deque>

namespace syntri
{
    /** Registro global de la actividad MIDI (entradas reales y simulador), para el monitor. Seguro entre hilos. */
    class MidiLog
    {
    public:
        struct Entry { juce::uint64 seq; double timeMs; juce::String source; juce::MidiMessage msg; };
        static void push (const juce::String& source, const juce::MidiMessage&);
        /** Copia las entradas con numero de secuencia > after. */
        static void readSince (juce::uint64 after, std::vector<Entry>& out);
    };

    /** Monitor MIDI: muestra cada mensaje que llega por las entradas MIDI activas y el simulador. */
    class MidiMonitor : public juce::Component, private juce::MidiInputCallback, private juce::Timer, private juce::ListBoxModel
    {
    public:
        explicit MidiMonitor (juce::AudioDeviceManager&);
        ~MidiMonitor() override;
        void resized() override;
        void paint (juce::Graphics&) override;

        /** Texto descriptivo de un mensaje, con el significado MCU/HUI cuando se reconoce. */
        static juce::String describe (const juce::MidiMessage&);

    private:
        juce::AudioDeviceManager& dm;
        std::deque<MidiLog::Entry> rows;
        juce::uint64 lastSeq = 0;
        juce::ListBox list { "midi", this };
        juce::ToggleButton hideClock { "Ocultar reloj (F8) y Active Sensing" }, pause { "Pausa" };
        juce::TextButton clearBtn { "Borrar" };
        juce::Label inputs;

        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
        void timerCallback() override;
        int getNumRows() override { return (int) rows.size(); }
        void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
        void refreshInputs();
    };

    /** Simulador de superficie de control (Model 12 / Mackie / HUI) y de MIDI Clock externo,
        para probar sin el aparato. Genera exactamente los mensajes que enviaria la superficie. */
    class SurfaceSimulator : public juce::Component, private juce::Timer, private juce::HighResolutionTimer
    {
    public:
        struct Hooks
        {
            std::function<ControlSurface*()> surface;
            std::function<int()> getProtocol;
            std::function<void (int)> setProtocol;
            std::function<bool()> getFollowClock;
            std::function<void (bool)> setFollowClock;
        };
        SurfaceSimulator (seq::SequencerEngine&, Hooks);
        ~SurfaceSimulator() override;
        void resized() override;
        void paint (juce::Graphics&) override;

    private:
        seq::SequencerEngine& sequencer;
        Hooks hooks;

        struct Strip
        {
            juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::TextBoxBelow };
            juce::Slider vpot { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
            juce::TextButton rec { "REC" }, solo { "SOLO" }, mute { "MUTE" }, sel { "SEL" };
            juce::Label name;
            double lastPot = 0.0;
        };
        std::array<Strip, 9> strips; // 8 canales + maestro
        juce::ComboBox protoBox;
        juce::TextButton bankL { "< BANK" }, bankR { "BANK >" }, rew { "REW" }, ff { "FF" }, stopB { "STOP" }, play { "PLAY" },
                         recB { "REC" }, loop { "LOOP" };
        juce::Label activity, clockTitle, help;
        juce::Slider bpm { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ToggleButton clockOn { "Enviar MIDI Clock" }, follow { "El secuenciador sigue el reloj" };
        juce::TextButton startB { "START" }, contB { "CONTINUE" }, stopClock { "STOP" };

        std::atomic<bool> clockRunning { false };
        std::atomic<double> clockBpm { 120.0 };
        double nextClockMs = 0.0;

        bool isHui() const { return hooks.getProtocol && hooks.getProtocol() == ControlSurface::hui; }
        void toSurface (const juce::MidiMessage&);
        void toSequencer (const juce::MidiMessage&);
        void pressButton (int mcuNote, int huiZone, int huiPort);
        void moveFader (int ch, int value);
        void turnPot (int ch, int delta);
        void timerCallback() override;
        void hiResTimerCallback() override;
    };
}
