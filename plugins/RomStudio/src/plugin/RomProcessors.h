// DX100 y TR-707: procesadores (dentro de la Kingston). Corren el sistema original de cada maquina con las ROM del usuario.
#pragma once
#include "../../../common/PadMarks.h"
#include "../../../common/MidiBytes.h"
#include "../../../common/TrackSetter.h"
#include "M1Sequencer.h"
#include "../../../common/MpkMini.h"
#include <JuceHeader.h>
#include "../../../common/MachineFiles.h"
#include "../../../common/PhotoPanel.h"
#include "../../../common/StudioBridge.h"
#include "../core/Dx100Machine.h"
#include "../core/Hr16Machine.h"
#include "../core/M1Machine.h"
#include "../core/M1Waves.h"
#include "../core/Mpc60Disk.h"
#include "../core/Mpc60Machine.h"
#include "../core/PhattMachine.h"
#include "../core/TritonMachine.h"
#include "../core/TritonWaves.h"
#include "../core/ProteusMachine.h"
#include "../core/ProteusWaves.h"
#include "../core/U110Machine.h"
#include "../core/U110Waves.h"
#include "../core/Resample.h"
#include "../core/Tr707Machine.h"

// lo comun: teclas y mandos sin bloquear el audio, MIDI en su muestra, memoria con pila, encendido y grabadora
namespace emu { struct Bank; } namespace xstudio { bool userBank (const juce::String& name, emu::Bank&); }
class RomProcessor : public juce::AudioProcessor
{
public:
    RomProcessor (const juce::String& n, const BusesProperties& outs = BusesProperties().withOutput ("Salida", juce::AudioChannelSet::stereo(), true)) : AudioProcessor (outs), name (n), tag (memoryTag()) { mpk.onKnob = [this] (int k, float v) { if (running()) knob (k, v); }; mpk.onTransport = [this] (int b) { if (running()) button (b); }; mpk.onProgram = [this] (int p) { if (running()) padProgram (p); }; mpk.onBank = [this] (int b) { if (running()) bankStep (b); }; }
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void prepareToPlay (double sr, int) override { rate = sr > 0 ? sr : 44100; recorder.prepare (rate); const juce::ScopedLock l (lock); resample.prepare (machineRate(), rate); }
    void releaseResources() override {} bool hasEditor() const override { return true; } const juce::String getName() const override { return name; } bool acceptsMidi() const override { return true; } bool producesMidi() const override { return name == "MPC60" || name == "M1" || name == "PLANET PHATT" || name == "TRITON" || name.startsWith ("EMULATOR"); } double getTailLengthSeconds() const override { return 2; }
    int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram (int) override {} const juce::String getProgramName (int) override { return {}; } void changeProgramName (int, const juce::String&) override {}
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi) override { render (b, midi, resample, [this] (float* o, int i, juce::AudioBuffer<float>& x) { x.getWritePointer (0)[i] = o[0]; x.getWritePointer (x.getNumChannels() > 1 ? 1 : 0)[i] = o[1]; }); }
protected:
    template <int N, typename Put> void render (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi, rom90::Resample<N>& conv, Put&& put)
    {
        juce::ScopedNoDenormals nd; b.clear(); b.setNotClear(); const juce::ScopedTryLock l (lock); if (! l.isLocked() || ! ok.load() || ! power.load()) { ++missed; midi.clear(); return; }
        { const auto s = fifo.read (fifo.getNumReady()); for (int i = 0; i < s.blockSize1; ++i) key (events[(size_t) (s.startIndex1 + i)]); for (int i = 0; i < s.blockSize2; ++i) key (events[(size_t) (s.startIndex2 + i)]); }
        keyboard.processNextMidiBuffer (midi, 0, b.getNumSamples(), true); auto it = midi.begin(); float o[N];
        for (int i = 0; i < b.getNumSamples(); ++i) { for (; it != midi.end() && (*it).samplePosition <= i; ++it) incoming ((*it).getMessage(), i); conv.next (o, [this] (float* c) { tick (c); }); after (i); put (o, i, b); }
        for (; it != midi.end(); ++it) incoming ((*it).getMessage(), b.getNumSamples() - 1); midi.clear(); midiOut (midi, b.getNumSamples()); finished (b);
    }
public:
    // los riddims, grabados en el secuenciador de la propia maquina
    virtual bool idle() const { return true; } virtual bool hasRiddims() const { return false; } virtual void playRiddim (int) {} virtual bool kitRiddims() const { return false; } virtual bool hasKits() const { return false; } virtual void playKit (int) {}      // kits del usuario: si sus riddims pueden llevar esos sonidos, y si carga un kit solo
    juce::PopupMenu riddimPopup(); int riddimNow = -1;      // el ultimo elegido (-1: ninguno)
    void press (int row, int bit, bool down) { const auto s = fifo.write (1); if (s.blockSize1 > 0) events[(size_t) s.startIndex1] = { (int16_t) row, (int16_t) bit, down }; else if (s.blockSize2 > 0) events[(size_t) s.startIndex2] = { (int16_t) row, (int16_t) bit, down }; }
    // pulsa y suelta sola (para menus y para seguir a la Kingston)
    void tap (int row, int bit, int after = 0) { juce::Timer::callAfterDelay (juce::jmax (1, after), [w = std::weak_ptr<bool> (alive), this, row, bit] { if (w.expired()) return; press (row, bit, true); juce::Timer::callAfterDelay (90, [w, this, row, bit] { if (! w.expired()) press (row, bit, false); }); }); }
    std::atomic<int> missed { 0 };                               // bloques en silencio porque la maquina estaba ocupada
    bool powered() const { return power.load(); } bool running() const { return ok.load() && power.load(); } juce::String status() const { return power.load() ? text : juce::String ("Apagada: pulsa el boton de encendido"); }
    void setPowered (bool on) { if (on == power.load()) return; if (! on) { saveMemory(); recorder.stopWav(); keyboard.allNotesOff (0); } else { const juce::ScopedLock l (lock); if (ok.load()) reset(); } power = on; }
    // MPK mini y parecidos: perillas, transporte y PROG CHANGE con su funcion en cada maquina. Devuelven falso si la maquina no usa ese mando (hilo de mensajes)
    /** Nombre del sonido que toca una nota (cajas de ritmos); vacio en las demas. */
    virtual juce::String soundOf (int) const { return {}; }
    virtual bool knob (int, float) { return false; } virtual bool button (int) { return false; } virtual bool programChange (int) { return false; } virtual bool ownKnobs() const { return true; } virtual bool ownPrograms() const { return false; } virtual bool synth() const { return true; } xstudio::MpkInbox mpk; xstudio::PadMarks marks;
    // PROG CHANGE en los pads elige dentro de un banco de 16; los bancos se pasan con bankStep
    virtual int programs() const { return 128; } virtual void choose (int n) { programChange (n); } int mpkBank = 0, mpkPad = 0; int banks() const { return juce::jmax (1, (programs() + 15) / 16); }
    virtual void bankStep (int by) { mpkBank = (mpkBank + by + banks()) % banks(); choose (juce::jmin (programs() - 1, mpkBank * 16 + mpkPad)); } void padProgram (int n) { if (n > 15) { mpkBank = 0; programChange (n); return; } mpkPad = n; choose (juce::jmin (programs() - 1, mpkBank * 16 + n)); }
    static juce::String& memoryTag() { static thread_local juce::String t; return t; }      // se lee al crear cada maquina
    static std::function<juce::AudioDeviceManager*()>& devices() { static std::function<juce::AudioDeviceManager*()> f; return f; }      // en los programas sueltos, sus entradas MIDI
    bool alone() const { return tag.isNotEmpty(); }                // fuera de la Kingston
    void chooseFolder (const juce::File& f) { load (f); }
    virtual void load (const juce::File& chosen = {}) = 0;
    xstudio::BridgeRecorder recorder; juce::MidiKeyboardState keyboard; juce::CriticalSection lock;
protected:
    void incoming (const juce::MidiMessage& e, int at)
    {
        if (mpk.take (e, ownKnobs(), ownPrograms())) return; juce::MidiMessage n; const bool cc = xstudio::MpkMini::padAsCc (e, n); if (! cc && ! (synth() && e.isNoteOnOrOff() && e.getChannel() == 10)) { midiIn (e, at); return; }
        if (! cc) n = e; if (synth()) n.setChannel (1); midiIn (n, at);      // los pads tocan el mismo sonido que las teclas
    }
    void nudge (int row, int bitDown, int bitUp, int steps, int rowUp = -1) { for (int i = juce::jmin (4, std::abs (steps)); i > 0; --i) tap (steps < 0 ? row : rowUp >= 0 ? rowUp : row, steps < 0 ? bitDown : bitUp, 1 + (i - 1) * 180); }
    void cc (int number, float v) { const juce::ScopedLock l (lock); if (ok.load()) midiIn (juce::MidiMessage::controllerEvent (1, number, juce::roundToInt (v * 127)), 0); }
    struct Ev { int16_t row = 0, bit = 0; bool down = false; };
    virtual double machineRate() const = 0; virtual void tick (float*) = 0; virtual void key (const Ev&) = 0; virtual void midiIn (const juce::MidiMessage&, int) = 0; virtual void after (int) {} virtual void finished (juce::AudioBuffer<float>& b) { recorder.process (b); } virtual void midiOut (juce::MidiBuffer&, int) {} virtual void reset() = 0; virtual void saveMemory() = 0;
    juce::File memoryFile() const { return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XStudio").getChildFile ("maquinas").getChildFile ("memoria-" + name + tag + ".bin"); }
    const juce::String name, tag; juce::String text; double rate = 44100; std::atomic<bool> ok { false }, power { true }; rom90::Resample<2> resample; juce::AbstractFifo fifo { 512 }; std::array<Ev, 512> events; std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
class Dx100Processor final : public RomProcessor
{
public:
    bool knob (int, float) override; bool programChange (int n) override { preset (n); return true; } int programs() const override { return 192; } bool ownPrograms() const override { return true; }
    Dx100Processor(); ~Dx100Processor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; rom90::Dx100Machine m; std::atomic<float> volume { 0.8f };
    void voiceNow (int v) { const juce::ScopedLock l (lock); m.giveBack(); current = v; slot = v; slotAt = 3000; }      // sin esperar al hilo de mensajes
    void preset (int voice);                                     // cualquiera de las 192 voces de fabrica, a la memoria de trabajo
    int getNumPrograms() override { return 192; } int getCurrentProgram() override { return current; } void setCurrentProgram (int i) override { preset (i); } const juce::String getProgramName (int i) override { return m.voiceName (i); }
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override; int current = 0;
private:
    double machineRate() const override { return rom90::Dx100Machine::kRate; } void tick (float* c) override; void key (const Ev& e) override { m.key (e.row, e.bit, e.down); } void midiIn (const juce::MidiMessage&, int) override; void reset() override { m.reset(); ready = 0; } void saveMemory() override; double ready = 0; std::vector<uint8_t> waiting; int slot = -1, slotAt = 0;
};
class Tr707Processor final : public RomProcessor
{
public:
    std::atomic<uint32_t> heard { 0 };      // voces que han sonado (para las pruebas)
    juce::String soundOf (int note) const override; bool knob (int, float) override { return false; } bool ownKnobs() const override { return false; } bool button (int) override; bool programChange (int) override; int programs() const override { return 64; } void choose (int n) override { pattern (n); } bool ownPrograms() const override { return true; } bool synth() const override { return false; }
    Tr707Processor(); ~Tr707Processor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; rom90::Tr707Machine m; void press (int k, bool d) { RomProcessor::press (k, 0, d); } void tap (int k, int after = 0) { RomProcessor::tap (k, 0, after); }
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;
    void transport (bool play); void setTempo (double bpm) { m.setBpm (bpm); }
    // la maquina solo cambia de modo, de escala o de patron a escribir estando parada, y solo acepta pasos en marcha: esto lo hace por el usuario
    enum { Playing = 4, StepWrite = 5, TapWrite = 6 }; void mode (int want, bool runAfter, std::function<void()> then = {}); void scale(); void step (int i, bool down); void demoPatterns (bool all);
    //--- lo que anade XStudio: patrones por nombre, secuenciador con todos los sonidos a la vista, cartucho M-64C y juegos de mandos
    int patternNow() const { return (m.cpu.ram[0x60 - 0x40] & 3) * 16 + (m.cpu.ram[0x61 - 0x40] & 15); } int bankNow() const { return m.cpu.ram[0xa9 - 0x40] >> 2 & 3; }      // banco 0: memoria interna; 1 y 2: el cartucho
    uint8_t* bankMemory (int b) { return b == 0 ? m.nvram.data() : m.cartridge.data() + (b == 1 ? 0x1000 : 0); } bool writing() const { return m.legend (StepWrite) || m.legend (TapWrite); }
    void pattern (int n); void bank (int b, std::function<void()> then = {}); void pick (int key); void rhythm (int which, int pattern, int bank); void factory (int bank, int group, bool force); juce::String copyBank (int from, int to); juce::String openCartridge (const juce::File&); bool saveCartridge (const juce::File&);
    static juce::StringArray kits(); void kit (int i); int kitNow = 0, panel = 1; void setPanel (int p); std::atomic<int> shownNote { -1 };
private:
    void advance (int want, int tries, std::function<void()> then); std::shared_ptr<bool> here = std::make_shared<bool> (true);
    double machineRate() const override { return rom90::Tr707Machine::kRate; } std::atomic<int> picking { -1 }; int pickAt = 0; std::array<float, 34> kept {}; void tick (float* c) override { m.tick (c); if (pickAt > 0) { --pickAt; const int k = picking.load(); if (pickAt == 21000) m.key (k, true); else if (pickAt == 12000) m.key (k, false); else if (pickAt == 6000) m.key (rom90::Tr707Machine::InstSelect, false); else if (pickAt == 0) picking = -1; } c[0] *= 0.85f; c[1] *= 0.85f; if (ready < 200000) { ++ready; if (ready == 180000 && m.legend (2)) m.key (rom90::Tr707Machine::Pattern, true); if (ready == 190000) m.key (rom90::Tr707Machine::Pattern, false); } }   // arranca en modo cancion, que vacia no toca nada: enseguida pasa sola a PATTERN
    int ready = 0; void key (const Ev& e) override { m.key (e.row, e.down); } void midiIn (const juce::MidiMessage&, int) override; void after (int) override; void reset() override { m.reset(); ready = 0; } void saveMemory() override;
};
class Hr16Processor final : public RomProcessor
{
public:
    bool knob (int, float) override; bool button (int) override; bool programChange (int) override; int programs() const override { return 100; } juce::String soundOf (int note) const override { static const char* const n[16] = { "TOM 1", "TOM 2", "TOM 3", "TOM 4", "RIDE", "CRASH", "PERC 1", "PERC 2", "KICK", "SNARE", "CLOSED HAT", "MID HAT", "OPEN HAT", "CLAPS", "PERC 3", "PERC 4" }; return n[padOf (note)]; } static int padOf (int note);      // nota -> pad del panel (0-15)
    bool ownPrograms() const override { return true; } bool synth() const override { return false; }
    Hr16Processor(); ~Hr16Processor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; rom90::Hr16Machine m; std::atomic<float> volume { 0.8f }; int lastPage = -1;
    void press (int column, int bit, bool d) { RomProcessor::press (column, bit, d); } void pad (int i, bool down, float strength) { RomProcessor::press (100 + i, juce::roundToInt (strength * 100), down); }
    bool isB() const { return modelB; } void setModel (bool b) { if (b == modelB) return; saveMemory(); modelB = b; load ({}); }      // HR-16 o HR-16B: cada una con su sistema, sus sonidos y su memoria
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;
private:
    double machineRate() const override { return rom90::Hr16Machine::kRate; } void tick (float* c) override { float o[4]; m.tick (o); const float v = volume.load() * volume.load() * 1.3f; c[0] = (o[0] + o[2]) * v; c[1] = (o[1] + o[3]) * v; } void key (const Ev& e) override; void midiIn (const juce::MidiMessage&, int) override; void after (int) override; void reset() override { m.reset(); } void saveMemory() override; juce::File memory() const { return memoryFile().getSiblingFile (juce::String (modelB ? "memoria-HR-16B" : "memoria-HR-16") + tag + ".bin"); } bool modelB = false;
};
// E-mu Proteus/1. Sin sus 8 ROM de sonido corre igual: las ondas las pone la Kingston con sus grabaciones (sounds())
class ProteusProcessor final : public RomProcessor
{
public:
    bool knob (int, float) override; bool programChange (int n) override { preset (n); return true; } int programs() const override { return 192; } bool ownPrograms() const override { return true; }
    ProteusProcessor(); ~ProteusProcessor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; rom90::ProteusMachine m;
    static rom90::ProteusSource& sounds() { static rom90::ProteusSource s; return s; }
    void press (int k, bool d) { RomProcessor::press (k, 0, d); } void turn (int steps) { RomProcessor::press (100, steps, true); } void preset (int n); int preset() const { const int n = m.preset(); return n >= 0 ? n : shown; } juce::String presetName (int n) const; bool original() const { return m.originalWaves; }
    int getNumPrograms() override { return 192; } int getCurrentProgram() override { return preset(); } void setCurrentProgram (int i) override { preset (i); } const juce::String getProgramName (int i) override { return presetName (i); }
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override; void factory();
private:
    struct Maker; std::unique_ptr<Maker> maker; int shown = 0;
    double machineRate() const override { return rom90::ProteusMachine::kRate; } void tick (float* c) override { m.tick (c); c[0] *= 2.4f; c[1] *= 2.4f; } void key (const Ev& e) override { if (e.row == 100) m.turn (e.bit); else if (e.row == 101) m.goTo (e.bit); else m.key (e.row, e.down); } void midiIn (const juce::MidiMessage&, int) override; void reset() override { m.reset(); } void saveMemory() override;
};
//============================================================================== PLANET PHATT
// E-mu Planet Phatt: su sistema 1.01 y sus ondas. Seis salidas: MAIN, SUB 1 y SUB 2 (sin pistas para las SUB salen por MAIN, como sin cable en la original)
class PhattProcessor final : public RomProcessor, private juce::AsyncUpdater
{
public:
    bool knob (int, float) override; bool button (int) override; bool programChange (int n) override { preset ((preset() & ~127) + n); return true; } int programs() const override { return 640; } void choose (int n) override { preset (n); } bool ownPrograms() const override { return true; }
    PhattProcessor(); ~PhattProcessor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; rom90::PhattMachine m;
    bool isBusesLayoutSupported (const BusesLayout& l) const override { if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false; for (int i = 1; i < l.outputBuses.size(); ++i) if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::stereo()) return false; return true; }
    void prepareToPlay (double sr, int n) override { RomProcessor::prepareToPlay (sr, n); const juce::ScopedLock l (lock); six.prepare (machineRate(), rate); } using AudioProcessor::processBlock; void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void press (int k, bool d) { RomProcessor::press (k, 0, d); } void turn (int steps) { RomProcessor::press (100, steps, true); } void preset (int n); int preset() const { const int n = m.preset(); return n >= 0 ? n : shown; } juce::String presetName (int n) const { return juce::String (m.presetName (n)); } void beats(); void send (const std::vector<uint8_t>&);
    int getNumPrograms() override { return rom90::PhattMachine::kPresets; } int getCurrentProgram() override { return preset(); } void setCurrentProgram (int i) override { preset (i); } const juce::String getProgramName (int i) override { return presetName (i); }
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override; void factory(); std::function<void (const juce::MemoryBlock&)> onDump;      // SysEx que manda la maquina
private:
    double machineRate() const override { return rom90::PhattMachine::kRate; } void tick (float* c) override { m.tick (c); } void key (const Ev& e) override { if (e.row == 100) m.turn (e.bit); else if (e.row == 101) m.goTo (e.bit); else m.key (e.row, e.down); } void midiIn (const juce::MidiMessage&, int) override; void midiOut (juce::MidiBuffer&, int) override; void reset() override { m.reset(); } void saveMemory() override; rom90::Resample<6> six; int shown = 0, dumpTurn = 0; xstudio::MidiBytes outBytes; juce::MemoryBlock dump, dumps; void handleAsyncUpdate() override;
};
xstudio::PhotoPanel* makePhattPanel (PhattProcessor&);
//============================================================================== TRITON
// Korg TRITON: su sistema 2.5.3 en un SH7043, con pantalla tactil, disquetera, los sonidos de fabrica y los 102 efectos. Seis salidas: L/R e individuales 1-4
class TritonProcessor final : public RomProcessor
{
public:
    using M = rom90::TritonMachine; TritonProcessor(); ~TritonProcessor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; M m;
    bool knob (int, float) override; bool button (int) override; bool programChange (int n) override { sound (shown / 128 % 5, n, shown >= 1000); return true; } bool ownPrograms() const override { return true; } bool synth() const override { return m.lamp (0x02); }
    bool isBusesLayoutSupported (const BusesLayout& l) const override { if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false; for (int i = 1; i < l.outputBuses.size(); ++i) if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::stereo()) return false; return true; }
    void prepareToPlay (double sr, int n) override { RomProcessor::prepareToPlay (sr, n); const juce::ScopedLock l (lock); six.prepare (48000, rate); } using AudioProcessor::processBlock; void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void press (int code, bool d) { RomProcessor::press (0, code, d); } void push (int code) { RomProcessor::tap (0, code); } void turn (int steps) { RomProcessor::press (100, steps, true); } void sound (int bank, int n, bool combi) { shown = (combi ? 1000 : 0) + bank * 128 + n; RomProcessor::press (combi ? 102 : 101, bank * 128 + n, true); }
    void touch (float x, float y, int phase) { RomProcessor::press (2000 + juce::jlimit (0, 2, phase) * 400 + juce::jlimit (0, 319, (int) (x * 320)), juce::jlimit (0, 239, (int) (y * 240)), true); } void pot (int n, float v) { pots[(size_t) (n & 15)] = v; RomProcessor::press (110 + (n & 15), juce::roundToInt (v * 255), true); } std::array<std::atomic<float>, 16> pots;
    juce::String soundName (int bank, int n, bool combi) { return juce::String (m.soundName (bank, n, combi)).trimEnd(); } int current() const { return shown; } void control (int number, float v) { cc (number, v); } void bend (float v) { const juce::ScopedLock l (lock); if (ok.load()) midiIn (juce::MidiMessage::pitchWheel (1, juce::roundToInt (v * 16383)), 0); }
    juce::String insertDisk (const juce::Array<juce::File>&); int saveDisk (const juce::File& folder); juce::StringArray diskFiles() const; void factory(); std::atomic<float> volume { 0.8f }; bool preparing() const { return worker != nullptr && worker->isThreadRunning(); } bool idle() const override { return ! preparing(); } bool hasRiddims() const override { return true; } void playRiddim (int) override;
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;
private:
    struct Worker; struct Job; void restore (const juce::MemoryBlock&); bool internalRom(); void saveNow(); juce::File romFolder; std::unique_ptr<juce::Thread> worker; std::unique_ptr<juce::FileChooser> chooser; juce::MemoryBlock pending; std::vector<uint8_t> pcg, sng, exb; std::array<std::vector<uint8_t>, 6> parts; std::vector<uint8_t> lastDisk; bool renew = false;
    double machineRate() const override { return 48000; } void tick (float* c) override { float o[6]; tick6 (o); c[0] = o[0] + o[2] + o[4]; c[1] = o[1] + o[3] + o[5]; } void tick6 (float*); void key (const Ev&) override; void midiIn (const juce::MidiMessage&, int) override; void midiOut (juce::MidiBuffer&, int) override; void reset() override { m.reset(); } void saveMemory() override; rom90::Resample<6> six; int shown = 0; std::atomic<bool> playing { false };      // su sistema avisa por MIDI (FA/FC); la luz START solo marca el compas
    xstudio::MidiBytes outBytes;
};
xstudio::PhotoPanel* makeTritonPanel (TritonProcessor&);
//============================================================================== U-110
class U110Processor final : public RomProcessor
{
public:
    bool knob (int, float) override; bool programChange (int n) override { patch (n); return true; } int programs() const override { return 64; } bool ownPrograms() const override { return true; }
    U110Processor(); ~U110Processor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; rom90::U110Machine m; static rom90::ProteusSource& sounds() { return ProteusProcessor::sounds(); }
    void press (int k, bool d) { RomProcessor::press (k, 0, d); } void patch (int n); int patch() const { return shown; } juce::String patchName (int n) const; void factory(); int control() const; bool insert (int slot, const juce::File&);
    int getNumPrograms() override { return 64; } int getCurrentProgram() override { return shown; } void setCurrentProgram (int i) override { patch (i); } const juce::String getProgramName (int i) override { return patchName (i); } void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;
private:
    struct Maker; std::unique_ptr<Maker> maker; int shown = 0; juce::String ready() const; void blend (const juce::MemoryBlock&); juce::MemoryBlock blob() const; void unblob (const juce::MemoryBlock&);
    double machineRate() const override { return rom90::U110Machine::kRate; } void tick (float* c) override { m.tick (c); c[0] *= 2.2f; c[1] *= 2.2f; } void key (const Ev& e) override { m.key (e.row, e.down); } void midiIn (const juce::MidiMessage&, int) override; void reset() override { m.reset(); } void saveMemory() override;
};
xstudio::PhotoPanel* makeU110Panel (U110Processor&);
xstudio::PhotoPanel* makeProteusPanel (ProteusProcessor&);
xstudio::PhotoPanel* makeHr16Panel (Hr16Processor&); xstudio::PhotoPanel* makeDx100Panel (Dx100Processor&); xstudio::PhotoPanel* makeTr707Panel (Tr707Processor&);
//============================================================================== MPC60
// Su sistema 1.12 (o 2.12) entero. Arranca con un juego de sonidos ya cargado y queda como se dejo: memoria, sonidos y disquete
class Mpc60Processor final : public RomProcessor
{
public:
    bool knob (int, float) override; bool button (int) override; bool programChange (int) override; void bankStep (int) override { tap (0x5c, 0); } bool ownPrograms() const override { return true; } bool synth() const override { return false; }
    using Sounds = std::vector<rom90::Mpc60Sound>;
    Mpc60Processor(); ~Mpc60Processor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; rom90::Mpc60Machine m; std::atomic<float> volume { 0.8f }, contrast { 0.5f }, inputLevel { 0.8f }, slider { 0.0f };
    std::function<Sounds()> riddim;      // los 16 sonidos del riddim abierto en la Kingston
    xstudio::SampleInput external;      // lo que tocan las otras maquinas del estudio (o el microfono), a su entrada REC IN
    int wantedTempo = 0; static juce::File kitFolder(); static void exportKit();      // esos sonidos en WAV, para la MPC3000 y las demas
    void prepareTrack (int channel);
    static Sounds factoryKit();                                  // los 34 sonidos de serie, con grabaciones de la Kingston
    void press (int k, bool d) { RomProcessor::press (k, 0, d); } void pad (int i, bool down, float strength) { RomProcessor::press (200 + i, down ? juce::roundToInt (strength * 127) : 0, down); } void turn (int steps) { RomProcessor::press (300, steps, true); } void slide (float v) { slider = v; RomProcessor::press (301, juce::roundToInt (v * 127), true); }
    // trabajos que la maquina hace sola a toda velocidad, con sus propias teclas
    void restart(); void loadKit(); void loadRiddim(); bool kitRiddims() const override { return true; } bool hasKits() const override { return true; } void playKit (int) override; static Sounds userKit (int kit, std::vector<int>& level, std::vector<std::pair<juce::String, juce::String>>* where = nullptr);  bool idle() const override { return ! working(); } bool hasRiddims() const override { return true; } void playRiddim (int) override; void loadSound (int drum, const juce::File& wav); bool insertDisk (const juce::File& img); void blankDisk(); void eject(); juce::MemoryBlock diskImage(); void feed (const juce::File& wav); bool working() const { return maker != nullptr && maker->isThreadRunning(); }
    static int drumOfPad (int pad, bool bank2); void transport (bool play); void setTempo (double bpm);
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;
private:
    struct Maker; std::unique_ptr<juce::Thread> maker; void work (std::function<bool (Maker&)>, const juce::String& what); juce::File bootFile() const; bool put (const juce::MemoryBlock&); juce::MemoryBlock take(); void notes (bool riddim); std::vector<float> feeding; std::atomic<int> feedAt { -1 }; struct Tempo; std::unique_ptr<Tempo> tempo; juce::String ready; bool settled = false;
    double machineRate() const override { return rom90::Mpc60Machine::kRate; } void tick (float* c) override; void key (const Ev& e) override; void midiIn (const juce::MidiMessage&, int) override; void reset() override {} void saveMemory() override; void midiOut (juce::MidiBuffer&, int) override; xstudio::MidiBytes outBytes; std::array<uint8_t, 128> padOf {}, sentTo {}; int looked = 0; public: xstudio::PadMarks marks; void mark (int note, bool on); int trackChannel = 16; int played (int note) const { return padOf[(size_t) note]; } int trackNow() const { return trackChannel == 16 ? 0 : trackChannel; } static int bankPad (int note) { return (note - 36) & 15; }      // 0-15: DR01-DR16
     bool fromKeys = true;      // false: lo toca otro secuenciador, el banco no cambia las notas
     float emphasis (float); float empX = 0, empY = 0; std::unique_ptr<xstudio::TrackSetter> setter;
};
xstudio::PhotoPanel* makeMpc60Panel (Mpc60Processor&);
//============================================================================== M1
// Su sistema original (rev. 19) y su banco de fabrica en su formato. Sin sus 8 ROM de sonido, las ondas las pone la Kingston en las mismas direcciones
class M1Processor final : public RomProcessor
{
public:
    bool knob (int, float) override; bool button (int) override; bool programChange (int n) override { program (n); return true; } int programs() const override { return 200; } bool ownPrograms() const override { return true; } bool synth() const override { return m.mode() == 0; }
    M1Processor(); ~M1Processor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; rom90::M1Machine m; static rom90::ProteusSource& sounds() { static rom90::ProteusSource s; return s; } static int& variant() { static int v = 0; return v; }      // 1 si el piano del M1 es el original del usuario
    void press (int row, int bit, bool d) { RomProcessor::press (row, bit, d); } void program (int n); juce::String programName (int n) const { return juce::isPositiveAndBelow (n, names.size()) ? names[n] : juce::String(); }      // 0-99 programas, 100-199 combinaciones
    void sequencer (int channelOrCommand); std::atomic<int> trackChannel { 0 }, playing { 0 };      // su secuenciador como maestro del estudio: ver M1Sequencer.h
    void factory(); bool idle() const override { return ! working(); } bool hasRiddims() const override { return true; } void playRiddim (int) override; bool sendSysex (const juce::File&); int current() const { return shown; } std::atomic<float> bend { 0.5f }, value { 0.5f }; void joystick (float x) { bend = x; RomProcessor::press (300, juce::roundToInt (x * 16383), true); } void modulation (float v) { RomProcessor::press (301, juce::roundToInt (v * 127), true); } void slide (float v) { value = v; m.analog[4] = (uint8_t) juce::roundToInt (v * 255); }
    int getNumPrograms() override { return 200; } int getCurrentProgram() override { return shown; } void setCurrentProgram (int i) override { program (i); } const juce::String getProgramName (int i) override { return programName (i); }
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override; bool working() const { return maker != nullptr && maker->isThreadRunning(); }
private:
    void finish(); void midiOut (juce::MidiBuffer&, int) override; xstudio::MidiBytes outBytes; std::unique_ptr<M1Sequencer> seq;
    struct Maker; std::unique_ptr<juce::Thread> maker; juce::StringArray names; int shown = 0; juce::String ready() const; void boot();
    double machineRate() const override { return rom90::M1Machine::kRate; } void tick (float* c) override { m.tick (c); for (int i = 0; i < 2; ++i) c[i] = juce::jlimit (-0.99f, 0.99f, c[i] * 1.45f); } void key (const Ev& e) override; void midiIn (const juce::MidiMessage&, int) override; void reset() override { boot(); } void saveMemory() override;
};
xstudio::PhotoPanel* makeM1Panel (M1Processor&);
