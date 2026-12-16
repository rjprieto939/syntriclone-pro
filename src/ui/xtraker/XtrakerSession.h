#pragma once
#include <map>
#include <mutex>
#include <thread>
#include <JuceHeader.h>
#include "core/AudioEngine.h"
#include "fx/rtconsole/RtConsole.h"

namespace syntri::xtk
{
    /** Un stem separado por Xtraker con su estado de mesa, efectos y notas. */
    struct Stem
    {
        juce::String id, name, kind;            // kind: mono | poly | drums
        juce::File original;                    // stem tal como salio de la separacion
        juce::File current;                     // con las notas editadas (render del motor) o = original
        juce::File printed;                     // con su cadena de efectos aplicada (motor) o vacio
        float volumeDb = 0.0f, pan = 0.0f;
        bool mute = false, solo = false;
        juce::Colour colour;
        juce::var fx = juce::var (juce::Array<juce::var>());       // [{type, enabled, params}]
        juce::var notes;                        // [note dicts] o void si no se detectaron
        float rmsDb = -90.0f;
        std::vector<float> peaks;               // envolvente para dibujar (max abs por bloque)
        /** Archivo que suena ahora: con efectos si estan impresos, si no el editado. */
        juce::File playing() const { return printed.existsAsFile() ? printed : (current.existsAsFile() ? current : original); }
        bool hasFx() const;
    };

    /** Sesion de Xtraker dentro de XStudio: cancion separada, stems, analisis y mezcla. Se guarda en
        session.json dentro de su carpeta, asi se puede volver a abrir sin separar otra vez. */
    struct Session
    {
        juce::File dir, mix, source;
        juce::String songName, preset;
        double sampleRate = 44100.0, duration = 0.0;
        juce::var analysis;                     // {tempo:{bpm,beats,...}, key:{...}, chords:[...]}
        juce::var masterFx = juce::var (juce::Array<juce::var>());
        float masterDb = 0.0f;
        std::vector<Stem> stems;

        bool isEmpty() const { return stems.empty(); }
        double bpm() const;
        juce::String keyName() const;
        int keyTonicPc() const;
        juce::Array<juce::var> keyScale() const;
        /** Capas en el formato del motor (export.mix / export.stems / render). */
        juce::var layers (bool withFx, bool useCurrent = true) const;
        /** Pistas para export.midi (solo los stems con notas). */
        juce::var midiTracks (bool onlyUnmuted = true) const;
        bool save() const;
        static bool load (const juce::File& dir, Session& out);
        /** Crea la sesion a partir del resultado de "separate" del motor. */
        static Session fromSeparation (const juce::var& result, const juce::File& dir, const juce::File& source);
        static juce::Colour colourFor (const juce::String& stemId, int index);
        /** Sesiones guardadas (mas recientes primero). */
        static juce::Array<juce::File> recentSessions();
    };

    /** Mesa de reproduccion en tiempo real de los stems (se suma a la salida de la app): volumen, paneo
        de potencia constante (igual que Xtraker), mute / solo, medidores y transporte. Los stems se
        remuestrean una vez a la frecuencia del dispositivo con interpolacion sinc (sin perder calidad). */
    class StemPlayer : public AuxSource
    {
    public:
        static constexpr int maxStems = 24;
        StemPlayer();
        ~StemPlayer() override;
        /** Carga (o recarga) los archivos que suenan de cada stem. Llamar desde el hilo de mensajes. */
        void load (const Session&, double deviceRate);
        /** Igual que load() pero en segundo plano (varios stems a la vez y con cache de los que no
            cambiaron): la interfaz no se congela. 'onLoaded' llega en el hilo de mensajes. */
        void loadAsync (const Session&, double deviceRate, std::function<void()> onLoaded);
        /** reloadStem() en segundo plano. */
        void reloadStemAsync (int index, const juce::File&, double deviceRate, std::function<void()> onLoaded = {});
        bool isLoading() const { return loadingJobs.load() > 0; }
        /** Inserts por stem (rack de plugins VST / nativos de XStudio), antes de la consola o la mesa simple. */
        void setInsert (int i, TrackInsertProcessor* p) { if (juce::isPositiveAndBelow (i, maxStems)) inserts[(size_t) i] = p; }
        void clearInserts() { for (auto& x : inserts) x = nullptr; }
        /** Consola analogica RETRACKER: si esta puesta, los stems (y la cancion original, silenciada como
            referencia) pasan por ella en lugar de la mesa simple. */
        void setConsole (rtc::Console* c) { console = c; }
        rtc::Console* getConsole() const { return console.load(); }
        int numChannels() const { return count.load(); }
        /** A/B: escuchar la referencia (al mismo volumen) en lugar de la mezcla */
        void setReference (std::shared_ptr<juce::AudioBuffer<float>> b, float gain) { const juce::SpinLock::ScopedLockType sl (swapLock); refBuf = std::move (b); refGain = gain; }
        std::atomic<bool> refOn { false };
        bool hasReference() const { return refBuf != nullptr; }
        /** audio de cada canal (para render offline / exportar) */
        std::vector<std::shared_ptr<juce::AudioBuffer<float>>> channelAudio() const
        {
            std::vector<std::shared_ptr<juce::AudioBuffer<float>>> v;
            for (int i = 0; i < count.load(); ++i) v.push_back (slots[(size_t) i].audio);
            return v;
        }
        double getRate() const { return rate.load(); }
        static std::shared_ptr<juce::AudioBuffer<float>> loadForRate (const juce::File& f, double r) { return loadResampled (f, r); }
        bool isMono (int i) const { return isPositiveAndBelow (i, maxStems) && monoSlot[(size_t) i]; }
        /** Recarga solo un stem (despues de render o de imprimir efectos). */
        void reloadStem (int index, const juce::File&, double deviceRate);
        void syncMix (const Session&);
        void addTo (juce::AudioBuffer<float>& out, int numSamples, double deviceRate) override;

        void play() { playing = true; }
        void stop() { playing = false; }
        bool isPlaying() const { return playing.load(); }
        void setPositionSeconds (double s) { pos = (juce::int64) (juce::jmax (0.0, s) * rate.load()); }
        double getPositionSeconds() const { return (double) pos.load() / juce::jmax (1.0, rate.load()); }
        double lengthSeconds() const { return (double) len.load() / juce::jmax (1.0, rate.load()); }
        float meter (int i) const { return isPositiveAndBelow (i, maxStems) ? meters[(size_t) i].load() : 0.0f; }
        float masterMeter (int ch) const { return masterPeak[(size_t) juce::jlimit (0, 1, ch)].load(); }
        std::atomic<bool> loop { false };
        /** Stems que no suenan (pistas de la RT-8 que se estan grabando de nuevo). */
        std::atomic<juce::uint64> hold { 0 };

    private:
        struct Slot
        {
            std::shared_ptr<juce::AudioBuffer<float>> audio;
            std::atomic<float> gain { 1.0f }, pan { 0.0f };
            std::atomic<bool> mute { false }, solo { false };
        };
        std::array<Slot, maxStems> slots;
        std::atomic<int> count { 0 }, stemCount { 0 };
        std::atomic<rtc::Console*> console { nullptr };
        std::array<bool, maxStems> monoSlot {};
        juce::AudioBuffer<float> scratch, conOut;
        juce::int64 silentFor = 0; bool wasPlaying = false;
        std::shared_ptr<juce::AudioBuffer<float>> refBuf; float refGain = 1.0f;
        void addThroughConsole (rtc::Console&, juce::AudioBuffer<float>& out, int n);
        std::atomic<float> master { 1.0f };
        std::array<std::atomic<float>, maxStems> meters {};
        std::array<std::atomic<float>, 2> masterPeak {};
        std::atomic<bool> playing { false };
        std::atomic<juce::int64> pos { 0 }, len { 0 };
        std::atomic<double> rate { 44100.0 };
        juce::SpinLock swapLock;
        static std::shared_ptr<juce::AudioBuffer<float>> loadResampled (const juce::File&, double targetRate);
        void recomputeLength();
        void install (std::array<std::shared_ptr<juce::AudioBuffer<float>>, maxStems>& loaded, int total, int stems, double deviceRate);
        std::shared_ptr<juce::AudioBuffer<float>> cached (const juce::File&, double rate);
        static bool isMonoBuffer (const std::shared_ptr<juce::AudioBuffer<float>>&);
        // cache de stems ya remuestreados (ruta + fecha + frecuencia)
        std::map<juce::String, std::shared_ptr<juce::AudioBuffer<float>>> cache;
        std::mutex cacheLock;
        std::atomic<int> loadingJobs { 0 }, generation { 0 };
        std::array<std::atomic<TrackInsertProcessor*>, maxStems> inserts {};
        bool runInsert (int i, const float*& l, const float*& r, int n);
        std::unique_ptr<juce::ThreadPool> pool = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions{}.withThreadName ("Xtraker carga").withNumberOfThreads (2));
    };

    /** Envolvente de un archivo de audio para dibujar (bins valores 0..1). */
    std::vector<float> computePeaks (const juce::File&, int bins);
}
