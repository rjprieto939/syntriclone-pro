#pragma once
#include <JuceHeader.h>

namespace syntri
{
    /** Captura "lo que suena en la computadora" (salida por defecto de Windows) con WASAPI en modo
        loopback: YouTube, otro programa, cualquier sonido. En otros sistemas no esta disponible. */
    class LoopbackCapture : private juce::Thread
    {
    public:
        LoopbackCapture();
        ~LoopbackCapture() override;
        static bool isAvailable();
        bool start (juce::String& error);
        void stop();
        bool isRunning() const { return isThreadRunning(); }
        double getSampleRate() const { return rate.load(); }
        /** Lee lo capturado desde la ultima llamada (estereo). */
        int read (juce::AudioBuffer<float>& dest, int maxSamples);

    private:
        void run() override;
        juce::AbstractFifo fifo { 48000 * 12 };
        juce::AudioBuffer<float> buffer { 2, 48000 * 12 };
        std::atomic<double> rate { 48000.0 };
        juce::String lastError;
        juce::WaitableEvent started;
        std::atomic<bool> ok { false };
        void push (const float* l, const float* r, int n);
    };
}
