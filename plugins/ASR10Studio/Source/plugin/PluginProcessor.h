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
        bool producesMidi() const override { return false; }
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
    };
}
