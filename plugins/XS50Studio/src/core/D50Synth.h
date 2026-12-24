// XS-50: motor de sintesis lineal propio con la arquitectura del D-50 (2 tonos x 2 parciales, 7 estructuras
// con modulador en anillo, TVF, TVA, P-ENV, 3 LFO, EQ, chorus y reverb), con los PCM de las ROM del usuario.
#pragma once

#include "D50Data.h"

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace xs50
{
class Synth
{
public:
    static constexpr int kMaxToneVoices = 32;   // 32 parciales del chip: 16 notas en Whole, 8 en Dual

    void setRom (const PcmRom* r) { rom = r; }
    void prepare (double sampleRate);
    Patch& patch() { return current; }
    const Patch& patch() const { return current; }
    void setPatch (const Patch& p) { current = p; }

    void noteOn (int channel, int key, int velocity);
    void noteOff (int channel, int key);
    void sustain (bool down);
    void setBend (float v) { bend = v; }              // -1..1
    void setModWheel (float v) { modWheel = v; }      // 0..1 (palanca hacia delante)
    void setAftertouch (float v) { after = v; }       // 0..1
    void setVolume (float v) { masterVolume = v; }    // 0..1
    void allNotesOff();
    void panic();

    bool portamentoOn = false;
    bool chaseOn = false;
    float masterTune = 0.0f;                          // semitonos
    int separateChannel = 1;                          // modo Separate: canal del tono superior (1-16)
    int basicChannel = 0;                             // 0 = omni

    void render (float* left, float* right, int numSamples);
    int activeNotes() const;
    // para el panel: nivel aproximado de cada tono
    float meter[2] {};

private:
    struct Env
    {
        int stage = 6;        // 0-3 subida por los niveles, 4 sostenido, 5 soltando, 6 fin
        float level = 0.0f, target = 0.0f, step = 0.0f;
        int remaining = 0;
    };
    struct Partial
    {
        bool on = false, pcm = false, finished = false;
        double phase = 0.0, pos = 0.0;
        float ic1 = 0.0f, ic2 = 0.0f;           // estado del filtro
        Env tva, tvf;
        float amp = 0.0f, ampTarget = 0.0f, cutoff = 0.5f, reso = 0.7f, inc = 0.0f, pw = 0.5f;
        float last = 0.0f;
        float lfoDelayGain = 0.0f;
    };
    struct ToneVoice
    {
        bool active = false, upper = true, held = false, releasing = false, sustained = false;
        int key = 60, channel = 0, velocity = 100;
        uint64_t age = 0;
        float pitch = 60.0f, pitchTarget = 60.0f;   // con portamento
        Partial p[2];
        Env penv;
        float penvValue = 0.0f;
        double lfoPhase = 0.0;                      // LFO-1 con KEY
        int samplesSinceOn = 0;
        int chaseDelay = 0;                         // muestras hasta empezar (Chase)
    };
    struct Tone
    {
        double lfoPhase[3] {}, lfoValue[3] {}, rnd[3] {};
        // EQ (biquads) y chorus
        float eqL[2][4] {}, eqR[2][4] {};
        float b0[2] {}, b1[2] {}, b2[2] {}, a1[2] {}, a2[2] {};
        int eqKey = -1;
        std::vector<float> cbuf;
        int cpos = 0;
        double cphase = 0.0;
        float cfb = 0.0f;
    };

    void startPartial (ToneVoice& v, int idx, int block, int commonBlock, bool pcm);
    void triggerEnv (Env& e, const float levels[], const float times[], int nSeg);
    void releaseEnv (Env& e, float endLevel, float time);
    float tickEnv (Env& e, const float levels[], const float times[], int nSeg, int samples);
    void controlVoice (ToneVoice& v, int samples);
    float lfo (const Tone& t, int which) const { return (float) t.lfoValue[which]; }
    ToneVoice* allocate (bool upper);
    void startNote (bool upper, int channel, int key, int velocity, int delay);
    void updateTone (Tone& t, int commonBlock, int samples);
    void processEffects (int tone, float* l, float* r, int n);
    void reverbProcess (float* l, float* r, int n);
    void setupReverb();

    const PcmRom* rom = nullptr;
    Patch current;
    double rate = 44100.0;
    std::array<ToneVoice, kMaxToneVoices> voices {};
    Tone tones[2];
    uint64_t ageCounter = 0;
    bool sustainDown = false;
    float bend = 0.0f, modWheel = 0.0f, after = 0.0f, masterVolume = 1.0f;
    int monoKeys[2][16] {};
    int monoCount[2] {};
    std::vector<float> toneBuf[2][2];
    // reverb
    struct Comb { std::vector<float> b; int pos = 0; float store = 0.0f; };
    Comb fdn[8];
    std::vector<float> preL, preR, dl, dr;
    int prePos = 0, dPos = 0, reverbTypeBuilt = -1;
    float fdnGain = 0.8f, fdnDamp = 0.3f, gateLen = 0.0f, gateEnv = 0.0f;
    int preDelay = 0, delayL = 0, delayR = 0;
    float delayFb = 0.0f;
    int reverbKind = 0;   // 0 sala, 1 eco, 2 eco cruzado, 3 puerta, 4 puerta al reves
    std::minstd_rand rng { 12345 };
};

// Banco propio de 64 patches (disenos originales del XS-50; los de fabrica se cargan con un .syx)
std::vector<Patch> factoryBank();
std::vector<Patch> kingstonBells();      // campanas y metales de cuatro parciales
} // namespace xs50
