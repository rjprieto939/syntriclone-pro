// Consola 1604: procesador (VST3 / programa suelto / sala de XStudio). 16 entradas; MAIN, SUB 1-2, SUB 3-4 y CONTROL ROOM.
// Si la grabadora B-16 esta abierta se conecta sola: le manda 16 idas y recibe sus 16 pistas.
#pragma once
#include <JuceHeader.h>
#include "../../../common/StudioBridge.h"
#include "../../../common/TapeCable.h"
#include "MixerParams.h"

class MixerProcessor final : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    explicit MixerProcessor (bool insideXStudio = false, std::shared_ptr<xstudio::CableData> cable = {}); ~MixerProcessor() override { cancelPendingUpdate(); }
    void prepareToPlay (double, int) override; void releaseResources() override {} bool isBusesLayoutSupported (const BusesLayout&) const override; void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override; using juce::AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override; bool hasEditor() const override { return true; } const juce::String getName() const override { return "Consola 1604"; } bool acceptsMidi() const override { return true; } bool producesMidi() const override { return false; } double getTailLengthSeconds() const override { return 4; }
    int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram (int) override {} const juce::String getProgramName (int) override { return "INITIAL"; } void changeProgramName (int, const juce::String&) override {} void getStateInformation (juce::MemoryBlock&) override; void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts; xstudio::BridgeRecorder recorder; const bool embedded; desk::Mixer& mixer() { return mix; } xstudio::TapeCable& cable() { return line; } bool wired() const { return line.connected(); }
    float value (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); } void put (const juce::String& id, float real) { if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (real)); } bool on (const juce::String& id) const { return value (id) > 0.5f; } void flip (const juce::String& id) { put (id, on (id) ? 0.0f : 1.0f); }
    bool powered() const { return power.load(); } void setPowered (bool b) { power = b; if (! b) recorder.stopWav(); } desk::Setup setup() const { return reader.read(); } void allToZero();
    static juce::StringArray sources() { return { "Canal directo", "Sub 1", "Sub 2", "Sub 3", "Sub 4", "Mezcla L", "Mezcla R", "Nada" }; }
    void hostInput (const float* const* in, int channels, int n);      // XStudio: in[c] es la linea del canal c+1 (o nullptr)
    std::function<void()> showBoth; std::function<bool()> bothShown;
private:
    static BusesProperties buses (bool all); static juce::AudioProcessorValueTreeState::ParameterLayout layout(); void handleAsyncUpdate() override;
    xstudio::TapeCable line; desk::Mixer mix; desk::Reader reader; juce::CriticalSection audioLock; juce::AudioBuffer<float> ins, back, directs, subs, room, card; bool cardOn[16] {}; int cardReady = 0, block = 512; std::atomic<bool> power { true }; std::atomic<float>* source[16] {}; std::atomic<juce::uint32> takeSeen { 0 }; bool takesKnown = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerProcessor)
};
juce::AudioProcessorEditor* makeMixerEditor (MixerProcessor&);
