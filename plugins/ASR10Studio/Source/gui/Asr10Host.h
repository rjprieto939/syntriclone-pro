#pragma once
#include <array>
// Anfitrion del emulador: carpeta de EPROM/OS del usuario (guardada en AppData), hilo que ejecuta la
// placa a tiempo real y puente con la interfaz. Lo usan la sala ASR de XStudio y el VST3/Standalone.
#include <JuceHeader.h>
#include "../../../common/Band.h"
#include "core/Asr10Machine.h"

namespace asr10
{
    struct RomSet
    {
        juce::File hi, lo;
        juce::Array<juce::File> osImages;   // .img / .hfe / .eda / .efe
        juce::String romVersion;            // "1.5b" segun el nombre
        bool complete() const { return hi.existsAsFile() && lo.existsAsFile(); }
    };

    class Asr10Host : private juce::Thread, private juce::Timer
    {
    public:
        Asr10Host();
        ~Asr10Host() override;

        /** Busca las EPROM (alta/baja, 128 KB) y los discos del sistema en la carpeta (y subcarpetas). */
        static RomSet scanFolder (const juce::File& folder);
        static juce::File settingsFile();
        static juce::File savedFolder();
        static void saveFolder (const juce::File&);

        /** Busca sola la carpeta con las EPROM: la guardada, junto al programa (ROM/), en AppData
            (ASR10-Studio/ROM) y en Escritorio, Documentos, Descargas y Musica (hasta 2 niveles). */
        static juce::File findRomFolder();
        /** Carga las EPROM y los discos del sistema con la maquina APAGADA (se enciende con POWER). */
        bool prepareFolder (const juce::File& folder, juce::String& message);
        /** Carga la carpeta y arranca la maquina directamente con el disco de sistema elegido. */
        bool loadFolder (const juce::File& folder, juce::String& message);
        void powerCycle();
        // ---- interruptor POWER del panel
        /** Enciende: si hay varios sistemas aparece el menu de arranque en la pantalla del XS-10
            (flechas arriba/abajo eligen, ENTER arranca, si no se toca arranca solo a los 6 s). */
        void powerOn (bool withMenu = true);
        void powerOff();
        void togglePower() { if (isPoweredOn()) powerOff(); else powerOn(); }
        bool isPoweredOn() const { return running.load() || bootMenu.load(); }
        bool inBootMenu() const { return bootMenu.load(); }
        /** Botones y teclas del panel pasan por aqui: con la maquina apagada no hacen nada y en el menu
            de arranque las flechas y ENTER/CANCEL eligen el sistema. */
        void button (int code, bool down);
        void key (int note, int velocity) { if (running.load()) m.kpc.key (note, velocity); }
        void patchSelect (int i, bool down) { if (running.load()) m.patchSelect (i, down); }
        void audioTrackButton (int i, bool down) { if (running.load()) m.audioTrackButton (i, down); }
        /** Sistemas disponibles para arrancar (uno por version; .img preferido a .hfe). */
        juce::Array<juce::File> bootChoices() const;
        void bootSelected();   // arranca con el sistema mostrado en el menu (ENTER)
        static juce::String osLabel (const juce::File& f);   // "3.53", "1.61"...
        /** Mete una imagen de disco en la disquetera (como el usuario al meter el disquete). */
        bool insertDisk (const juce::File& image, juce::String& message);
        void ejectDisk();
        juce::String diskName() const;
        bool driveActive() { return m.fdc.activity > 0; }
        /** Disco del sistema que se mete solo al encender (el que pide "PLEASE INSERT DISK"). */
        void setBootDisk (const juce::File& f) { bootDisk = f; }
        bool isRunning() const { return running.load(); }
        const RomSet& roms() const { return romSet; }

        Asr10Machine& machine() { return m; }
        /** Saca audio de la maquina remuestreado a la frecuencia del anfitrion (un solo lector). */
        void renderAudio (float* left, float* right, int numFrames, double hostRate);
        /** Igual con las salidas del expansor: outs[0..1] principal, outs[2..7] AUX 1-3 (nullptr o sin pedir =
            sumadas a la principal). */
        void renderAudioMulti (float* const* outs, int numOuts, int numFrames, double hostRate);
        /** Audio para samplear (del DAW o de la entrada del PC), remuestreado a la frecuencia del A/D (Asr10Machine::adcRate). */
        void feedInput (const float* left, const float* right, int numFrames, double hostRate);
        // un sonido de la libreria por la entrada de sampleo (mientras suena, la entrada normal calla), y los avisos de lo que hace
        void feedLibrary (std::vector<float> mono, double rate) { const juce::SpinLock::ScopedLockType l (libraryLock); std::swap (library, mono); libraryRate = rate; libraryAt = 0; }
        void soundToInstrument (int instrument, const juce::File& f); void listen (std::vector<float> mono, double rate) { const juce::SpinLock::ScopedLockType l (libraryLock); std::swap (heard, mono); heardRate = rate; heardAt = 0; }
        void setNews (const juce::String& s) { const juce::ScopedLock l (newsLock); lastNews = s; } juce::String news() const { const juce::ScopedLock l (newsLock); return lastNews; }
        Kpc& panel() { return m.kpc; }

        // ---- Studio Bridge
        bool saveDisk (juce::String& message);                                  // lo grabado por la maquina, a archivo
        bool createBlankDisk (const juce::File& f, juce::String& message);       // disquete HD en blanco
        juce::File insertedDiskFile() const { return insertedFile; }
        bool loadFileForInput (const juce::File& f, juce::String& message);      // WAV/AIFF/FLAC/OGG/MP3 para samplear
        void playFileToInput (bool play);
        bool fileInputPlaying() const { return filePlaying; }
        double fileInputProgress() const;
        juce::String fileInputName() const { return fileName; }
        bool startWavRecording (const juce::File& f, juce::String& message);    // la salida del XS-10 a WAV
        void stopWavRecording();
        bool isRecordingWav() const { return wavWriter != nullptr; }
        juce::File wavRecordingFile() const { return wavFile; }
        void midiFromHost (const juce::MidiMessage&, int source = 0);           // MIDI IN real (DUART)
        /** Origen del MIDI en el .exe: 0 = el DAW / Options de JUCE, 1 = los puertos que abre el XS-10. Si un
            controlador llega por los dos caminos, el mismo mensaje por el otro camino en 60 ms se descarta. */
        void setMidiSourceName (const juce::String& n) { const juce::SpinLock::ScopedLockType l (infoLock); lastSourceName = n; }
        juce::String midiDiagnostics() const;
        /** Teclas que el controlador MIDI tiene pulsadas ahora (para marcarlas en el teclado de pantalla). */
        bool midiKeyHeld (int note) const { return juce::isPositiveAndBelow (note, 128) && midiHeld[(size_t) note].load() > 0; }
        uint32_t midiKeysVersion() const { return midiKeysVer.load(); }

        /** Perillas del controlador (CC) asignadas al deslizador DATA ENTRY y al VOLUME del panel.
            Por defecto CC 70 y CC 71: las perillas K1 y K2 del Akai MPK mini. -1 = sin asignar. */
        enum KnobTarget { knobDataEntry = 0, knobVolume = 1, numKnobTargets };
        int knobCc (int target) const { return knobCcs[(size_t) target].load(); }
        void setKnobCc (int target, int cc);
        void learnKnob (int target) { knobLearn = target; }           // la proxima perilla que se mueva
        int learningKnob() const { return knobLearn.load(); }
        /** Valor nuevo (0..1) de la perilla de ese destino desde la ultima llamada, o -1. */
        float takeKnobValue (int target) { return knobValue[(size_t) target].exchange (-1.0f); }
        void loadKnobMap();
        void writeMidiLog (bool force);
        void startMidiRecording();                                              // MIDI OUT a .mid
        bool stopMidiRecording (const juce::File& f, juce::String& message);
        bool isRecordingMidi() const { return midiRecording; }
        void popMidiOut (juce::MidiBuffer& out, int sampleOffset);              // MIDI OUT hacia el DAW
        /** Proyecto: el estado completo de la maquina (memoria con los instrumentos, secuencias, efecto,
            pantalla, disco metido...) comprimido. Necesita las mismas EPROM cargadas. */
        bool saveProject (juce::MemoryBlock& out, juce::String& message);
        bool loadProject (const juce::MemoryBlock& in, juce::String& message);
        juce::File systemDisk() const;      // el disco del sistema 3.53 (o con el que arranco)
        bool openState (const std::vector<uint8_t>& state, juce::String& message);      // la memoria entera de otra maquina con estas mismas EPROM
        bool saveProjectFile (const juce::File& f, juce::String& message);
        bool loadProjectFile (const juce::File& f, juce::String& message);
        juce::String status() const;
        // ---- SCSI (SP-3): imagenes de disco duro (.img) o CD-ROM (.iso) en los ID 0-6 (el ASR usa el 3).
        // Se guardan en la configuracion y se conectan al encender; el sistema busca los discos al arrancar.
        bool attachScsi (int id, const juce::File& image, bool cdRom, juce::String& message);
        void detachScsi (int id);
        juce::File scsiImage (int id) const { return isPositiveAndBelow (id, 8) ? scsiFiles[(size_t) id] : juce::File(); }
        bool scsiIsCd (int id) const { return isPositiveAndBelow (id, 8) && scsiCd[(size_t) id]; }
        static bool createScsiImage (const juce::File& f, int megabytes, juce::String& message);
        void restoreScsiFromSettings();
        // ---- disquetes con WAV/MP3: una maquina aparte (mismas EPROM y sistema) samplea cada archivo y lo
        // guarda con SAVE INSTRUMENT en un disquete formateado por el propio OS; si no cabe en uno, se hacen
        // varios. Al terminar el primero entra en la disquetera.
        bool startDiskBuild (const juce::Array<juce::File>& audio, const juce::File& outImage, juce::String& message);
        bool diskBuildRunning() const { return diskBuildThread != nullptr && diskBuildThread->isThreadRunning(); }
        juce::String diskBuildStatus() const { const juce::SpinLock::ScopedLockType l (infoLock); return diskBuildText; }
        // seleccion de controladores (solo el .exe la rellena)
        std::function<juce::StringArray()> midiDeviceNames;
        std::function<bool (const juce::String&)> midiDeviceOn;
        std::function<void (const juce::String&, bool)> setMidiDeviceOn;
        std::function<void()> reconnectMidi;   // cierra y vuelve a abrir los puertos del .exe
        void setMidiDevicesInfo (const juce::String& s) { const juce::SpinLock::ScopedLockType l (infoLock); midiDevices = s; }
        /** Velocidad conseguida respecto al hardware (1.0 = tiempo real). */
        double speed() const { return speedRatio.load(); }
        std::atomic<int> underruns { 0 }, dropped { 0 };   // diagnostico del bufer de salida

    private:
        juce::SpinLock libraryLock; std::vector<float> library, libraryBlock, heard; double libraryRate = 0, libraryAt = 0, heardRate = 0, heardAt = 0; juce::CriticalSection newsLock; juce::String lastNews; std::shared_ptr<class InstrumentSampler> sampler;
        void feedNow (const float* left, const float* right, int numFrames, double hostRate); void playLibrary (float* const* outs, int numOuts, int numFrames, double hostRate);
        Asr10Machine m;
        RomSet romSet;
        std::atomic<bool> running { false };
        std::atomic<double> speedRatio { 0.0 };
        juce::CriticalSection machineLock;
        juce::String lastError;
        juce::File bootDisk;
        double bootInsertAt = -1.0;
        double resPos = 1.0, inPos = 0.0;
        std::vector<float> inHistL, inHistR; xstudio::Band inBand, fileBand;
        std::vector<float> inTmpL, inTmpR;
        float hist[8][4] {};
        bool priming = true;
        std::atomic<double> lastRenderMs { -1.0e9 };
        std::atomic<int> audioTarget { 1200 };
    public:
        /** En la sala de XStudio: si nadie pide audio (sala oculta), la placa se para y no gasta CPU. */
        std::atomic<bool> pauseWithoutAudio { false };
    private:
        double marginMs = 8.0, lastMarginChange = 0.0;   // margen de audio por delante (latencia), adaptable
        int lastUnderrunSeen = 0;
        void run() override;
        void timerCallback() override;
        void showBootMenu();
        std::atomic<bool> bootMenu { false };
        int menuIndex = 0;
        double menuDeadline = 0.0;
        void startMachine();
        juce::File insertedFile;
        // archivo -> entrada
        juce::SpinLock fileLock, inputLock;
        juce::AudioBuffer<float> fileBuf;
        double fileRate = 44100.0, filePos = 0.0, fileAcc = 0.0;
        std::atomic<bool> filePlaying { false };
        juce::String fileName;
        void pumpFileToInput (double ms);
        // salida -> WAV
        juce::SpinLock wavLock;
        juce::TimeSliceThread wavThread { "XS10 WAV" };
        std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> wavWriter;
        juce::File wavFile;
        std::atomic<double> lastHostRate { 0.0 };
        // MIDI
        juce::CriticalSection midiRecLock;
        std::vector<std::pair<uint8_t, uint64_t>> midiRec;
        uint64_t midiRecStart = 0;
        std::atomic<bool> midiRecording { false };
        std::atomic<uint32_t> midiInCount { 0 }, lastMidiInMs { 0 };
        std::array<std::atomic<uint8_t>, 128> midiHeld {};
        std::atomic<uint32_t> midiKeysVer { 0 };
        std::array<std::atomic<int>, numKnobTargets> knobCcs { { 70, 71 } };
        std::array<std::atomic<float>, numKnobTargets> knobValue { { -1.0f, -1.0f } };
        std::atomic<int> knobLearn { -1 };
        struct RecentMidi { uint8_t b[3] {}; int len = 0, source = 0; uint32_t ms = 0; };
        std::array<RecentMidi, 32> recentMidi {};
        int recentPos = 0;
        juce::SpinLock recentLock;
        juce::String lastSourceName, lastMidiText;
        juce::StringArray midiLogLines;
        uint32_t midiLogLastWrite = 0;

        std::array<juce::File, 8> scsiFiles;
        std::array<bool, 8> scsiCd {};
        void saveScsiSettings();
        mutable juce::SpinLock infoLock;
        juce::String diskBuildText;
        std::unique_ptr<juce::Thread> diskBuildThread;
        juce::File diskBuildResult;
        juce::String midiDevices;
        juce::SpinLock midiOutLock;
        std::vector<uint8_t> midiOutPending;
        uint8_t outStatus = 0;
        std::vector<uint8_t> outData;
    };
}
