#include "plugin/LiveRack.h"
#include <map>
#include "gui/Asr10Studio.h"
#include "../../../SP12Studio/src/plugin/Sp12Processor.h"
#include "../../../XS81Studio/src/plugin/Xs81Processor.h"
#include "../../../XS50Studio/src/plugin/Xs50Processor.h"
#include "../../../XS01Studio/src/plugin/Xs01Processor.h"
#include "../../../RomStudio/src/plugin/RomProcessors.h"
#include "plugin/RomWaves.h"

class LiveMachine
{
public:
    virtual ~LiveMachine() = default;
    virtual void prepare (double, int) {}
    virtual void process (juce::AudioBuffer<float>&, juce::MidiBuffer&, int n) = 0;
    virtual std::unique_ptr<juce::Component> view() = 0;
    virtual juce::String status() = 0;
    virtual void transport (bool) {}                             // hilo de mensajes, para las que no tienen reloj MIDI
    virtual void tempo (int) {}
};
namespace
{
struct LiveAsr final : public LiveMachine, private juce::Timer      // el primer arranque lee el disco como la original (cerca de un minuto); despues abre ya arrancado
{
    asr10::Asr10Host host; double rate = 44100; juce::String text;
    LiveAsr()
    {
        host.pauseWithoutAudio = true; const auto f = asr10::Asr10Host::findRomFolder(); if (! f.isDirectory()) { text = "No encuentro las EPROM del ASR-10"; return; }
        host.prepareFolder (f, text); const auto c = host.bootChoices(); if (! c.isEmpty()) host.setBootDisk (c.getLast()); host.powerOn (false);
        cache = xstudio::MachineFiles::privateFolder().getChildFile ("asr10-arrancado-" + juce::String::toHexString (c.isEmpty() ? 0 : c.getLast().getFileName().hashCode()) + ".xs10"); juce::String msg; if (! (cache.existsAsFile() && host.loadProjectFile (cache, msg))) startTimer (1000);
    }
    ~LiveAsr() override { stopTimer(); }
    void timerCallback() override { if (! juce::String (host.panel().screenText()).contains ("FILE")) return; stopTimer(); juce::String m; cache.getParentDirectory().createDirectory(); host.saveProjectFile (cache, m); }
    juce::File cache;
    void prepare (double r, int) override { rate = r; }
    void process (juce::AudioBuffer<float>& b, juce::MidiBuffer& m, int n) override
    {
        for (const auto e : m) { if (e.numBytes == 1 && e.data[0] >= 0xf8) { if (host.isRunning()) host.machine().midiIn (e.data, 1); } else host.midiFromHost (e.getMessage(), 0); }
        host.renderAudio (b.getWritePointer (0), b.getWritePointer (1), n, rate);
    }
    std::unique_ptr<juce::Component> view() override { return std::make_unique<asr10::Asr10Studio> (host); }
    juce::String status() override { return host.isRunning() ? juce::String (host.panel().screenText()).upToFirstOccurrenceOf ("\n", false, false).trim() : text; }
};
template <typename P> struct LivePlugin : public LiveMachine
{
    std::unique_ptr<P> owned; P& proc; juce::MidiBuffer part; juce::AudioBuffer<float> wide; int slice;
    LivePlugin (std::unique_ptr<P> p, int s) : owned (std::move (p)), proc (*owned), slice (s) {}
    void prepare (double r, int block) override { proc.setRateAndBufferSizeDetails (r, block); proc.prepareToPlay (r, block); wide.setSize (juce::jmax (2, proc.getTotalNumOutputChannels()), block); part.ensureSize (2048); }
    void process (juce::AudioBuffer<float>& b, juce::MidiBuffer& m, int n) override
    {
        for (int at = 0; at < n; at += slice)      // a trozos cortos: cada nota entra en su sitio
        {
            const int k = juce::jmin (slice, n - at); part.clear(); part.addEvents (m, at, k, -at); juce::AudioBuffer<float> w (wide.getArrayOfWritePointers(), wide.getNumChannels(), k); proc.processBlock (w, part);
            const int outs = juce::jmax (1, proc.getMainBusNumOutputChannels()); for (int c = 0; c < 2; ++c) b.copyFrom (c, at, w, juce::jmin (c, outs - 1), 0, k);
        }
    }
    std::unique_ptr<juce::Component> view() override { if constexpr (requires (P& q) { q.createEditor(); }) return std::unique_ptr<juce::Component> (proc.createEditor()); else return std::unique_ptr<juce::Component> (proc.createEditorIfNeeded()); }
    juce::String status() override { if constexpr (requires (P& q) { q.status(); }) return proc.status(); else return "Encendida"; }
};
struct LiveSp12 final : public LivePlugin<Sp12Processor> { LiveSp12() : LivePlugin (std::make_unique<Sp12Processor> ("kingston"), 32) {} };
struct LiveDmx final : public LivePlugin<Xs81Processor>
{
    LiveDmx() : LivePlugin (std::make_unique<Xs81Processor> ("kingston"), 512) {}
    // cada instrumento tiene tres teclas (flojo, medio, fuerte): la elige la fuerza del golpe
    juce::MidiBuffer mapped;
    void process (juce::AudioBuffer<float>& b, juce::MidiBuffer& m, int n) override
    {
        static constexpr int trio[2][3] = { { 36, 35, 34 }, { 38, 40, 33 } }; mapped.clear();
        for (const auto e : m)
        {
            auto x = e.getMessage(); if (! x.isNoteOnOrOff()) { mapped.addEvent (x, e.samplePosition); continue; }
            for (auto& t : trio) if (x.getNoteNumber() == t[0]) { if (x.isNoteOn()) x.setNoteNumber (t[x.getVelocity() > 95 ? 2 : x.getVelocity() > 60 ? 1 : 0]); else { for (int k : t) mapped.addEvent (juce::MidiMessage::noteOff (1, k), e.samplePosition); } break; }
            mapped.addEvent (x, e.samplePosition);
        }
        LivePlugin::process (b, mapped, n);
    }
    // no tiene reloj MIDI: se pulsa su PLAY y se le escribe el tempo
    void transport (bool) override { proc.keyDown (xs81keys::play); juce::Timer::callAfterDelay (90, [w = std::weak_ptr<bool> (alive), this] { if (! w.expired()) proc.keyUp (xs81keys::play); }); }
    void tempo (int bpm) override { proc.typeTempo (bpm); }
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
struct LiveD50 final : public LivePlugin<Xs50Processor> { LiveD50() : LivePlugin (std::make_unique<Xs50Processor>(), 64) {} };
struct LiveCs01 final : public LivePlugin<Xs01Processor> { LiveCs01() : LivePlugin (std::make_unique<Xs01Processor>(), 64) {} };
struct LiveDx100 final : public LivePlugin<Dx100Processor> { LiveDx100() : LivePlugin (std::make_unique<Dx100Processor>(), 64) {} };
struct LiveHr16 final : public LivePlugin<Hr16Processor> { LiveHr16() : LivePlugin (std::make_unique<Hr16Processor>(), 64) {} };      // su sistema sigue el reloj MIDI el solo
std::shared_ptr<const kingston::Sample> piano (const std::shared_ptr<const kingston::SampleBank>& b) { return b ? b->find ("M1/Piano 16") : nullptr; }
struct LiveM1 final : public LivePlugin<M1Processor> { LiveM1 (std::shared_ptr<const kingston::SampleBank> b) : LivePlugin ((M1Processor::sounds() = romwaves::m1Sounds (piano (b)), std::make_unique<M1Processor>()), 64) {} };
struct LiveRom final : public LivePlugin<RomProcessor> { explicit LiveRom (int machine) : LivePlugin (romwaves::make (machine, {}), 64) {} };      // Planet Phatt, Triton y las Emulator, con su memoria aparte
struct LiveProteus final : public LivePlugin<ProteusProcessor> { LiveProteus() : LivePlugin ((ProteusProcessor::sounds() = romwaves::proteusSound, std::make_unique<ProteusProcessor>()), 64) {} };
struct LiveU110 final : public LivePlugin<U110Processor> { LiveU110() : LivePlugin ((ProteusProcessor::sounds() = romwaves::proteusSound, std::make_unique<U110Processor>()), 64) {} };
struct LiveMpc60 final : public LivePlugin<Mpc60Processor>
{
    LiveMpc60() : LivePlugin ((ProteusProcessor::sounds() = romwaves::proteusSound, std::make_unique<Mpc60Processor>()), 64) { proc.fromKeys = false; }
    void transport (bool play) override { proc.transport (play); } void tempo (int bpm) override { proc.setTempo (bpm); }
};
struct LiveTr707 final : public LivePlugin<Tr707Processor>
{
    LiveTr707() : LivePlugin (std::make_unique<Tr707Processor>(), 64) { proc.m.follow (true); }
    void transport (bool play) override { if (proc.m.followsHost()) proc.transport (play); } void tempo (int bpm) override { if (proc.m.followsHost()) proc.setTempo (bpm); }
};
// la MPC3000 es un programa aparte (su nucleo es de MAME): entra como plugin VST3, igual que en XStudio
struct LiveMpc final : public LiveMachine
{
    juce::AudioPluginFormatManager formats; std::unique_ptr<juce::AudioPluginInstance> plug; juce::AudioBuffer<float> wide; juce::MidiBuffer part; juce::String text; double rate = 44100; int block = 512;
    LiveMpc()
    {
       #if JUCE_PLUGINHOST_VST3
        romwaves::exportMpc60Kit(); formats.addFormat (std::make_unique<juce::VST3PluginFormat>()); const auto f = LiveRack::mpcPlugin(); if (! f.exists()) { text = "No encuentro MPC3000 Studio.vst3: viene con XStudio Suite"; return; }
        juce::OwnedArray<juce::PluginDescription> d; for (int i = 0; i < formats.getNumFormats(); ++i) formats.getFormat (i)->findAllTypesForFile (d, f.getFullPathName());
        if (d.isEmpty()) { text = "No pude abrir " + f.getFileName(); return; } plug = formats.createPluginInstance (*d[0], 44100, 512, text); if (plug) text = "Encendida";
       #else
        text = "Esta version no abre plugins";
       #endif
    }
    ~LiveMpc() override { if (plug) plug->releaseResources(); }
    void prepare (double r, int b) override { rate = r; block = b; if (! plug) return; plug->releaseResources(); plug->setRateAndBufferSizeDetails (r, b); plug->prepareToPlay (r, b); wide.setSize (juce::jmax (2, plug->getTotalNumInputChannels(), plug->getTotalNumOutputChannels()), b); }
    void process (juce::AudioBuffer<float>& b, juce::MidiBuffer& m, int n) override
    {
        if (! plug) { b.clear(); return; } juce::AudioBuffer<float> w (wide.getArrayOfWritePointers(), wide.getNumChannels(), n); w.clear(); for (const auto e : m) { auto x = e.getMessage(); if (x.getChannel() == 1) x.setChannel (16); part.addEvent (x, e.samplePosition); } plug->processBlock (w, part); part.clear(); const int outs = juce::jmax (1, plug->getMainBusNumOutputChannels());
        for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, w, juce::jmin (c, outs - 1), 0, n);
    }
    std::unique_ptr<juce::Component> view() override { return plug ? std::unique_ptr<juce::Component> (plug->createEditorIfNeeded()) : nullptr; }
    juce::String status() override { return text; }
};
}

LiveRack::LiveRack() { for (auto& p : live) p = nullptr; for (auto& b : buffers) { b.setSize (2, 512); b.clear(); } for (auto& m : midi) m.ensureSize (4096); outgoing.ensureSize (4096); }
LiveRack::~LiveRack() { for (int i = 0; i < Count; ++i) stop (i); }
const char* LiveRack::name (int m) { static const char* const n[Count] = { "ASR-10", "SP-12", "DMX", "D-50", "CS01", "MPC3000", "DX100", "TR-707", "HR-16", "PROTEUS", "U-110", "MPC60", "M1", "PLANET PHATT", "TRITON", "EMULATOR III", "EMULATOR II" }; return n[juce::jlimit (0, (int) Count - 1, m)]; }
int LiveRack::route (const juce::String& s)
{
    if (! s.startsWith ("LIVE/")) return -1; if (s.startsWith ("LIVE/MIDI OUT")) return Out * 16 + juce::jlimit (1, 16, s.getTrailingIntValue()) - 1;
    for (int i = 0; i < Count; ++i) if (s.substring (5).startsWith (name (i))) return i * 16 + (multi (i) ? juce::jlimit (1, 16, s.getTrailingIntValue()) - 1 : 0);
    return -1;
}
juce::File LiveRack::mpcPlugin()
{
    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory(), app = juce::File::getSpecialLocation (juce::File::currentApplicationFile).getParentDirectory(), common = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getChildFile ("Common Files").getChildFile ("VST3");
    for (const auto& d : { app.getChildFile ("Plugins").getChildFile ("MPC3000 Studio"), exe.getChildFile ("Plugins").getChildFile ("MPC3000 Studio"), exe.getChildFile ("Plugins"), exe.getChildFile ("MPC3000 Studio"), exe, common, juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".vst3"),
                           juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getChildFile ("XStudio Suite").getChildFile ("Plugins").getChildFile ("MPC3000 Studio") })
        if (const auto f = d.getChildFile ("MPC3000 Studio.vst3"); f.exists()) return f;
    return {};
}
void LiveRack::start (int i)
{
    if (on (i)) return; std::unique_ptr<LiveMachine> m;
    if (i == Asr) m = std::make_unique<LiveAsr>(); else if (i == Sp12) m = std::make_unique<LiveSp12>(); else if (i == Dmx) m = std::make_unique<LiveDmx>(); else if (i == D50) m = std::make_unique<LiveD50>(); else if (i == Cs01) m = std::make_unique<LiveCs01>(); else if (i == Dx100) m = std::make_unique<LiveDx100>(); else if (i == Tr707) m = std::make_unique<LiveTr707>(); else if (i == Hr16) m = std::make_unique<LiveHr16>(); else if (i == Proteus) m = std::make_unique<LiveProteus>(); else if (i == U110) m = std::make_unique<LiveU110>(); else if (i == M1) m = std::make_unique<LiveM1> (bank ? bank() : nullptr); else if (i == Mpc60) { auto l = std::make_unique<LiveMpc60>(); l->proc.riddim = [this] { Mpc60Processor::Sounds s; if (riddim) for (auto& x : riddim()) s.push_back ({ std::move (x.first), 0, std::move (x.second) }); return s; }; m = std::move (l); } else if (i >= Phatt) m = std::make_unique<LiveRom> (i == Phatt ? romwaves::Phatt : i == Triton ? romwaves::Triton : i == Emu3 ? romwaves::Emulator3 : romwaves::Emulator2); else m = std::make_unique<LiveMpc>();
    m->prepare (rate, buffers[(size_t) i].getNumSamples()); lastBpm = 0; const juce::ScopedLock l (lock); owned[(size_t) i] = std::move (m); live[(size_t) i] = owned[(size_t) i].get();
}
void LiveRack::stop (int i) { std::unique_ptr<LiveMachine> old; { const juce::ScopedLock l (lock); live[(size_t) i] = nullptr; old = std::move (owned[(size_t) i]); buffers[(size_t) i].clear(); held[(size_t) i].fill (0); } }
juce::String LiveRack::status (int i) const { return owned[(size_t) i] ? owned[(size_t) i]->status() : juce::String ("Apagada"); }
std::unique_ptr<juce::Component> LiveRack::view (int i) { return owned[(size_t) i] ? owned[(size_t) i]->view() : nullptr; }
void LiveRack::tempo (double bpm)
{
    const int b = juce::roundToInt (bpm), r = run.load();
    if (sync.load() && b != lastBpm && r == 0) { lastBpm = b; for (auto& m : owned) if (m) m->tempo (b); }
    if (r != ran) { ran = r; if (sync.load()) for (auto& m : owned) if (m) m->transport (r != 0); }
}
void LiveRack::prepare (double r, int block) { const juce::ScopedLock l (lock); rate = r; for (size_t i = 0; i < Count; ++i) { buffers[i].setSize (2, juce::jmax (block, 64)); buffers[i].clear(); if (owned[i]) owned[i]->prepare (r, buffers[i].getNumSamples()); } }
void LiveRack::note (int route, int n, int vel, int sample)
{
    if (goesOut (route))
    {
        if (! juce::isPositiveAndBelow (n, 128)) return; const int c = route % 16 + 1; auto& h = heldOut[(size_t) c - 1][(size_t) n]; if (vel <= 0 && h == 0) return; if (h != 0) outgoing.addEvent (juce::MidiMessage::noteOff (c, n), sample);
        h = vel > 0; if (vel > 0) outgoing.addEvent (juce::MidiMessage::noteOn (c, n, (juce::uint8) juce::jlimit (1, 127, vel)), sample); return;
    }
    if (route < 0) return; const auto m = (size_t) (route / 16); const int ch = route % 16 + 1; if (live[m].load() == nullptr || ! juce::isPositiveAndBelow (n, 128)) return;
    auto& h = held[m][(size_t) n]; if (vel <= 0 && h == 0) return; if (h != 0) midi[m].addEvent (juce::MidiMessage::noteOff (ch, n), sample);
    h = vel > 0; if (vel > 0) midi[m].addEvent (juce::MidiMessage::noteOn (ch, n, (juce::uint8) juce::jlimit (1, 127, vel)), sample);
}
void LiveRack::transport (bool playing, double bpm, int samples)
{
    if (! sync.load()) playing = false;
    if (playing != was) { was = playing; phase = 0; run = playing ? 1 : 0; for (auto& m : midi) m.addEvent (playing ? juce::MidiMessage::midiStart() : juce::MidiMessage::midiStop(), 0); }
    if (! playing) return; const double inc = bpm / 60 * 24 / rate;
    for (double at = std::ceil (-phase / inc); at < samples; at += 1 / inc) { if (at >= 0) for (auto& m : midi) m.addEvent (juce::MidiMessage::midiClock(), (int) at); }
    phase += samples * inc; phase -= std::ceil (phase - 1e-9);   // queda entre -1 y 0: lo que falta para el siguiente pulso
}
void LiveRack::process (int n)
{
    const juce::ScopedTryLock l (lock);
    for (size_t i = 0; i < Count; ++i)
    {
        auto* m = live[i].load(); auto& b = buffers[i];
        if (l.isLocked() && m != nullptr && n <= b.getNumSamples()) m->process (b, midi[i], n); else b.clear();
        midi[i].clear();
    }
}
int LiveRack::padNote (int i, int n) const { if (i == Mpc60) if (auto* l = dynamic_cast<LiveMpc60*> (live[Mpc60].load())) if (l->proc.m.led (10)) return 84 + Mpc60Processor::bankPad (n); return n; }
void* LiveRack::processor (int i) { if (i == M1) if (auto* l = dynamic_cast<LiveM1*> (owned[M1].get())) return &l->proc; if (i == Mpc60) if (auto* l = dynamic_cast<LiveMpc60*> (owned[Mpc60].get())) return &l->proc; return nullptr; }
bool LiveRack::sample (int pad, const juce::File& wav)
{
    if (live[Sp12].load() == nullptr || pad < 0 || pad > 7) return false; auto* m = dynamic_cast<LiveSp12*> (owned[Sp12].get()); if (m == nullptr) return false;
    m->proc.dropSample (pad, wav); return true;
}
