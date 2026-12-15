#pragma once
#include "seq/Instruments.h"

/** Sintetizadores nativos con parametros genericos (editor automatico, preajustes, guardado y
    automatizacion): FM de 4 operadores (estilo DX100), Pluck (cuerda pulsada) y Bajo 303. */
namespace syntri::seq
{
    struct SynthParamInfo
    {
        juce::String id, name, unit;
        float min = 0, max = 1, def = 0;
        juce::StringArray choices;   // si no esta vacio: seleccion (valor = indice)
        float skewMid = 0;           // centro visual del control (0 = lineal)
        int decimals = 2;
        juce::String group;          // seccion del editor (p. ej. "OP1", "Filtro")
    };

    struct SynthPresetValues { juce::String name; std::vector<std::pair<juce::String, float>> values; };

    /** Base: parametros atomicos (se leen en el hilo de audio sin bloqueos). */
    class ParamInstrument : public Instrument
    {
    public:
        static constexpr int maxParams = 128;
        virtual juce::String getTypeId() const = 0;
        virtual const std::vector<SynthParamInfo>& getParamInfo() const = 0;
        virtual std::vector<SynthPresetValues> getPresets() const = 0;

        int numParams() const { return (int) getParamInfo().size(); }
        int indexOf (const juce::String& id) const;
        float get (int i) const noexcept { return values[(size_t) i].load (std::memory_order_relaxed); }
        float get (const juce::String& id) const { const int i = indexOf (id); return i >= 0 ? get (i) : 0.0f; }
        void set (int i, float v);
        void set (const juce::String& id, float v) { const int i = indexOf (id); if (i >= 0) set (i, v); }
        void resetToDefaults();
        bool applyPreset (const juce::String& name);
        juce::String presetName { "Init" };

        /** Presets de fabrica + presets propios del usuario (guardados en disco, prefijo "Mio: "). */
        std::vector<SynthPresetValues> allPresets() const;
        /** Guarda los valores actuales como preset propio. Devuelve el nombre final ("Mio: ..."). */
        juce::String saveUserPreset (const juce::String& name);
        bool deleteUserPreset (const juce::String& name);
        static bool isUserPreset (const juce::String& name) { return name.startsWith (userPrefix()); }
        static juce::String userPrefix() { return "Mio: "; }
        /** Carpeta de presets propios de un tipo de instrumento (se puede cambiar para las pruebas). */
        static juce::File userPresetDir (const juce::String& typeId);
        static juce::File& presetRootOverride() { static juce::File f; return f; }
        void pitchBend (float semis) override { bendSemis = semis; }
        bool isIdle() const override { return getActiveVoices() == 0; }
        void controller (int cc, int value) override { if (cc == 1) modWheel = (float) value / 127.0f; }

    protected:
        std::atomic<float> bendSemis { 0.0f }, modWheel { 0.0f };
        double bendRatio() const { return std::pow (2.0, (double) bendSemis.load() / 12.0); }
        void initParams() { resetToDefaults(); }
        std::array<std::atomic<float>, maxParams> values {};
    };

    // ======================================================================
    /** FM de 4 operadores, 8 algoritmos, realimentacion en el operador 4 (estilo Yamaha DX100 / TX81Z). */
    class FMSynth : public ParamInstrument
    {
    public:
        FMSynth();
        juce::String getTypeName() const override { return "FM 4-OP"; }
        juce::String getTypeId() const override { return "fm4"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }
        static juce::StringArray algorithmNames();

    private:
        struct Env { int stage = 0; float v = 0; };   // 0 idle 1 att 2 dec 3 sus 4 rel
        struct Voice
        {
            bool on = false, held = false;
            int note = 0;
            float vel = 0;
            double freq = 440, target = 440;
            double ph[4] {};
            float out[4] {}, fb1 = 0, fb2 = 0;
            Env env[4];
            juce::uint64 age = 0;
        };
        std::array<Voice, 8> voices;
        double sr = 44100.0, lfo = 0;
        juce::uint64 counter = 0;
        std::atomic<int> active { 0 };
        int lastMonoNote = -1;
    };

    // ======================================================================
    /** Pluck: cuerda pulsada (Karplus-Strong extendido) al estilo del "Pluck!" de FL Studio. */
    class PluckSynth : public ParamInstrument
    {
    public:
        PluckSynth();
        juce::String getTypeName() const override { return "Pluck"; }
        juce::String getTypeId() const override { return "pluck"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }

    private:
        struct Str
        {
            std::vector<float> line;
            int pos = 0;
            double len = 100;
            float last = 0, apState = 0, apCoef = 0;
        };
        struct Voice
        {
            bool on = false, held = false;
            int note = 0;
            float vel = 0, rel = 1.0f, energy = 0;
            Str s[2];
            float bodyL = 0, bodyR = 0;
            int silent = 0;
            juce::uint64 age = 0;
        };
        std::array<Voice, 12> voices;
        double sr = 44100.0;
        juce::uint64 counter = 0;
        juce::Random rng;
        std::atomic<int> active { 0 };
    };

    // ======================================================================
    /** Bajo 303: oscilador sierra/cuadrada, filtro escalera de 4 polos resonante, envolvente de
        decaimiento, acento (velocidad >= 100), slide (legato), distorsion y sub-oscilador para subs. */
    class Bass303 : public ParamInstrument
    {
    public:
        Bass303();
        juce::String getTypeName() const override { return "Bajo 303"; }
        juce::String getTypeId() const override { return "bass303"; }
        const std::vector<SynthParamInfo>& getParamInfo() const override;
        std::vector<SynthPresetValues> getPresets() const override;
        void prepare (double rate, int) override { sr = rate; allNotesOff(); }
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>&, int start, int n) override;
        int getActiveVoices() const override { return active.load(); }

    private:
        /** Una voz completa de la 303 (oscilador, filtro escalera y envolventes). En MONO solo suena la
            voz 0 (con slide y legato, como la original); en POLIFONICO cada nota toma una voz. */
        struct Voice
        {
            double phase = 0, subPhase = 0, freq = 110, targetFreq = 110;
            float amp = 0, ampTarget = 1, fenv = 0, accentEnv = 0, z[4] {};
            bool gate = false, accent = false;
            int note = -1;
            juce::uint64 age = 0;
            bool sounding() const { return gate || amp > 1.0e-5f; }
        };
        static constexpr int maxVoices = 8;
        std::array<Voice, maxVoices> voices;
        double sr = 44100.0;
        std::vector<int> held;
        juce::uint64 counter = 0;
        bool wasPoly = false;
        std::atomic<int> active { 0 };
        bool isPoly() const { return get ("poly") >= 0.5f; }
        void renderVoice (Voice&, float* L, float* R, int n);
        void syncMode();
    };

    /** Crea un sinte nativo a partir de su identificador ("fm4", "pluck", "bass303"). */
    std::unique_ptr<ParamInstrument> createNativeSynth (const juce::String& typeId);
    juce::StringArray nativeSynthIds();
    juce::String nativeSynthName (const juce::String& typeId);
}
