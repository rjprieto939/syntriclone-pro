#pragma once
#include "seq/NativeSynths.h"

/** Mas instrumentos nativos (sonido propio, sintetizado; no usan muestras de otros fabricantes):
    - HybridSynth: motor de dos capas + filtro + efectos, con dos personalidades:
        "ws"  Workstation (estilo teclados de los 90/2000: pianos, cuerdas, pads, metales, coros...)
        "la"  Sinte LA (estilo D-50: transitorio de ataque + capa sintetica, chorus y reverb)
    - DrumMachine: cajas de ritmos analogicas/digitales sintetizadas "dm808", "dm909", "dm707". */
namespace syntri::seq
{
    class HybridSynth : public ParamInstrument
    {
    public:
        explicit HybridSynth (bool laMode);
        juce::String getTypeName() const override { return la ? "Sinte LA" : "Workstation"; }
        juce::String getTypeId() const override { return la ? "la" : "ws"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int maxBlock) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }
        bool isIdle() const override { return active.load() == 0 && silentSamples > sr * 0.25; } // colas de chorus/reverb agotadas
        /** Nombres de las formas de onda / generadores de cada capa. */
        static juce::StringArray generatorNames();

    private:
        struct Svf { float ic1 = 0, ic2 = 0; };
        struct Layer
        {
            double ph[7] {};        // fases (supersaw usa 7)
            double modPh = 0;       // modulador FM
            float formA[2] {}, formB[2] {}; // estados de formantes (coro)
            float lvl = 1.0f;       // envolvente propia de la capa (decaimiento)
            float noiseLp = 0;
        };
        struct Voice
        {
            bool on = false, held = false;
            int note = 0;
            float vel = 0;
            double freq = 440;
            Layer layer[2];
            float amp = 0, fenv = 0;
            int ampStage = 0, fStage = 0; // 1 A, 2 D, 3 S, 4 R, 0 libre
            Svf filt[2];
            float panA = 0, panB = 0;
            juce::uint64 age = 0;
            juce::uint64 t = 0;
        };
        const bool la;
        std::array<Voice, 16> voices;
        double sr = 44100.0, lfoPh = 0;
        juce::uint64 counter = 0;
        juce::Random rng;
        std::atomic<int> active { 0 };
        // efectos
        std::vector<float> chorusBuf[2];
        int chorusPos = 0;
        double chorusPh = 0;
        juce::Reverb reverb;
        std::vector<float> wetL, wetR;
        double silentSamples = 1.0e9;
        float renderLayer (Voice&, int li, int gen, double f, float timbre, float detune);
    };

    // ======================================================================
    class DrumMachine : public ParamInstrument
    {
    public:
        enum Model { m808 = 0, m909 = 1, m707 = 2 };
        enum Drum { kick, rim, snare, clap, lowTom, midTom, hiTom, closedHat, openHat, crash, ride, cowbell, claves, maracas, tamb, congaLow, congaHi, numDrums };

        explicit DrumMachine (Model);
        juce::String getTypeName() const override;
        juce::String getTypeId() const override;
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int) override {}
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }

        static int drumForNote (int note);
        /** Sonido de una tecla segun el mapa elegido (0 = por octava, 1 = General MIDI). Las notas 0-15 son los 16 pads. */
        static int drumForKey (int note, int keymap);
        static int noteForDrum (int drum);
        static juce::String drumName (int drum);
        /** Orden de los sonidos al cargar el kit en 16 pads (A01 = bombo, A02 = caja...). */
        static std::array<int, 16> padLayout();
        /** Renderiza un golpe aislado (para cargarlo en un pad de la MPC). */
        juce::AudioBuffer<float> renderHit (int drum, double rate, int velocity = 110);
        Model getModel() const noexcept { return model; }

    private:
        struct Svf { float ic1 = 0, ic2 = 0; float process (float x, float g, float k, int mode); };
        struct Hit
        {
            bool on = false;
            float vel = 1;
            juce::uint64 t = 0;
            double ph[6] {};
            Svf f1, f2;
            float hp = 0, lpState = 0, choke = 1.0f;
            float crushHold = 0; int crushCount = 0;
        };
        const Model model;
        std::array<Hit, numDrums> hits;
        double sr = 44100.0;
        juce::Random rng { 0x909 };
        std::atomic<int> active { 0 };
        float renderDrum (int drum, Hit&);
    };

    // ======================================================================
    /** Monofonico analogico modelado sobre la arquitectura publicada del Yamaha CS-01:
        VCO (32'/16'/8'/4', sierra/cuadrada/pulso/PWM) con deriva analogica, glissando, VCF resonante
        de 12 dB/oct con saturacion tipo OTA, VCA, EG ADSR con curvas RC, LFO a VCO/VCF/PWM,
        pitch bend, rueda de modulacion y controlador de soplido (CC2) al VCF y al VCA. */
    class CS01Synth : public ParamInstrument
    {
    public:
        CS01Synth();
        juce::String getTypeName() const override { return "Mono CS-01"; }
        juce::String getTypeId() const override { return "cs01"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return gate || env > 1.0e-4f ? 1 : 0; }
        void controller (int cc, int value) override
        {
            if (cc == 2) breath = (float) value / 127.0f;
            ParamInstrument::controller (cc, value);
        }

    private:
        double sr = 44100.0, phase = 0, freq = 220, target = 220, lfoPh = 0, drift = 0, driftTarget = 0;
        float env = 0, ic1 = 0, ic2 = 0, dcState = 0, shValue = 0;
        int stage = 0;                // 1 ataque 2 decaimiento/sostenido 3 relajacion 0 libre
        bool gate = false;
        std::vector<std::pair<int, int>> held; // (nota, transposicion)
        std::atomic<float> breath { 1.0f };
        juce::Random rng { 0xC501 };
        int driftCount = 0;
        float vel = 1.0f;
    };

    /** Todos los instrumentos nativos (incluidos los de NativeSynths.h). */
    std::unique_ptr<ParamInstrument> createExtraSynth (const juce::String& typeId);
    juce::StringArray extraSynthIds();
    juce::String extraSynthName (const juce::String& typeId);
}
