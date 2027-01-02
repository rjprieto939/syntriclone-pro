// XS-12 Turbo - procesador (VST3 / Standalone). Corre el sistema 2.6 real de la SP-12 Turbo en el Z80
// emulado, con sus sonidos de fabrica, y saca la mezcla y las 8 salidas de canal.
#pragma once
#include "../../../common/SpOutput.h"
#include "../../../common/PadMarks.h"

#include "core/Sp12Machine.h"
#include "plugin/Sp12Roms.h"

#include <JuceHeader.h>
#include "../../../common/StudioBridge.h"
#include "../../../common/Resample.h"
#include "../../../common/MidiBytes.h"

#include <array>
#include <atomic>
#include <deque>

// Teclas del panel: (fila, bit) de la matriz de botones, tal como las lee el sistema en el puerto 0x58.
struct Sp12Key { uint8_t row, bit; };
namespace sp12keys
{
    constexpr Sp12Key setup { 4, 5 }, cassette { 4, 6 }, sync { 4, 7 }, sample { 5, 3 }, songSeg { 4, 4 }, performance { 4, 3 },
                      select { 3, 7 }, trigger { 3, 6 }, repeat { 3, 5 }, subsong { 3, 4 }, end { 3, 3 }, insert { 2, 7 },
                      del { 2, 6 }, tempoChange { 2, 5 }, mixChange { 2, 4 }, record { 2, 3 }, tap { 1, 4 }, run { 1, 3 },
                      tempo { 5, 4 }, left { 5, 5 }, right { 5, 6 }, enter { 5, 7 };
    constexpr Sp12Key digits[10] = { { 7, 7 }, { 7, 6 }, { 7, 5 }, { 7, 4 }, { 7, 3 }, { 6, 7 }, { 6, 6 }, { 6, 5 }, { 6, 4 }, { 6, 3 } };
    constexpr Sp12Key pads[8] = { { 1, 5 }, { 1, 6 }, { 1, 7 }, { 0, 3 }, { 0, 4 }, { 0, 5 }, { 0, 6 }, { 0, 7 } };
}

class Sp12Processor final : public juce::AudioProcessor
{
public:
    explicit Sp12Processor (const juce::String& memoryTag = {});   // con nombre: su propia memoria, aparte de la maquina principal
    ~Sp12Processor() override;

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "XS-12 Turbo"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }
    int getNumPrograms() override { return 1; }
    xstudio::PadMarks marks;                 // que pads tocan las notas que llegan
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- interfaz (hilo de mensajes) ----
    void keyDown (Sp12Key k);
    void keyUp (Sp12Key k);
    void setSlider (int index, float value01);
    std::atomic<float> mixVolume { 0.8f }, metronomeVolume { 0.6f }, inputGain { 0.5f };

    struct Panel
    {
        std::array<uint8_t, 128> ddram {};
        std::array<uint8_t, 64> cgram {};
        bool displayOn = false;
        uint8_t led8c = 0xff, led90 = 0xff;
        uint32_t serial = 0;
    };
    Panel panel() const;
    // ultima posicion que el controlador MIDI dio a cada fader (-1 = ninguna); el panel la sigue
    std::vector<float> grab; std::atomic<int> grabState { 0 }, grabAt { 0 }; int grabQuiet = 0, grabPad = 0; void finishSample();      // 0 nada, 1 espera, 2 graba, 3 acabada
    xstudio::MidiBytes outBytes;
    std::array<std::atomic<float>, 8> midiFader { { -1, -1, -1, -1, -1, -1, -1, -1 } }, photoFader { { -1, -1, -1, -1, -1, -1, -1, -1 } };

    // ---- sonidos propios: arrastrar WAV/MP3 a un pad ----
    // Sustituye el sonido de ese pad (en el banco elegido con SELECT) por el archivo; el secuenciador, el MIDI
    // y los faders de afinacion/nivel lo siguen usando como si fuera el sonido de la maquina.
    juce::String dropSample (int pad, const juce::File& file);
    void restorePad (int pad);                 // vuelve al sonido de fabrica del pad en el banco actual
    juce::String importedName (int pad) const; // nombre del archivo puesto en el pad (banco actual), o vacio
    void pollCapture();                        // llamado por el editor: guarda la asignacion cuando ya se capturo
    int currentBank() const;                   // 0-3 segun los LED de SELECT

    juce::File romFolder() const;
    static juce::File privateRomFolder();
    void findAndKeepRoms();
    void setRomFolder (const juce::File& f);
    juce::String status() const;
    // samplear por la entrada: espera el primer golpe, graba y deja el sonido en el pad (banco actual). Otra llamada lo termina
    void sampleToPad (int pad); bool sampling() const { return grabState.load() != 0; }
    void sampleIn (const float* l, const float* r, int n);      // hilo de audio
    void transport (bool play, bool record);                    // RUN/STOP, o RECORD y RUN
    bool running() const noexcept { return machineReady.load(); }
    bool snapshot (std::vector<uint16_t>& sound, std::vector<uint8_t>& memory); void putMemory (const std::vector<uint8_t>&, const juce::String& text);      // un riddim: la memoria entera

    // ---- Studio Bridge ----
    xstudio::BridgeRecorder recorder;
    bool powered() const noexcept { return poweredOn.load(); }
    void setPowered (bool on);

private:
    static BusesProperties makeBuses();
    const juce::String memoryTag;
    void loadMachine();
    juce::File memoryFile (bool main = false) const;
    void saveMemoryToDisk();

    struct Imported { int bank, pad; uint32_t key; juce::String path; };
    std::vector<Imported> imported;            // hilo de mensajes
    struct PendingDrop { int bank = -1, pad = -1; juce::String path; } pendingDrop;
    void saveImported();
    void loadImported();                       // con machineLock tomado
    static std::shared_ptr<const std::vector<float>> decodeSample (const juce::File&, juce::String& error);

    sp12::Sp12Machine machine;
    std::atomic<bool> machineReady { false };
    juce::CriticalSection machineLock;     // carga / guardado frente al hilo de audio
    std::unique_ptr<juce::PropertiesFile> settings;
    juce::String statusText;
    std::atomic<bool> poweredOn { true };

    struct UiEvent { uint8_t type, a; float v; };   // 0 tecla abajo, 1 tecla arriba, 2 fader
    juce::AbstractFifo uiFifo { 512 };
    std::array<UiEvent, 512> uiEvents {};
    void pushUi (UiEvent e);

    // arranque en frio: el sistema 2.6 inicializa su memoria con Set-up 23 (Special), 12 (Clear All Mem), YES
    struct Macro { double at; Sp12Key key; bool down; };
    std::deque<Macro> macro;
    double machineTime = 0.0, lastMacroAt = 0.0;
    bool wantSegmentMode = false;
    std::array<double, 8> padDownAt {}, padUpAt { { -1, -1, -1, -1, -1, -1, -1, -1 } };

    // remuestreo 27,5 kHz -> host
    double hostRate = 44100.0;
    xstudio::Resample<9> resample;               // a 4 veces la frecuencia de la maquina: canales 7 y 8 con los escalones del conversor, como en la original
    int quarter = 0; std::array<xstudio::SpChannel, 8> board;
    std::array<float, 8> prev {}, next {};
    float metPrev = 0.0f, metNext = 0.0f;

    mutable juce::SpinLock panelLock;
    Panel panelCopy;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Sp12Processor)
};
