#pragma once
#include "VSHost.h"

/** VocalStudio Pro VST3 / Standalone. En Standalone añade reproductor de beat y grabador de la voz procesada. */
class VocalStudioProcessor final : public juce::AudioProcessor, public vs::Host, public vs::Studio
{
public:
    VocalStudioProcessor();
    ~VocalStudioProcessor() override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "VocalStudio Pro"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return (int) vs::factoryPresets().size(); }
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int i) override;
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // vs::Host
    float getReal (int i) const override { return i >= 0 && i < (int) raw.size() ? raw[(size_t) i]->load() : 0.0f; }
    void setReal (int i, float v) override;
    void beginEdit (int i) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->beginChangeGesture(); }
    void endEdit (int i) override { if (i >= 0 && i < (int) ordered.size()) ordered[(size_t) i]->endChangeGesture(); }
    vs::Engine& engine() override { return eng; }
    vs::SlotHost& slots() override { return slotHost; }
    vs::Studio* studio() override { return wrapperType == wrapperType_Standalone ? this : nullptr; }

    // vs::Studio
    bool loadBeat (const juce::File&, juce::String& error) override;
    juce::String beatName() const override { return beatFile; }
    void setPlaying (bool p) override { playing = p; }
    bool isPlaying() const override { return playing.load(); }
    double beatPosition() const override { return beatPos.load() / juce::jmax (1.0, rate); }
    double beatLength() const override { return beat ? beat->getNumSamples() / juce::jmax (1.0, rate) : 0.0; }
    void setBeatGain (float g) override { beatGain = g; }
    float getBeatGain() const override { return beatGain.load(); }
    bool startRecording (juce::String& error) override;
    void stopRecording() override;
    bool isRecording() const override { return recording.load(); }
    double recordedSeconds() const override { return recSamples.load() / juce::jmax (1.0, rate); }
    juce::File lastRecording() const override { return lastRec; }
    void showAudioSettings() override;

    juce::AudioProcessorValueTreeState apvts;

private:
    vs::Engine eng;
    vs::SlotHost slotHost;
    std::vector<juce::RangedAudioParameter*> ordered;
    std::vector<std::atomic<float>*> raw;
    std::vector<float> values;
    int currentProgram = 0;
    double rate = 44100;
    // standalone
    std::shared_ptr<juce::AudioBuffer<float>> beat, beatPending;
    juce::SpinLock beatLock;
    juce::String beatFile;
    std::atomic<bool> playing { false }, recording { false };
    std::atomic<juce::int64> beatPos { 0 }, recSamples { 0 };
    std::atomic<float> beatGain { 0.8f };
    juce::TimeSliceThread writerThread { "VocalStudio grabador" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
    juce::SpinLock writerLock;
    juce::File lastRec;
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VocalStudioProcessor)
};
