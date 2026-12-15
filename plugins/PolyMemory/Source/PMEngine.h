#pragma once
#include <JuceHeader.h>
#include <array>
#include <map>
#include <optional>
#include <vector>

/** PolyMemory: sintetizador analogico virtual de 6 voces con la arquitectura del polifonico de 1982
    de 6 voces y 3 osciladores por voz (version "Plus" con arpegiador):
      - 3 VCO por voz (sierra / triangulo / pulso combinables, 16' 8' 4' 2', sync 2->1, VCO 3 en baja
        frecuencia y sin control de teclado), ruido, mezclador con saturacion
      - filtro escalera de 24 dB/oct ZDF con saturacion, resonancia que auto-oscila y seguimiento de teclado
      - envolventes de filtro y de volumen (Keyboard Follow, Return to Zero, Unconditional, Release)
      - LFO de 5 formas a VCO 1-2-3, anchos de pulso y filtro; Voice Modulation (VCO 3 y envolvente del filtro)
      - modos de teclado poly / mono-unisono 1-6 voces con prioridad y disparo, glide, Hold (memoria de acorde),
        arpegiador, bend programable, volumen programable, deriva analogica por voz y oversampling 2x / 4x
    Todo independiente del formato: lo usan el VST3/Standalone y el instrumento nativo de XStudio. */
namespace pm
{
    struct ParamSpec
    {
        juce::String id, name, section;
        float min = 0, max = 1, def = 0;
        juce::StringArray choices;     // conmutadores y listas (valor = indice)
        juce::String unit;
        float skewMid = 0;             // centro visual (0 = lineal)
        bool isChoice() const { return choices.size() > 0; }
    };

    const std::vector<ParamSpec>& paramSpecs();
    int paramIndex (const juce::String& id);
    int numParams();

    struct Program
    {
        juce::String name;
        std::map<juce::String, float> values;
        juce::var toVar() const;
        static Program fromVar (const juce::var&);
    };

    /** 100 programas de fabrica (00-99) programados para este motor. */
    const std::vector<Program>& factoryPrograms();

    /** 100 memorias del usuario (empiezan con los de fabrica); JSON en userApplicationData/PolyMemory. */
    class ProgramBank
    {
    public:
        static constexpr int size = 100;
        ProgramBank() { restoreFactory(); }
        static juce::File defaultFile();
        void load (const juce::File& f = defaultFile());
        bool save (const juce::File& f = defaultFile()) const;
        bool exportBank (const juce::File& f) const { return save (f); }
        bool importBank (const juce::File& f);
        const Program& get (int i) const { return progs[(size_t) juce::jlimit (0, size - 1, i)]; }
        void set (int i, const Program& p) { progs[(size_t) juce::jlimit (0, size - 1, i)] = p; }
        void restoreFactory();
    private:
        std::array<Program, size> progs;
    };

    // ======================================================================
    class Synth
    {
    public:
        static constexpr int numVoices = 6;
        Synth();
        ~Synth();
        void prepare (double sampleRate, int maxBlock);
        void reset();
        /** values: valor real de cada parametro (orden de paramSpecs()), leido al inicio de cada bloque. */
        void setValues (const float* values);
        void noteOn (int note, float velocity);
        void noteOff (int note);
        void allNotesOff();
        void sustain (bool down);
        void pitchWheel (float minus1to1) { bend = juce::jlimit (-1.0f, 1.0f, minus1to1); }
        void modWheel (float zeroTo1) { wheel = juce::jlimit (0.0f, 1.0f, zeroTo1); }
        void setTransport (double bpm, bool playing, double ppq) { hostBpm = bpm; hostPlaying = playing; hostPpq = ppq; }
        /** Suma la salida estereo en L/R. */
        void render (float* L, float* R, int n);
        int activeVoices() const { return active.load(); }
        bool idle() const { return active.load() == 0 && arpNotes.empty(); }

        // memoria de acorde (HOLD): intervalos guardados
        std::vector<int> chordIntervals() const { return chord; }
        void setChordIntervals (const std::vector<int>& c) { chord = c; }

        std::array<std::atomic<float>, numVoices> voiceLevel {};   // LEDs de voz
        std::atomic<int> lastNote { -1 };

    private:
        struct Env
        {
            int stage = 0;  // 0 reposo 1 ataque 2 caida 3 sostenido 4 liberacion
            float v = 0;
            bool releaseAfterAttack = false;
        };
        struct Voice
        {
            bool gate = false, sounding = false;
            int note = 60, key = -1;
            double pitch = 60, target = 60;          // en semitonos (glide)
            double ph[3] {};
            float tri[3] {};
            Env fenv, aenv;
            float s[4] {};                            // estados del filtro
            float drift[3] {}, driftT[3] {}, cutDrift = 0, envDrift = 1;
            float detune = 0;                         // unisono (semitonos)
            float pan = 0;
            juce::uint64 age = 0;
            float out = 0;
            juce::Random rng;
        };

        double sr = 44100.0;
        int osFactor = 2, osIndex = 1;
        int maxBlock = 512;
        std::array<Voice, numVoices> voices;
        std::vector<float> v;                         // valores actuales
        std::unique_ptr<juce::dsp::Oversampling<float>> os2, os4;
        juce::AudioBuffer<float> work, silent;
        float bend = 0, wheel = 0;
        double hostBpm = 0, hostPpq = 0; bool hostPlaying = false;
        double lfoPh = 0; float lfoSH = 0, lfoOut = 0, lfoDelayEnv = 1; double lfoDelayT = 0;
        juce::Random rng;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        float pinkB[3] {};
        float dcL = 0, dcR = 0, dcXL = 0, dcXR = 0;
        // teclado
        std::vector<int> held;                        // teclas pulsadas (orden)
        std::vector<int> sustained;
        bool sustainDown = false;
        std::vector<int> chord;                       // HOLD
        bool prevHold = false;
        // arpegiador
        std::vector<int> arpNotes;                    // notas que arpegia
        int arpIndex = -1, arpDir = 1, arpPlaying = -1;
        double arpCount = 0, arpGateOff = 0;
        bool prevArpOn = false;
        // indices cacheados
        struct Ix;
        std::unique_ptr<Ix> ix;

        float P (int i) const { return v[(size_t) i]; }
        void keyDown (int note);
        void keyUp (int note);
        void trigger (int note);
        void release (int note);
        void voiceOn (Voice&, int note, int key, bool retrig);
        void gateOff (Voice&, bool allowUnconditional);
        void monoUpdate (bool retrig);
        std::vector<int> monoNotes;                   // notas activas en modo mono (orden)
        void stepArp();
        void renderVoices (float* L, float* R, int n, int factor);
        static void envStart (Env&, bool returnToZero);
        float envTick (Env&, float a, float d, float s, float r, bool gate);
    };
}
