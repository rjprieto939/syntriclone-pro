// MPC HYBRID: el nucleo (HybridMachine) como maquina del estudio, con sus librerias, sampleo, plugins VST3 en las pistas y los efectos, y la MPC60 original dentro (CLASICA)
#pragma once
#include "Emulators.h"
#include "../core/HybridMachine.h"
#if JUCE_PLUGINHOST_VST3
 #include <juce_audio_processors/juce_audio_processors.h>
#endif

namespace kits { struct Kit; }
// las librerias del usuario, leidas donde estan: sus kits, las expansiones de Akai (.xpm), Maschine (.mxgrp) y las carpetas de Native Instruments, archivos de MPC y cualquier carpeta
struct HybridLibrary
{
    enum Kind { Folder = 0, Group, KitOf, RiddimOf, RiddimHere, Xpm, Mxgrp, Akai, Wave, FolderKit, Project, Factory, Expansion };
    struct Node { juce::String name; Kind kind = Folder; juce::File file; int n = 0; bool open() const { return kind == Folder || kind == Group || kind == Expansion; } };
    static std::vector<Node> roots (const juce::File& extra = {}); static std::vector<Node> children (const Node&);
    static juce::Array<juce::File> expansions(), instruments();      // las carpetas encontradas en sus discos
    static std::shared_ptr<hybrid::Sound> wave (const juce::File&, double most = 120); static juce::File own();      // Documentos\XStudio\MPC Hybrid
};
struct HybridLoad { std::shared_ptr<hybrid::Program> program; std::vector<hybrid::Sequence> seqs; std::vector<std::pair<int, int>> song; juce::String title, error; float swing = 0; bool keys = false; int riddim = -1; };

class HybridProcessor final : public RomProcessor, private juce::Timer
{
public:
    HybridProcessor(); ~HybridProcessor() override; hybrid::Machine m; using Gate = std::lock_guard<std::mutex>;
    void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; bool isBusesLayoutSupported (const BusesLayout&) const override; void prepareToPlay (double, int) override; using RomProcessor::processBlock; void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override; double getTailLengthSeconds() const override { return 6; }
    bool knob (int, float) override; bool button (int) override; bool programChange (int) override; int programs() const override { return hybrid::kSequences; } void choose (int n) override; void bankStep (int by) override; void setBank (int); void goTo (int sequence); bool ownPrograms() const override { return true; } bool synth() const override { return false; } juce::String soundOf (int note) const override;
    bool hasRiddims() const override { return true; } bool kitRiddims() const override { return true; } bool hasKits() const override { return true; } void playRiddim (int) override; void playKit (int) override; bool idle() const override { return worker.left.load() == 0; }
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override; int getNumPrograms() override { return 1; }
    //--- lo que pide el panel (hilo de mensajes)
    void open (const HybridLibrary::Node&, int pad = -1, std::function<void (juce::String)> done = {});      // un programa entero o, si es un sonido, a ese pad
    void audition (const juce::File&); int engineWanted = 0, lastMpc = 1; void pickSequencer (int s);      // el secuenciador trae su motor: la ASR-10 suena como la ASR-10 (Motor se puede cambiar aparte)
    void setEngine (int); void setSound (int pad, std::shared_ptr<hybrid::Sound>, bool keepSettings = false); hybrid::SoundPtr soundAt (int pad); void edit (const juce::String& what, float amount = 0); void changeSound (const std::function<void (hybrid::Sound&)>&); void chop (const std::vector<int>&, int firstPad); bool undoSound();
    void hit (int pad, float v), lift (int pad), keyDown (int key, float v), keyUp (int key); void transport (int what); enum { TStop, TPlay, TStart, TRec, TOver };
    void arm(), stopSampling(); juce::String sampleText(); int inputPair = 0; void clearAll(); void newKit(); void asrEffects(); bool asrWait (double seconds); std::atomic<bool> asrLooked { false }; void separate (const juce::File& song, std::function<void (juce::String, juce::File)> done); std::atomic<bool> separating { false };      // stems (voz, bateria, bajo...) con el motor de Xtraker; sin archivo, el sonido del pad elegido
   
    //--- plugins
    struct Plug { juce::String id, name; juce::File file; bool instrument = false; }; static juce::Array<juce::File> pluginFiles(); bool pluginList (juce::Array<juce::File>& out);      // la ultima lista, sin esperar al disco; false si aun la esta buscando
    void captureNote (int slot, int note, std::function<void (juce::String)> done);      // suena esa nota en el VST y la guarda en un pad, para tocarla afinada
    juce::String pluginName (int slot) const; void openPlugin (int slot, const juce::File&, std::function<void (juce::String)> done = {}); void closePlugin (int slot); void showPlugin (int slot); bool hasPlugin (int slot) const; enum { FxSlot1 = hybrid::kSlots, FxSlot2, MasterSlot, kAllSlots };
    //--- la MPC60 original
    std::unique_ptr<Mpc60Processor> classic; std::atomic<bool> classicOn { false }; void setClassic (bool); juce::String projectName = "Programa"; bool named = false; int lastKit = -1; std::atomic<bool> engineBusy { false };
    //--- perillas Q-Link: cuatro por pagina
    struct Link { juce::String name, value; float at = 0; }; Link link (int i); void turn (int i, float v); int linkPage = 0; static constexpr int kLinkPages = 7; void nextLinks (int by = 1) { linkPage = (linkPage + by + kLinkPages) % kLinkPages; } int fxShown = 0, fxFirst = 0;
    std::function<void()> changed;      // avisa al panel
private:
    double machineRate() const override { return hybrid::kRate; } void tick (float*) override; void key (const Ev&) override {} void midiIn (const juce::MidiMessage&, int) override; void after (int i) override { at = i + 1; } void finished (juce::AudioBuffer<float>&) override; void reset() override; void saveMemory() override; void timerCallback() override; void takeSample();
    void midiToSlot (int slot, int note, int vel, bool on); void install (HybridLoad&&); static HybridLoad build (const HybridLibrary::Node&, const hybrid::Program& open); static HybridLoad kit (int), riddim (int), riddimHere (int, const hybrid::Program&), xpm (const juce::File&), mxgrp (const juce::File&), akai (const juce::File&), folder (const juce::File&), factory(); void prepareProgram (hybrid::Program&); juce::MemoryBlock machineState(); juce::AudioBuffer<float> extra; void prepareMissing(); void equal (int i, float* l, float* r, int n); bool sustain = false; std::array<bool, 128> sustained {}; std::array<int, 128> padOfNote {}; public: std::array<bool, 128> keyOn {}; bool tape = false; std::atomic<int> keysMode { 0 };      // 0: el sonido elegido, afinado por todo el teclado; 1: cada tecla, un pad (Do2 = A01)
    std::atomic<int> padsAre { 0 }, padsFrom { 0 }, padPressed { -1 };      // 0 sonidos, 1 mutes de pista, 2 secuencias, 3 los modos de la pantalla
    bool padMute = false, padSolo = false; void keyPlay (int note, int vel, bool on); void padHit (int pad, int vel); private:
    struct Capture { std::vector<float> l, r; int slot = -1, n = 0, quiet = 0, off = 0, note = 60; std::atomic<int> state { 0 }; std::function<void (juce::String)> done; } cap; void finishCapture(); struct Scan { std::mutex lock; juce::Array<juce::File> files; bool ready = false, busy = false; }; std::shared_ptr<Scan> scan = std::make_shared<Scan>();
    struct Slot { std::unique_ptr<juce::AudioPluginInstance> p; juce::AudioBuffer<float> work, last; juce::MidiBuffer midi, now; std::unique_ptr<juce::DocumentWindow> window; juce::String name, file; }; std::array<Slot, kAllSlots> slots; juce::CriticalSection plugLock; juce::AudioBuffer<float> ext; rom90::Resample<12> out12; xstudio::SampleInput inL, inR; int at = 0, block = 512; std::vector<std::pair<int, hybrid::Pad>> soundPast; EmulatorWorker worker;
   #if JUCE_PLUGINHOST_VST3
    juce::AudioPluginFormatManager formats;
   #endif
};
xstudio::PhotoPanel* makeHybridPanel (HybridProcessor&);
