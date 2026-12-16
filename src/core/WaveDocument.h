#pragma once
#include <JuceHeader.h>

namespace syntri
{
    struct Marker
    {
        juce::int64 position = 0;
        juce::String name;
    };

    /** Almacena bloques de audio en disco (historial Undo/Redo en disco). */
    class DiskAudioStore
    {
    public:
        static juce::File getDirectory();
        static juce::File write (const juce::AudioBuffer<float>& buffer);
        static juce::AudioBuffer<float> read (const juce::File& f);
        static void cleanup();
    };

    /** Interfaz comun para todo lo que el motor de audio puede reproducir. */
    class PlaybackSource
    {
    public:
        virtual ~PlaybackSource() = default;
        virtual double getSourceSampleRate() const = 0;
        virtual juce::int64 getSourceLength() const = 0;
        /** Rellena 'dest' (numSamples) leyendo desde 'startSample' a la frecuencia de la fuente.
            Se llama desde el hilo de audio: no debe bloquear. */
        virtual void renderBlock (juce::AudioBuffer<float>& dest, int numSamples, juce::int64 startSample) = 0;
        /** Llamado cuando el transporte esta detenido (instrumentos en vivo, colas de reverb). */
        virtual void renderIdle (juce::AudioBuffer<float>& dest, int numSamples) { dest.clear (0, numSamples); }
    };

    /** Procesador de insercion (rack VST) para una pista o para la vista de onda. */
    class TrackInsertProcessor
    {
    public:
        virtual ~TrackInsertProcessor() = default;
        virtual void prepare (double sampleRate, int blockSize) = 0;
        virtual void process (juce::AudioBuffer<float>& stereo, int numSamples) = 0;
        virtual bool isEmpty() const = 0;
        /** Igual que process, con las notas de los clips MIDI de la pista (posiciones dentro del bloque). */
        virtual void processWithMidi (juce::AudioBuffer<float>& stereo, int numSamples, const juce::MidiBuffer&) { process (stereo, numSamples); }
        /** Automatizacion: fija un parametro (normalizado 0..1) de un plugin de la cadena. Hilo de audio. */
        virtual void setAutomatedParameter (int /*slot*/, int /*param*/, float /*normalized*/) {}
    };

    /** Documento de forma de onda (Waveform View): buffer en punto flotante de 32 bits,
        seleccion, cursor, marcadores e historial de deshacer respaldado en disco. */
    class WaveDocument : public juce::ChangeBroadcaster, public PlaybackSource
    {
    public:
        WaveDocument();
        ~WaveDocument() override;

        // ---- Datos
        const juce::AudioBuffer<float>& getBuffer() const noexcept { return buffer; }
        int getNumChannels() const noexcept { return buffer.getNumChannels(); }
        juce::int64 getLength() const noexcept { return (juce::int64) buffer.getNumSamples(); }
        double getSampleRate() const noexcept { return sampleRate; }
        juce::CriticalSection& getLock() noexcept { return lock; }
        juce::uint32 getDataVersion() const noexcept { return dataVersion; }
        bool isEmpty() const noexcept { return buffer.getNumSamples() == 0; }

        // ---- Archivo
        void newDocument (double sampleRate, int numChannels);
        bool loadFromFile (const juce::File&, juce::AudioFormatManager&, juce::String& error);
        bool saveToFile (const juce::File&, juce::AudioFormatManager&, int bitDepth, juce::String& error);
        void setContent (juce::AudioBuffer<float>&& newData, double newSampleRate, const juce::File& file);
        const juce::File& getFile() const noexcept { return file; }
        bool hasChanged() const noexcept { return changed; }
        void setChangedFlag (bool c) noexcept { changed = c; }
        juce::String getTitle() const;
        int getSourceBitDepth() const noexcept { return sourceBitDepth; }
        void setSourceBitDepth (int b) noexcept { sourceBitDepth = b; }
        /** Convierte el formato (frecuencia/canales). No se puede deshacer: limpia el historial. */
        void convertFormat (juce::AudioBuffer<float>&& converted, double newSampleRate, int bitDepth);

        // ---- Seleccion / cursor (en muestras)
        juce::int64 getSelectionStart() const noexcept { return selStart; }
        juce::int64 getSelectionEnd() const noexcept { return selEnd; }
        juce::int64 getSelectionLength() const noexcept { return selEnd - selStart; }
        bool hasSelection() const noexcept { return selEnd > selStart; }
        void setSelection (juce::int64 start, juce::int64 end);
        void selectAll() { setSelection (0, getLength()); }
        juce::int64 getCursor() const noexcept { return cursor; }
        void setCursor (juce::int64 pos);
        /** Rango de trabajo: la seleccion o, si no hay, todo el archivo. */
        juce::Range<juce::int64> getWorkRange() const;

        // ---- Edicion (todas deshacibles y almacenadas en disco)
        juce::AudioBuffer<float> copyRange (juce::int64 start, juce::int64 length) const;
        void replaceRange (juce::int64 start, juce::int64 removeLength, const juce::AudioBuffer<float>& insert,
                           const juce::String& actionName);
        /** Aplica una funcion de proceso sobre una copia del rango y la reemplaza (deshacible). */
        void processRange (juce::Range<juce::int64> range, const juce::String& actionName,
                           const std::function<void (juce::AudioBuffer<float>&)>& fn);
        juce::UndoManager& getUndoManager() noexcept { return undoManager; }

        // ---- Marcadores
        const std::vector<Marker>& getMarkers() const noexcept { return markers; }
        void addMarker (juce::int64 pos, const juce::String& name = {});
        void removeMarker (int index);
        void clearMarkers();

        // ---- PlaybackSource
        double getSourceSampleRate() const override { return sampleRate; }
        juce::int64 getSourceLength() const override { return getLength(); }
        void renderBlock (juce::AudioBuffer<float>& dest, int numSamples, juce::int64 startSample) override;

        // Uso interno de las acciones de deshacer
        void applyReplace (juce::int64 start, juce::int64 removeLength, const juce::AudioBuffer<float>& insert);
        void notifyDataChanged();

    private:
        juce::AudioBuffer<float> buffer;
        double sampleRate = 44100.0;
        int sourceBitDepth = 16;
        juce::File file;
        bool changed = false;
        juce::int64 selStart = 0, selEnd = 0, cursor = 0;
        std::vector<Marker> markers;
        juce::UndoManager undoManager { 1 << 30, 64 };
        juce::CriticalSection lock;
        juce::uint32 dataVersion = 1;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveDocument)
    };

    /** Adapta el numero de canales de un buffer (mono <-> estereo). */
    juce::AudioBuffer<float> adaptChannels (const juce::AudioBuffer<float>& src, int numChannels);
}
