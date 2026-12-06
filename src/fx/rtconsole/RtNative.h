#pragma once
#include "fx/rtconsole/RtDsp.h"
#include <map>

/** Efectos nativos de la serie RT de Retracker (inserts de canal y de master), portados del original. */
namespace syntri::rtc
{
    struct NativeParamDef { const char* key; float min, max, def; const char* unit; bool log; juce::StringArray choices; };
    struct NativeDef { const char* id; const char* name; const char* family; std::vector<NativeParamDef> params; };

    const std::vector<NativeDef>& nativeDefs();
    const NativeDef* nativeDef (const juce::String& id);

    /** Elemento de la lista de inserts (como en Retracker: nativo RT, o un plugin de XStudio / VST3). */
    struct InsertItem
    {
        juce::String native;                  // "comp", "eq", ... ("" = plugin)
        std::map<juce::String, float> p;      // parametros del nativo
        bool bypass = false;
        juce::String pluginId, name;          // plugin (identificador de PluginDescription)
        bool isNative() const { return native.isNotEmpty() && nativeDef (native) != nullptr; }
        float get (const juce::String& k) const;
        juce::var toVar() const;
        static InsertItem fromVar (const juce::var&);
    };

    /** Un efecto RT procesando en tiempo real. */
    class NativeNode
    {
    public:
        explicit NativeNode (juce::String type);
        void prepare (double sr, int block, double bpm);
        /** hilo de mensajes: parametros nuevos (y regenera la respuesta de la reverb si cambio el tamano) */
        void setParams (const std::map<juce::String, float>& p);
        /** hilo de audio. ch = 2 punteros; mono = la senal es mono (se vuelve estereo si el efecto lo hace) */
        void process (float* const* ch, bool& mono, int n);
        const juce::String& type() const { return kind; }
        float gainReduction() const;  // dB (<= 0), para el medidor
        bool makesStereo() const;

    private:
        juce::String kind;
        double sr = 44100, bpm = 120;
        int block = 512;
        std::map<juce::String, float> par;
        juce::SpinLock parLock;
        std::map<juce::String, float> live;   // copia del hilo de audio
        void pull();
        float q (const char* k) const;

        Dyn dyn;
        TubeStage tube;
        SBiquad b1, b2, b3, b4;
        Smooth wet, dry, gIn, gOut;
        Shaper ws;
        Delay dl; CycleFb cyc;
        Lfo lfo;
        Convolver conv;
        float irSize = -1;
        // fase (6 pasa todo) y su realimentacion
        Biquad ap[6];
        std::vector<float> phFb[2]; int phW = 0;
        // clarity: redes de primer orden por motor
        struct One { double b0 = 0, b1 = 0, a1 = 0, x1[2] {}, y1[2] {}; inline float tick (float x, int c) { const double y = b0 * x + b1 * x1[c] - a1 * y1[c]; x1[c] = x; y1[c] = y; return (float) y; } };
        One focus[2][2][2];  // [lift/open][tight/diffuse][hp/lp]
        One clar[4];
        Smooth focusG[2][2], clarG[4], ffG, selSt, selMid, selSide, wSt, wSide;
        juce::AudioBuffer<float> tmp, tmp2;
    };
}
