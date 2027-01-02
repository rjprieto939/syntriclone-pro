// MPC HYBRID: 64 pads con el sonido de cuatro maquinas (MPC60, MPC3000, MPC2000XL y SP-1200) y tres secuenciadores (MPC, ASR-10 y SP-1200), con mezclador, dos efectos y sampleo.
// Motores propios (sin sistema de ninguna maquina): el de la MPC60 usa la reconstruccion de 12 bits comprobada con su sistema original, y el de la SP-1200 sus convertidores y filtros.
// Todo lo publico se llama con 'gate' cogido, salvo lo que se indica.
#pragma once
#include "HybridFx.h"
#include "Resample.h"
#include <atomic>
#include <functional>
#include <mutex>

namespace hybrid
{
enum Engine { EngMpc60 = 0, EngMpc3000, EngMpc2000, EngSp1200, EngAsr10, EngAsr44, kEngines }; enum Seq { SeqMpc = 0, SeqAsr, SeqSp, kSeqs };
float padLevel (int engine, float level); std::string cutoffText (int engine, float percent); const char* engineName (int); const char* seqName (int);
constexpr int kPpq = 96, kPads = 64, kTracks = 64, kSequences = 99, kSlots = 8, kBuses = 2 + 12 + 6;      // buses: mezcla, FX1 y FX2 (tres buses cada uno, como la ASR) y salidas 3-8
constexpr double kRate = 44100;

//--- sonidos
struct Render { double rate = 44100; std::vector<int16_t> l, r; float gain = 1; };      // el sonido tal como lo guarda cada maquina
struct Sound { std::string name, category; double rate = 44100; std::vector<float> l, r; float root = 60, bpm = 0; int start = 0, end = 0, loop = -1; std::vector<int> slices; mutable std::array<std::shared_ptr<const Render>, kEngines> as; double seconds() const { return (double) l.size() / rate; } };
using SoundPtr = std::shared_ptr<const Sound>;
void prepare (const Sound&, int engine);      // hace la version de ese motor (hilo de mensajes)
struct Zone { SoundPtr s; float root = 60, gain = 1, pan = 0; int lo = 0, hi = 127, vlo = 0, vhi = 127, start = -1, end = -1, loop = -1; };      // start/end/loop -1: los del sonido
enum PadParam { PLevel, PPan, PTune, PAttack, PDecay, PCutoff, PReso, PFEnv, PFAttack, PFDecay, PVelLevel, PVelFilter, PMode, PChoke, PPoly, PFx1, PFx2, PBus1, PBus2, POut, PChannel, PEqOn, PEqLow, PEqLowHz, PEqMid, PEqMidHz, PEqMidQ, PEqHigh, PEqHighHz, PKeyTo, PKeyAmt, PKeyRate, kPadParams };
struct ParamInfo { const char* name; float lo, hi, home; const char* unit; }; const ParamInfo& padParam (int);
struct Pad { std::string name; std::vector<Zone> zones; std::array<float, kPadParams> p; bool mute = false, solo = false; int note = 60; Pad(); bool empty() const { return zones.empty(); } };
struct Program { std::string name = "Programa"; std::array<Pad, kPads> pad; };

//--- secuencias
struct Event { int tick = 0, len = 24; uint8_t pad = 0, vel = 100; int8_t key = 0; uint8_t var = 0, val = 64; };      // key: semitonos; var: 0 nada, 1 TUNE, 2 ATTACK, 3 DECAY, 4 FILTER (el fader)
struct Touch { int tick = 0; uint8_t pad = 0; int8_t key = 0; uint8_t val = 0; };      // Poly-Key: la presion de una tecla (pad 255: la nota de un VST)
struct Track { std::string name; std::vector<Event> ev; std::vector<Touch> touch; bool mute = false, solo = false; float level = 1, pan = 0; int slot = -1; };      // slot: el VST que toca (-1, los pads)
struct Sequence { std::string name; int bars = 2, num = 4, den = 4; double bpm = 96; bool loop = true; std::array<Track, kTracks> track; int ticks() const { return bars * num * kPpq * 4 / den; } int bar() const { return num * kPpq * 4 / den; } bool empty() const { for (auto& t : track) if (! t.ev.empty()) return false; return true; } };
struct Song { std::string name; std::vector<std::pair<int, int>> step; };      // secuencia, veces
struct Timing { const char* name; int ticks; }; const std::vector<Timing>& timings (int seq); const std::vector<int>& swings (int seq); const std::vector<Timing>& repeatRates();      // los cuantizados y el swing de cada secuenciador
int snap (int tick, int step, float swing);       // el golpe, en la rejilla con swing
int swung (int gridTick, int step, float swing);      // donde cae una posicion recta de la rejilla

enum Var { VarOff = 0, VarTune, VarAttack, VarDecay, VarFilter, kVars };
struct FaderTarget { enum { Tune = VarTune, Attack, Decay, Filter, Level, Pan, Fx1, Fx2, Master, FxParam1, FxParam2, Swing, Tempo, kTargets }; static const char* name (int); };

class Machine
{
public:
    Machine(); std::mutex gate;
    //--- reproduccion
    void tick (float* out, float inL, float inR);      // out: 12 canales (mezcla, salidas 3-8 y los envios a los efectos que son un VST); a 44,1 kHz
    int play (int pad, int vel, int key = 0, int len = -1, int var = 0, int val = 64, int track = -1);      // devuelve el numero de la voz
    void release (int pad, int key = 0); void silence(); void ringStop() { ringOff (true); } int sounding() const;
    //--- lo que hace el usuario (con sus funciones: 16 LEVELS, FULL LEVEL, NOTE REPEAT, grabacion)
    void hit (int pad, int vel, int key = 0, bool keys = false); void lift (int pad, int key = 0, bool keys = false); void pressure (float v);      // la de todo el teclado: la misma para cada tecla pulsada
    void touch (int pad, int key, bool keys, float v);      // Poly-Key: la de una sola tecla
    std::function<void (int slot, int note, int val)> midiTouch;
    std::function<void (int slot, int note, int vel, bool on, int track)> midi;      // notas para los VST (hilo de audio)
    std::function<void (int pad, int vel, bool on)> heard;      // cada golpe que suena (para las marcas y la grabadora)
    //--- transporte
    enum Rec { RecOff, RecReplace, RecOver, RecWrite }; void start (bool fromTop); void stop(); void record (Rec); void locate (int tick); bool playing = false; Rec rec = RecOff; int countIn = 0; bool metronome = true, metroPlay = false; float metroLevel = 0.6f; int position = 0; int songAt = -1, songRep = 0; bool songMode = false; int queued = -1;
    enum Change { AtEnd = 0, AtBar, AtOnce }; int change = AtEnd; void jump (int sequence);      // cambiar de secuencia en vivo: al acabar, al siguiente compas o ya
    double tickAt() const { return position + frac; }
    //--- estado
    Program program; std::array<Sequence, kSequences> seq; std::array<Song, 20> song; int seqNow = 0, songNow = 0, trackNow = 0, padNow = 0, bank = 0;
    int engine = EngMpc60, sequencer = SeqMpc; void setEngine (int); void setSequencer (int);
    int timing = 4; float swing = 50; int shiftLate = 0; int repeatRate = 4; int slotNote = 60; bool repeat = false, full = false, levels = false, erase = false; int levelsType = 0; bool keysOpen = false;
    int fader = FaderTarget::Filter; int faderPad = -1; float faderValue = 0.5f; bool faderAfter = false; void moveFader (float v);      // faderPad -1: el pad elegido
    float master = 0.8f; std::array<FxUnit, 2> fx; bool fxSeries = false; MasterComp comp; std::array<Eq3, kSlots + 1> eq;      // los de los VST y, el ultimo, el de la salida
    float wheel = 0, bend = 0, bendRange = 2; std::array<float, kSlots> slotLevel {}, slotPan {}, slotFx1 {}, slotFx2 {}; bool slotWhole (int s) const { return (slotFx1[(size_t) s] > 0 && fx[0].whole() && ! fx[0].external) || (slotFx2[(size_t) s] > 0 && fx[1].whole() && ! fx[1].external); } /* su sonido va todo por el efecto: lo mezcla tick y no el anfitrion */ std::array<float, kSlots * 2> slotIn {};      // lo que tocan los VST en esta muestra
    //--- medidores (se pueden leer sin gate)
    std::array<std::atomic<float>, kPads> meter; std::array<std::atomic<float>, kSlots> slotMeter; std::atomic<float> meterL { 0 }, meterR { 0 }, inputMeter { 0 }; std::array<std::atomic<int>, kPads> lit;
    //--- edicion de la secuencia
    int tracks() const { int n = sequencer == SeqAsr ? 8 : kTracks; if (n < kTracks) for (int t = kTracks; --t >= n;) { const auto& x = seq[(size_t) seqNow].track[(size_t) t]; if (! x.ev.empty() || x.slot >= 0) return t + 1; } return n; }      // la ASR lleva 8; si lo abierto trae mas, no se esconden
    Sequence& now() { return seq[(size_t) seqNow]; } Track& track() { return now().track[(size_t) trackNow]; }
    void quantize (Track&, int step, float sw); void toggle (int track, int pad, int step16, int vel); void sort (Track&);
    void remember (int sequence = -1); bool undo(); bool redo(); int undoable() const { return (int) past.size(); }      // remember: antes de cambiar la secuencia
    void copySequence (int from, int to, const std::string& name); void copyTrack (int fromSeq, int fromTrack, int toSeq, int toTrack); bool copyBars (int from, int first, int last, int to, int after); void setBars (int bars, bool repeat); void setSignature (int num, int den);      // copias enteras, con sus mutes; cada secuencia guarda los suyos
    //--- sampleo
    struct Sampling { enum State { Off, Waiting, On, Done } state = Off; std::vector<float> l, r; size_t n = 0; float threshold = 0.03f, gain = 1; bool stereo = true, monitor = true; int source = 0; } sampling;      // source: 0 entrada, 1 la mezcla propia, 2 los VST
    void arm (std::vector<float> l, std::vector<float> r); void startSampling(); void stopSampling();
    std::vector<SoundPtr> kept; void keep (const SoundPtr& s) { if (s != nullptr) kept.push_back (s); } void tidyInto (std::vector<SoundPtr>& out); void silenceNow() { for (auto& v : voice) v.on = false; for (auto& h : held) h.on = false; for (auto& h : heldKey) h.on = false; } void undoClear() { past.clear(); future.clear(); } void copySettings (const Machine&);      // tidyInto: los que ya no usa nadie, para soltarlos fuera del audio
    static Eq3 eqOf (const Pad&); static void eqTo (Pad&, const Eq3&); void setPad (int i, Pad p); void reset();
private:
    struct Voice { bool on = false, gateOn = true, oneShot = true; int e = 0, pad = 0, key = 0, track = -1, slot = 0; uint32_t age = 0; const Render* r = nullptr; double pos = 0, step = 1, end = 0, loop = -1, first = 0; int64_t left = -1; float vel = 1, gl = 0, gr = 0; float amp = 0, attack = 0, fall = 0, choke = 0; int stage = 0; double decayAt = 0; float fenv = 0, fatt = 0, fdec = 0, famt = 0, cutoff = 1, reso = 0; int fstage = 0; float s[2][6] {}, out[2][5] {}, pole[2] {}; int32_t z[2] {}; float zf[2] {}, env = 4.08f, g[kBuses] {}, want[kBuses] {}; int age32 = 0; float cf = 0, q = 0; float peak = 0; bool eqOn = false; Biquad eq[3]; float touch = 0, touchNow = 0, lfo = 0, step0 = 1; bool keys = false; int hold = 0; float held[2] {}; };
    std::array<std::array<float, 512>, 18> lateRing {}; int lateAt = 0, lateFor = 0;
    std::array<Voice, 32> voice; uint32_t clock = 0; std::array<xstudio::Resample<kBuses>, kEngines> conv; std::array<int, kEngines> tail {}; void renderEngine (int e, float* bus); void voiceStep (Voice&, float* bus); void gains (Voice&); std::array<float, 3> shares (float a, float b) const; bool anySolo = false;
    double frac = 0; int lastTick = -1; double repeatClock = 0; int freeTick = 0, repTick = 0; void repeatHeld (int t, bool inSequence); void sequencerTick (int tick); void clockTick(); void wrap(); int click = 0; float clickHz = 1000, clickPhase = 0; void click_ (bool down) { click = 1400; clickHz = down ? 1760.0f : 1175.0f; clickPhase = 0; }
    struct Held { bool on = false; int vel = 100, key = 0, var = 0, val = 64; bool keys = false; int tick = 0, out = 0, slot = -1; size_t at = 0; }; std::array<Held, kPads> held; std::array<Held, 128> heldKey; struct Ring { int slot, note, end, track; bool on; }; std::array<Ring, 64> ring {}; void ringOff (bool all); float press = 0;
    void write (int pad, int vel, int key, int track); void finish (Held&, int pad, int track); int recordTick (int raw) const; bool fromKeys = false; void touchVoices (int track, int pad, int key, float v); int pendingVar (int pad, int& val) const; std::vector<std::pair<int, Sequence>> past, future; std::vector<Event> justWritten; float keepL = 0, keepR = 0;
    int levelsOf (int pad, int& vel, int& key, int& var, int& val) const;
};
//--- herramientas de onda (fuera del hilo de audio)
std::vector<int> transients (const Sound&, int most, float sensitivity); std::vector<int> equalSlices (const Sound&, int n); std::shared_ptr<Sound> trimmed (const Sound&, int from, int to); std::shared_ptr<Sound> edited (const Sound&, const std::string& what, float amount = 0);      // "normalizar", "invertir", "fundido", "estirar" (amount: proporcion), "mono", "recortar"
std::vector<float> resampled (const std::vector<float>&, double from, double to, double edge = 0.95);
//--- archivos: SND de la MPC60, MPC3000 y MPC2000, SET y PGM; imagenes de disquete (IMG/HFE con formato DOS)
struct Loaded { std::vector<std::shared_ptr<Sound>> sounds; std::vector<std::string> wanted; std::shared_ptr<Program> program; std::string error; };
Loaded readAkai (const std::string& name, const std::vector<uint8_t>& data, const std::function<std::shared_ptr<Sound> (const std::string&)>& find = {});
struct DiskFile { std::string name; std::vector<uint8_t> data; }; std::vector<DiskFile> readDisk (std::vector<uint8_t> image); std::vector<uint8_t> hfeToImg (const std::vector<uint8_t>&);
std::vector<uint8_t> writeSnd (const Sound&);      // SND de la MPC2000XL
//--- todo el estado
std::vector<uint8_t> save (const Machine&); bool load (Machine&, const std::vector<uint8_t>&);
}
