// XS-50: procesador (VST3 / Standalone / sala de XStudio). Busca las ROM del D-50 del usuario (sistema y PCM),
// guarda una copia privada y toca con el motor LA propio.
#pragma once

#include <JuceHeader.h>
#include "../../../common/StudioBridge.h"
#include "core/D50Synth.h"

class Xs50Processor final : public juce::AudioProcessor
{
public:
    Xs50Processor();
    ~Xs50Processor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "XS-50"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 64; }
    int getCurrentProgram() override { return currentPatch; }
    void setCurrentProgram (int i) override { selectPatch (i); }
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- ROM
    bool romsReady() const noexcept { return romOk.load(); }
    juce::String status() const;
    juce::File romFolder() const;
    void setRomFolder (const juce::File&);
    juce::String romVersion() const { return rom.version; }
    juce::String waveName (int i) const { return rom.ready() ? juce::String (rom.wave (i).name) : juce::String (i + 1); }

    // ---- patches (hilo de mensajes)
    const xs50::Patch& editPatch() const { return uiEdit; }
    int patchNumber() const { return currentPatch; }
    void selectPatch (int index);
    void setParam (int block, int offset, int value);       // edita el patch que suena
    void setWholePatch (const xs50::Patch& p);               // reemplaza el patch en edicion
    void writePatch (int index);                             // guarda la edicion en la memoria
    bool edited() const { return editedFlag; }
    void compare (bool on);                                  // escuchar el guardado / la edicion
    bool comparing() const { return comparingFlag; }
    const std::vector<xs50::Patch>& bank() const { return memory; }
    juce::String loadSysexFile (const juce::File& f);        // banco o patch del D-50
    juce::String saveBankFile (const juce::File& f);
    juce::String savePatchFile (const juce::File& f);
    void resetBank();

    // ---- interpretacion
    juce::MidiKeyboardState keyboard;
    std::atomic<float> uiBend { 0.0f }, uiMod { 0.0f };
    std::atomic<bool> portamento { false }, chase { false };
    std::atomic<float> volume { 0.85f };
    std::atomic<int> lastNote { -1 };
    float toneMeter (int t) const { return synth.meter[t]; }
    void pullUiChanges();   // lo que cambiaron las perillas MIDI pasa a la pantalla (hilo de mensajes)

    // ---- Studio Bridge
    xstudio::BridgeRecorder recorder;
    bool powered() const noexcept { return poweredOn.load(); }
    void setPowered (bool on);

private:
    void findAndKeepRoms();
    bool loadRomsFrom (const juce::File& folder, juce::String& message);
    juce::File privateFolder() const;
    void saveBankToDisk();
    void applyMidi (const juce::MidiMessage& m);

    xs50::PcmRom rom;
    xs50::Synth synth;
    std::atomic<bool> romOk { false }, poweredOn { true };
    juce::String statusText;
    juce::File folderSetting;
    double hostRate = 44100.0;
    float lastUiBend = 0.0f, lastUiMod = 0.0f;

    std::vector<xs50::Patch> memory;
    int currentPatch = 0;
    xs50::Patch uiEdit, savedCopy;
    bool editedFlag = false, comparingFlag = false;

    // cambios de la interfaz -> hilo de audio
    struct ParamEv { int16_t block, offset, value; };
    juce::AbstractFifo paramFifo { 2048 };
    std::array<ParamEv, 2048> paramEvents {};
    juce::SpinLock patchLock;
    xs50::Patch pendingPatch;
    std::atomic<bool> hasPending { false };
    std::atomic<bool> audioEdited { false };
    juce::SpinLock audioCopyLock;
    xs50::Patch audioCopy;    // copia de lo que el audio cambio (perillas MIDI)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Xs50Processor)
};
