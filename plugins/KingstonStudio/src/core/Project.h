// KINGSTON 90s WORKSTATION: datos del proyecto (16 canales, patron, efectos). Sin dependencias de JUCE.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace kingston
{
constexpr int kChannels = 16;
constexpr int kPpq = 96;              // como la MPC60 / 3000
constexpr int kTicks16 = kPpq / 4;    // una semicorchea
constexpr int kTicksBar = kPpq * 4;

enum class Engine { FM = 0, Analog, Rompler };
enum class Color { Clean = 0, MPC60, SP1200, HR16, DMX, TR707, ASR10 };
constexpr int kNumColors = 7;

//============================================================================== FM
struct FmOp
{
    float ratio = 1.0f;               // o frecuencia fija en Hz
    bool fixed = false;
    float detune = 0.0f;              // cents
    int level = 0;                    // 0-99
    int rate[4] { 99, 50, 30, 60 };   // tasas y niveles 0-99 (estilo DX)
    int env[4] { 99, 90, 0, 0 };
    int velSens = 0;                  // 0-7
    int rateScale = 0;                // 0-7
    int wave = 0;                     // 0-7 (ondas del TX81Z; en 6 operadores siempre seno)
};
struct FmVoice
{
    std::string name = "INIT";
    int ops = 4;                      // 4 u 6
    int algorithm = 0;                // 0-7 (4 op) o 0-31 (6 op)
    int feedback = 0;                 // 0-7
    int transpose = 0;                // semitonos
    std::array<FmOp, 6> op {};        // [0] = operador 1
};

//============================================================================== canal
// mandos 0..1 de cada canal; X1-X3 cambian de sentido con el motor
enum Knob { kCutoff = 0, kReso, kEnvAmt, kFAttack, kFDecay, kFSustain, kFRelease, kAttack, kDecay, kSustain, kRelease, kTune, kFine, kGlide,
            kVelocity, kLfoRate, kLfoPitch, kLfoFilter, kLfoAmp, kDrive, kX1, kX2, kX3, kNoise, kNumKnobs };
// Analog:  X1 onda (triangulo / sierra / cuadrada / pulso / PWM)  X2 ancho de pulso       X3 suboscilador (una octava abajo)
// FM:      X1 brillo de los moduladores (0,5 = el del programa)   X2 realimentacion extra  X3 desafinacion doble
// Rompler: X1 afinacion de la capa 2 (0,5 = igual, +-12)          X2 nivel de la capa 2    X3 punto de inicio
enum class Filter { LP24 = 0, LP12, BP, HP, Notch };
constexpr int kNumFilters = 5;
enum class LfoWave { Triangle = 0, Square, Saw, Random };

struct Patch
{
    std::string name = "Canal";
    Engine engine = Engine::Rompler;
    std::string source, source2;      // sonidos del rompler ("M1/Piano 16")
    std::string rom;                  // sonido de las ROM del usuario que lo sustituye si esta cargado ("D50/Spect3")
    FmVoice fm;
    std::array<float, kNumKnobs> k {};
    Filter filter = Filter::LP24;
    LfoWave lfoWave = LfoWave::Triangle;
    bool mono = false, oneShot = false;
    int choke = 0;                    // grupo de silencio 0 = ninguno, 1-8
    int padNote = 60;                 // nota que toca su pad
    Color color = Color::Clean;
    float clock = 0.5f;               // reloj de muestreo / afinacion del sampler (0,5 = nominal)
    float touch = 0;                  // dinamica: tocar flojo suena mas oscuro, tocar fuerte abre el sonido
    float human = 0;                  // expresion: entrada desde abajo, vibrato tardio, brillo segun la fuerza y afinacion viva, nota a nota
    int shift = 0;                    // Shift Timing: -11..+11 ticks
    // efectos de insercion del canal
    int insert = 0;                   // 0 nada, 1 chorus, 2 flanger, 3 phaser, 4 tremolo, 5 autopan, 6 dimension
    float insRate = 0.35f, insDepth = 0.5f, insMix = 0.5f;
    float eqLow = 0.5f, eqMid = 0.5f, eqHigh = 0.5f;      // +-15 dB
    float volume = 0.7f, pan = 0.5f, delaySend = 0.0f, reverbSend = 0.0f;
    bool mute = false, solo = false;
    Patch();
    void engineDefaults();            // X1-X3 en su posicion neutra para el motor elegido
};

struct Note { int tick = 0, length = kTicks16, note = 60, vel = 100, raw = -1; };      // raw: el sitio que tenia antes de la correccion (-1 = no se ha corregido); no se guarda

struct Effects
{
    float delayFeedback = 0.45f, delayTone = 0.4f, delayMix = 0.7f;
    int delayDiv = 3;                 // en semicorcheas: 3 = corchea con puntillo
    int reverb = 0;                   // 0 muelles, 1 hall, 2 room, 3 plate, 4 gate
    float springDecay = 0.5f, springTone = 0.5f, springMix = 0.6f;
    float consoleHp = 0.0f, drive = 0.25f, limiter = 0.5f, master = 0.75f;
    float sirenPitch = 0.45f, sirenRate = 0.4f, sirenDepth = 0.5f; int sirenWave = 0; float sirenLevel = 0.5f;
};

struct Pattern
{
    std::string name = "Secuencia";
    int bars = 4;
    std::array<std::vector<Note>, kChannels> notes;
    int length() const { return bars * kTicksBar; }
};
struct SongStep { int pattern = 0, repeats = 1; };

struct Project
{
    std::string name = "Nuevo", style;
    double bpm = 96.0;
    int clock = 0;                    // reloj: 0 MPC60/3000, 1 SP-12/SP-1200, 2 DMX, 3 ASR-10, 4 HR-16, 5 TR-707, 6 M1
    float swing = 50.0f;              // 50-75 %
    bool swing8 = false;              // swing sobre corcheas en vez de semicorcheas
    std::array<Patch, kChannels> ch;
    std::vector<Pattern> pats { Pattern {} };
    std::vector<SongStep> song;
    Effects fx;
};

// Secuenciadores de las maquinas: resolucion, swing y valores de correccion de cada una. El de la MPC sale de su manual (96 PPQN, swing del 50 al 75 % de uno en uno). El de la DMX se
// midio con su propio sistema (2.21): 48 PPQN y swing en pasos de un tick (50 54 58 62 66 70 = 12 a 17 ticks de 24).
struct Clock { const char* name; int ppq; std::vector<int> swings; std::vector<int> steps; const char* about; };   // steps: que valores de correccion tiene, como indices de kTimingSteps
const std::vector<Clock>& clocks();
float nearestSwing (int clock, float swing);

// Timing Correct como en la MPC: 0 = off, si no el paso en ticks (1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T)
constexpr int kNumSteps = 11;
constexpr int kTimingSteps[kNumSteps] = { 1, 48, 32, 24, 16, 12, 8, 96, 64, 6, 4 };      // off, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T, 1/4, 1/4T, 1/64, 1/64T
int allowedStep (int clock, int index);                // el valor mas parecido que tiene esa maquina
int timingCorrect (int tick, int step, int length);

// swing de Roger Linn: la segunda semicorchea de cada pareja cae al 50-75 %, redondeada a ticks de 96 PPQN como el original
int swungTick (int tick, const Project& p);

// voces FM de fabrica (programadas para este instrumento)
const std::vector<FmVoice>& fmFactory();
const FmVoice* findFm (const std::string& name);
// bancos .syx: DX7 (32 voces o una) y 4 operadores (DX100 / TX81Z, 32 voces)
std::vector<FmVoice> parseFmSysex (const std::vector<uint8_t>& data);
FmVoice fmFromDx100 (const uint8_t* rom67);            // una voz tal como esta en la ROM del DX100
}
