// Suite DSP nativa (Hito 3): definiciones de efectos, parametros y graficas.
#include "dsp/EffectsRegistry.h"
#include "dsp/BasicOps.h"
#include "dsp/Processors.h"
#include "dsp/NoiseReduction.h"
#include "ui/EffectGraphs.h"
#include "app/CommandIDs.h"

namespace syntri
{
using namespace juce;

namespace
{
    double v (const ParamValues& p, const char* id) { auto it = p.find (id); return it != p.end() ? it->second : 0.0; }
    bool on (const ParamValues& p, const char* id)  { return v (p, id) > 0.5; }

    // --------------------------------------------------------------- Noise Reduction
    EffectDef noiseReduction()
    {
        EffectDef e;
        e.name = "Reduccion de ruido (Noise Reduction)";
        e.params = { ParamSpec::choice ("fft", "Resolucion FFT", { "2048 puntos", "4096 puntos", "8192 puntos", "16384 puntos" }, 1),
                     ParamSpec::slider ("reduce", "Reducir ruido en", 0.0, 100.0, 30.0, "dB", 30.0, 1),
                     ParamSpec::slider ("sens", "Sensibilidad (umbral)", 0.5, 8.0, 1.5, "x", 2.0, 2),
                     ParamSpec::slider ("smooth", "Suavizado espectral", 0.0, 12.0, 2.0, "bandas", 0.0, 0, 1.0),
                     ParamSpec::slider ("att", "Ataque", 0.0, 200.0, 5.0, "ms", 30.0, 1),
                     ParamSpec::slider ("rel", "Liberacion", 1.0, 1000.0, 80.0, "ms", 150.0, 0),
                     ParamSpec::check ("noiseOnly", "Conservar solo el ruido (para comprobar)", false) };
        e.makeExtra = [] (ParamDialog& d) { return std::make_unique<NoiseProfilePanel> (d); };
        e.extraHeight = 190;
        e.validate = [] {
            return getNoiseProfile().isValid() ? String()
                                               : String ("Primero captura un perfil de ruido: selecciona una zona con solo ruido y pulsa "
                                                         "\"Obtener perfil de la seleccion\".");
        };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& progress) {
            if (! getNoiseProfile().isValid())
                return;
            NoiseReductionSettings s;
            s.fftOrder = 11 + (int) v (p, "fft");
            s.reductionDb = (float) v (p, "reduce");
            s.sensitivity = (float) v (p, "sens");
            s.freqSmoothing = (float) v (p, "smooth");
            s.attackMs = (float) v (p, "att");
            s.releaseMs = (float) v (p, "rel");
            s.keepNoiseOnly = on (p, "noiseOnly");
            applyNoiseReduction (b, sr, getNoiseProfile(), s, progress);
        };
        return e;
    }

    // --------------------------------------------------------------- Ecualizador parametrico
    EffectDef parametricEq (double sr)
    {
        EffectDef e;
        e.name = "Ecualizador parametrico";
        const double defaults[] = { 200, 500, 1000, 2500, 5000 };
        for (int i = 1; i <= 5; ++i)
        {
            const String n (i);
            e.params.push_back (ParamSpec::slider ("f" + n, "Banda " + n + " - frecuencia", 20.0, 20000.0, defaults[i - 1], "Hz", 1000.0, 0));
            e.params.push_back (ParamSpec::slider ("g" + n, "Banda " + n + " - ganancia", -24.0, 24.0, 0.0, "dB", 0.0, 1));
            e.params.push_back (ParamSpec::slider ("q" + n, "Banda " + n + " - Q", 0.1, 30.0, 1.0, "", 2.0, 2));
        }
        e.params.push_back (ParamSpec::slider ("lsf", "Shelf graves - frecuencia", 20.0, 2000.0, 80.0, "Hz", 200.0, 0));
        e.params.push_back (ParamSpec::slider ("lsg", "Shelf graves - ganancia", -24.0, 24.0, 0.0, "dB", 0.0, 1));
        e.params.push_back (ParamSpec::slider ("hsf", "Shelf agudos - frecuencia", 1000.0, 20000.0, 10000.0, "Hz", 6000.0, 0));
        e.params.push_back (ParamSpec::slider ("hsg", "Shelf agudos - ganancia", -24.0, 24.0, 0.0, "dB", 0.0, 1));
        e.params.push_back (ParamSpec::check ("hp", "Filtro paso alto", false));
        e.params.push_back (ParamSpec::slider ("hpf", "Paso alto - corte", 10.0, 2000.0, 40.0, "Hz", 100.0, 0));
        e.params.push_back (ParamSpec::check ("lp", "Filtro paso bajo", false));
        e.params.push_back (ParamSpec::slider ("lpf", "Paso bajo - corte", 1000.0, 22000.0, 18000.0, "Hz", 8000.0, 0));
        e.params.push_back (ParamSpec::slider ("master", "Ganancia general", -24.0, 24.0, 0.0, "dB", 0.0, 1));
        e.makeExtra = [sr] (ParamDialog& d) { return std::make_unique<ParametricEqGraph> (d, sr); };
        e.extraHeight = 520;
        e.extraLeft = true;
        e.process = [] (AudioBuffer<float>& b, double rate, const ParamValues& p, const ProgressFn&) {
            dsp::applyEq (b, rate, ParametricEqGraph::bandsFromValues (p), (float) v (p, "master"));
        };
        return e;
    }

    // --------------------------------------------------------------- Ecualizador grafico
    EffectDef graphicEq()
    {
        EffectDef e;
        e.name = "Ecualizador grafico";
        e.params = { ParamSpec::choice ("bands", "Bandas", { "10 bandas (1 octava)", "20 bandas (1/2 octava)", "30 bandas (1/3 octava)" }, 0),
                     ParamSpec::choice ("range", "Rango de los faders", { "+/- 6 dB", "+/- 12 dB", "+/- 24 dB", "+/- 48 dB" }, 1),
                     ParamSpec::slider ("master", "Ganancia general", -24.0, 24.0, 0.0, "dB", 0.0, 1) };
        for (int i = 0; i < 30; ++i)
            e.params.push_back (ParamSpec::slider ("g" + String (i), "g" + String (i), -48.0, 48.0, 0.0, "dB").asHidden());
        e.makeExtra = [] (ParamDialog& d) { return std::make_unique<GraphicEqGraph> (d, 44100.0); };
        e.extraHeight = 300;
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            const int nb = GraphicEqGraph::numBandsFromValues (p);
            const float range = GraphicEqGraph::rangeFromValues (p);
            const auto freqs = dsp::graphicEqFrequencies (nb);
            std::vector<dsp::EqBand> bands;
            for (int i = 0; i < nb; ++i)
            {
                const float gdb = jlimit (-range, range, (float) p.at ("g" + String (i)));
                if (freqs[(size_t) i] < sr * 0.47)
                    bands.push_back ({ 0, freqs[(size_t) i], gdb, dsp::graphicEqQ (nb), true });
            }
            dsp::applyEq (b, sr, bands, (float) v (p, "master"));
        };
        return e;
    }

    // --------------------------------------------------------------- Dynamics Processing
    EffectDef dynamics()
    {
        EffectDef e;
        e.name = "Procesado dinamico (Dynamics Processing)";
        e.params = { ParamSpec::choice ("preset", "Preajuste", { "Personalizado", "Compresor suave 2:1", "Voz / radio 4:1",
                                                                  "Limitador -1 dB", "Puerta de ruido -45 dB", "Expansor 2:1", "Masterizacion" }, 0),
                     ParamSpec::slider ("gateT", "Umbral de puerta", -100.0, 0.0, -90.0, "dB", 0.0, 1),
                     ParamSpec::slider ("expT", "Umbral del expansor", -100.0, 0.0, -80.0, "dB", 0.0, 1),
                     ParamSpec::slider ("expR", "Ratio del expansor", 1.0, 10.0, 1.0, ":1", 3.0, 2),
                     ParamSpec::slider ("compT", "Umbral del compresor", -60.0, 0.0, -20.0, "dB", 0.0, 1),
                     ParamSpec::slider ("compR", "Ratio del compresor", 1.0, 50.0, 4.0, ":1", 6.0, 2),
                     ParamSpec::slider ("knee", "Codo suave", 0.0, 24.0, 6.0, "dB", 0.0, 1),
                     ParamSpec::slider ("limT", "Techo del limitador", -40.0, 0.0, 0.0, "dB", 0.0, 1),
                     ParamSpec::slider ("makeup", "Ganancia de compensacion", -12.0, 36.0, 0.0, "dB", 0.0, 1),
                     ParamSpec::slider ("att", "Ataque", 0.0, 500.0, 5.0, "ms", 30.0, 1),
                     ParamSpec::slider ("rel", "Liberacion", 1.0, 3000.0, 120.0, "ms", 200.0, 0),
                     ParamSpec::slider ("look", "Anticipacion (look-ahead)", 0.0, 20.0, 0.0, "ms", 0.0, 1),
                     ParamSpec::check ("rms", "Detector RMS (en vez de pico)", false),
                     ParamSpec::check ("link", "Enlazar canales", true) };
        e.makeExtra = [] (ParamDialog& d) { return std::make_unique<DynamicsGraph> (d); };
        e.extraHeight = 460;
        e.extraLeft = true;
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& progress) {
            dsp::DynamicsSettings s;
            s.curve = DynamicsGraph::curveFromValues (p);
            s.attackMs = (float) v (p, "att");
            s.releaseMs = (float) v (p, "rel");
            s.lookaheadMs = (float) v (p, "look");
            s.rmsDetector = on (p, "rms");
            s.linkChannels = on (p, "link");
            dsp::processDynamics (b, sr, s, progress);
        };
        return e;
    }

    EffectDef hardLimiting()
    {
        EffectDef e;
        e.name = "Limitacion dura (Hard Limiting)";
        e.params = { ParamSpec::slider ("ceil", "Amplitud maxima", -24.0, 0.0, -0.3, "dB", 0.0, 1),
                     ParamSpec::slider ("boost", "Aumentar entrada", 0.0, 24.0, 0.0, "dB", 0.0, 1),
                     ParamSpec::slider ("look", "Anticipacion", 0.5, 20.0, 7.0, "ms", 0.0, 1),
                     ParamSpec::slider ("rel", "Liberacion", 1.0, 1000.0, 100.0, "ms", 150.0, 0),
                     ParamSpec::check ("link", "Enlazar canales", true) };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            dsp::hardLimit (b, sr, (float) v (p, "ceil"), (float) v (p, "boost"), (float) v (p, "look"), (float) v (p, "rel"), on (p, "link"));
        };
        return e;
    }

    EffectDef normalize()
    {
        EffectDef e;
        e.name = "Normalizar";
        e.params = { ParamSpec::slider ("target", "Normalizar a", -40.0, 0.0, -0.1, "dB", 0.0, 1),
                     ParamSpec::check ("indep", "Normalizar canales por separado", false),
                     ParamSpec::check ("dc", "Corregir desplazamiento DC", true) };
        e.process = [] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            ops::normalize (b, (float) v (p, "target"), on (p, "indep"), on (p, "dc"));
        };
        e.preview = false;
        return e;
    }

    // --------------------------------------------------------------- Retardos
    EffectDef delay()
    {
        EffectDef e;
        e.name = "Retardo (Delay)";
        e.params = { ParamSpec::slider ("dL", "Retardo izquierdo", 0.0, 2000.0, 250.0, "ms", 300.0, 1),
                     ParamSpec::slider ("mL", "Mezcla izquierda", 0.0, 100.0, 50.0, "%", 0.0, 0),
                     ParamSpec::check ("iL", "Invertir izquierdo", false),
                     ParamSpec::slider ("dR", "Retardo derecho", 0.0, 2000.0, 375.0, "ms", 300.0, 1),
                     ParamSpec::slider ("mR", "Mezcla derecha", 0.0, 100.0, 50.0, "%", 0.0, 0),
                     ParamSpec::check ("iR", "Invertir derecho", false),
                     ParamSpec::slider ("dry", "Senal original", 0.0, 100.0, 100.0, "%", 0.0, 0) };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            dsp::simpleDelay (b, sr, (float) v (p, "dL"), (float) v (p, "dR"), (float) v (p, "mL"), (float) v (p, "mR"),
                              (float) v (p, "dry"), on (p, "iL"), on (p, "iR"));
        };
        e.tailSeconds = [] (const ParamValues& p) { return jmax (v (p, "dL"), v (p, "dR")) * 0.001; };
        return e;
    }

    EffectDef echo()
    {
        EffectDef e;
        e.name = "Eco";
        e.params = { ParamSpec::slider ("dL", "Retardo izquierdo", 1.0, 3000.0, 300.0, "ms", 400.0, 1),
                     ParamSpec::slider ("dR", "Retardo derecho", 1.0, 3000.0, 300.0, "ms", 400.0, 1),
                     ParamSpec::slider ("decay", "Decaimiento (realimentacion)", 0.0, 95.0, 50.0, "%", 0.0, 0),
                     ParamSpec::slider ("init", "Volumen del primer eco", 0.0, 100.0, 60.0, "%", 0.0, 0),
                     ParamSpec::slider ("damp", "Amortiguacion de agudos", 500.0, 20000.0, 6000.0, "Hz", 4000.0, 0),
                     ParamSpec::check ("pp", "Eco ping-pong (alterna canales)", false),
                     ParamSpec::slider ("dry", "Senal original", 0.0, 100.0, 100.0, "%", 0.0, 0) };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            dsp::echo (b, sr, (float) v (p, "dL"), (float) v (p, "dR"), (float) v (p, "decay"), (float) v (p, "init"),
                       (float) v (p, "damp"), on (p, "pp"), (float) v (p, "dry"));
        };
        e.tailSeconds = [] (const ParamValues& p) {
            const double d = jmax (v (p, "dL"), v (p, "dR")) * 0.001;
            const double fb = jlimit (0.01, 0.95, v (p, "decay") * 0.01);
            return jmin (30.0, d * std::log (0.001) / std::log (fb) + d);
        };
        return e;
    }

    EffectDef reverb()
    {
        EffectDef e;
        e.name = "Reverberacion";
        e.params = { ParamSpec::slider ("room", "Tamano de la sala", 0.0, 100.0, 70.0, "%", 0.0, 0),
                     ParamSpec::slider ("damp", "Absorcion de agudos", 0.0, 100.0, 40.0, "%", 0.0, 0),
                     ParamSpec::slider ("width", "Amplitud estereo", 0.0, 100.0, 100.0, "%", 0.0, 0),
                     ParamSpec::slider ("pre", "Pre-retardo", 0.0, 200.0, 20.0, "ms", 0.0, 0),
                     ParamSpec::slider ("lo", "Corte de graves (reverb)", 20.0, 1000.0, 80.0, "Hz", 150.0, 0),
                     ParamSpec::slider ("hi", "Corte de agudos (reverb)", 1000.0, 20000.0, 9000.0, "Hz", 6000.0, 0),
                     ParamSpec::slider ("wet", "Senal procesada", 0.0, 100.0, 35.0, "%", 0.0, 0),
                     ParamSpec::slider ("dry", "Senal original", 0.0, 100.0, 100.0, "%", 0.0, 0) };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            dsp::reverb (b, sr, (float) v (p, "room"), (float) v (p, "damp"), (float) v (p, "width"), (float) v (p, "wet"),
                         (float) v (p, "dry"), (float) v (p, "pre"), (float) v (p, "lo"), (float) v (p, "hi"));
        };
        e.tailSeconds = [] (const ParamValues& p) { return 0.5 + v (p, "room") * 0.05 + v (p, "pre") * 0.001; };
        return e;
    }

    EffectDef chorus()
    {
        EffectDef e;
        e.name = "Chorus";
        e.params = { ParamSpec::slider ("voices", "Voces", 1.0, 8.0, 3.0, "", 0.0, 0, 1.0),
                     ParamSpec::slider ("rate", "Velocidad", 0.05, 10.0, 1.2, "Hz", 2.0, 2),
                     ParamSpec::slider ("depth", "Profundidad", 0.0, 20.0, 4.0, "ms", 0.0, 1),
                     ParamSpec::slider ("delay", "Retardo medio", 1.0, 50.0, 15.0, "ms", 0.0, 1),
                     ParamSpec::slider ("fb", "Realimentacion", 0.0, 90.0, 10.0, "%", 0.0, 0),
                     ParamSpec::slider ("spread", "Dispersion estereo", 0.0, 100.0, 60.0, "%", 0.0, 0),
                     ParamSpec::slider ("mix", "Mezcla", 0.0, 100.0, 50.0, "%", 0.0, 0) };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            dsp::chorus (b, sr, (int) v (p, "voices"), (float) v (p, "rate"), (float) v (p, "depth"), (float) v (p, "delay"),
                         (float) v (p, "fb"), (float) v (p, "mix"), (float) v (p, "spread") * 0.01f);
        };
        return e;
    }

    EffectDef flanger()
    {
        EffectDef e;
        e.name = "Flanger";
        e.params = { ParamSpec::slider ("min", "Retardo inicial", 0.0, 10.0, 0.5, "ms", 0.0, 2),
                     ParamSpec::slider ("max", "Retardo final", 0.1, 20.0, 5.0, "ms", 0.0, 2),
                     ParamSpec::slider ("rate", "Velocidad", 0.01, 10.0, 0.3, "Hz", 1.0, 2),
                     ParamSpec::slider ("fb", "Realimentacion", -95.0, 95.0, 50.0, "%", 0.0, 0),
                     ParamSpec::slider ("phase", "Desfase estereo", 0.0, 360.0, 90.0, "grados", 0.0, 0),
                     ParamSpec::choice ("shape", "Forma del LFO", { "Senoidal", "Triangular" }, 0),
                     ParamSpec::check ("inv", "Invertir senal procesada", false),
                     ParamSpec::slider ("mix", "Mezcla", 0.0, 100.0, 50.0, "%", 0.0, 0) };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            dsp::flanger (b, sr, (float) v (p, "min"), (float) v (p, "max"), (float) v (p, "rate"), (float) v (p, "fb"),
                          (float) v (p, "mix"), (float) v (p, "phase"), v (p, "shape") > 0.5, on (p, "inv"));
        };
        return e;
    }

    // --------------------------------------------------------------- Tiempo / tono
    EffectDef timePitch()
    {
        EffectDef e;
        e.name = "Estirar tiempo / tono (Time/Pitch Stretch)";
        e.params = { ParamSpec::choice ("mode", "Modo", { "Estirar tiempo (conserva el tono)", "Cambiar tono (conserva la duracion)",
                                                          "Remuestrear (cambia ambos)" }, 0),
                     ParamSpec::slider ("ratio", "Duracion resultante", 25.0, 400.0, 100.0, "%", 100.0, 1),
                     ParamSpec::slider ("semi", "Transponer", -24.0, 24.0, 0.0, "semitonos", 0.0, 0, 1.0),
                     ParamSpec::slider ("cents", "Ajuste fino", -100.0, 100.0, 0.0, "cents", 0.0, 0, 1.0),
                     ParamSpec::choice ("prec", "Precision", { "Baja (rapida, 1024)", "Media (2048)", "Alta (4096)" }, 1) };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& progress) {
            const int order = 10 + (int) v (p, "prec");
            const int mode = (int) v (p, "mode");
            const double semis = v (p, "semi") + v (p, "cents") / 100.0;
            if (mode == 0)
            {
                if (std::abs (v (p, "ratio") - 100.0) > 0.01)
                    b = dsp::timeStretch (b, v (p, "ratio") / 100.0, order, progress);
            }
            else if (mode == 1)
            {
                if (std::abs (semis) > 0.001)
                    b = dsp::pitchShift (b, semis, order, progress);
            }
            else
            {
                // Remuestreo: como cambiar la velocidad de una cinta
                const double speed = std::pow (2.0, semis / 12.0);
                b = resampleBuffer (b, sr * speed, sr);
            }
        };
        return e;
    }
}

void registerNativeEffects (std::map<int, EffectDef>& reg)
{
    reg[cmd::fxNoiseReduction] = noiseReduction();
    reg[cmd::fxParametricEQ] = parametricEq (44100.0);
    reg[cmd::fxGraphicEQ] = graphicEq();
    reg[cmd::fxDynamics] = dynamics();
    reg[cmd::fxHardLimit] = hardLimiting();
    reg[cmd::fxNormalize] = normalize();
    reg[cmd::fxDelay] = delay();
    reg[cmd::fxEcho] = echo();
    reg[cmd::fxReverb] = reverb();
    reg[cmd::fxChorus] = chorus();
    reg[cmd::fxFlanger] = flanger();
    reg[cmd::fxTimePitch] = timePitch();
}
}
