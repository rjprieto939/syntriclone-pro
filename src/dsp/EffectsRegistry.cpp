#include "dsp/EffectsRegistry.h"
#include "dsp/BasicOps.h"
#include "app/CommandIDs.h"

namespace syntri
{
using namespace juce;

namespace
{
    const StringArray fadeShapes { "Lineal", "Logaritmica (rapida)", "Exponencial (lenta)", "Coseno (curva en S)" };

    EffectDef makeAmplify()
    {
        EffectDef e;
        e.name = "Amplificar";
        e.params = { ParamSpec::slider ("gain", "Ganancia", -48.0, 24.0, 0.0, "dB", 0.0, 1),
                     ParamSpec::check ("clip", "Evitar saturacion (limitar a 0 dB)", false) };
        e.presets = { { "+3 dB", { { "gain", 3 } } }, { "+6 dB", { { "gain", 6 } } }, { "+12 dB", { { "gain", 12 } } },
                      { "-3 dB", { { "gain", -3 } } }, { "-6 dB", { { "gain", -6 } } }, { "-12 dB", { { "gain", -12 } } },
                      { "Silenciar casi (-40 dB)", { { "gain", -40 } } } };
        e.process = [] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            ops::amplify (b, (float) p.at ("gain"));
            if (p.at ("clip") > 0.5)
                for (int ch = 0; ch < b.getNumChannels(); ++ch)
                    FloatVectorOperations::clip (b.getWritePointer (ch), b.getReadPointer (ch), -1.0f, 1.0f, b.getNumSamples());
        };
        return e;
    }

    EffectDef makeFade (bool in)
    {
        EffectDef e;
        e.name = in ? "Fundido de entrada" : "Fundido de salida";
        e.params = { ParamSpec::choice ("shape", "Curva", fadeShapes, 0) };
        e.presets = { { "Lineal", { { "shape", 0 } } }, { "Logaritmico (rapido)", { { "shape", 1 } } },
                      { "Exponencial (lento)", { { "shape", 2 } } }, { "Curva en S", { { "shape", 3 } } } };
        e.process = [in] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            ops::fade (b, in, (int) p.at ("shape"));
        };
        return e;
    }
}

void registerNativeEffects (std::map<int, EffectDef>& reg); // implementado en NativeEffects.cpp (Hito 3)
void registerClassicEffects (std::map<int, EffectDef>& reg); // ClassicEffects.cpp (Hito 11)

const std::map<int, EffectDef>& getEffectRegistry()
{
    static const std::map<int, EffectDef> reg = [] {
        std::map<int, EffectDef> r;
        r[cmd::fxAmplify] = makeAmplify();
        r[cmd::fxFadeIn] = makeFade (true);
        r[cmd::fxFadeOut] = makeFade (false);
        registerNativeEffects (r);
        registerClassicEffects (r);
        return r;
    }();
    return reg;
}
}
