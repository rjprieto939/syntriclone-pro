#pragma once
#include "VSDSP.h"
#include "VSPitch.h"
#include <map>
#include <optional>

/** VocalStudio Pro: motor completo (independiente del formato).
    Cadena en serie reordenable: GATE, HPF, TUNE, PREAMP, DE-ESSER, FET, OPTO, EQ, MATCH, SLOT A, SLOT B;
    despues los envios espaciales DOUBLER, DELAY y REVERB. Cada modulo con bypass y solo. */
namespace vs
{
    struct ParamSpec
    {
        juce::String id, name, module;
        float min = 0, max = 1, def = 0;
        juce::StringArray choices;
        juce::String unit;
        float skewMid = 0;
        bool isChoice() const { return choices.size() > 0; }
    };
    const std::vector<ParamSpec>& paramSpecs();
    int paramIndex (const juce::String& id);

    enum Module { mGate = 0, mHpf, mTune, mPre, mDeEss, mFet, mOpto, mEq, mMatch, mSlotA, mSlotB, numChain, mDoubler = numChain, mDelay, mReverb, numModules };
    juce::String moduleName (int m);
    juce::String moduleOnParam (int m);

    /** Ranura de plugin externo: el procesador del plugin la rellena (VST3 cargado en el hilo de mensajes). */
    struct ExternalSlot
    {
        virtual ~ExternalSlot() = default;
        virtual void processSlot (int slot, juce::AudioBuffer<float>&, int n) = 0;
    };

    class Engine
    {
    public:
        Engine();
        void prepare (double sampleRate, int maxBlock);
        void reset();
        void setTempo (double bpm) { hostBpm = bpm; }
        void process (juce::AudioBuffer<float>&, const float* values);
        int latencySamples() const { return tune.latencySamples(); }
        double sampleRate() const { return sr; }

        // orden de la cadena y solo (no son parametros automatizables; se guardan en el estado)
        std::array<std::atomic<int>, numChain> order {};
        std::atomic<int> solo { -1 };
        void setOrder (const std::array<int, numChain>&);
        std::array<int, numChain> getOrder() const;
        void moveModule (int module, int delta);

        // EQ de igualacion (Reference Match)
        void setMatchCurve (const std::array<float, MatchEq::bands>& dB);
        std::array<float, MatchEq::bands> getMatchCurve() const;

        ExternalSlot* slots = nullptr;

        // medidores
        std::atomic<float> inPeak { 0 }, outPeak { 0 }, inRms { 0 }, outRms { 0 };
        std::array<std::atomic<float>, numModules> gr {};
        PitchCorrector tune;
        // muestras para el analizador (la interfaz las lee)
        juce::AbstractFifo specFifo { 8192 };
        std::vector<float> specBuf = std::vector<float> (8192);
        juce::AbstractFifo inFifo { 16384 };
        std::vector<float> inBuf = std::vector<float> (16384);
        std::atomic<bool> captureInput { false };

    private:
        double sr = 44100, hostBpm = 120;
        int block = 512;
        Gate gate; HighPass hpf; Preamp pre; DeEsser des; FetComp fet; OptoComp opto; VocalEq eq; MatchEq match;
        Doubler dbl; EchoDelay dly; Reverb rev;
        juce::AudioBuffer<float> wet, mono, dryDelayBuf;
        std::array<float, MatchEq::bands> matchDb {};
        std::atomic<int> matchVersion { 0 };
        juce::SpinLock matchLock;
        float inS = 1, outS = 1, mixS = 1;
        // retardo del camino seco (para la mezcla con la latencia de la afinacion)
        std::vector<float> dryRing[2]; int dryW = 0;
        std::vector<float> sideRing; int sideW = 0;
        inline float sideDelay (float x) noexcept
        {
            const int N = (int) sideRing.size();
            sideRing[(size_t) sideW] = x;
            const int rd = (sideW - tune.latencySamples() + N) % N;
            sideW = (sideW + 1) % N;
            return sideRing[(size_t) rd];
        }
        void runModule (int m, float* L, float* R, int n, const float* v, juce::AudioBuffer<float>& buf);
    };

    // ======================================================================
    struct Preset
    {
        juce::String name, category;
        std::map<juce::String, float> values;
        juce::var toVar() const;
        static Preset fromVar (const juce::var&);
    };
    const std::vector<Preset>& factoryPresets();
    juce::StringArray presetCategories();
    juce::File userPresetDir();
    std::vector<Preset> userPresets();
    bool saveUserPreset (const Preset&);

    // ======================================================================
    /** Clonador de referencia: espectro medio (1/3 de octava), factor de cresta y cola espacial. */
    struct ReferenceProfile
    {
        bool valid = false;
        juce::String name;
        std::array<float, MatchEq::bands> spectrumDb {};
        float crestDb = 12, tail = 0.2f, brightness = 0, lowMid = 0;
    };
    ReferenceProfile analyseReference (const juce::File&, juce::String& error);
    ReferenceProfile analyseBuffer (const juce::AudioBuffer<float>&, double sampleRate);
    /** Espectro de la voz aprendido (o uno vocal tipico si no se aprendio) -> curva de correccion. */
    std::array<float, MatchEq::bands> matchCurve (const ReferenceProfile& ref, const ReferenceProfile* voice);
    /** Ajustes sugeridos (id de parametro -> valor) para acercar compresion, saturacion y reverb a la referencia. */
    std::map<juce::String, float> matchSettings (const ReferenceProfile& ref, const ReferenceProfile* voice);
}
