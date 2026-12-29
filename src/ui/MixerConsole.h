#pragma once
#include "core/Session.h"
#include "core/PluginHost.h"
#include "ui/Theme.h"

namespace syntri
{
    class MixerConsole;

    /** El ecualizador de la consola es un insert nativo de la cadena ("EQ de canal"): se crea solo al mover un mando. */
    struct ConsoleEq { static int find (const PluginRack*); static float get (const PluginRack*, int param); };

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
        int insertKey() const;
        juce::String title() const;
        juce::Colour colour() const;
        float level() const { return juce::jmax (hold[0], hold[1]); }
        void syncEq();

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
        juce::Slider lo { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox }, hi { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::TextButton solo { "S" }, mute { "M" }, arm { "R" }, fx { "FX" };
        juce::Label name;
        float peak[2] {}, hold[2] {};
        int holdTicks[2] {};
        bool clip = false;
        juce::Rectangle<int> insertArea, meterArea, readoutArea;
        juce::Rectangle<int> slotRect (int i) const { const int w = insertArea.getWidth() / 5; return { insertArea.getX() + i * w, insertArea.getY(), w - 2, insertArea.getHeight() }; }
    };

    /** Consola del Multipista, igual que la de Crear: maestro a la izquierda, una tira por pista y por bus con su color,
        y a la derecha los efectos y el ecualizador de la elegida. */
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
        std::function<void()> onPlay, onStop;

        Session& getSession() noexcept { return session; }
        PluginHost& getHost() noexcept { return host; }
        void resized() override;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void rebuild();
        int selectedKey() const noexcept { return selected; }
        void select (int key);
        /** Mueve un mando del EQ de una tira (crea el EQ si aun no esta). */
        void setEq (int key, const juce::String& name, int param, float value);

        static constexpr int stripW = 94;

    private:
        Session& session;
        PluginHost& host;
        juce::Viewport viewport;
        juce::Component content;
        juce::OwnedArray<ChannelStrip> strips;
        juce::TextButton playBtn { "PLAY" }, trackBtn { "+ Pista" }, busBtn { "+ Bus" }, resetBtn { "Mixer a cero" }, addFxBtn { "+ EFECTO / ABRIR LA CADENA" };
        juce::Slider eq[4];
        juce::Rectangle<int> sideArea, headArea, curveArea;
        int selected = Session::masterInsertKey;
        std::array<float, 1024> scope {}; std::array<float, 40> bands {}; juce::dsp::FFT fft { 10 };
        ChannelStrip* chosen() const;
        PluginRack* chosenRack (bool create = false) const;
        void syncEq();
        juce::Rectangle<int> fxRect (int i) const { return { sideArea.getX() + 10, sideArea.getY() + 34 + i * 27, sideArea.getWidth() - 20, 24 }; }
        int lastTracks = -1, lastBuses = -1, ticks = 0;
        bool wasPlaying = false, wroteAutomation = false;
    public:
        void noteAutomationWritten() { if (! wroteAutomation) { wroteAutomation = true; session.beginGesture(); } }
    private:
        void timerCallback() override;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
    };
}
