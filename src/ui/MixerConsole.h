#pragma once
#include "core/Session.h"
#include "core/PluginHost.h"
#include "ui/Theme.h"
#include "ui/HardwareLook.h"

namespace syntri
{
    class MixerConsole;

    /** Tira de canal de la consola (pista, bus o maestro). */
    class ChannelStrip : public juce::Component
    {
    public:
        enum class Kind { track, bus, master };
        ChannelStrip (MixerConsole&, Kind, int index);
        void refresh();
        void updateMeter();
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;

        Kind kind;
        int index;

    private:
        MixerConsole& owner;
        juce::ComboBox output, autoMode;
        // Escritura de automatizacion
        double lastWriteTime = -1.0;
        bool latchVol = false, latchPan = false, latchMute = false;
        std::map<std::pair<int, int>, float> lastFx;      // (ranura, parametro) -> ultimo valor visto
        std::set<std::pair<int, int>> latchedFx;
    public:
        int autoIndex() const;
        /** Llamado por la consola en cada tic mientras suena: escribe la automatizacion segun el modo. */
        void automationTick (bool playing, double now);
    private:
        juce::Slider pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Slider fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
        juce::TextButton solo { "S" }, mute { "M" }, arm { "R" };
        juce::Label name;
        float peak[2] {}, hold[2] {};
        int holdTicks[2] {};
        bool clip = false;
        juce::Rectangle<int> insertArea, meterArea, scaleArea, readoutArea;
        int insertKey() const;
        juce::String title() const;
    };

    /** Mesa de mezcla de estetica analogica (estilo consola / ventana Mix de Pro Tools). */
    class MixerConsole : public juce::Component, private juce::Timer, private juce::ChangeListener
    {
    public:
        MixerConsole (Session&, PluginHost&);
        ~MixerConsole() override;

        /** Devuelve (creando si hace falta) el rack de una clave (uid de pista, bus o maestro). */
        std::function<PluginRack* (int key, const juce::String& name, bool create)> rackFor;
        std::function<void (int key, const juce::String& name)> openRack;
        std::function<bool()> isPlaying;
        std::function<double()> playTime;   // segundos de la sesion bajo el cabezal

        Session& getSession() noexcept { return session; }
        PluginHost& getHost() noexcept { return host; }
        void resized() override;
        void paint (juce::Graphics&) override;
        void rebuild();

        static constexpr int stripW = 92;

        hw::Skin skin { hw::skinFor ("mixer") };
    private:
        hw::Look look { skin };
        Session& session;
        PluginHost& host;
        juce::Viewport viewport;
        juce::Component content;
        juce::OwnedArray<ChannelStrip> strips;
        int lastTracks = -1, lastBuses = -1;
        bool wasPlaying = false, wroteAutomation = false;
    public:
        void noteAutomationWritten() { if (! wroteAutomation) { wroteAutomation = true; session.beginGesture(); } }
    private:
        void timerCallback() override;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
    };
}
