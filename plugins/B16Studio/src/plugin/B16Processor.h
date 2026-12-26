// B-16: procesador (VST3 / programa suelto / sala de XStudio)
#pragma once
#include <JuceHeader.h>
#include "../../../common/StudioBridge.h"
#include "core/Machine.h"
#include "../../../common/TapeCable.h"
#include <deque>

class B16Processor final : public juce::AudioProcessor, private juce::AsyncUpdater, private juce::Thread
{
public:
    explicit B16Processor (bool insideXStudio = false, std::shared_ptr<xstudio::CableData> cable = {}); ~B16Processor() override;
    void prepareToPlay (double, int) override; void releaseResources() override {} bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override; using juce::AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override; bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "B-16 Studio"; } bool acceptsMidi() const override { return true; } bool producesMidi() const override { return false; } double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override; int getCurrentProgram() override { return preset; } void setCurrentProgram (int) override; const juce::String getProgramName (int) override; void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts; xstudio::BridgeRecorder recorder; b16::Machine& machine() { return *mac; } const bool embedded; const xstudio::TapeCable& cable() const { return line; } bool wired() const { return line.connected(); }
    float value (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); } void put (const juce::String& id, float real); bool on (const juce::String& id) const { return value (id) > 0.5f; } void flip (const juce::String& id) { put (id, on (id) ? 0.0f : 1.0f); }
    void press (b16::Command::Kind k, double v = 0) { mac->send ({ k, v }); }
    bool powered() const { return power.load(); } void setPowered (bool);
    std::atomic<double> locate[2] { -1.0, -1.0 }; std::atomic<bool> autoReturn { false };      // al llegar a LOC 2 vuelve a LOC 1

    // archivos (hilo de mensajes; trabajan en segundo plano y avisan por say)
    void loadFiles (juce::Array<juce::File>, int firstTrack = -1); void loadBuffers (std::vector<std::pair<juce::String, juce::AudioBuffer<float>>>, double rate); void exportTo (const juce::File& folder, bool tracks, bool mix); void eraseTape(); void eraseTrack (int);
    void saveTape (const juce::File&); void openTape (const juce::File&); bool busy() const { return working.load(); } juce::String message() const { const juce::ScopedLock l (textLock); return text; }
    void renderMix (std::function<void (juce::AudioBuffer<float>, double)> done);       // la mezcla de la cinta, para XStudio
    std::function<std::function<void (const juce::AudioBuffer<float>&, const bool*, juce::AudioBuffer<float>&)>()> deskMix;      // XStudio: la mezcla se hace con los mandos de la consola
    std::function<void()> showBoth; std::function<bool()> bothShown; std::function<void()> pullFromHost; std::function<void (juce::AudioBuffer<float>, double)> sendToHost;

    // sala de XStudio: lo que entra por la tarjeta
    // in[c] es la entrada de linea del canal c+1 (o nullptr)
    void hostInput (const float* const* in, int channels, int n);
    // grabar otra maquina: la cinta arranca sola, desde su cero, con el primer golpe que suene
    void waitForSound (bool b) { waiting = b; if (b) press (b16::Command::stop); } bool isWaiting() const { return waiting.load(); } static constexpr double kPreRoll = 0.05;
private:
    static BusesProperties buses (bool all); static juce::AudioProcessorValueTreeState::ParameterLayout layout(); void handleAsyncUpdate() override; void run() override; bool pendingJobs(); void say (const juce::String&); void later (std::function<void()>); void place (std::vector<std::pair<juce::String, juce::AudioBuffer<float>>>&, double rate, int first); b16::Controls controls() const; void afterTake(); void blend (const juce::AudioBuffer<float>& tracks, juce::AudioBuffer<float>& io, int at, int n, bool direct); juce::File tapeFile();
    bool writeTape (const juce::File&); bool readTape (const juce::File&); void render (const std::function<void (const juce::AudioBuffer<float>& tracks, const juce::AudioBuffer<float>& mix)>&);
    std::shared_ptr<b16::Tape> tape; std::unique_ptr<b16::Machine> mac; xstudio::TapeCable line; juce::CriticalSection audioLock; juce::AudioBuffer<float> outs, ins, card, returns; bool cardOn[16] {}; bool tookTape = false; int cardReady = 0, block = 512; std::atomic<bool> waiting { false }; std::atomic<bool> power { true }, working { false }; std::atomic<int> mmc { 0 }; std::array<std::pair<int, int>, 16> orderIn {}; std::atomic<unsigned> orderAt { 0 }; unsigned orderDone = 0; void tell (juce::uint32 mask); int preset = 0; juce::String text, tapeId; float gl[16] {}, gr[16] {}; juce::CriticalSection textLock, jobLock; std::deque<std::function<void()>> jobs; juce::WaitableEvent wake;
    std::atomic<float>*raw[22] {}, *arm[16] {}, *vol[16] {}, *pan[16] {}, *mute[16] {}, *solo[16] {};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (B16Processor)
};
juce::AudioProcessorEditor* makeB16Editor (B16Processor&);
