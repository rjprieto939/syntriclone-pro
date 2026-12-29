#pragma once
#include "core/WaveDocument.h"
#include "core/MidiClip.h"

namespace syntri::rtc { class Console; }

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

    /** Carril de automatizacion de pista/bus/maestro. Tiempo en segundos de la sesion, valor normalizado 0..1.
        Destinos: "vol", "pan", "mute" y "fx:<ranura>:<parametro>" (parametros de los inserts). */
    struct AutomationLane
    {
        juce::String target;
        std::vector<EnvelopePoint> points;
        enum Kind { vol = 0, pan, mute, fx, unknown };
        int kind = unknown, slot = -1, param = -1;   // derivados de target (para el hilo de audio)
        void parseTarget();
        float valueAt (double t) const;
    };

    /** Modos de automatizacion (como Pro Tools). */
    enum class AutoMode { off = 0, read, touch, latch, write };
    juce::StringArray autoModeNames();

    namespace automation
    {
        float volNormToDb (float n);          // 0 = -inf, 1 = +12 dB
        float dbToVolNorm (float db);
        juce::String targetName (const juce::String& target);
        const AutomationLane* find (const std::vector<AutomationLane>&, int kind);
        AutomationLane* findTarget (std::vector<AutomationLane>&, const juce::String& target);
    }

    struct Clip
    {
        int id = 0;
        std::shared_ptr<ClipAudio> audio;
        std::shared_ptr<const MidiClipData> midi;   // clip MIDI (pistas de instrumento); audio = nullptr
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
        int uid = 0;           // identificador estable (racks de plugins, deshacer)
        juce::String name;
        float volumeDb = 0.0f, pan = 0.0f;
        bool mute = false, solo = false, armed = false;
        bool midi = false;     // pista MIDI / de instrumento: sus clips son notas y su rack lleva el instrumento
        int output = 0;        // 0 = maestro, n = bus n
        int inputPair = 0;     // entrada de grabacion: 0 = 1+2, 1 = 3+4... (negativo = mono -(n+1))
        juce::uint32 colour = 0xff00ff66;
        std::vector<Clip> clips;
        juce::String pluginState; // rack de insercion serializado (Hito 5)
        std::vector<AutomationLane> automation;
        AutoMode autoMode = AutoMode::read;
    };

    struct Bus
    {
        juce::String name;
        float volumeDb = 0.0f, pan = 0.0f;
        bool mute = false;
        juce::String pluginState; // cadena de inserts del bus
        std::vector<AutomationLane> automation;
        AutoMode autoMode = AutoMode::read;
    };

    /** Estado completo (copiable de forma barata: el audio es compartido). */
    struct SessionState
    {
        std::vector<Track> tracks;
        std::vector<Bus> buses;
        float masterDb = 0.0f;
        double bpm = 120.0;             // tempo de la rejilla MIDI (cuantizar, piano roll)
        juce::String masterPluginState; // inserts del maestro
        std::vector<AutomationLane> masterAutomation;
        AutoMode masterAutoMode = AutoMode::read;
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
        /** Renderiza una sola pista (con sus inserts, automatizacion, envios y la cadena maestra) - para exportar stems. */
        juce::AudioBuffer<float> renderTrackOffline (int trackIndex, double start, double end, const std::function<bool (double)>& progress);

        // ---- Racks de insercion (los asigna el host de plugins)
        void setInsertProcessor (int trackUid, std::shared_ptr<TrackInsertProcessor>);
        std::shared_ptr<TrackInsertProcessor> getInsertProcessor (int trackUid) const;
        void clearInsertProcessors();
        int nextTrackUid() { return ++trackUidCounter; }

        // PlaybackSource
        double getSourceSampleRate() const override { return sampleRate; }
        juce::int64 getSourceLength() const override;
        void renderBlock (juce::AudioBuffer<float>& dest, int numSamples, juce::int64 startSample) override;
        void renderIdle (juce::AudioBuffer<float>& dest, int numSamples) override;
        void prepare (int maxBlockSize);
        /** Prepara todos los racks a una nueva frecuencia del dispositivo. */
        void prepareInserts (double deviceRate, int blockSize);
        /** Mezclar las pistas con la consola RETRACKER (nullptr = mezcla normal). Preparada a getSampleRate(). */
        void setConsole (rtc::Console* c) { const juce::SpinLock::ScopedLockType sl (consoleLock); console = c; }
        juce::SpinLock& getConsoleLock() { return consoleLock; }

        // Medidores por pista (pico, actualizados en la reproduccion)
        float getTrackPeak (int track) const;
        float getBusPeak (int bus) const;
        float getMasterPeak (int channel) const;
        /** Claves de rack para buses y maestro (las pistas usan su uid > 0). */
        static int busInsertKey (int bus) { return -(bus + 10); }
        static constexpr int masterInsertKey = -1;

        // ---- Automatizacion (Hito 14)
        /** Indice de canal de automatizacion: pistas 0..127, buses 128..143, maestro 144. */
        static constexpr int busAutoIndex (int bus) { return maxTracks + bus; }
        static constexpr int masterAutoIndex = maxTracks + 16;
        static constexpr int numAutoChannels = maxTracks + 17;
        enum TouchBits : juce::uint8 { touchVol = 1, touchPan = 2, touchMute = 4, touchFx = 8 };
        /** Mientras un control esta "tocado" (o en escritura), la reproduccion no aplica su carril. */
        void setTouched (int autoIndex, juce::uint8 bits) { if (juce::isPositiveAndBelow (autoIndex, numAutoChannels)) touched[(size_t) autoIndex] = bits; }
        juce::uint8 getTouched (int autoIndex) const { return juce::isPositiveAndBelow (autoIndex, numAutoChannels) ? touched[(size_t) autoIndex].load() : 0; }
        /** Valores efectivos aplicados por la reproduccion (para que los faders sigan la automatizacion). */
        float getLiveVolumeDb (int autoIndex) const { return liveVol[(size_t) jlimit (0, numAutoChannels - 1, autoIndex)].load(); }
        float getLivePan (int autoIndex) const { return livePan[(size_t) jlimit (0, numAutoChannels - 1, autoIndex)].load(); }
        /** Escribe un tramo de automatizacion: borra los puntos en (t0, t1] y anade el valor en t1. Sin deshacer (gesto). */
        void writeAutomation (int autoIndex, const juce::String& target, double t0, double t1, float value);
        static std::vector<AutomationLane>* lanesFor (SessionState&, int autoIndex);
        static const std::vector<AutomationLane>* lanesFor (const SessionState&, int autoIndex);
        static AutoMode modeFor (const SessionState&, int autoIndex);

    private:
        std::array<std::atomic<juce::uint8>, numAutoChannels> touched {};
        std::array<std::atomic<float>, numAutoChannels> liveVol {}, livePan {};
        std::array<float, numAutoChannels> lastGain {};
        void applyFxAutomation (TrackInsertProcessor*, const std::vector<AutomationLane>&, AutoMode, juce::uint8 touchedBits, double t);
        SessionState state, gestureStart;
        double sampleRate = 44100.0;
        juce::CriticalSection lock;
        juce::UndoManager undo { 1 << 30, 200 };
        int clipCounter = 0;
        juce::File projectFile;
        bool changed = false, inGesture = false;

        std::map<int, std::shared_ptr<TrackInsertProcessor>> inserts; // por uid de pista
        int trackUidCounter = 0;
        juce::AudioBuffer<float> trackBuf, busMix, masterMix;
        std::atomic<rtc::Console*> console { nullptr };
        juce::SpinLock consoleLock;
        juce::AudioBuffer<float> conIn, conOut;
        std::vector<char> conActive;
        std::vector<float> gainScratch, panScratch;
        std::array<std::atomic<float>, maxTracks> trackPeaks;
        std::array<std::atomic<float>, 16> busPeaks;
        std::array<std::atomic<float>, 2> masterPeaks;
    public:
        std::array<std::atomic<float>, 1024> scope {}; std::atomic<int> scopePos { 0 };      // ultimas muestras de la salida, para dibujarla en la consola
    private:

        // MIDI: continuidad por pista (si el bloque no sigue al anterior se apagan las notas)
        std::array<juce::int64, maxTracks> midiNextPos {};
        std::array<bool, maxTracks> midiSounding {};
        juce::MidiBuffer midiBlock;
        const juce::MidiBuffer& buildMidi (size_t trackIndex, const Track&, int numSamples, juce::int64 start, bool idle);

        int renderOnlyTrack = -1; // >= 0: solo suena esa pista (render de stems)
        void mixInto (juce::AudioBuffer<float>& out, int numSamples, juce::int64 startSample, bool realtime, bool idle = false);
        void renderTrack (const Track&, juce::AudioBuffer<float>& out, int numSamples, juce::int64 startSample);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Session)
    };
}
