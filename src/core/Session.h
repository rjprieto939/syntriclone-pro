#pragma once
#include "core/WaveDocument.h"

namespace syntri
{
    /** Audio fuente de un clip, ya convertido a la frecuencia de la sesion (compartido entre copias). */
    struct ClipAudio
    {
        juce::AudioBuffer<float> buffer;
        std::vector<std::pair<float, float>> peaks; // min/max por bloque (de todos los canales)
        static constexpr int peakBlock = 256;
        juce::File file;      // archivo de origen (vacio si fue grabado/generado y aun no se guardo)
        juce::String name;
        void buildPeaks();
    };

    struct EnvelopePoint
    {
        double time = 0.0;   // segundos desde el inicio del clip
        float value = 1.0f;  // volumen: ganancia lineal (0..2); paneo: -1..1
    };

    struct Envelope
    {
        std::vector<EnvelopePoint> points;
        float defaultValue = 1.0f;
        float valueAt (double t) const;
        bool isFlat() const;
    };

    struct Clip
    {
        int id = 0;
        std::shared_ptr<ClipAudio> audio;
        double start = 0.0;    // posicion en la sesion (s)
        double offset = 0.0;   // inicio dentro del audio fuente (s)
        double length = 0.0;  // duracion (s)
        float gainDb = 0.0f;
        bool muted = false;
        Envelope volume { {}, 1.0f }, pan { {}, 0.0f };
        double end() const { return start + length; }
    };

    struct Track
    {
        juce::String name;
        float volumeDb = 0.0f, pan = 0.0f;
        bool mute = false, solo = false, armed = false;
        int output = 0;        // 0 = maestro, n = bus n
        int inputPair = 0;     // entrada de grabacion: 0 = 1+2, 1 = 3+4... (negativo = mono -(n+1))
        juce::uint32 colour = 0xff00ff66;
        std::vector<Clip> clips;
        juce::String pluginState; // rack de insercion serializado (Hito 5)
    };

    struct Bus
    {
        juce::String name;
        float volumeDb = 0.0f, pan = 0.0f;
        bool mute = false;
    };

    /** Estado completo (copiable de forma barata: el audio es compartido). */
    struct SessionState
    {
        std::vector<Track> tracks;
        std::vector<Bus> buses;
        float masterDb = 0.0f;
    };

    /** Procesador de insercion opcional por pista (rack VST), asignado por el host de plugins. */
    class TrackInsertProcessor
    {
    public:
        virtual ~TrackInsertProcessor() = default;
        virtual void prepare (double sampleRate, int blockSize) = 0;
        virtual void process (juce::AudioBuffer<float>& stereo, int numSamples) = 0;
    };

    /** Sesion multipista: hasta 128 pistas, buses auxiliares, envolventes y mezcla. */
    class Session : public PlaybackSource, public juce::ChangeBroadcaster
    {
    public:
        static constexpr int maxTracks = 128;

        Session();
        ~Session() override;

        // ---- Estado
        const SessionState& getState() const noexcept { return state; }
        double getSampleRate() const noexcept { return sampleRate; }
        void reset (double sampleRate, int numTracks);
        double getLengthSeconds() const;
        juce::CriticalSection& getLock() noexcept { return lock; }

        /** Modifica el estado de forma deshacible. */
        void modify (const juce::String& actionName, const std::function<void (SessionState&)>& fn);
        /** Modifica sin crear punto de deshacer (p. ej. durante un arrastre; llamar a commitGesture al final). */
        void modifyLive (const std::function<void (SessionState&)>& fn);
        void beginGesture();
        void commitGesture (const juce::String& actionName);
        void setStateInternal (const SessionState& s);
        juce::UndoManager& getUndoManager() noexcept { return undo; }

        // ---- Utilidades
        int addTrack();
        int addBus();
        std::shared_ptr<ClipAudio> importAudio (const juce::File&, juce::AudioFormatManager&, juce::String& error);
        std::shared_ptr<ClipAudio> makeAudio (juce::AudioBuffer<float>&& data, double rate, const juce::String& name);
        int nextClipId() { return ++clipCounter; }

        // ---- Seleccion / cursor (segundos)
        double cursor = 0.0, selStart = 0.0, selEnd = 0.0;
        int selectedTrack = 0;
        int selectedClip = -1; // id
        bool hasTimeSelection() const { return selEnd > selStart; }

        // ---- Archivo de proyecto
        bool saveProject (const juce::File&, juce::String& error);
        bool loadProject (const juce::File&, juce::AudioFormatManager&, juce::String& error);
        const juce::File& getProjectFile() const noexcept { return projectFile; }
        bool hasChanged() const noexcept { return changed; }

        // ---- Mezcla
        /** Renderiza fuera de linea [start, end) a un buffer estereo. */
        juce::AudioBuffer<float> renderOffline (double start, double end, const std::function<bool (double)>& progress);

        // ---- Racks de insercion (los asigna el host de plugins)
        void setInsertProcessor (int track, std::shared_ptr<TrackInsertProcessor>);
        std::shared_ptr<TrackInsertProcessor> getInsertProcessor (int track) const;

        // PlaybackSource
        double getSourceSampleRate() const override { return sampleRate; }
        juce::int64 getSourceLength() const override;
        void renderBlock (juce::AudioBuffer<float>& dest, int numSamples, juce::int64 startSample) override;
        void prepare (int maxBlockSize);

        // Medidores por pista (pico, actualizados en la reproduccion)
        float getTrackPeak (int track) const;

    private:
        SessionState state, gestureStart;
        double sampleRate = 44100.0;
        juce::CriticalSection lock;
        juce::UndoManager undo { 1 << 30, 200 };
        int clipCounter = 0;
        juce::File projectFile;
        bool changed = false, inGesture = false;

        std::vector<std::shared_ptr<TrackInsertProcessor>> inserts;
        juce::AudioBuffer<float> trackBuf, busMix, masterMix;
        std::vector<float> gainScratch, panScratch;
        std::array<std::atomic<float>, maxTracks> trackPeaks;

        void mixInto (juce::AudioBuffer<float>& out, int numSamples, juce::int64 startSample, bool realtime);
        void renderTrack (const Track&, juce::AudioBuffer<float>& out, int numSamples, juce::int64 startSample);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Session)
    };
}
