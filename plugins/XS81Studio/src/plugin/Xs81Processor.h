// XS-81 - procesador (VST3 / Standalone / pestana de XStudio). Corre el sistema real de la caja de ritmos de 1981
// en el Z80 emulado con las ROM de sonido del usuario y saca la mezcla estereo y las 8 salidas individuales.
#pragma once
#include "../../../common/PadMarks.h"

#include "core/DmxMachine.h"
#include "plugin/Xs81Roms.h"

#include <JuceHeader.h>
#include "../../../common/StudioBridge.h"
#include "../../../common/Resample.h"

#include <array>
#include <atomic>

// Teclas del panel: (puerto, bit) tal como las lee el sistema en los puertos 0-5
struct Xs81Key { uint8_t port, bit; };
namespace xs81keys
{
    // tres filas de instrumentos (puertos 5, 4 y 3): bombo, caja, charles, toms 1-3, toms 4-6, platillos, perc 1, perc 2
    constexpr Xs81Key drum (int row, int col) { return { uint8_t (5 - row), uint8_t (col) }; }
    constexpr Xs81Key digit (int d) { return d >= 2 ? Xs81Key { 0, uint8_t (d - 2) } : Xs81Key { 1, uint8_t (d) }; }
    constexpr Xs81Key left { 1, 2 }, right { 1, 3 }, swing { 1, 4 }, song { 1, 5 }, edit { 1, 6 }, step { 1, 7 },
                      record { 2, 0 }, erase { 2, 1 }, copy { 2, 2 }, length { 2, 3 }, play { 2, 4 }, tempo { 2, 5 },
                      quantize { 2, 6 }, signature { 2, 7 };
}

class Xs81Processor final : public juce::AudioProcessor
{
public:
    explicit Xs81Processor (const juce::String& memoryTag = {});   // con nombre: su propia memoria, aparte de la maquina principal
    ~Xs81Processor() override;

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    xstudio::PadMarks marks;                 // que teclas tocan las notas que llegan (fila * 8 + columna)
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "XS-81"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- interfaz (hilo de mensajes) ----
    void keyDown (Xs81Key k);
    void keyUp (Xs81Key k);
    void setFader (int p, float v01);          // P1-P10 (9 = VOLUME)
    float fader (int p) const { return faderPos[(size_t) p].load(); }
    void setPitch (int voice, float v01);
    float pitch (int voice) const { return pitchPos[(size_t) voice].load(); }
    std::array<std::atomic<bool>, 10> faderMovedByMidi {};

    struct Panel { std::array<char, 16> text {}; uint32_t serial = 0; uint64_t triggers = 0; };
    Panel panel() const;

    // ROM de cada tarjeta de voz
    juce::StringArray availableSounds() const { return roms.soundNames(); }
    juce::String cardRomName (int voice) const { return cardNames[(size_t) voice]; }
    void chooseCardRom (int voice, const juce::String& spec);   // "" = kit por defecto

    juce::File romFolder() const;
    static juce::File privateRomFolder();
    void setRomFolder (const juce::File& f);
    juce::String status() const { return statusText; }
    bool running() const noexcept { return machineReady.load(); }

    // ---- Studio Bridge ----
    xstudio::BridgeRecorder recorder;
    bool powered() const noexcept { return poweredOn.load(); }
    void setPowered (bool on);
    void typeTempo (int bpm);                   // TEMPO, los numeros y TEMPO, como a mano
    std::atomic<bool> followHostTempo { false };
    std::atomic<double> hostBpm { 0.0 };

private:
    static BusesProperties makeBuses();
    const juce::String memoryTag;
    void findAndKeepRoms();
    void loadMachine();
    juce::File memoryFile (bool main = false) const;
    void saveMemoryToDisk();

    xs81::DmxMachine machine;
    Xs81RomSet roms;
    std::array<juce::String, 8> cardNames;
    std::atomic<bool> machineReady { false };
    juce::CriticalSection machineLock;
    std::unique_ptr<juce::PropertiesFile> settings;
    juce::String statusText;
    std::atomic<bool> poweredOn { true };
    // teclas pulsadas solas desde el hilo de mensajes (tempo)
    struct KeyMacro final : juce::Timer
    {
        explicit KeyMacro (Xs81Processor& p) : proc (p) {}
        void timerCallback() override;
        Xs81Processor& proc;
        struct Step { double at; Xs81Key key; bool down; };
        std::vector<Step> steps;
        double clock = 0;
        int lastTyped = 0;
    };
    KeyMacro keyMacro { *this };
    std::array<std::atomic<float>, 10> faderPos;
    std::array<std::atomic<float>, 8> pitchPos;

    struct UiEvent { uint8_t type, a, b; float v; };   // 0 tecla abajo, 1 tecla arriba, 2 fader, 3 afinacion
    juce::AbstractFifo uiFifo { 512 };
    std::array<UiEvent, 512> uiEvents {};
    void pushUi (UiEvent e);

    // teclas pulsadas por MIDI: el sistema barre el panel cada ~20 ms, asi que se mantienen al menos 60 ms
    std::array<double, 24> midiDownAt {}, midiUpAt {};
    double machineTime = 0.0;
    std::array<uint8_t, 6> held {};
    xs81::KeyFeeder feeder;   // teclas que el usuario mantiene (panel, teclado, MIDI)

    double hostRate = 44100.0;
    xstudio::Resample<10> resample;

    mutable juce::SpinLock panelLock;
    Panel panelCopy;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Xs81Processor)
};
