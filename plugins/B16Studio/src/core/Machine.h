// B-16: la grabadora entera. Transporte segun la logica del manual de servicio (64 pulsos por segundo a 15 ips; rebobinado a unas
// 19 veces la velocidad de grabacion, media a 1 minuto del cero y lenta a 10 segundos), 16 pistas, mezcla y medidores. Sin JUCE.
#pragma once
#include "core/Tape.h"
#include "core/TapeDsp.h"

namespace b16
{
enum class Mode { stop, play, forward, rewind, pause };
struct Command { enum Kind { none, stop, play, forward, rewind, pause, record, zero, locate, resetCounter } kind = none; double value = 0; };
struct TrackSettings { bool armed = false; };
struct Controls
{
    Settings tape; std::array<TrackSettings, kTracks> track; bool monitorAll = true, input = true, bypass = false, autoPlay = false, cue = false, follow = false, desk = false;      // desk: la entrada llega despues, por record(), cuando la consola ya ha mezclado
    
};

class Machine
{
public:
    explicit Machine (std::shared_ptr<Tape>); void prepare (double sampleRate, int maxBlock); int latency() const { return base; }
    // hilo de audio. in[t] puede ser nullptr (sin entrada); out: 16 pistas
    void process (const float* const* in, float* const* out, int n);
    void record (const float* const* in, int n, double late = 0);          // con desk: graba las armadas, corregido el retraso con que se oye la cinta
    void set (const Controls&);                          // hilo de audio, antes de process
    void startAt (double seconds, bool record);          // hilo de audio: arranca ya, a velocidad (al sonar la maquina que se graba)
    void host (bool playing, double seconds);            // hilo de audio: seguir al DAW
    void send (Command c) { size_t w = qw.load(); q[w % q.size()] = c; qw.store (w + 1); }        // un solo hilo (el de mensajes)

    // para la pantalla
    double seconds() const { return shownPos.load(); }         // posicion en la cinta
    double counter() const { return shownPos.load() - zeroAt.load(); } double zero() const { return zeroAt.load(); } void setZero (double s) { zeroAt = s; }
    float speed() const { return shownSpeed.load(); }     // 1 = 15 ips
    Mode mode() const { return (Mode) shownMode.load(); } bool recording() const { return shownRec.load(); } bool returning() const { return shownReturn.load(); }
    float meter (int t) const { return meters[(size_t) t].load(); }     // pico, dB VU
    bool sounding (int t) const { return vu[(size_t) t] > 1e-5f; }      // hilo de audio
    bool live (int t) const { return liveNow[(size_t) t].load(); }
    void feed();                                          // hilo de servicio: reserva cinta por delante de las pistas armadas
    void jump (double seconds);                           // con el audio parado (exportar)
    // grabar un archivo en una pista sin tiempo real: pasa por su amplificador y su cinta
    static bool lay (Tape&, int track, const float* samples, int64_t n, double at, const Shared&);
    std::shared_ptr<Tape> tape;

private:
    void capture (size_t t, const float* fresh, bool punching, int n, double shift); double step = 0; bool whole = false, writing = false;
    void obey (const Command&); void motor (int n);
    double sr = 48000, pos = 0, vel = 0; int base = 240; Controls c; Shared sh; bool dirty = true; Mode now = Mode::stop, next = Mode::stop; bool rec = false, hosted = false, playAfter = false, standby = false; double target = -1;
    std::array<RecordPath, kTracks> recs; std::array<PlayPath, kTracks> plays; std::array<std::vector<float>, kTracks> flux, line, dry; std::array<float, kTracks> punch {}, vu {}, lastFlux {}; int linePos = 0, mask = 0;
    std::vector<double> at; std::vector<float> delays, zeros; double wowPh = 0, flPh = 0, capPh = 0; float drift = 0, scrape = 0; unsigned seed = 77;
    std::array<Command, 64> q; std::atomic<size_t> qw { 0 }; size_t qr = 0;
    std::atomic<double> shownPos { 0 }, zeroAt { 0 }; std::atomic<float> shownSpeed { 0 }; std::atomic<int> shownMode { 0 }; std::atomic<bool> shownRec { false }, shownReturn { false }; std::array<std::atomic<float>, kTracks> meters {}; std::array<std::atomic<bool>, kTracks> liveNow {}, armedNow {};
};
}
