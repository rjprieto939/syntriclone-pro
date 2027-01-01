// KINGSTON 90s WORKSTATION: procesador (VST3 / Standalone / sala de XStudio)
#pragma once

#include <JuceHeader.h>
#include "../../../common/StudioBridge.h"
#include "core/AkaiDisk.h"
#include "core/Engine.h"
#include "core/Json.h"
#include "core/RomPresets.h"
#include "core/D50Patches.h"
#include "core/SoundPack.h"
#include "plugin/LiveRack.h"
#include "plugin/EmuSounds.h"
#include "plugin/Recreate.h"
#include <map>

class KingstonProcessor final : public juce::AudioProcessor, private juce::Timer
{
public:
    KingstonProcessor();
    ~KingstonProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Kingston 90s Workstation"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 6.0; }
    int getNumPrograms() override { return juce::jmax (1, (int) riddims.size()); }
    int getCurrentProgram() override { return currentRiddim; }
    void setCurrentProgram (int i) override { if (i != currentRiddim) loadRiddim (i); }
    const juce::String getProgramName (int i) override { return juce::isPositiveAndBelow (i, (int) riddims.size()) ? riddims[(size_t) i].name : juce::String(); }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //---------------------------------------------------------------- todo lo de abajo: hilo de mensajes
    // proyecto y edicion (con deshacer). id: los cambios seguidos con el mismo id son un solo paso
    const kingston::Project& project() const { return proj; }
    void edit (const std::function<void (kingston::Project&)>& change, const juce::String& id = {});
    void undo(); void redo();
    bool canUndo() const { return ! undoList.empty(); }
    bool canRedo() const { return ! redoList.empty(); }
    int revision() const { return rev; }                 // cambia con cada edicion
    // cada mando del instrumento por su nombre: "k0".."k23", "volume", "pan"... (canal elegido), "volume:5" (canal 5), "fx.master"
    static float* param (kingston::Project&, int selected, const juce::String& id);
    float get (const juce::String& id) const;
    void set (const juce::String& id, float value);

    int selected() const { return sel.load(); }
    void select (int channel);
    const kingston::Patch& patch() const { return proj.ch[(size_t) selected()]; }

    // riddims y sonidos
    struct Riddim { juce::String name, style; juce::String json; double bpm = 0; int machines = -1; };      // machines >= 0: version con los sonidos de las maquinas emuladas
    std::vector<Riddim> riddims;
    void loadRiddim (int index); void loadRiddimKit (int index, int kit); void loadKit (int kit);      // con los sonidos de un kit del usuario; el kit solo
    int riddimIndex() const { return currentRiddim; }
    struct Preset { juce::String category; kingston::Patch patch; };
    std::vector<Preset> presets;
    std::vector<kingston::RomPreset> romPresets;                 // los originales, leidos de tus ROM
    void loadPreset (const kingston::Patch&, int channel);     // conserva la mezcla del canal
    void newProject();
    bool readJson (const juce::String& text, juce::String& error);
    juce::String writeJson() const;

    // secuenciador
    void play(); void stop(); void toggleRecord();
    void record (bool replace);                                  // la pista (canal) elegida de la secuencia elegida: replace = desde cero, como REC en la MPC; si no, encima
    bool replacing = false; std::atomic<bool> onlyTrack { false };      // onlyTrack: solo se graba la pista elegida, aunque se toquen otras
    bool playing() const { return uiPlaying.load(); }
    bool recording() const { return recOn.load(); }
    bool counting() const { return uiCount.load(); }
    double tick() const { return uiTick.load(); }
    int pattern() const { return uiPattern.load(); }            // la que suena
    int queued() const { return uiQueued.load(); }
    int songStep() const { return uiSongStep.load(); }
    int editPattern() const { return juce::jlimit (0, (int) proj.pats.size() - 1, uiPattern.load()); }
    void choosePattern (int index);                             // sonando: entra al acabar la actual
    bool songMode() const { return songOn; }
    void setSongMode (bool);
    int timingStep() const { return stepIndex; }                // indice en kTimingSteps
    void setTimingStep (int index);                       // valor con el que se graba y se repite
    void correctRiddim (int index);                       // lo mismo desde la pantalla: ademas ajusta lo que ya suena (OFF lo devuelve a su sitio)
    void setSwing (int steps);                            // sube o baja al siguiente valor que tiene ese secuenciador
    void setPadNote (int channel, int note);              // la nota del pad y las del riddim en ese canal
    bool hostDriven() const { return hostDrives.load(); } std::atomic<bool> hostDrives { false };
    bool noteRepeat() const { return repeatOn; }
    void setNoteRepeat (bool);
    bool erasing() const { return eraseOn; }
    void setErase (bool);
    bool metronome() const { return metroOn; }
    void setMetronome (bool on) { metroOn = on; ++rev; }         // grabando suena siempre
    bool countInEnabled = true;
    void tapTempo();
    enum class Levels { Off, Velocity, Pitch };
    Levels levels = Levels::Off;
    bool fullLevel = false;
    void quantiseChannel(); void clearChannel(); void clearPattern();
    int insertNote (int channel, kingston::Note n);              // desde la rejilla

    // tocar
    void padDown (int pad, float velocity);
    void padUp (int pad);
    void keyDown (int note, float velocity);
    void keyUp (int note);
    std::array<std::atomic<int>, kingston::kChannels> hits {};   // cuenta de golpes por canal
    float meter (int channel) const { return meters[(size_t) channel].load(); }
    std::atomic<float> bend { 0 }, mod { 0 }, peakL { 0 }, peakR { 0 }, gainReduction { 1 };
    std::atomic<bool> siren { false }, delayThrow { false };
    std::array<std::atomic<float>, 128> scope {}; std::atomic<int> scopeAt { 0 };   // onda de salida para la pantalla
    juce::MidiKeyboardState keyboard;

    // sonidos: modelados, ROM y muestras del usuario
    std::vector<std::string> soundNames() const;
    std::vector<std::pair<juce::String, std::vector<kingston::FmVoice>>> fmBanks;
    juce::File romFolder() const;
    void setRomFolder (const juce::File&);
    void rescan();                                               // relee ROMs y .syx en segundo plano
    juce::String romStatus() const { return asrText.isEmpty() ? romText : romText + "  -  " + asrText; }
    juce::File libraryFolder() const;
    void setLibraryFolder (const juce::File&);
    std::vector<float> channelSound (size_t channel, double rate);
    juce::File exportMachine (int machine, juce::String& message);           // los 16 sonidos para 0 ASR-10, 1 SP-12 / SP-1200, 2 MPC60 / MPC3000
    std::shared_ptr<const kingston::SampleBank> sounds() const { return bank; }
    bool loadRecord (const juce::File& folder, juce::String& message);      // de una grabacion separada en pistas: su patron de bateria con sus golpes, y su bajo y sus instrumentos en bucle
    // recrear una cancion (Recreate.h): un audio suelto o la carpeta con sus pistas. Trabaja aparte; al acabar monta el proyecto
    bool recreate (const juce::File& song, juce::String& msg); bool recreating() const { return maker != nullptr && ! maker->done; } void stopRecreating() { maker.reset(); asrText = {}; } juce::File recreatedFolder() const;
    static juce::Array<juce::File> recordFolders();                          // canciones ya separadas por Retracker
    bool loadSong (const juce::File& folder, bool audio, juce::String& message);      // la separacion de una cancion (Retracker u otra): sus .mid con los sonidos de la Kingston, o sus pistas WAV, una por canal
    bool loadFile (const juce::File&, int channel, juce::String& message);   // WAV, MP3, AIFF, FLAC, .SND, .syx, .mid, .json
    void preview (const juce::File&);
    static bool isAudio (const juce::File&);

    // sampler
    enum class SamplerState { Idle, Armed, Recording };
    SamplerState samplerState() const { return (SamplerState) sampState.load(); }
    bool sampleFromOutput = false;                               // false = entrada, true = la propia salida (resample)
    void samplerStart(); void samplerStop();
    struct Take { std::vector<float> data; double rate = 44100; float start = 0, end = 1; juce::String name; } take;
    float samplerLevel() const { return sampLevel.load(); }
    float samplerSeconds() const;
    enum class TakeEdit { Trim, Normalise, Reverse, FadeOut, Louder };
    void editTake (TakeEdit);
    void takeToChannel (int channel, juce::String& message);
    void chopTake (int slices, juce::String& message);           // cada tecla / pad toca un trozo
    void takeFromChannel (juce::String& message);
    bool saveTake (const juce::File&) const;

    // archivos
    bool importMidi (const juce::File&, juce::String& message);
    bool exportMidi (const juce::File&, juce::String& message) const;
    struct StemJob { juce::File folder; int bits = 24; double rate = 44100; bool song = false; };
    bool exportStems (const StemJob&);
    float exportProgress() const;                                // <0 = nada en marcha
    std::function<void (juce::String)> onMessage;                // avisos para la barra
    void say (const juce::String& s) { if (onMessage) onMessage (s); }

    // controlador MIDI
    void learn (const juce::String& id) { learnId = id; lastCc = -1; }
    juce::String learning() const { return learnId; }
    std::map<int, juce::String> ccMap;
    bool multiChannelMidi = false;                               // canal MIDI n = pista n
    void resetCcMap();

    LiveRack rack;                                               // ASR-10, SP-12 y DMX con su sistema
    int midiTrack (int midiChannel, const juce::String& name);   // el canal que manda a ese canal MIDI: el que ya lo hace o uno sin notas; queda elegido. -1 si no hay sitio
    std::atomic<int> machineShown { -1 };                        // con el panel de una maquina abierto, los pads del controlador la tocan a ella (y se graban en su canal)
    void useMachine (int machine, int channel);                  // la enciende y la pone en un canal

    xstudio::BridgeRecorder recorder;
    bool powered() const noexcept { return poweredOn.load(); }
    void setPowered (bool on);
    juce::AudioFormatManager formats;
    void tick60() { timerCallback(); }                           // las pruebas lo llaman a mano

private:
    static BusesProperties makeBuses();
    void timerCallback() override;
    void publish();
    void machineSounds(); void matchVolumes (const kingston::Project& was); bool pristine = false, asrReady = false;
    std::shared_ptr<kingston::AkaiLibrary> akai; std::shared_ptr<kingston::SoundPack> pack; void openPack(); void addPack(); void addKits(); void addCs01(); void addD50Patches(); void addLive(); void addAsr();
    static juce::File asrFolder(); bool loadAsr (const std::string& source, kingston::Sample&) const;
    std::array<std::atomic<int>, kingston::kChannels> liveRoute;
    bool resolveD50 (kingston::Project&);                        // calcula las muestras de los patches de D-50 que use el proyecto
    kingston::D50Patches d50;
    void pushUndo (const juce::String& id);
    void setBank (std::shared_ptr<kingston::SampleBank>);
    juce::String addUserSample (const juce::String& name, kingston::Sample);
    bool readAudio (const juce::File&, std::vector<float>& mono, double& rate, double maxSeconds) const;
    void saveSettings(); void loadSettings();
    void handleMidi (const juce::MidiMessage&, int offset);
    void drainRecording(); void drainErase();
    int straightTick (double played, int step, int length) const;
    void liveNote (int channel, int note, int vel);
    void liveOff (int channel, int note);

    struct Cmd { enum Type { NoteOn, NoteOff, Play, Stop, Pattern, Queue, Song, AllOff, Repeat, PadOn, PadOff, KeyOn, KeyOff } t; int a = 0, b = 0, c = 0; };
    void send (Cmd);
    void run (const Cmd&);
    void padEvent (int pad, int vel);                            // audio: vel 0 = soltar
    static void heard (void*, int, int, int, double, int, kingston::Workstation::Source);

    kingston::Workstation engine;
    kingston::Project proj;
    std::vector<std::shared_ptr<const kingston::Compiled>> alive;
    std::atomic<const kingston::Compiled*> live { nullptr }, taking { nullptr }, using_ { nullptr };
    std::shared_ptr<kingston::SampleBank> bank;
    std::map<std::string, kingston::Sample> userSamples;         // "USER/Nombre"
    struct Undo { kingston::Project p; juce::String id; };
    std::vector<Undo> undoList, redoList;
    juce::String lastEditId; juce::uint32 lastEditTime = 0;
    int rev = 0, currentRiddim = 0, stepIndex = 3;
    std::atomic<int> sel { 0 };
    bool songOn = false, metroOn = false, repeatOn = false, eraseOn = false;
    std::atomic<int> aLevels { 0 }, aRepeat { 0 }; std::atomic<bool> aFull { false }, aMulti { false }, aErase { false };
    std::array<std::atomic<bool>, kingston::kChannels> eraseHeld {}; std::atomic<uint32_t> eraseTap { 0 };
    std::vector<double> taps;

    juce::AbstractFifo cmdFifo { 512 }; std::array<Cmd, 512> cmds {};
    struct Rec { int channel, note, vel, length; double tick; };  // vel 0 = se solto; length > 0 = ya cerrada
    juce::AbstractFifo recFifo { 2048 }; std::array<Rec, 2048> recs {};
    std::vector<Rec> openNotes;
    struct Pending { int channel; kingston::Note n; int pattern; double after; int laps; };
    std::vector<Pending> pending;
    double lastTick = 0; int laps = 0;

    std::atomic<bool> uiPlaying { false }, recOn { false }, uiCount { false }, poweredOn { true };
    std::atomic<double> uiTick { 0 };
    std::atomic<int> uiPattern { 0 }, uiQueued { -1 }, uiSongStep { -1 };
    std::array<std::atomic<float>, kingston::kChannels> meters {};
    bool wasOn = true, hostWasPlaying = false, sustain = false; double hostNext = 0;
    std::vector<std::pair<int, int>> sustained;
    std::array<uint8_t, 128> padNoteAs {};
    std::array<int, 128> keyChannel {};                           // audio: a que canal fue cada tecla
    std::array<std::array<int, 2>, 16> padPlayed {};              // audio: canal y nota de cada pad
    std::array<std::atomic<int>, 128> ccIn;
    juce::String learnId; std::atomic<int> lastCc { -1 };

    double rate = 44100;
    std::vector<float> sampBuf; std::atomic<int> sampPos { 0 }, sampState { 0 }; std::atomic<bool> sampOut { false }, sampDone { false }; std::atomic<float> sampLevel { 0 };
    std::vector<float> pvData; double pvRate = 44100, pvPos = 0; juce::SpinLock pvLock;

    juce::String romText = "Sonidos propios", asrText;
    struct Scanner; std::unique_ptr<Scanner> scanner;
    struct AsrBaker; std::unique_ptr<AsrBaker> asrBaker; std::unique_ptr<emu::Baker> emuBaker; void addEmu(); std::unique_ptr<Recreator> maker; void applyRecreated(); bool emuAdded = false;
    struct Exporter; std::unique_ptr<Exporter> exporter;
    std::unique_ptr<juce::PropertiesFile> settings;
    juce::AudioParameterBool *pSiren = nullptr, *pThrow = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KingstonProcessor)
};
