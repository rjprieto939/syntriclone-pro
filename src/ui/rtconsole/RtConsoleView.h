#pragma once
#include "fx/rtconsole/RtConsole.h"
#include "ui/rtconsole/RtWidgets.h"
#include <map>
#include <set>

/** Vista de la consola analogica RETRACKER 16x4 (mismo aspecto y misma disposicion que Retracker
    v1.3.0): puente de VU, tiras de canal, canal DUB FX, grupos 1-4 y seccion master; panel DUB FX
    y editor de inserts RT. Se usa en XTRAKER y, si se elige en Preferencias, como mesa de la app. */
namespace syntri::rtui
{
    struct ConsoleChannel
    {
        juce::String role, name;
        juce::Colour colour { 0xff9aa5b8 };
        rtc::ChannelSettings s;
        bool tools = true;        // botones AUD / MIDI / INST
        juce::String tip;
    };

    struct ConsoleModel
    {
        std::vector<ConsoleChannel> ch;
        rtc::MasterSettings m;
        double bpm = 120;
        juce::String referenceName;
        /** Automatizacion grabada (como Retracker: "c:<rol>:<ajuste>", "m:<ajuste>", "g:<n>:<ajuste>", "d:<ajuste>", "k:<ajuste>"). */
        struct AutoEv { double t = 0; juce::String p; juce::var v; };
        std::vector<AutoEv> autoEv;
        juce::var tape;   // ajustes de la RT-8 (si la hay)
        juce::String desk = "analog";   // "analog" (16x4) o "digital" (RT-16D)
        /** guarda / carga los ajustes (mismos nombres que Retracker) */
        juce::var toVar() const;
        void fromVar (const juce::var&);
        /** aplica todo el modelo a la consola de audio */
        void pushTo (rtc::Console&) const;
    };

    /** Colores y nombres de los stems como en Retracker. */
    juce::Colour roleColour (const juce::String& role);
    juce::String roleName (const juce::String& role);

    /** Automatizacion: valores automatizables de la consola ("ruta" -> valor), aplicar valores, estado en un instante. */
    std::map<juce::String, juce::var> autoSnapshot (const ConsoleModel&);
    void autoSetValues (ConsoleModel&, const std::map<juce::String, juce::var>&);
    std::map<juce::String, juce::var> autoStateAt (const std::vector<ConsoleModel::AutoEv>&, double pos);

    class DubPanel;
    class DigitalDesk;
    class InsertEditor;

    class ConsoleView : public juce::Component, private juce::Timer
    {
    public:
        ConsoleView (rtc::Console&, ConsoleModel&);
        ~ConsoleView() override;
        /** rehace las tiras (cuando cambian los canales) */
        void rebuild();
        void paint (juce::Graphics&) override;
        void resized() override;

        std::function<void()> onChanged;                 // guardar
        std::function<void (int)> onAud, onMidi, onInst; // botones de herramientas del canal
        std::function<void()> onPlay, onStop, onLoop, onReference, onAB, onMatch;
        std::function<bool()> isPlaying, isLooping, isAB;
        std::function<juce::String()> timeText;
        std::function<double()> position;                // segundos de la cancion (para la automatizacion)
        std::function<bool()> showTransport;             // barra con transporte propio (XTRAKER)

        void openDubPanel();
        void openInserts (int channel);                  // -1 = master
        void channelChanged (int i);
        void masterChanged();
        /** Unidad encima de la consola (la grabadora RT-8 en XTRAKER); el boton RT-8 la muestra u oculta. */
        void setTopUnit (juce::Component* unit, int height);
        /** Cambia de mesa al momento ("analog" / "digital"). */
        void showDesk (const juce::String& d) { model.desk = d; rebuild(); }

    private:
        juce::Component* topUnit = nullptr;
        int topUnitH = 0;
        bool topUnitShown = true;
        class Board;
        rtc::Console& console;
        ConsoleModel& model;
        juce::Viewport vp;
        std::unique_ptr<Board> board;
        std::unique_ptr<DigitalDesk> digital;
        void setDesk (const juce::String& d);
        juce::OwnedArray<juce::Component> barItems;
        juce::Component::SafePointer<juce::Component> dubWin, insWin;
        void timerCallback() override;
        void buildBar();
        // automatizacion
        bool autoRec = false, wasPlaying = false, uiDirty = false;
        double autoLastPos = 0;
        juce::uint32 autoApplied = 0;
        std::map<juce::String, juce::var> autoLast;
        std::set<juce::String> autoTouched;
        void autoCapture();
        void autoTick (bool playing);
        void setAutoRec (bool on);
        void refreshAutoInfo();
        void rebuildKeepingView();
    };
}
