#pragma once
#include <JuceHeader.h>
#include <map>
#include <mutex>

namespace syntri::xtk
{
    /** Proceso hijo con tuberias de entrada, salida y error (JUCE ChildProcess no permite escribir). */
    class PipeProcess
    {
    public:
        PipeProcess() = default;
        ~PipeProcess();
        bool start (const juce::File& exe, const juce::StringArray& args, const juce::File& cwd,
                    const juce::StringPairArray& extraEnv, juce::String& error);
        bool isRunning() const;
        bool writeLine (const juce::String& utf8Line);
        /** Lectura con espera maxima: >0 bytes leidos, 0 = tuberia cerrada, -1 = sin datos todavia. */
        int readOut (void* dest, int max, int timeoutMs = 200);
        int readErr (void* dest, int max, int timeoutMs = 200);
        void kill();
        int exitCode() const { return code; }

    private:
        std::mutex writeLock;
        int code = -1;
       #if JUCE_WINDOWS
        void* proc = nullptr;
        void* inW = nullptr;
        void* outR = nullptr;
        void* errR = nullptr;
       #else
        int pid = -1, inFd = -1, outFd = -1, errFd = -1;
       #endif
        void closeAll();
    };

    /** Cliente del motor de Xtraker (el mismo motor Python de la app Xtraker: separacion de stems con
        IA, deteccion y re-sintesis de notas, analisis, efectos de estudio y exportacion). Habla su
        protocolo JSON por lineas: peticiones {"id","method","params"}, respuestas {"id","result"|"error"}
        y eventos {"event":"progress"|"ready"}. Un solo proceso persistente compartido por la app. */
    class Engine
    {
    public:
        static Engine& get();
        ~Engine();

        struct Location
        {
            juce::File exe;
            juce::StringArray args;
            juce::File cwd;
            juce::String source;   // "incluido", "Xtraker instalado", "desarrollo"...
            juce::File dataDir;    // carpeta de datos (modelos, PyTorch) o vacia = la del motor
            bool valid() const { return exe.existsAsFile(); }
        };
        /** Busca el motor: incluido con XStudio, Xtraker instalado, ruta elegida o entorno de desarrollo. */
        static Location locate();
        static juce::File chosenEngineFile();
        static void setChosenEngineFile (const juce::File&);

        using ResultFn = std::function<void (const juce::var& result, const juce::String& error)>;
        using ProgressFn = std::function<void (const juce::var& data)>;

        /** Arranca el proceso si no esta en marcha (no bloquea: el motor avisa "ready"). */
        bool ensureStarted();
        bool isRunning() const;
        bool isReady() const { return ready.load(); }
        /** Llamada asincrona. Las respuestas llegan en el hilo de mensajes (o en el lector si 'syncMode'). */
        int call (const juce::String& method, const juce::var& params, ResultFn onResult, ProgressFn onProgress = {});
        void cancel (int id);
        /** Llamada bloqueante (pruebas y procesos por lotes). */
        juce::var callSync (const juce::String& method, const juce::var& params, int timeoutMs, juce::String& error, ProgressFn onProgress = {});
        void stop();

        juce::String getLastError() const;
        juce::String getVersion() const;
        juce::String getLogTail (int maxLines = 40) const;
        Location getLocation() const { return loc; }
        /** true: las respuestas se entregan en el hilo lector (sin bucle de mensajes, p. ej. pruebas). */
        std::atomic<bool> syncMode { false };
        std::function<void()> onStateChanged;   // arranque, listo, salida (hilo de mensajes)

        /** Carpeta de trabajo para sesiones de XStudio (stems, renders). */
        static juce::File workDir();

    private:
        Engine() = default;
        struct Pending { juce::String method; ResultFn onResult; ProgressFn onProgress; double lastProgress = 0; juce::String lastStage; };
        class Reader;
        std::unique_ptr<PipeProcess> proc;
        std::unique_ptr<juce::Thread> outReader, errReader;
        mutable std::mutex lock;
        std::map<int, Pending> pending;
        std::atomic<int> nextId { 1 };
        std::atomic<bool> ready { false };
        juce::String lastError, version;
        juce::StringArray log;
        Location loc;
        juce::String lineBuffer;

        void handleLine (const juce::String&);
        void handleExit();
        void deliver (std::function<void()>);
        void notifyState();
    };

    /** Escribe un buffer como WAV de 32 bits flotante (sin perdida) para pasarselo al motor. */
    bool writeWav32 (const juce::File&, const juce::AudioBuffer<float>&, double rate);
    /** Lee un WAV (o cualquier formato) a un buffer. */
    bool readAudio (const juce::File&, juce::AudioBuffer<float>&, double& rate);
}
