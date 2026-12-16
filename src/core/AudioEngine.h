#pragma once
#include "core/WaveDocument.h"

namespace syntri
{
    /** Fuente de audio auxiliar que se suma a la salida (p. ej. la mesa de Xtraker), a la frecuencia del dispositivo. */
    struct AuxSource
    {
        virtual ~AuxSource() = default;
        virtual void addTo (juce::AudioBuffer<float>& out, int numSamples, double deviceRate) = 0;
        /** Entradas del dispositivo en este bloque (para quien samplea, p. ej. la sala XS-10). */
        virtual void takeInput (const float* const* inputs, int numInputs, int numSamples, double deviceRate)
        { juce::ignoreUnused (inputs, numInputs, numSamples, deviceRate); }
    };

    /** Motor de audio: dispositivo (WASAPI/DirectSound/ASIO), transporte, grabacion a disco y medidores. */
    class AudioEngine : public juce::AudioIODeviceCallback, public juce::ChangeBroadcaster
    {
    public:
        AudioEngine();
        ~AudioEngine() override;

        juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager; }
        double getDeviceSampleRate() const noexcept { return deviceSampleRate.load(); }
        void requestSampleRate (double sr);

        // ---- Transporte
        void setSource (PlaybackSource* src);
        PlaybackSource* getSource() const noexcept { return source.load(); }
        void play (juce::int64 from, juce::int64 to, bool loop);
        void stop();
        bool isPlaying() const noexcept { return playing.load(); }
        juce::int64 getPosition() const noexcept { return (juce::int64) position.load(); }
        juce::int64 getPlayStart() const noexcept { return playStart; }
        void setLooping (bool l) noexcept { looping = l; }

        // ---- Grabacion
        /** Inicia la grabacion de 'numInputs' entradas a archivos temporales.
            channelMap: por cada archivo, los indices de entradas del dispositivo que contiene. */
        bool startRecording (const std::vector<std::vector<int>>& channelMap, juce::String& error);
        /** Detiene la grabacion y devuelve los archivos grabados. */
        juce::Array<juce::File> stopRecording();
        bool isRecording() const noexcept { return recording.load(); }
        juce::int64 getRecordedSamples() const noexcept { return recordedSamples.load(); }
        double getRecordingSampleRate() const noexcept { return recordSampleRate; }

        // ---- Medidores
        struct MeterValues { float peak[2] {}; float rms[2] {}; bool clipped[2] {}; };

        /** Toma de audio para muestrear (SAMPLEAR): 0 apagada, 1 salida de la aplicacion, 2 entradas 1-2 de la tarjeta.
            Se lee con readTap desde el hilo de mensajes (hasta ~10 s de margen). */
        std::atomic<int> tapMode { 0 };
        int readTap (juce::AudioBuffer<float>& dest, int maxSamples);
        MeterValues getMeters() const;
        void resetClip();
        double getCpuUsage() const { return deviceManager.getCpuUsage(); }

        /** Fuente auxiliar sumada a la salida (null = ninguna). Cambiarla es seguro desde el hilo de mensajes. */
        void setAuxSource (AuxSource* s) { const juce::SpinLock::ScopedLockType sl (auxLock); aux = s; }
        AuxSource* getAuxSource() const noexcept { return aux; }
        /** Rack de insercion en la salida (vista de onda). Puede ser nullptr. */
        std::atomic<TrackInsertProcessor*> outputInsert { nullptr };
        juce::SpinLock auxLock;
        AuxSource* aux = nullptr;
        /** Sonido del sistema (bienvenida): un buffer a la frecuencia del dispositivo que suena una vez. */
        void playSystemSound (std::shared_ptr<juce::AudioBuffer<float>> b)
        {
            const juce::SpinLock::ScopedLockType sl (sysLock);
            sysOld = std::move (sysSound);   // se libera fuera del hilo de audio
            sysSound = std::move (b); sysPos = 0;
        }
        int getBlockSize() const noexcept { return blockSize.load(); }

        // ---- Ruteo de salida, monitoreo y latencia (tarjetas multicanal, p. ej. TASCAM Model 12)
        /** Par de salidas (indice de canal ACTIVO) donde sale la mezcla principal: 0 = salidas 1-2. */
        std::atomic<int> mainOutPair { 0 };
        /** Copiar la mezcla tambien a todas las demas salidas activas (por ejemplo, auriculares). */
        std::atomic<bool> mirrorToAllOutputs { false };
        /** Monitoreo por software de entradas: hasta 16 entradas (indice activo; -1 = libre) con su paneo. */
        static constexpr int maxMonitors = 16;
        std::array<std::atomic<int>, maxMonitors> monitorInputs;
        std::array<std::atomic<float>, maxMonitors> monitorPan;
        std::atomic<bool> monitorOnlyWhileRecording { true };
        std::atomic<float> monitorGain { 1.0f };
        void clearMonitors() { for (auto& m : monitorInputs) m = -1; }
        /** Nombres de las entradas / salidas ACTIVAS del dispositivo (en orden de indice). */
        juce::StringArray getActiveInputNames() const;
        juce::StringArray getActiveOutputNames() const;
        struct LatencyInfo { int bufferSamples = 0, inputSamples = 0, outputSamples = 0; double sampleRate = 44100.0; juce::String device, driver; };
        LatencyInfo getLatencyInfo() const;
        /** Monitor de procesamiento: carga del callback de audio (fraccion del tiempo del bloque),
            pico, bloques que no llegaron a tiempo y bloques procesados. */
        float getCallbackLoad() const noexcept { return cbLoad.load(); }
        float takeCallbackPeak() noexcept { return cbPeak.exchange (0.0f); }
        int getOverruns() const noexcept { return overruns.load(); }
        juce::int64 getCallbackCount() const noexcept { return callbacks.load(); }
        void resetOverruns() noexcept { overruns = 0; }
        /** Memoria usada por el proceso (MB), o -1 si el sistema no lo informa. */
        static double getProcessMemoryMB();
        /** Ajusta el dispositivo para tocar en vivo con la menor latencia: ASIO si hay (allowAsio),
            si no "Windows Audio (Low Latency Mode)", y el buffer mas pequeno estable (>= 128 muestras).
            Devuelve un resumen de lo hecho. */
        juce::String optimiseLatency (bool allowAsio, int minBuffer = 128);

        // AudioIODeviceCallback
        void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs,
                                               int numOutputs, int numSamples,
                                               const juce::AudioIODeviceCallbackContext&) override;
        void audioDeviceAboutToStart (juce::AudioIODevice*) override;
        void audioDeviceStopped() override;

    private:
        juce::SpinLock sysLock;
        std::shared_ptr<juce::AudioBuffer<float>> sysSound, sysOld;
        int sysPos = 0;
        juce::AbstractFifo tapFifo { 48000 * 12 };
        juce::AudioBuffer<float> tapBuffer { 2, 48000 * 12 };
        void writeTap (const float* const* chans, int numChans, int numSamples);
        juce::AudioDeviceManager deviceManager;
        std::atomic<PlaybackSource*> source { nullptr };
        std::atomic<bool> playing { false }, recording { false };
        std::atomic<double> position { 0.0 };
        std::atomic<double> deviceSampleRate { 44100.0 };
        std::atomic<int> blockSize { 512 };
        std::atomic<bool> looping { false };
        juce::int64 playStart = 0, playEnd = 0;
        juce::AudioBuffer<float> scratch, outBuffer;
        juce::CriticalSection transportLock;

        // Grabacion
        std::atomic<float> cbLoad { 0.0f }, cbPeak { 0.0f };
        std::atomic<int> overruns { 0 };
        std::atomic<juce::int64> callbacks { 0 };
        juce::TimeSliceThread writerThread { "SyntriClone Disk Writer" };
        struct RecTarget
        {
            juce::File file;
            std::vector<int> inputs;
            std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
        };
        std::vector<std::unique_ptr<RecTarget>> recTargets;
        juce::CriticalSection writerLock;
        std::atomic<juce::int64> recordedSamples { 0 };
        double recordSampleRate = 44100.0;
        juce::HeapBlock<const float*> recPtrs;

        // Medidores
        std::atomic<float> peak[2], rms[2];
        std::atomic<bool> clip[2];

        void updateMeters (const float* const* data, int numChans, int numSamples);
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
    };
}
