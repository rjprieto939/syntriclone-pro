#pragma once
#include "fx/rtconsole/RtTape.h"
#include "fx/rtconsole/RtNative.h"

/** Consola analogica RETRACKER 16x4 (de Retracker v1.3.0): canales, grupos 1-4, retornos de reverb y
    delay, canal DUB FX con eco de cinta / muelle / sirenas / golpes, suma analogica y maquina del
    master. Mismo grafo de senal y mismos valores por defecto que el original. */
namespace syntri::rtc
{
    struct EqBand { float f = 1000, g = 0, q = 1; bool sh = false; };

    struct ChannelSettings
    {
        bool pad = false; float trim = 0;
        bool gate = false; float gThr = -45, gRng = -60, gRel = 150, gAtt = 0.3f, gHold = 30;
        float hpf = 0; bool dEq = false; EqBand eqB[4] { { 100, 0, 0.7f, true }, { 400, 0, 1, false }, { 2500, 0, 1, false }, { 8000, 0, 0.7f, true } };
        bool cOn = false; float cThr = -18, cRatio = 3, cAtt = 10, cRel = 120, cMk = 0; bool cAuto = false; bool lOn = false; float lThr = -1;
        float hf = 0, hff = 12000, mid = 0, midf = 1000, lf = 0, lff = 80, eqColor = 35; bool eq = true;
        float efx = 0, fb = 0, pan = 0;
        bool b12 = false, b34 = false, blr = true, pfl = false, solo = false;
        float vol = 0; bool mute = false;
        float lpf = 20000, res = 0.7f, ph = 0, phRate = 0.5f, fl = 0, flRate = 0.25f, bits = 0, srate = 0, tube = 20;
        std::vector<InsertItem> ins;

        static ChannelSettings defaultsFor (const juce::String& role);
        juce::var toVar() const;
        static ChannelSettings fromVar (const juce::var&, const juce::String& role);
    };

    /** Canal de grupo: fader y paneo como en Retracker, mas filtros, EQ, compresor e inserts (extension de XStudio). */
    struct GroupSettings
    {
        float vol = 0, pan = 0; bool mute = false;
        float hpf = 20, lpf = 20000;
        float hf = 0, hff = 10000, mid = 0, midf = 1000, lf = 0, lff = 100;
        bool cOn = false; float cThr = -18, cRatio = 3, cAtt = 10, cRel = 150, cMk = 0;
        std::vector<InsertItem> ins;
    };
    struct DubSettings { juce::String time = "3/8"; float fb = 0.6f, tone = 2600, hpf = 180, spring = 0.35f, ret = 0, sirenLvl = -8, pitch = 0, rate = 1, depth = 1; };
    struct DubChannelSettings { float vol = 0, pan = 0, lf = 0, hf = 0, lpf = 20000; bool mute = false; };

    struct MasterSettings
    {
        float vol = 0, efxM = 0, fbM = 0, ret1 = 0, ret1pan = 0, ret2 = -6, ret2pan = 0, soloLvl = 0;
        juce::String mon = "stereo";
        GroupSettings groups[4] { { 0, -1 }, { 0, 1 }, { 0, -1 }, { 0, 1 } };
        std::vector<InsertItem> ins;
        DubSettings dub;
        float analog = 30;
        juce::String machine = "none", mQuality = "std"; bool mNr = true;
        DubChannelSettings dubCh;
        // EQ de referencia (MATCH): 10 bandas + ganancia entre el bus estereo y el master
        bool matchOn = false; float matchGain = 0; std::vector<std::pair<float, float>> matchBands; juce::String matchRef;

        juce::var toVar() const;
        static MasterSettings fromVar (const juce::var&);
    };

    inline float sendGain (float v) { return v <= 0.001f ? 0.0f : dbToGain (-40.0 + v * 4.6); }

    /** Medidores (escritos por el hilo de audio, leidos por la interfaz). */
    struct Meter
    {
        std::atomic<float> peak { 0 }, rms { 0 };
        void put (float pk, float r) { if (pk > peak.load()) peak = pk; rms = r; }
        float takePeak() { return peak.exchange (0.0f); }
    };

    class Console
    {
    public:
        static constexpr int maxChannels = 64;
        Console();
        ~Console();

        /** hilo de mensajes */
        void prepare (double sampleRate, int maxBlock);
        void setNumChannels (int n);
        int getNumChannels() const { return numCh; }
        void setChannel (int i, const ChannelSettings&);
        void setMaster (const MasterSettings&);
        void setBpm (double bpm);
        double getSampleRate() const { return sr; }

        /** hilo de audio: in[c][0..1] = canales izquierdo/derecho de cada canal (der. = izq. si mono) */
        void process (const float* const* inL, const float* const* inR, const bool* mono, int numSamples, float* outL, float* outR);
        /** reinicia colas (al parar o saltar) */
        void resetTails();
        /** el proximo bloque aplica los ajustes sin rampas (render offline / exportar) */
        void snapNextBlock() { snapNext = true; }

        // DUB FX en vivo (hilo de mensajes)
        int dubStart (const juce::String& kind);       // sirena mantenida o golpe; devuelve id de voz
        void dubStop (int voiceId);
        void dubThrow (int channel, bool on);
        void dubKill (bool on);                         // CORTAR ECO

        // medidores
        Meter chPost[maxChannels], chPre[maxChannels], groups[4], masterL, masterR, dub;
        std::atomic<bool> gateOpen[maxChannels];
        std::atomic<bool> poke { false };
        /** ESCUCHAR MASTER: con false se oye la mezcla sin los inserts del master (comparar A/B). */
        std::atomic<bool> masterInsOn { true };
        /** Grabadora RT-8 conectada (nullptr = ninguna): recibe las tomas de la consola en cada bloque. */
        std::atomic<TapeMachine*> tape { nullptr };   // algo se toco (dub): quien la alimente debe seguir procesando
        /** reduccion de ganancia de un insert: channel >= 0 canal, -1 master, -2..-5 grupo 1-4 */
        float insertGr (int channel, int slot) const;
        float groupGr (int g) const;
        /** Reduccion del compresor y del limitador del canal "fat" (dB, <= 0) para la mesa digital. */
        float fatGr (int channel) const;
        float fatLim (int channel) const;

        static const juce::StringArray& sirenKinds();
        static const juce::StringArray& hitKinds();
        static juce::String dubKindName (const juce::String&);

    private:
        struct Strip;
        struct Voice;
        struct DubFx;
        double sr = 44100.0; int block = 512; double bpmNow = 120;
        int numCh = 0;
        std::vector<std::unique_ptr<Strip>> strips;
        std::unique_ptr<DubFx> dubFx;
        MasterSettings master, masterLive;
        juce::SpinLock masterLock;
        bool masterDirty = false;
        // nodos del master
        std::vector<std::unique_ptr<NativeNode>> masterIns;
        std::vector<std::unique_ptr<NativeNode>> pendingMasterIns; bool masterInsPending = false;
        juce::String masterInsSig;
        TubeStage analog;
        Machine machine;
        Smooth masterGain, efxM, fbM, ret1, ret2, soloLvl, monSt, monEfx, monFb, monPfl;
        Panner ret1Pan, ret2Pan;
        Smooth grpFader[4]; Panner grpPan[4];
        struct GroupDsp
        {
            SBiquad hp, lf, mid, hf, lp; Dyn comp;
            std::vector<std::unique_ptr<NativeNode>> ins, pending; bool insPending = false; juce::String sig;
        } grp[4];
        Convolver reverb;
        SBiquad matchBq[10]; Smooth matchG;
        Delay echo; CycleFb echoFb; Biquad echoLp;
        juce::AudioBuffer<float> bus12, bus34, efxBus, fbBus, pflBus, dubIn, stereoIn, work, tmp, tmp2, grpTmp;
        std::atomic<bool> killEcho { false };
        bool lastPfl = false, lastSolo = false;
        bool snapNext = false;
        juce::AudioBuffer<float> tapBuf;   // 8 tomas para la RT-8
        void applyMasterLive();
        friend struct Strip;
    };
}
