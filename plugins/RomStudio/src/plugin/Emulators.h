// Emulator II y Emulator III: dos maquinas aparte, cada una con su sistema original. Los sonidos salen de los discos (.iso) del usuario.
#pragma once
#include "RomProcessors.h"
#include "../core/E2Bank.h"
#include "../core/E2Machine.h"
#include "../core/E3Machine.h"
#include "../core/EmuBank.h"
#include "../core/RiddimKit.h"
#include <unordered_map>

// los discos de Emulator III que haya en la carpeta "EMULATOR" (o al lado); comunes a las dos
class EmulatorDisks
{
public:
    struct Volume { juce::File file; juce::String name; std::vector<emu::Entry> banks; uint64_t blocks = 0; };
    static std::vector<Volume> find (const juce::File& chosen = {}); static bool open (const juce::File&, Volume&);
    static bool bank (const Volume&, const emu::Entry&, emu::Bank& out); static bool sound (const juce::File&, emu::Sample& out);      // un WAV/MP3 como muestra
    static int exportWavs (const emu::Bank&, const juce::File& folder);
};
namespace xstudio { bool userBank (const juce::String& name, emu::Bank&); }      // un banco de sus discos por su nombre (los busca una vez)
// un hilo con cola, para no parar el audio ni la ventana
struct EmulatorWorker final : public juce::Thread
{
    EmulatorWorker() : juce::Thread ("Emulator") {} ~EmulatorWorker() override { stopThread (60000); } juce::CriticalSection cs; std::deque<std::function<void()>> jobs; std::atomic<int> left { 0 };
    void add (std::function<void()> f) { { const juce::ScopedLock l (cs); jobs.push_back (std::move (f)); ++left; } if (! isThreadRunning()) startThread (juce::Thread::Priority::normal); notify(); }
    void run() override { while (! threadShouldExit()) { std::function<void()> f; { const juce::ScopedLock l (cs); if (! jobs.empty()) { f = std::move (jobs.front()); jobs.pop_front(); } } if (f) { f(); --left; } else wait (500); } }
    void clear() { const juce::ScopedLock l (cs); left -= (int) jobs.size(); jobs.clear(); }
};
class EmulatorProcessor : public RomProcessor
{
public:
    explicit EmulatorProcessor (const juce::String& n, const juce::StringArray& pairs); bool ownPrograms() const override { return true; } bool programChange (int n) override { preset (n); return true; }
    bool isBusesLayoutSupported (const BusesLayout& l) const override { if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false; for (int i = 1; i < l.outputBuses.size(); ++i) if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::stereo()) return false; return true; }
    void prepareToPlay (double sr, int n) override { RomProcessor::prepareToPlay (sr, n); const juce::ScopedLock l (lock); eight.prepare (48000, rate); } using AudioProcessor::processBlock; void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    bool producesMidi() const override { return true; } virtual void preset (int n) = 0; int presetNow() const { return shown; } virtual juce::StringArray presets() const = 0; int getNumPrograms() override { return 100; } int getCurrentProgram() override { return shown; } void setCurrentProgram (int i) override { if (i != shown) preset (i); } const juce::String getProgramName (int i) override { const auto s = presets(); return i < s.size() ? s[i] : juce::String(); }
    std::vector<EmulatorDisks::Volume> volumes() const { const juce::ScopedLock l (listLock); return list; } bool busy() const { return worker.left.load() > 0; } virtual void loadBank (int volume, int entry, int part = 0) = 0; juce::String bankTitle() const { const juce::ScopedLock l (listLock); return title; }
    virtual juce::String sampleInput (const juce::File&) = 0; bool idle() const override { return ok.load() && ! busy(); } bool hasRiddims() const override { return true; } bool kitRiddims() const override { return true; } bool findBank (const juce::String& name, emu::Bank&) const;  int exportSamples (const juce::File& folder); void addDisk (const juce::File&); juce::PopupMenu bankMenu(), presetMenu(); void bend (float v) { RomProcessor::press (120, juce::roundToInt (v * 1000), true); } void mod (float v) { RomProcessor::press (121, juce::roundToInt (v * 1000), true); } void control (int c, float v) { cc (c, v); }
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override; 
    std::atomic<float> volume { 0.8f }, cut { 0.5f }, reso { 0.5f };
protected:
    void load (const juce::File&) override = 0; double machineRate() const override { return 48000; } virtual void tick8 (float*) = 0; void tick (float* c) override { float o[8]; tick8 (o); c[0] = o[0] + o[2] + o[4] + o[6]; c[1] = o[1] + o[3] + o[5] + o[7]; } virtual std::vector<uint8_t>& sent() = 0; void midiOut (juce::MidiBuffer&, int) override;
    void saveMemory() override; virtual void take (juce::ValueTree&) = 0; virtual void restore (const juce::ValueTree&) = 0; virtual bool hasRom() const = 0; bool usePending(); juce::ValueTree remembered() const; static void pack (juce::ValueTree&, const char* id, const std::vector<uint8_t>&); static std::vector<uint8_t> unpack (const juce::ValueTree&, const char* id); void say (const juce::String& s) { const juce::ScopedLock l (lock); text = s; }
    void setBank (const juce::String& t, const juce::File& f, int number, std::shared_ptr<const emu::Bank> b) { const juce::ScopedLock l (listLock); title = t; bankFile = f.getFileName(); bankNumber = number; bankNow = std::move (b); } std::shared_ptr<const emu::Bank> bank() const { const juce::ScopedLock l (listLock); return bankNow; }
    juce::CriticalSection listLock; std::vector<EmulatorDisks::Volume> list; juce::String title, bankFile; int bankNumber = -1, part = 0; std::shared_ptr<const emu::Bank> bankNow; rom90::Resample<8> eight; int shown = 0; juce::ValueTree pending; std::shared_ptr<xstudio::MidiBytes> outBytes; EmulatorWorker worker; std::unique_ptr<juce::FileChooser> chooser; std::atomic<bool> closing { false }, opened { false };
};
//============================================================================== EMULATOR III
class Emulator3Processor final : public EmulatorProcessor
{
public:
    using M = e3::Machine; enum Button { Digital = 0x00, Right = 0x01, Analog = 0x02, Up = 0x06, Back = 0x07, PresetManage = 0x08, Down = 0x09, Preset = 0x0a, Forward = 0x0f, SeqEdit = 0x10, Left = 0x11, PresetDef = 0x12, Play = 0x17, SeqSetup = 0x18, Yes = 0x19, No = 0x1a, Transpose = 0x1b, Save = 0x1c, Load = 0x1d, Stop = 0x1f, Click = 0x22, Rec = 0x23, Enter = 0x25, Song = 0x26, SeqManage = 0x27, Master = 0x28, Sample = 0x29 };
    static constexpr int kDigit[10] = { 0x16, 0x03, 0x0b, 0x13, 0x04, 0x0c, 0x14, 0x05, 0x0d, 0x15 };
    Emulator3Processor(); ~Emulator3Processor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; M m;
    bool knob (int, float) override; bool button (int) override; void preset (int n) override; juce::StringArray presets() const override; void loadBank (int volume, int entry, int part = 0) override; juce::String sampleInput (const juce::File&) override; void playRiddim (int) override;
    void push (int b) { RomProcessor::press (101, b, true); } void press (int b, bool d) { RomProcessor::press (0, b, d); } void slider (int adc, float v) { RomProcessor::press (110 + adc, juce::roundToInt (v * 1000), true); } float sliderNow (int adc) const { return (float) m.adc[(size_t) adc] / 32767.0f; } bool lamp (int bit) const { return running() && (m.leds >> bit & 1) == 0; } bool playing() const { return lamp (13); }
    void mount (int slot, int volume); int mounted (int slot) const { return slots[(size_t) slot]; } static constexpr int kIds[5] = { 1, 3, 4, 5, 6 };      // unidades D1, D3, D4, D5 = tus discos; D6 = disco propio para guardar
private:
    void boot (bool fresh); void connect(); void type (std::initializer_list<int>, int gap = 250); void tick8 (float*) override; void key (const Ev&) override; void midiIn (const juce::MidiMessage&, int) override; void reset() override; std::vector<uint8_t>& sent() override { return m.scc.out; } void take (juce::ValueTree&) override; void restore (const juce::ValueTree&) override; bool hasRom() const override { return ! rom.empty() && ! os.empty(); } void saveMemory() override;
    std::vector<uint8_t> rom, os; std::array<int, 5> slots { -1, -1, -1, -1, -1 }; std::array<juce::String, 5> slotNames; std::array<std::shared_ptr<juce::FileInputStream>, 5> streams; std::unordered_map<uint64_t, std::array<uint8_t, 512>> written; bool dirty = false; std::vector<uint8_t> riddimDisk; void loadFrom (int id, int number, const juce::String& name); juce::File diskFile() const { return memoryFile().getSiblingFile ("emulator3-disco.bin"); } int noteOn[128] {}; int typeAt = 0;
};
//============================================================================== EMULATOR II
class Emulator2Processor final : public EmulatorProcessor
{
public:
    using M = e2::Machine; enum Button { Dynamic = 0x0a, Tune = 0x0b, Transpose = 0x0c, Filter = 0x0d, Vca = 0x0e, VoiceDef = 0x0f, PresetDef = 0x10, Enter = 0x11, RealTime = 0x12, Disk = 0x13, Sample = 0x14, Special = 0x15, Setup = 0x18, Define = 0x1a, Edit = 0x1b, Rec = 0x1c, Play = 0x1d, Select = 0x1e, Stop = 0x1f };
    Emulator2Processor(); ~Emulator2Processor() override; void load (const juce::File&) override; juce::AudioProcessorEditor* createEditor() override; M m;
    bool knob (int, float) override; bool button (int) override; void preset (int n) override; juce::StringArray presets() const override; void loadBank (int volume, int entry, int part = 0) override; void nextPart (int step); juce::String sampleInput (const juce::File&) override; void playRiddim (int) override; int parts() const { return partCount.load(); } int partNow() const { return part; }
    void press (int b, bool d) { RomProcessor::press (0, b, d); } void slider (int n, float v) { RomProcessor::press (110 + 4 + n, juce::roundToInt (v * 1000), true); } float sliderNow (int n) const { return (float) m.adc[(size_t) (4 + n)] / 255.0f; } bool lamp (int byte, int bit) const { return running() && (m.leds[(size_t) byte] >> bit & 1) == 0; } bool playing() const { return lamp (2, 0); }
    void ownSounds (const juce::Array<juce::File>&); juce::String insertImage (const juce::File&); bool saveImage (const juce::File&); void newDisk();
private:
    void record(); void insert (std::vector<uint8_t>, const juce::String& title, bool pickFirst); void tick8 (float*) override; void key (const Ev&) override; void midiIn (const juce::MidiMessage&, int) override; void reset() override; std::vector<uint8_t>& sent() override { return m.midiOut; } void take (juce::ValueTree&) override; void restore (const juce::ValueTree&) override; bool hasRom() const override { return ! romMain.empty() && ! os.empty(); }
    std::vector<uint8_t> romMain, romScan, os; std::vector<e2::Bank2> plan; std::shared_ptr<const emu::Bank> thin; juce::StringArray names; std::atomic<int> partCount { 0 }, waking { 0 }; int wakeAt = 0; int volumeNow = -1, entryNow = -1; bool local[128] {};
};
