#pragma once
#include <JuceHeader.h>
#include "seq/NativeSynths.h"

/** Los sintes nativos de XStudio (FM, PolyMemory, 808, pianos...) como instrumentos de rack:
    se cargan en cualquier pista igual que un VSTi y reciben las notas de los clips MIDI y del teclado. */
namespace syntri::fx
{
    /** fileOrIdentifier de los instrumentos nativos: "nativeinst:<id del sinte>". */
    constexpr const char* nativeInstrumentPrefix = "nativeinst:";

    class NativeInstrumentPlugin : public juce::AudioPluginInstance
    {
    public:
        NativeInstrumentPlugin (const juce::String& typeId, std::unique_ptr<seq::ParamInstrument>);
        ~NativeInstrumentPlugin() override;

        seq::ParamInstrument& getInstrument() noexcept { return *inst; }
        const juce::String& getTypeId() const noexcept { return typeId; }
        /** Nota desde el panel del sinte (hilo de mensajes). */
        void playNote (int note, int velocity);

        /** Panel grafico: lo pone la aplicacion (si no hay, editor generico de parametros). */
        static std::function<juce::AudioProcessorEditor* (NativeInstrumentPlugin&)>& editorFactory();

        // AudioPluginInstance
        const juce::String getName() const override;
        void fillInPluginDescription (juce::PluginDescription&) const override;
        void prepareToPlay (double sampleRate, int blockSize) override;
        void releaseResources() override {}
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        bool isBusesLayoutSupported (const BusesLayout&) const override;
        double getTailLengthSeconds() const override { return 2.0; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return false; }
        bool isSynth() const { return true; }
        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }
        int getNumPrograms() override;
        int getCurrentProgram() override;
        void setCurrentProgram (int) override;
        const juce::String getProgramName (int) override;
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;

    private:
        juce::String typeId;
        std::unique_ptr<seq::ParamInstrument> inst;
        juce::MidiMessageCollector panelNotes;
        juce::MidiBuffer panelBuf;
        bool sustain = false;
        std::array<bool, 128> heldBySustain {};
        void handle (const juce::MidiMessage&);
    };

    juce::Array<juce::PluginDescription> nativeInstrumentDescriptions();
    std::unique_ptr<juce::AudioPluginInstance> createNativeInstrument (const juce::PluginDescription&);
}
