#pragma once
#include "core/Session.h"

namespace syntri
{
    /** Superficie de control Mackie Control (MCU) - por ejemplo la TASCAM Model 12 en modo DAW CONTROL "MCU".
        Faders (pitch bend), V-Pots (paneo), REC/SOLO/MUTE/SELECT, bancos y transporte.
        Devuelve el estado de los LED por la salida MIDI elegida. */
    class ControlSurface : public juce::MidiInputCallback, private juce::AsyncUpdater, private juce::Timer
    {
    public:
        explicit ControlSurface (Session&);
        ~ControlSurface() override;

        std::function<void()> onPlay, onStop, onRecord, onRewind, onForward, onToStart, onToEnd, onLoop;

        /** Abre los puertos (identificadores de dispositivo MIDI; vacio = desactivado). */
        void setPorts (juce::AudioDeviceManager&, const juce::String& inputId, const juce::String& outputId);
        void close (juce::AudioDeviceManager&);
        juce::String getInputId() const { return inId; }
        juce::String getOutputId() const { return outId; }
        int getBank() const noexcept { return bank.load(); }
        juce::String getLastActivity() const;

        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

        /** Procesa un mensaje en el hilo de mensajes (publico para las pruebas). */
        void handleMessage (const juce::MidiMessage&);
        /** Valor de fader MCU (0..16383) -> dB, y al reves (misma curva que la consola). */
        static float faderToDb (int value);
        static int dbToFader (float db);

    private:
        Session& session;
        juce::String inId, outId;
        std::unique_ptr<juce::MidiOutput> output;
        std::atomic<int> bank { 0 };
        juce::CriticalSection queueLock;
        std::vector<juce::MidiMessage> queue;
        juce::String lastActivity;
        juce::uint32 lastFeedback = 0;
        void handleAsyncUpdate() override;
        void timerCallback() override;    // LED de mute/solo/rec y nombres
        void sendLed (int note, bool on);
        std::array<int, 3 * 8> ledState {};
    };
}
