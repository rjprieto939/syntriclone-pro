// XS-01: motor del mini sintetizador analogico de 1982 (arquitectura del Yamaha CS01): VCO -> VCF -> VCA,
// una envolvente ADSR, un LFO y controlador de soplido. Modelo propio, sin dependencias de JUCE.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace xs01
{
enum Wave { Triangle = 0, Sawtooth, Square, NarrowPulse, Pwm };
enum Feet { F32 = 0, F16, F8, F4, WhiteNoise };

// todos los mandos en su posicion 0..1 (los interruptores en bool)
struct Params
{
    bool poly = false, lowPriority = false;
    int feet = F8, wave = Sawtooth;
    float tune = 0.5f;                       // 0..1 = -1..+1 semitono
    bool glissOn = false;  float gliss = 0.0f;
    float cutoff = 0.6f, reso = 0.1f, vcfEg = 0.3f;
    bool slope24 = false;                    // false = 12 dB (CS01), true = 24 dB (CS01 II)
    float vcaEg = 1.0f;
    float a = 0.0f, d = 0.4f, s = 0.7f, r = 0.15f;
    float pwmSpeed = -1;                       // velocidad propia de la onda PWM; negativa = la del LFO
    float lfoSpeed = 0.5f, lfoPitch = 0.0f, lfoVcf = 0.0f;
    bool modToVcf = false;                   // destino de la rueda de modulacion (VCO / VCF)
    bool breathVcf = false, breathVca = false, breathPitch = false;
    float volume = 0.7f;
    bool speaker = false;
    bool chorus = false;  float chorusMix = 0.5f;
    bool delay = false;   float delayTime = 0.4f, delayFeedback = 0.35f, delayMix = 0.3f;
};

// leyes de los mandos
float cutoffHz (float v);      // 20 Hz - 18 kHz
float lfoHz (float v);         // 0,1 - 30 Hz
float attackSeconds (float v);
float decaySeconds (float v);  // caida y relajacion

class Engine
{
public:
    static constexpr int kPoly = 4;

    void prepare (double sampleRate);
    void reset();
    void setParams (const Params& p);
    void noteOn (int note);
    void noteOff (int note);
    void sustain (bool down);
    void allNotesOff();
    void setBend (float v)   { bend = v; }     // -1..1 = +-2 semitonos
    void setMod (float v)    { mod = v; }      // 0..1
    void setBreath (float v) { breath = v; }   // 0..1
    void render (float* left, float* right, int n);
    int activeVoices() const;

private:
    struct Voice
    {
        int note = -1;
        bool gate = false, held = false;
        uint64_t age = 0;
        float pitch = 60.0f, target = 60.0f;       // en semitonos, con glissando
        double phase = 0.0;
        int stage = 0;                             // 0 parada, 1 ataque, 2 caida/sostenido, 3 relajacion
        float env = 0.0f;
        float ic1 = 0.0f, ic2 = 0.0f, lad[4] {};   // filtros
        float drift = 0.0f, driftTarget = 0.0f, offset = 0.0f;
        int driftCount = 0;
        float vca = 0.0f;
    };
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float run (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };

    void start (Voice& v, int note, bool retrigger, bool glide);
    float voiceSample (Voice& v);
    int pickMonoNote() const;
    float noise();
    float filter (Voice& v, float x, float hz);
    void effects (float& l, float& r);

    Params p;
    double rate = 44100.0, osRate = 88200.0;
    std::array<Voice, kPoly> voices {};
    std::vector<int> stack;        // notas pulsadas, la ultima al final
    std::vector<int> pedal;        // soltadas con el pedal pisado
    bool pedalDown = false;
    uint64_t counter = 0;
    float bend = 0, mod = 0, breath = 0;
    float sCut = 0.6f, sReso = 0.1f, sEg = 0.3f, sBreath = 0, sBend = 0, sMod = 0, sVol = 0.7f, sVcaEg = 1.0f, smooth = 0.002f;
    float aCoef = 1, dCoef = 1, rCoef = 1, glCoef = 1;
    double lfoPhase = 0.0, pwmPhase = 0.0;
    float lfo = 0.0f, pwm = 0.0f;
    uint32_t seed = 0x12345678u;
    // decimador (media banda de 2 x)
    std::array<float, 32> fir {};
    int firPos = 0;
    // salida
    Biquad spk[4];
    float dcX = 0, dcY = 0;
    std::vector<float> chL, dlL, dlR;
    int chPos = 0, dlPos = 0;
    double chPhase = 0, wowPhase = 0;
    float chLpL = 0, chLpR = 0, dlLpL = 0, dlLpR = 0, sDelay = 0.3f, sCh = 0, sDl = 0, sSpk = 0;
};
} // namespace xs01
