#pragma once
#include "core/WaveDocument.h"

namespace syntri
{
    class PluginRack;

    /** Host de plugins: formatos (VST3 y, si se compila con el SDK, VST2), lista de plugins conocidos,
        escaner, y MIDI en vivo hacia el rack seleccionado. */
    class PluginHost
    {
    public:
        explicit PluginHost (juce::PropertiesFile& settings);
        ~PluginHost();

        juce::AudioPluginFormatManager formats;
        juce::KnownPluginList known;
        juce::MidiMessageCollector midi;
        std::atomic<PluginRack*> midiTarget { nullptr };

        void saveList();
        juce::StringArray getFormatNames() const;
        std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription&, double sampleRate, int blockSize, juce::String& error);
        void showScanner (juce::Component* centreAround);
        /** Menu de plugins agrupado por fabricante; llama a onChosen con la descripcion elegida. */
        void showPluginMenu (std::function<void (const juce::PluginDescription&)> onChosen);
        /** Las maquinas de estudio de XStudio como VST3: salen siempre, sin escanear (se leen al elegirlas). */
        juce::PopupMenu machineMenu (std::function<void (const juce::PluginDescription&)> onChosen);
        static juce::Array<juce::File> machineFiles();
        juce::PropertiesFile& getSettings() noexcept { return settings; }

        /** Escaneo fuera de proceso: cada plugin se carga en un proceso hijo con limite de tiempo,
            asi un plugin que se cuelga o se cae no atasca ni tumba la aplicacion. */
        static constexpr const char* scanArg = "--syntri-scan";
        static int scanTimeoutMs;
        /** Punto de entrada del proceso hijo: <formato> <archivo> <xml de salida>. Devuelve el codigo de salida. */
        static int runScanChild (const juce::StringArray& args);
        /** Escanea un archivo en un proceso hijo (exe = ejecutable a lanzar). false si fallo o expiro. */
        static bool scanInChildProcess (const juce::File& exe, const juce::String& formatName, const juce::String& fileOrId,
                                        juce::OwnedArray<juce::PluginDescription>& result, int timeoutMs,
                                        std::function<bool()> shouldExit = {});
        void enableOutOfProcessScanning (const juce::File& exe);
        bool isOutOfProcessScanning() const;
        void setOutOfProcessScanning (bool);

        /** Plugins desactivados porque se cayeron (al escanear, cargar o procesar). */
        bool isDisabled (const juce::PluginDescription&) const;
        void disable (const juce::PluginDescription&, const juce::String& reason);
        juce::StringArray getDisabledNames() const;
        void enableAllDisabled();
        /** Si la sesion anterior se cerro dentro de un plugin, lo desactiva y devuelve un aviso. */
        juce::String checkPreviousCrash();
        /** Nombres de plugins que fallaron procesando audio desde la ultima llamada. */
        juce::StringArray takeRuntimeFaults();

    private:
        juce::PropertiesFile& settings;
        juce::File deadMansPedal, scannerExe;
        void applyScanMode();
    };

    /** Rack de insercion: cadena de plugins (efectos o instrumentos) con bypass y editores. */
    class PluginRack : public TrackInsertProcessor, public juce::ChangeBroadcaster
    {
    public:
        PluginRack (PluginHost&, juce::String name);
        ~PluginRack() override;

        const juce::String& getName() const noexcept { return name; }
        int size() const;
        juce::String getSlotName (int i) const;
        bool isBypassed (int i) const;
        bool isInstrument (int i) const;
        bool add (const juce::PluginDescription&, juce::String& error);
        void remove (int i);
        void move (int i, int delta);
        void setBypassed (int i, bool b);
        juce::AudioPluginInstance* getPlugin (int i) const;
        juce::String getSlotIdentifier (int i) const;
        void showEditor (int i);
        void closeEditors();

        juce::String toString() const;
        void fromString (const juce::String&, juce::StringArray& errors);

        /** Procesa un buffer completo fuera de linea (compensando la latencia de los plugins). */
        bool processOffline (juce::AudioBuffer<float>& data, double sampleRate, const std::function<bool (double)>& progress);

        // TrackInsertProcessor
        void prepare (double sampleRate, int blockSize) override;
        void process (juce::AudioBuffer<float>& stereo, int numSamples) override;
        void processWithMidi (juce::AudioBuffer<float>& stereo, int numSamples, const juce::MidiBuffer& events) override;
        /** Tiene un instrumento (VSTi o sinte nativo) en alguna ranura. */
        bool hasInstrument() const;
        bool isEmpty() const override { return numActive.load() == 0; }
        void setAutomatedParameter (int slot, int param, float normalized) override;
        /** Valores de parametros para escribir automatizacion (hilo de mensajes). */
        int getNumParameters (int slot) const;
        float getParameterValue (int slot, int param) const;
        juce::String getParameterName (int slot, int param) const;

    private:
        struct Slot
        {
            juce::PluginDescription desc; // descripcion original (escaneada), usada al guardar
            std::unique_ptr<juce::AudioPluginInstance> plugin;
            bool bypass = false;
            std::atomic<bool> faulted { false };
            std::unique_ptr<juce::Component> window;   // ventana interna con el editor
        };
        PluginHost& host;
        juce::String name;
        std::vector<std::unique_ptr<Slot>> slots;
        mutable juce::CriticalSection lock;
        double sampleRate = 44100.0;
        int blockSize = 512;
        juce::AudioBuffer<float> work;
        juce::MidiBuffer midiBuf, liveBuf;
        std::atomic<int> numActive { 0 };

        void updateActive();
        void processSlot (Slot&, juce::AudioBuffer<float>& io, int n, juce::MidiBuffer& m);
        static void configureBuses (juce::AudioPluginInstance&);
    };

    /** Ventana de rack (lista de plugins con bypass, editar, mover, quitar). */
    class PluginRackComponent : public juce::Component, private juce::ChangeListener
    {
    public:
        PluginRackComponent (PluginRack&, PluginHost&);
        ~PluginRackComponent() override;
        void resized() override;
        void paint (juce::Graphics&) override;

        /** Botones extra opcionales (vista de onda). */
        std::function<void()> onApplyToSelection;
        std::function<void (bool)> onMonitorChanged;
        void setMonitorState (bool on);
        std::function<void()> onRackChanged;

    private:
        PluginRack& rack;
        PluginHost& host;
        struct Row
        {
            std::unique_ptr<juce::ToggleButton> enabled;
            std::unique_ptr<juce::Label> name;
            std::unique_ptr<juce::TextButton> edit, up, down, del, presets;
        };
        std::vector<Row> rows;
        juce::TextButton addBtn { "Agregar plugin..." }, scanBtn { "Gestor de plugins..." }, applyBtn { "Aplicar a la seleccion" };
        juce::ToggleButton monitorBtn { "Escuchar a traves del rack" };
        void rebuild();
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
    };
}
