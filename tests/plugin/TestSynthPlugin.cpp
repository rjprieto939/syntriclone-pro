// Instrumento VST3 minimo de prueba: un seno por nota (sin entradas de audio, solo MIDI), como un VSTi tipico.
#include <JuceHeader.h>

class TestSynthProcessor : public juce::AudioProcessor
{
public:
    TestSynthProcessor() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true)) {}
    const juce::String getName() const override { return "SyntriTestSynth"; }
    void prepareToPlay (double r, int) override { sr = r; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi) override
    {
        b.clear();
        int pos = 0;
        auto renderTo = [&] (int end) {
            for (; pos < end; ++pos)
                if (note >= 0)
                {
                    const float s = 0.3f * (float) std::sin (phase);
                    phase += juce::MathConstants<double>::twoPi * juce::MidiMessage::getMidiNoteInHertz (note) / sr;
                    for (int ch = 0; ch < b.getNumChannels(); ++ch) b.setSample (ch, pos, s);
                }
        };
        for (const auto m : midi)
        {
            renderTo (juce::jlimit (0, b.getNumSamples(), m.samplePosition));
            const auto msg = m.getMessage();
            if (msg.isNoteOn()) note = msg.getNoteNumber();
            else if (msg.isNoteOff() && msg.getNoteNumber() == note) note = -1;
            else if (msg.isAllNotesOff()) note = -1;
        }
        renderTo (b.getNumSamples());
    }
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

private:
    double sr = 44100.0, phase = 0.0;
    int note = -1;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestSynthProcessor(); }
