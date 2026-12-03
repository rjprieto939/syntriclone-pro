#pragma once
#include "seq/MpcEngine.h"

namespace syntri::seq
{
    /** Instrumento de un canal del Channel Rack (sampler de pads, sinte o VSTi). */
    class Instrument
    {
    public:
        virtual ~Instrument() = default;
        virtual juce::String getTypeName() const = 0;
        virtual void prepare (double deviceRate, int maxBlock) = 0;
        virtual void noteOn (int note, int velocity, int tuneSemis = 0) = 0;
        virtual void noteOff (int note) = 0;
        virtual void allNotesOff() = 0;
        /** Suma su salida estereo en out[start, start+n). */
        virtual void render (juce::AudioBuffer<float>& out, int start, int n) = 0;
        virtual void setEngine (const EngineSpec&) {}
        /** Tempo actual (para arpegiadores y ecos sincronizados). */
        virtual void setTempo (double /*bpm*/) {}
        virtual int getActiveVoices() const { return 0; }
        /** Sin nada sonando (ni colas de efectos): el secuenciador puede saltarse su render para ahorrar CPU.
            Por defecto no (los VSTi pueden sonar sin notas). */
        virtual bool isIdle() const { return false; }
        /** Pitch bend en semitonos (+-rango) desde la rueda/joystick del controlador. */
        virtual void pitchBend (float /*semis*/) {}
        /** Control continuo del teclado (CC1 = modulacion, etc.). El sustain (CC64) lo resuelve el secuenciador. */
        virtual void controller (int /*cc*/, int /*value*/) {}
    };

    /** Un pad: muestra (original y convertida al motor) y sus parametros de sonido. */
    struct Pad
    {
        juce::String name;
        std::shared_ptr<const juce::AudioBuffer<float>> original; // como se cargo
        double originalRate = 44100.0;
        std::shared_ptr<const juce::AudioBuffer<float>> engineData; // pasada por el convertidor del motor
        double engineRate = 44100.0;
        float tune = 0.0f;          // semitonos
        float level = 1.0f;         // 0..1
        float pan = 0.0f;           // -1..1
        float attackMs = 0.0f, decayMs = 0.0f; // decay 0 = hasta el final
        bool oneShot = true;        // ONE SHOT / NOTE ON (como la MPC)
        int muteGroup = 0;          // 0 = ninguno; 1..32 (p. ej. charles abierto/cerrado)
        bool poly = true;           // POLY / MONO
        float cutoff = 20000.0f, resonance = 0.0f, filterEnv = 0.0f, velToFilter = 0.0f; // solo modelo 3000 / moderno
        float velToLevel = 1.0f;
        juce::String sourcePath;    // archivo de origen (vacio = kit sintetizado)
        bool hasSound() const { return engineData != nullptr && engineData->getNumSamples() > 0; }
    };

    /** Sampler de 64 pads (bancos A-D x 16) con el motor seleccionado. Notas 36..99 = A01..D16. */
    class PadSampler : public Instrument
    {
    public:
        static constexpr int numPads = 64;
        static constexpr int baseNote = 36;

        PadSampler();
        juce::String getTypeName() const override { return "Sampler de pads"; }
        void prepare (double deviceRate, int maxBlock) override;
        void noteOn (int note, int velocity, int tuneSemis = 0) override;
        void noteOff (int note) override;
        void allNotesOff() override;
        void render (juce::AudioBuffer<float>& out, int start, int n) override;
        void setEngine (const EngineSpec&) override;
        int getActiveVoices() const override { return activeVoices.load(); }
        bool isIdle() const override { return activeVoices.load() == 0; }
        /** Mixer de pads (MPC): mute / solo por pad. */
        std::array<std::atomic<bool>, 64> padMute {}, padSolo {};

        /** Carga una muestra en un pad (se convierte con la cadena del motor). Hilo de mensajes. */
        void setPadSample (int pad, juce::AudioBuffer<float> data, double rate, const juce::String& name);
        Pad getPad (int pad) const;
        void setPad (int pad, const Pad& p);
        const EngineSpec& getEngine() const noexcept { return spec; }
        void loadDefaultKit();

    private:
        struct Voice
        {
            bool active = false;
            int pad = -1, note = 0;
            std::shared_ptr<const juce::AudioBuffer<float>> data;
            double pos = 0.0, inc = 1.0;
            float gainL = 1, gainR = 1, env = 0, envTarget = 1, attackStep = 1, decayMul = 1;
            bool releasing = false, attacking = false;
            float releaseMul = 0.999f;
            VoiceFilter filter[2];
            bool useFilter = false;
            juce::uint64 age = 0;
        };

        std::array<Pad, numPads> pads;
        std::vector<Voice> voices;
        EngineSpec spec = getSpec (EngineModel::model60);
        double deviceRate = 44100.0;
        juce::uint64 counter = 0;
        std::atomic<int> activeVoices { 0 };
        mutable juce::SpinLock padLock;

        void startVoice (Voice&, int pad, int note, int velocity, int tuneSemis);
    };
}
