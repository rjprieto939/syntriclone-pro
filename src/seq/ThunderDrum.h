#pragma once
#include "seq/NativeSynths.h"

/** TRUENO DS-4: sintetizador de percusion de 4 voces con secuenciador propio, recreacion de la
    arquitectura de la Perkons HD-01 (estilo, diseno propio): cada voz tiene 3 algoritmos x 3 modos
    (fold drum, wavetable drum, simple / complex drum, resonant drums, slap, karplus, noise hat,
    noise/tone, acoustic hats), TUNE, DECAY (al maximo: drone), PARAM 1/2, filtro HP/BP/LP, DRIVE,
    FX SEND y LEVEL; delay BBD emulado (TIME, FEEDBACK, SHORT/LONG, COLOUR, LFO), compresor y
    secuenciador de 4 pistas con DIVIDE/MULTIPLY, GROOVE, PLAY MODE, SHUFFLE, LAST STEP, acentos,
    RATCHET, ODDS, PROB, parameter locks, grabacion de movimientos, LFO con matriz de modulacion,
    64 patrones y 64 kits. Tambien se dispara con notas: Do, Do#, Re, Re# = voces 1-4. */
namespace syntri::seq
{
    class ThunderDrum : public ParamInstrument
    {
    public:
        static constexpr int numVoices = 4, numSteps = 16, numVoiceParams = 11, numSlots = 64;
        enum VP { tune = 0, decay, p1, p2, cutoff, drive, fxSend, level, algo, mode, vcf };   // orden de los parametros de voz
        enum ModDest { mTune = 0, mDecay, mP1, mP2, mVcf, mDrive, mFx, mLvl };

        struct Step
        {
            bool on = false, accent = false;
            int ratchet = 1;                 // 1 = sin repeticiones, 2..5
            int odds = 0;                    // 0 ninguno; 1..4 = 1/2,1/3,1/4,1/8 (ODDS1); 5..8 = 2/3,3/4,4/5,7/8 (ODDS2)
            int prob = 100;                  // 10, 25, 50, 90, 100
            std::array<float, numVoiceParams> lock;   // NaN = sin parameter lock
            Step() { lock.fill (std::numeric_limits<float>::quiet_NaN()); }
        };
        struct Track
        {
            std::array<Step, numSteps> steps {};
            int last = 16;                   // ultimo paso (1..16)
            int rate = 4;                    // 0 ÷8, 1 ÷4, 2 ÷2, 3 ÷4/3, 4 x1, 5 x2, 6 x3/2, 7 x4
            int groove = 0;                  // 0 ninguno, 1 A, 2 B, 3 C, 4 RND
            int playMode = 0;                // 0 FWD, 1 BWD, 2 PP, 3 RND
            int shuffle = 0;                 // 0..15
            std::array<float, 8> modDepth {};   // profundidad del LFO por destino (0..0.8)
            bool muted = false;
        };
        struct Pattern { std::array<Track, numVoices> tracks {}; bool used = false; };

        ThunderDrum();
        juce::String getTypeName() const override { return "TRUENO DS-4"; }
        juce::String getTypeId() const override { return "thunder"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int) override {}
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        void setTempo (double b) override { bpm = juce::jlimit (20.0, 420.0, b); }
        void setTransport (bool playing, double beat) override;
        bool isIdle() const override { return false; }
        int getActiveVoices() const override;
        juce::String getExtraState() const override;
        void setExtraState (const juce::String&) override;

        // ---- acceso del panel (hilo de mensajes; el secuenciador se protege con un spinlock)
        Pattern getPattern() const;
        void setPattern (const Pattern&);
        void editTrack (int voice, const std::function<void (Track&)>& f);
        int currentStep (int voice) const { return playStep[(size_t) voice].load(); }
        float voiceMeter (int voice) const { return meters[(size_t) voice].load(); }
        float lfoValue() const { return lfoOut.load(); }
        bool isRunning() const { return running.load(); }
        /** PLAY/STOP propio (cuando la cancion del DAW esta parada) y RESET. */
        void setStandalonePlay (bool on);
        bool standalonePlaying() const { return standalone.load(); }
        void resetSequencer() { resetRequest = true; }
        /** Dispara una voz a mano (teclas de voz). */
        void triggerVoice (int voice, float velocity = 1.0f);
        /** Fill: mientras se mantiene, la voz se repite a la densidad indicada (x1..x4). */
        void setFill (int voice, int density) { fill[(size_t) voice] = density; }
        /** Grabacion de movimientos (REC): el parametro tocado se guarda como lock en el paso que suena. */
        std::atomic<bool> recordMoves { false };
        void recordMove (int voice, int vp, float value);
        // patrones y kits
        void savePatternSlot (int slot);
        bool loadPatternSlot (int slot);
        void clearPatternSlot (int slot);
        bool patternSlotUsed (int slot) const;
        void saveKitSlot (int slot);
        bool loadKitSlot (int slot);
        void clearKitSlot (int slot);
        bool kitSlotUsed (int slot) const;
        int currentPatternSlot = -1, currentKitSlot = -1;
        static juce::String paramId (int voice, int vp) { return "v" + juce::String (voice + 1) + "_" + vpIds()[vp]; }
        static const juce::StringArray& vpIds();
        static juce::String algoName (int voice, int algo);
        static juce::String modeName (int voice, int algo, int mode);
        static juce::String p1Name (int voice, int algo);
        static juce::String p2Name (int voice, int algo);

    private:
        struct Voice
        {
            double ph = 0, ph2 = 0, freq = 100;
            float amp = 0, pitchEnv = 0, vel = 1, transient = 0, attackEnv = 1;
            int trig = 0;   // cuenta de disparos
            float s1 = 0, s2 = 0;   // filtro
            std::vector<float> ks;  // karplus
            int ksPos = 0;
            float ksLast = 0;
            float res1a = 0, res1b = 0, res2a = 0, res2b = 0;   // resonadores
            float held = 0; double holdPh = 0;
            std::array<double, 6> mph {};
            juce::uint32 lfsr = 0xACE1u;
            float slapT = 0, verb = 0;
            int sampPos = 0;
            float crush = 0, crushPh = 0;
            std::array<float, numVoiceParams> p {};   // parametros vigentes (con locks)
            bool active = false;
        };
        std::array<Voice, numVoices> voices;
        double sr = 44100.0, bpm = 120.0;
        // secuenciador
        Pattern pat;
        mutable juce::SpinLock patLock;
        std::array<Pattern, numSlots> patterns;
        std::array<std::vector<float>, numSlots> kits;
        std::array<double, numVoices> trackPhase {};
        std::array<int, numVoices> trackStep {}, passCount {}, ppDir {};
        std::array<std::atomic<int>, numVoices> playStep {};
        std::array<std::atomic<float>, numVoices> meters {};
        std::array<std::atomic<int>, numVoices> fill {};
        std::array<double, numVoices> fillPhase {};
        struct Pending { int voice; double atBeat; float vel; int stepIndex; };
        std::vector<Pending> pending;
        std::atomic<bool> running { false }, standalone { false }, hostPlaying { false }, resetRequest { false };
        double beatPos = 0, hostBeat = 0;
        bool hostBeatNew = false;
        juce::Random rng;
        // LFO de modulacion y BBD
        double lfoPh = 0;
        float lfoHold = 0;
        std::atomic<float> lfoOut { 0 };
        std::vector<float> bbdL, bbdR;
        int bbdPos = 0;
        float bbdLp = 0, bbdLpR = 0, compEnv = 0, bbdTimeSmooth = 0.2f;
        double bbdLfo = 0;
        std::array<std::vector<float>, 3> hatSamples;
        std::vector<std::array<float, 2048>> wavetables;

        void stepClock (int n);
        void fireStep (int v, int stepIndex, double atBeat);
        void startVoice (int v, float vel, const std::array<float, numVoiceParams>* locks);
        float voiceSample (int v, float modTune, float modDecay, float modP1, float modP2);
        float paramFor (int v, int vp) const;
        void buildTables();
    };
}
