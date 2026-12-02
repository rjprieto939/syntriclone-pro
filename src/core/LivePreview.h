#pragma once
#include "core/WaveDocument.h"

namespace syntri
{
    /** Vista previa en vivo: reproduce en bucle un fragmento mientras se ajustan los parametros.
        Cada cambio se procesa en un hilo de fondo y se intercambia sin detener la reproduccion. */
    class LivePreview : public PlaybackSource, private juce::Thread
    {
    public:
        using Render = std::function<void (juce::AudioBuffer<float>&, double sampleRate, const std::function<bool()>& cancelled)>;

        LivePreview();
        ~LivePreview() override;

        /** Fija el audio original (y su posicion en el documento) y procesa sincronicamente la primera vez. */
        void start (juce::AudioBuffer<float>&& original, double sampleRate, juce::int64 docOffset, Render render);
        /** Nuevo procesado con otros parametros (asincrono, no corta el audio). */
        void update (Render render);
        void stop();

        void setBypass (bool b) noexcept { bypass = b; }
        bool isBypassed() const noexcept { return bypass.load(); }
        juce::int64 getDocOffset() const noexcept { return docOffset; }
        bool isRendering() const noexcept { return pending.load() || busy.load(); }

        // PlaybackSource
        double getSourceSampleRate() const override { return rate; }
        /** La vista previa hace su propio bucle: longitud "infinita" para el motor. */
        juce::int64 getSourceLength() const override { return (juce::int64) 1 << 40; }
        /** Posicion en el documento correspondiente a una posicion del motor. */
        juce::int64 mapToDoc (juce::int64 enginePos) const;
        void renderBlock (juce::AudioBuffer<float>& dest, int numSamples, juce::int64 start) override;

    private:
        juce::AudioBuffer<float> original;
        std::shared_ptr<juce::AudioBuffer<float>> processed;
        juce::SpinLock swapLock;
        double rate = 44100.0;
        juce::int64 docOffset = 0;
        std::atomic<bool> bypass { false }, pending { false }, busy { false };
        std::atomic<juce::uint32> generation { 0 };
        std::atomic<juce::int64> processedLength { 0 };
        juce::CriticalSection requestLock;
        Render nextRender;
        juce::WaitableEvent wake;

        void run() override;
        std::shared_ptr<juce::AudioBuffer<float>> renderNow (const Render&, juce::uint32 gen);
    };
}
