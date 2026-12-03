#pragma once
#include "core/AudioEngine.h"
#include "seq/Sequencer.h"
#include "ui/Theme.h"
#include <deque>

namespace syntri
{
    /** Monitor de procesamiento: carga del audio en tiempo real, picos, bloques tarde (cortes),
        latencia, memoria y carga de cada canal del rack. */
    class ProcessMonitor : public juce::Component, private juce::Timer
    {
    public:
        ProcessMonitor (AudioEngine&, seq::SequencerEngine&, std::function<juce::String (int)> channelName);
        ~ProcessMonitor() override { stopTimer(); }
        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        AudioEngine& engine;
        seq::SequencerEngine& seq;
        std::function<juce::String (int)> nameOf;
        std::deque<float> history, peaks;
        float peakHold = 0, lastLoad = 0;
        double memMB = -1, startMB = -1;
        juce::int64 lastCallbacks = 0;
        int callbacksPerSec = 0, tick = 0;
        juce::TextButton resetBtn { "Reiniciar contadores" }, optimiseBtn { "Optimizar latencia" };
        void timerCallback() override;
    };
}
