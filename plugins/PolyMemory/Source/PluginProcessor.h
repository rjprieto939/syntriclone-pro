#pragma once
#include "PMHost.h"

/** PolyMemory VST3 / Standalone. */
class PolyMemoryProcessor final : public juce::AudioProcessor, public pm::Host
{
public:
    PolyMemoryProcessor();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "PolyMemory"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return pm::ProgramBank::size; }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram (int i) override { loadProgram (i); }
    const juce::String getProgramName (int i) override { return juce::String (i).paddedLeft ('0', 2) + " " + store.get (i).name; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // pm::Host
    float getReal (int i) const override { return i >= 0 && i < (int) raw.size() ? raw[(size_t) i]->load() : 0.0f; }
    void setReal (int i, float v) override;
    void beginEdit (int i) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->beginChangeGesture(); }
    void endEdit (int i) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->endChangeGesture(); }
    pm::ProgramBank& bank() override { return store; }
    void keyboardNote (int note, bool on) override { const juce::SpinLock::ScopedLockType sl (panelLock); panelMidi.addEvent (on ? juce::MidiMessage::noteOn (1, note, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, note), 0); }
    void wheels (float pitch, float mod) override { panelPitch = pitch; panelMod = mod; }
    int activeVoices() const override { return synth.activeVoices(); }
    float voiceLevel (int i) const override { return synth.voiceLevel[(size_t) juce::jlimit (0, 5, i)].load(); }

    juce::AudioProcessorValueTreeState apvts;

private:
    pm::Synth synth;
    pm::ProgramBank store;
    std::vector<juce::RangedAudioParameter*> ordered;
    std::vector<std::atomic<float>*> raw;
    std::vector<float> values;
    juce::MidiBuffer panelMidi;
    juce::SpinLock panelLock;
    std::atomic<float> panelPitch { 0 }, panelMod { 0 };
    float lastPanelPitch = 0, lastPanelMod = 0;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PolyMemoryProcessor)
};
