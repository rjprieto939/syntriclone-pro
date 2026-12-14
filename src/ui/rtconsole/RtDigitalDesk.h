#pragma once
#include "ui/rtconsole/RtConsoleView.h"

/** RETRACKER RT-16D: mesa digital de 16 canales (como en Retracker): entrada (GAIN / PAN con medidor
    y reduccion de ganancia), envios, banda azul "fat channel" del canal seleccionado (puerta,
    compresor, limitador, EQ parametrico de 4 bandas con filtro de graves), teclas SELECT / SOLO / MUTE,
    lecho de faders plateado, 4 SUB y MAIN, y control master con pantalla. Mismo audio y estado que la
    mesa analogica: se cambia de una a otra sin cortes. */
namespace syntri::rtui
{
    class DigitalDesk : public juce::Component
    {
    public:
        struct Hooks
        {
            std::function<void (int)> channelChanged;
            std::function<void()> masterChanged, openMasterInserts, openDub, toAnalog;
        };
        DigitalDesk (rtc::Console&, ConsoleModel&, Hooks);
        void paint (juce::Graphics&) override;
        void tick (bool playing);   // medidores (desde el temporizador de la consola)
        static int selected;        // canal del fat channel (se recuerda al cambiar de mesa)

        // medidas de Retracker (.dd)
        static constexpr int cw = 62, hIn = 140, hAux = 74, hFat = 236, hKey = 30, hFad = 250, hNum = 22, pad = 12;

    private:
        rtc::Console& console;
        ConsoleModel& model;
        Hooks hooks;
        juce::OwnedArray<juce::Component> items;
        std::vector<Led*> chLeds;
        std::vector<juce::Component*> grBars;
        Led* subLeds[4] {};
        Led* mainL = nullptr; Led* mainR = nullptr;
        juce::Component* cgr = nullptr; juce::Component* lgr = nullptr; juce::Component* ggr = nullptr;
        juce::Component* lcd = nullptr;
        int nch = 0, leftW = 0;
        void build();
        void buildFat (int x, int y, int w);
        void buildRight (int x);
        template <typename T> T* add (T* c, int x, int y, int w, int h) { items.add (c); addAndMakeVisible (c); c->setBounds (x, y, w, h); return c; }
        juce::Component* key (const juce::String& text, const juce::String& kind, bool on, std::function<bool (const juce::MouseEvent&)> click, const juce::String& tip, int x, int y, int w, int h);
    };
}
