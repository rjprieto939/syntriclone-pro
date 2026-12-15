#pragma once
#include "ChromaHost.h"

/** ChromaSuite VST3 / Standalone: AudioProcessorValueTreeState con todos los parametros del motor. */
class ChromaSuiteProcessor final : public juce::AudioProcessor, public chroma::Host
{
public:
    ChromaSuiteProcessor();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "ChromaSuite"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override { return chroma::Presets::total; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int i) override { loadSlot (i); }
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // chroma::Host
    chroma::Engine& engine() override { return eng; }
    chroma::Presets& presets() override { return store; }
    float getReal (int index) const override;
    void setReal (int index, float value) override;
    void beginEdit (int index) override;
    void endEdit (int index) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    chroma::Engine eng;
    chroma::Presets store;
    std::vector<juce::RangedAudioParameter*> ordered;
    std::vector<std::atomic<float>*> raw;
    std::vector<float> values;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChromaSuiteProcessor)
};
