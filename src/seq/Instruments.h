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
        /** Nota que ya habia empezado: los canales de audio entran por ese punto (en segundos). */
        virtual void noteOnFrom (int note, int velocity, int tuneSemis, double /*seconds*/) { noteOn (note, velocity, tuneSemis); }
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
        /** Transporte del secuenciador (para instrumentos con secuenciador propio): reproduciendo y
            posicion en negras al inicio del bloque. */
        virtual void setTransport (bool /*playing*/, double /*beatPosition*/) {}
        /** Estado adicional que no son parametros (patrones internos, kits...) para guardar en el proyecto. */
        virtual juce::String getExtraState() const { return {}; }
        virtual void setExtraState (const juce::String&) {}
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
        // Efectos por pad (programa de la MPC)
        float sampleRateHz = 0.0f;  // 0 = la del motor; si no, se reduce (efecto lo-fi / "sample rate")
        int bits = 0;               // 0 = los del motor; 4..16 = reduccion de bits
        bool reverse = false;       // reproducir al reves
        float reverbSend = 0.0f;    // envio a la reverb del programa (0..1)
        int startSample = 0;        // inicio de la reproduccion (en muestras del original; no destructivo)
        int endSample = 0;          // final (0 = hasta el final)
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
        bool isIdle() const override { return activeVoices.load() == 0 && reverbTail <= 0; }
        /** Mixer de pads (MPC): mute / solo por pad. */
        std::array<std::atomic<bool>, 64> padMute {}, padSolo {};
        /** Pico de salida por pad (para los medidores del mixer de pads); se lee con exchange (0). */
        std::array<std::atomic<float>, 64> padPeak {};
        std::array<std::atomic<float>, 64> padPeakRack {};   // medidores del Channel Rack (lector propio)
        /** Afinacion en vivo por pad (fader NOTE VARIATION en modo afinacion), en semitonos. */
        std::array<std::atomic<float>, 64> liveTune {};
        /** Grupo de mute de cada pad ("note groups"): 0 = ninguno; los pads del mismo grupo se mutean juntos. */
        std::array<std::atomic<int>, 64> noteGroup {};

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
            double pos = 0.0, inc = 1.0, startPos = 0.0, endPos = 0.0;
            float gainL = 1, gainR = 1, env = 0, envTarget = 1, attackStep = 1, decayMul = 1;
            bool releasing = false, attacking = false;
            float releaseMul = 0.999f;
            VoiceFilter filter[2];
            bool useFilter = false;
            bool reverse = false;
            double holdStep = 1.0, holdPh = 1.0;
            float heldA = 0, heldB = 0, quant = 0, send = 0;
            juce::uint64 age = 0;
        };

        std::array<Pad, numPads> pads;
        std::vector<Voice> voices;
        EngineSpec spec = getSpec (EngineModel::model60);
        double deviceRate = 44100.0;
        juce::uint64 counter = 0;
        std::atomic<int> activeVoices { 0 };
        mutable juce::SpinLock padLock;
        juce::Reverb reverb;
        juce::AudioBuffer<float> sendBuf;
        int reverbTail = 0;
    public:
        /** Reverb del programa (envios por pad): tamano 0..1 y amortiguacion. */
        std::atomic<float> reverbSize { 0.55f }, reverbDamp { 0.45f };
    private:

        void startVoice (Voice&, int pad, int note, int velocity, int tuneSemis);
    };
}
