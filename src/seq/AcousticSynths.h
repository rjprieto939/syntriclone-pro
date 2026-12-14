#pragma once
#include "seq/NativeSynths.h"

/** Instrumentos acusticos sintetizados (sin muestras de nadie: todo es sintesis escrita aqui):
    - Cuerdas (pulsadas): guitarras de nylon / acero / electricas, bajos, contrabajo pizzicato,
      tres, cuatro y requinto (cuerdas dobles). Modelo de cuerda (Karplus-Strong extendido) + cuerpo.
    - Arco: seccion de cuerdas frotadas (ensemble, staccato, legato lento, solistas).
    - Vientos: metales (trompeta, trombon, trompas, secciones), saxo, flauta, acordeon, bandoneon, armonica.
    - Karate: efectos de pelea (golpes, barridos, espadas, gritos).
    - Percusion: congas, bongos, timbales, tambora, surdo, panderos de plena, barriles de bomba,
      djembe, claves, campana, agogo, maracas, guiro, guira, chekere, pandereta, steel drum y cajon.
      Las notas Do4 / Re4 / Mi4 / Fa4 (60 / 62 / 64 / 65) son los cuatro golpes de cada instrumento
      (abierto, slap / aro, grave y apagado); el steel drum es melodico. */
namespace syntri::seq
{
    struct Biq
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process (float x) noexcept { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() noexcept { z1 = z2 = 0; }
        void peak (double sr, double f, double q, double db);
        void lowpass (double sr, double f, double q = 0.707);
        void highpass (double sr, double f, double q = 0.707);
        void bandpass (double sr, double f, double q);
    };

    // ======================================================================
    class CuerdasSynth : public ParamInstrument
    {
    public:
        CuerdasSynth();
        juce::String getTypeName() const override { return "Cuerdas (pulsadas)"; }
        juce::String getTypeId() const override { return "cuerdas"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); lastModel = -1; }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }

    private:
        static constexpr int lineLen = 8192;
        struct Str
        {
            std::vector<float> line, exc;
            int w = 0, excLen = 0, excPos = 0;
            double delay = 100, target = 100;
            float lp = 0, dcx = 0, dcy = 0, pan = 0;
        };
        struct Voice
        {
            bool on = false, held = false, released = false;
            int note = 0;
            float vel = 0, level = 0, silent = 0;
            juce::uint64 age = 0;
            Str s[2];
        };
        std::array<Voice, 8> voices;
        double sr = 44100.0, lastFreq = 0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        int lastModel = -1;
        Biq body[2][3], amp[2][3];
        juce::Random rnd;
        void setupModel (int model);
    };

    // ======================================================================
    class ArcoSynth : public ParamInstrument
    {
    public:
        ArcoSynth();
        juce::String getTypeName() const override { return "Arco (cuerdas frotadas)"; }
        juce::String getTypeId() const override { return "arco"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }

    private:
        static constexpr int maxPlayers = 6;
        struct Voice
        {
            bool on = false, held = false;
            int note = 0;
            float vel = 0, env = 0, t = 0;
            double freq = 440;
            double ph[maxPlayers] {}, vph[maxPlayers] {};
            float s1L = 0, s2L = 0, s1R = 0, s2R = 0, s3L = 0, s4L = 0, s3R = 0, s4R = 0, nz = 0;
            juce::uint64 age = 0;
        };
        std::array<Voice, 10> voices;
        double sr = 44100.0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        Biq body[2][3];
        juce::Random rnd;
    };

    // ======================================================================
    class VientosSynth : public ParamInstrument
    {
    public:
        VientosSynth();
        juce::String getTypeName() const override { return "Vientos (metales, saxo, acordeon)"; }
        juce::String getTypeId() const override { return "vientos"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); lastModel = -1; }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }

    private:
        static constexpr int maxPlayers = 4;
        struct Voice
        {
            bool on = false, held = false;
            int note = 0;
            float vel = 0, env = 0, t = 0;
            double freq = 440;
            double ph[maxPlayers][3] {};
            float lp1[maxPlayers] {}, lp2[maxPlayers] {}, nz = 0, nz2 = 0;
            float delay[maxPlayers] {};   // entrada escalonada de cada musico de la seccion
            juce::uint64 age = 0;
        };
        std::array<Voice, 8> voices;
        double sr = 44100.0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        int lastModel = -1;
        Biq form[2][3];
        juce::Random rnd;
        void setupModel (int model);
    };

    // ======================================================================
    class PercusSynth : public ParamInstrument
    {
    public:
        PercusSynth();
        juce::String getTypeName() const override { return "Percusion (latina y del mundo)"; }
        juce::String getTypeId() const override { return "percus"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int) override {}
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }
        static juce::StringArray modelNames();
        /** Nombre del golpe (0..3) del instrumento elegido, para el editor y el piano roll. */
        static juce::String strokeName (int model, int stroke);

        struct Mode { float ratio = 1, amp = 0, decay = 0.1f; };
        struct Stroke
        {
            float f0 = 200;
            Mode modes[4];
            float bend = 0, bendTau = 0.01f;            // caida de afinacion al golpear (semitonos)
            float nAmp = 0, nFreq = 2000, nQ = 1, nDecay = 0.03f;
            float scrape = 0, scrapeDur = 0;            // guiro / guira: frecuencia del raspado (Hz) y duracion
            float shake = 0;                            // maracas: ataque suave (s)
            float gain = 1, pan = 0;
        };
        static Stroke strokeFor (int model, int stroke);

    private:
        struct Voice
        {
            bool on = false;
            Stroke st;
            float t = 0, vel = 0, freqMul = 1, life = 0;
            double ph[4] {};
            float m[4] {}, mk[4] {}, n = 0, nk = 0;
            Biq bp;
            int choke = -1;
            juce::uint64 age = 0;
        };
        std::array<Voice, 16> voices;
        double sr = 44100.0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        float lpL = 0, lpR = 0;
        juce::Random rnd;
    };

    // ======================================================================
    /** KARATE: efectos de pelea sintetizados (estilo peliculas de artes marciales), uno por tecla
        desde Do3: punetazos, patadas, bofetada, golpe al cuerpo, bloqueo, barridos de aire, espada,
        choque de espadas, nunchaku, caida, gritos (kiai, ha), impacto de cine y gong. Otras octavas
        repiten los sonidos mas graves o mas agudos. */
    class KarateSynth : public ParamInstrument
    {
    public:
        KarateSynth();
        juce::String getTypeName() const override { return "KARATE (efectos de pelea)"; }
        juce::String getTypeId() const override { return "karate"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int) override {}
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }
        static juce::StringArray soundNames();

    private:
        struct Voice
        {
            bool on = false;
            int type = 0;
            float t = 0, dur = 1, vel = 1, pm = 1, pan = 0, seed = 0;
            double ph[6] {};
            float lp[4] {};
            Biq f[3];
            int counter = 0;
            juce::uint64 age = 0;
        };
        std::array<Voice, 12> voices;
        double sr = 44100.0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        juce::Random rnd;
        float renderVoice (Voice&);
    };

    std::unique_ptr<ParamInstrument> createAcousticSynth (const juce::String& typeId);
    juce::StringArray acousticSynthIds();
    juce::String acousticSynthName (const juce::String& typeId);
}
