#pragma once
#include "ChromaDSP.h"
#include <atomic>
#include <map>
#include <optional>

/** ChromaSuite: procesador completo (independiente del formato: lo usan el VST3 y el efecto nativo de XStudio).
    Entrada calibrada -> 4 modulos en el orden elegido -> MIX -> OUTPUT LEVEL, con GESTURE (graba y repite
    movimientos de perillas en bucle), CAPTURE (looper de 30 s antes o despues de los efectos), tap tempo /
    tempo del host y LED de headroom. */
namespace chroma
{
    struct ParamSpec
    {
        juce::String id, name;
        float min = 0, max = 1, def = 0;
        juce::StringArray choices;   // listas y conmutadores
        juce::String unit;
        bool isChoice() const { return choices.size() > 0; }
    };

    const std::vector<ParamSpec>& paramSpecs();
    int paramIndex (const juce::String& id);   // -1 si no existe
    juce::String orderLabel (int order);        // "A > B > C > D"
    std::array<int, 4> orderOf (int order);     // permutacion (24 posibles)
    int orderIndexOf (const std::array<int, 4>&);
    juce::StringArray syncDivisionNames (bool forTime);
    double syncBeats (bool forTime, float normalised);

    class Engine
    {
    public:
        Engine();
        void prepare (double sampleRate, int maxBlock);
        void reset();
        /** Tempo y transporte del host para este bloque (bpm <= 0 si no hay host). */
        void setHostInfo (double bpm, bool playing, double ppqPosition);
        /** values: valor real de cada parametro (en el orden de paramSpecs()). */
        void process (juce::AudioBuffer<float>&, const float* values);

        // ---- valores efectivos (con GESTURE aplicado) para pintar las perillas
        static constexpr int maxParams = 48;
        std::array<std::atomic<float>, maxParams> effective {};

        // ---- tap tempo: pide al host que cambie el parametro "tempo"
        std::function<void (int index, float realValue)> requestParam;
        void tap();
        double currentBpm() const { return bpmNow.load(); }

        // ---- GESTURE
        enum GestureState { gIdle = 0, gArmed, gRecording, gPlaying };
        void gestureButton();                       // armar / terminar de grabar / volver a grabar
        void gestureClear();
        void gestureTouch (int index, float realValue);   // la interfaz avisa al mover una perilla
        int gestureState() const { return gState.load(); }
        double gestureLength() const { return gLen.load(); }
        juce::var gestureToVar() const;
        void gestureFromVar (const juce::var&);

        // ---- CAPTURE
        enum CaptureState { cIdle = 0, cRecording, cLooping, cFading };
        void captureButton();                       // grabar -> repetir en bucle -> parar
        void captureStop();
        int captureState() const { return cState.load(); }
        double captureSeconds() const { return cLenSec.load(); }

        // ---- medidores
        std::atomic<int> headroom { 0 };            // 0 bajo, 1 medio, 2 alto, 3 muy alto
        std::atomic<float> inPeak { 0 }, outPeak { 0 };
        std::array<std::atomic<float>, 4> moduleLevel {};
        std::atomic<double> beatPhase { 0 };         // para el LED de tempo

    private:
        double sr = 44100;
        int block = 512;
        std::array<std::unique_ptr<Module>, 4> modules;
        juce::AudioBuffer<float> dryBuf, wetBuf;
        double hostBpm = 0, hostPpq = 0; bool hostPlaying = false;
        std::atomic<double> bpmNow { 120 };
        double clock = 0;                            // segundos desde que empezo
        float bypassGain = 1, mixS = 0.5f, outS = 1, inS = 1;
        float hrPeak = 0; int hrCount = 0;
        // tap
        std::vector<double> taps;
        // gesture
        struct GEv { double t; int idx; float v; };
        std::vector<GEv> gEvents;
        juce::SpinLock gLock;
        std::atomic<int> gState { gIdle };
        std::atomic<double> gLen { 0 };
        double gStart = 0;
        std::array<float, maxParams> gValue {};
        std::array<bool, maxParams> gHas {};
        // capture
        juce::AudioBuffer<float> cBuf;
        std::atomic<int> cState { cIdle };
        std::atomic<double> cLenSec { 0 };
        int cWrite = 0, cLen = 0, cRead = 0;
        float cGain = 0;
        void applyGesture (float* v, int n);
    };

    // ======================================================================
    /** Presets: 4 bancos (A-D) x 20 = 80 posiciones guardadas en JSON; el banco A viene con los
        20 presets de fabrica. Cada preset guarda todos los parametros (orden, efectos, primarios,
        secundarios, filtro, bypass y colas) y la grabacion de GESTURE. */
    struct Preset
    {
        juce::String name;
        std::map<juce::String, float> values;
        juce::var gesture;
        juce::var toVar() const;
        static Preset fromVar (const juce::var&);
    };

    class Presets
    {
    public:
        static constexpr int banks = 4, slots = 20, total = banks * slots;
        Presets();
        static const std::vector<Preset>& factory();
        static juce::File defaultFile();
        void load (const juce::File& f = defaultFile());
        bool save (const juce::File& f = defaultFile()) const;
        const std::optional<Preset>& get (int index) const { return user[(size_t) juce::jlimit (0, total - 1, index)]; }
        void set (int index, const Preset& p) { user[(size_t) juce::jlimit (0, total - 1, index)] = p; }
        void clear (int index) { user[(size_t) juce::jlimit (0, total - 1, index)].reset(); }
        void restoreFactory();
        static juce::String slotName (int index);   // "A01"
    private:
        std::array<std::optional<Preset>, total> user;
    };
}
