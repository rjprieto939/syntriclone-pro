// Maquinas en vivo dentro de la Kingston, todas a la vez si hace falta: ASR-10, SP-12, DMX y MPC3000 con su propio sistema, su
// panel y su secuenciador; D-50 y CS01 con su motor de sintesis completo.
// Suenan por el canal de la Kingston que las use, reciben sus notas y siguen su PLAY, STOP y tempo.
#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class LiveMachine; namespace kingston { class SampleBank; }
class LiveRack
{
public:
    enum { Asr = 0, Sp12, Dmx, D50, Cs01, Mpc, Dx100, Tr707, Hr16, Proteus, U110, Mpc60, M1, Phatt, Triton, Emu3, Emu2, Count, Out = Count };      // Out: no es una maquina de aqui; sale por el MIDI OUT de la Kingston (las otras de XStudio, un DAW...)
    LiveRack(); ~LiveRack();
    static const char* name (int machine);                       // "ASR-10", "SP-12", "DMX", "D-50", "CS01", "MPC3000", "DX100", "TR-707", "HR-16", "PROTEUS", "U-110", "MPC60", "M1", "PLANET PHATT", "TRITON", "EMULATOR III", "EMULATOR II"
    static bool multi (int m) { return m == Asr || m == Mpc || m == Proteus || m == U110 || m == M1 || (m >= Phatt && m < Count); }      // las que tocan varios canales MIDI a la vez
    static juce::File mpcPlugin();                               // el MPC3000 Studio.vst3 que viene con XStudio, si esta
    static juce::String source (int machine, int midiChannel) { return juce::String ("LIVE/") + name (machine) + (multi (machine) ? " " + juce::String (midiChannel) : juce::String()); }
    static juce::String outSource (int midiChannel) { return "LIVE/MIDI OUT " + juce::String (midiChannel); } static bool goesOut (int route) { return route >= Out * 16; }
    juce::MidiBuffer outgoing;                                   // hilo de audio: lo que manda en este bloque
    static int route (const juce::String& source);               // maquina * 16 + canal MIDI (0-15), o -1
    // hilo de mensajes
    void start (int machine); void stop (int machine);
    int padNote (int machine, int note) const;                   // hilo de audio: la nota que toca un pad del controlador (la MPC60 tiene dos bancos)
    bool on (int machine) const { return live[(size_t) machine].load() != nullptr; }
    juce::String status (int machine) const;
    std::unique_ptr<juce::Component> view (int machine);
    bool sample (int pad, const juce::File& wav);                // un WAV a un pad de la SP-12 encendida
    void tempo (double bpm);
    std::atomic<bool> sync { true };
    std::function<std::shared_ptr<const kingston::SampleBank>()> bank;      // los sonidos cargados: si esta el piano original de la M1, lo usa la M1
    std::function<std::vector<std::pair<std::string, std::vector<float>>>()> riddim;      // los sonidos del riddim abierto, a 40 kHz, para la MPC60
    void* processor (int machine);                               // la maquina encendida (para las pruebas)
    // hilo de audio
    void prepare (double rate, int block);
    void note (int route, int note, int velocity, int sample);
    void transport (bool playing, double bpm, int samples);      // arranque, parada y reloj de 24 por negra
    void process (int samples);
    const float* out (int machine, int side) const { return buffers[(size_t) machine].getReadPointer (side); }
private:
    std::array<std::unique_ptr<LiveMachine>, Count> owned;
    std::array<std::atomic<LiveMachine*>, Count> live;
    juce::CriticalSection lock;
    std::array<juce::AudioBuffer<float>, Count> buffers; std::array<juce::MidiBuffer, Count> midi;
    std::array<std::array<uint8_t, 128>, Count> held {}; std::array<std::array<uint8_t, 128>, 16> heldOut {};
    double rate = 44100, phase = 0; bool was = false; int lastBpm = 0; std::atomic<int> run { 0 }; int ran = 0;
};
