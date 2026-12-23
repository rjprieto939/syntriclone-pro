// XS-01: procesador (VST3 / Standalone / sala de XStudio)
#pragma once

#include <JuceHeader.h>
#include "../../../common/StudioBridge.h"
#include "dsp/Xs01Presets.h"

class Xs01Processor final : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    Xs01Processor();
    ~Xs01Processor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "XS-01"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return (int) xs01::presets().size(); }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int i) override { loadPreset (i); }
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // presets (hilo de mensajes)
    void loadPreset (int index);
    int presetIndex() const { return currentPreset; }

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboard;
    // ruedas y soplido: lo que se mueve en pantalla y lo que llega por MIDI comparten el mismo valor
    std::atomic<float> bend { 0.0f }, mod { 0.0f }, breath { 0.0f };
    std::atomic<bool> breathSeen { false };     // ya llego soplido (CC 2 / aftertouch) por MIDI

    // Studio Bridge
    xstudio::BridgeRecorder recorder;
    bool powered() const noexcept { return poweredOn.load(); }
    void setPowered (bool on) { poweredOn = on; if (! on) { recorder.stopWav(); keyboard.allNotesOff (0); } }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    void handleAsyncUpdate() override;
    void setParam (const juce::String& id, float realValue);
    xs01::Params readParams() const;
    void applyMidi (const juce::MidiMessage&);

    xs01::Engine engine;
    std::atomic<bool> poweredOn { true };
    bool wasOn = true;
    std::atomic<int> currentPreset { 0 }, pendingProgram { -1 };
    std::array<std::atomic<int>, 8> pendingKnob;

    struct Raw { std::atomic<float>* v[40] {}; } raw;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Xs01Processor)
};
