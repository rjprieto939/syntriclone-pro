#pragma once
#include <JuceHeader.h>
#include "gui/Asr10Host.h"

namespace asr10
{
    /** ASR10-Studio como VST3 / Standalone: el emulador recibe el MIDI del host como si fuera su teclado. */
    class Asr10Processor : public juce::AudioProcessor
    {
    public:
        Asr10Processor();
        ~Asr10Processor() override;
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout&) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }
        const juce::String getName() const override { return "ASR10-Studio"; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return true; }
        double getTailLengthSeconds() const override { return 0.0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return "ASR10"; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;

        Asr10Host host;
        std::vector<float> tmpR;

        /** En el .exe (Standalone) JUCE trae las entradas MIDI desactivadas hasta marcarlas en Opciones:
            aqui se abren solas todas las que haya (MPK mini, etc.) y las que se conecten despues. */
        struct StandaloneMidi : juce::MidiInputCallback, juce::Timer
        {
            explicit StandaloneMidi (Asr10Host& h) : host (h) { loadChoices(); timerCallback(); startTimer (1000); }
            ~StandaloneMidi() override { stopTimer(); host.midiDeviceNames = nullptr; host.midiDeviceOn = nullptr; host.setMidiDeviceOn = nullptr; host.reconnectMidi = nullptr; for (auto& d : open) d->stop(); }
            void handleIncomingMidiMessage (juce::MidiInput* in, const juce::MidiMessage& m) override { if (in != nullptr) host.setMidiSourceName (in->getName()); host.midiFromHost (m, 1); }
            void timerCallback() override;
            Asr10Host& host;
            std::vector<std::unique_ptr<juce::MidiInput>> open;
            juce::StringArray openIds, failedIds, names, userOn, userOff;
            juce::String lastIds;   // si la lista de puertos cambia (se desenchufa y enchufa rapido) se reabren todos
            static bool defaultOn (const juce::String& name);
            bool isOn (const juce::String& name) const;
            void setOn (const juce::String& name, bool on);
            void loadChoices();
        };
        std::unique_ptr<StandaloneMidi> standaloneMidi;
    };
}
