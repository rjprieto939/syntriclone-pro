#pragma once
#include "core/AudioEngine.h"
#include "core/ControlSurface.h"
#include "ui/Theme.h"

namespace syntri
{
    /** Opciones de audio/MIDI que guarda la aplicacion (ademas del estado del dispositivo de JUCE). */
    struct AudioMidiOptions
    {
        int monitorMode = 1;            // 0 apagado, 1 solo al grabar, 2 siempre (pistas armadas)
        float monitorGainDb = 0.0f;
        int recCompMode = 0;            // 0 automatica (latencia del driver), 1 manual, 2 sin compensar
        float recCompMs = 0.0f;
        float recCalibMs = 0.0f;         // ajuste medido con "Calibrar latencia de grabacion" (modo automatico)
        int mainOutPair = 0;
        bool mirrorOutputs = false;
        juce::String surfaceIn, surfaceOut;   // superficie de control MCU
        juce::String clockOut;                // salida de MIDI Clock
        bool sendClock = false;
        bool followClock = false;             // esclavo de MIDI Clock de entrada
        int surfaceProtocol = 0;              // 0 = Mackie Control (MCU), 1 = HUI

        void load (juce::PropertiesFile&);
        void save (juce::PropertiesFile&) const;
    };

    /** Ventana "Configuracion de audio y MIDI": dispositivo/canales/frecuencia/buffer, latencia,
        monitoreo, salidas, MIDI, superficie de control (TASCAM Model 12 / Mackie) y MIDI Clock. */
    class AudioMidiSettings : public juce::Component, private juce::Timer
    {
    public:
        AudioMidiSettings (AudioEngine&, ControlSurface&, AudioMidiOptions&, std::function<void()> onChanged);
        ~AudioMidiSettings() override;
        void resized() override;
        void paint (juce::Graphics&) override;

    private:
        AudioEngine& engine;
        ControlSurface& surface;
        AudioMidiOptions& opts;
        std::function<void()> changed;
        juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
        std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;

        struct LatencyPage;
        struct MidiPage;
        LatencyPage* latencyPage = nullptr;
        MidiPage* midiPage = nullptr;
        juce::Label status;
        void timerCallback() override;
    };
}
