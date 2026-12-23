// Motor de audio de la Kingston: secuenciador de 96 PPQN, 16 canales, color de sampler y efectos de consola
#pragma once
#include "core/Samples.h"
#include <atomic>
#include <memory>

namespace kingston
{
// Proyecto ya resuelto (sonidos encontrados). Es inmutable: la interfaz publica uno nuevo en cada cambio.
struct Compiled
{
    Project p;
    std::array<std::shared_ptr<const Sample>, kChannels> s1, s2;
    std::vector<std::array<std::vector<Note>, kChannels>> play;   // [secuencia][canal], con el swing puesto y ordenadas
    std::shared_ptr<const SampleBank> bank;
};
std::shared_ptr<const Compiled> compile (const Project& p, std::shared_ptr<const SampleBank> bank);

struct StemOut { float* ch[kChannels][2] {}; float* fx[2] {}; };      // salidas por canal (opcionales)

class Workstation
{
public:
    Workstation();
    ~Workstation();
    void prepare (double sampleRate);
    void reset();
    // el dueno garantiza que el proyecto sigue vivo mientras suena
    void setProject (const Compiled* c);

    void noteOn (int channel, int note, int velocity);
    void noteOff (int channel, int note);
    void allNotesOff();
    void setBend (int channel, float semis);
    void setMod (int channel, float amount);                // rueda de modulacion: vibrato

    // Note Repeat: mientras se mantienen, las notas se repiten al paso de la correccion de tiempo (con el swing puesto)
    void setRepeat (int stepTicks) { repeatStep = stepTicks; if (stepTicks <= 0) held.clear(); }
    int repeat() const { return repeatStep; }
    void holdRepeat (int channel, int note, int velocity);
    void releaseRepeat (int channel, int note);
    // aviso de cada nota que suena (y con velocidad 0, de cada una que se suelta): canal, nota, velocidad, tick de la secuencia, muestra dentro del bloque y origen
    enum class Source { Live = 0, Sequence, Repeat };
    using Listener = void (*) (void* user, int channel, int note, int velocity, double tick, int sample, Source from);
    void setListener (Listener f, void* user) { listener = f; listenerUser = user; }

    // transporte
    void play (double fromTick = 0, int countInTicks = 0);  // la cuenta de entrada suena siempre
    double countIn() const { return pre; }
    void stop();
    bool playing() const { return running; }
    double tick() const { return pos; }
    void setTempo (double bpm) { hostBpm = bpm; }          // 0 = el del proyecto
    void locate (double tick);                              // dentro de la secuencia
    void locateAbsolute (double tick);                      // sincronia con el DAW (cuenta la cancion entera)
    void setLoop (bool l) { looping = l; }
    void setPattern (int i);                                // al momento
    void queuePattern (int i) { queued = i; }               // al terminar la que suena, como en la MPC
    int pattern() const { return pat; }
    int queuedPattern() const { return queued; }
    void setSongMode (bool on) { songMode = on; songStep = 0; songRep = 0; }
    int currentSongStep() const { return songMode ? songStep : -1; }

    // consola
    std::atomic<bool> siren { false }, delayThrow { false }, metronome { false };
    std::atomic<uint32_t> hush { 0 };                       // canales cuya secuencia calla (mientras se borra)

    void render (float* left, float* right, int n, const StemOut* stems = nullptr);
    float meter (int ch) const;
    float gainReduction() const;
    bool silent() const;                                    // ya no queda cola
    double bpmNow() const;
    // audio de una maquina en vivo que entra por un canal, antes de su volumen, panorama y envios; vale hasta el siguiente setExternal
    void setExternal (int ch, const float* l, const float* r) { extL[(size_t) ch] = l; extR[(size_t) ch] = r; }

private:
    std::array<const float*, kChannels> extL {}, extR {};
    struct Impl;
    std::unique_ptr<Impl> d;
    bool running = false, looping = true;
    bool songMode = false;
    int pat = 0, queued = -1, songStep = 0, songRep = 0;
    double pos = 0, hostBpm = 0, pre = 0, freePos = 0;
    int repeatStep = 0; long repeatIndex = -1;
    struct Held { int channel, note, vel; };
    std::vector<Held> held;
    Listener listener = nullptr; void* listenerUser = nullptr;
    long gridIndex (double at) const;
    void advancePattern();
};
}
