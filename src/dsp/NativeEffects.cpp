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
        e.presets = { { "Suave (voz)", { { "fft", 1 }, { "reduce", 12 }, { "sens", 1.2 }, { "smooth", 3 }, { "att", 10 }, { "rel", 150 } } },
                      { "Medio", { { "fft", 1 }, { "reduce", 24 }, { "sens", 1.5 }, { "smooth", 2 }, { "att", 5 }, { "rel", 80 } } },
                      { "Agresivo", { { "fft", 2 }, { "reduce", 45 }, { "sens", 2.5 }, { "smooth", 2 }, { "att", 2 }, { "rel", 60 } } },
                      { "Siseo de cinta (hiss)", { { "fft", 2 }, { "reduce", 30 }, { "sens", 2.0 }, { "smooth", 4 }, { "att", 5 }, { "rel", 120 } } },
                      { "Zumbido / hum", { { "fft", 3 }, { "reduce", 40 }, { "sens", 2.0 }, { "smooth", 0 }, { "att", 20 }, { "rel", 300 } } },
                      { "Restauracion de vinilo", { { "fft", 1 }, { "reduce", 20 }, { "sens", 1.8 }, { "smooth", 3 }, { "att", 1 }, { "rel", 50 } } } };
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
        e.presets = { { "Plano (sin cambios)", {} },
                      { "Telefono", { { "hp", 1 }, { "hpf", 400 }, { "lp", 1 }, { "lpf", 3400 }, { "g3", 6 }, { "f3", 1500 }, { "q3", 1.0 } } },
                      { "Radio AM", { { "hp", 1 }, { "hpf", 200 }, { "lp", 1 }, { "lpf", 5000 }, { "g2", 4 }, { "f2", 800 }, { "q2", 0.8 } } },
                      { "Refuerzo de graves", { { "lsf", 100 }, { "lsg", 6 }, { "f1", 60 }, { "g1", 3 }, { "q1", 1.0 } } },
                      { "Refuerzo de agudos", { { "hsf", 8000 }, { "hsg", 6 } } },
                      { "Presencia vocal", { { "hp", 1 }, { "hpf", 80 }, { "f2", 250 }, { "g2", -3 }, { "q2", 1.2 }, { "f4", 3500 }, { "g4", 4 }, { "q4", 1.0 }, { "hsf", 10000 }, { "hsg", 2 } } },
                      { "Quitar retumbe (rumble)", { { "hp", 1 }, { "hpf", 60 } } },
                      { "Quitar zumbido 60 Hz", { { "f1", 60 }, { "g1", -24 }, { "q1", 20 }, { "f2", 120 }, { "g2", -18 }, { "q2", 20 }, { "f3", 180 }, { "g3", -12 }, { "q3", 20 } } },
                      { "Quitar zumbido 50 Hz", { { "f1", 50 }, { "g1", -24 }, { "q1", 20 }, { "f2", 100 }, { "g2", -18 }, { "q2", 20 }, { "f3", 150 }, { "g3", -12 }, { "q3", 20 } } },
                      { "Curva de sonrisa (V)", { { "lsf", 120 }, { "lsg", 5 }, { "f3", 1000 }, { "g3", -3 }, { "q3", 0.7 }, { "hsf", 8000 }, { "hsg", 5 } } },
                      { "Calidez", { { "f1", 200 }, { "g1", 2.5 }, { "q1", 0.7 }, { "hsf", 9000 }, { "hsg", -2 } } } };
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
        auto geq = [] (std::initializer_list<double> gains) {
            ParamValues pv { { "bands", 0 }, { "range", 1 } };
            int i = 0;
            for (double g : gains) pv["g" + String (i++)] = g;
            return pv;
        };
        //                      31   63  125  250  500   1k   2k   4k   8k  16k
        e.presets = { { "Plano", geq ({ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }) },
                      { "Rock", geq ({ 4, 3, 2, 0, -1, -1, 1, 3, 4, 4 }) },
                      { "Pop", geq ({ -1, 1, 3, 4, 3, 0, -1, -1, 1, 2 }) },
                      { "Clasica en V", geq ({ 5, 4, 2, 0, -2, -2, 0, 2, 4, 5 }) },
                      { "Loudness (volumen bajo)", geq ({ 6, 5, 3, 0, 0, 0, 0, 2, 4, 5 }) },
                      { "Claridad de voz", geq ({ -6, -4, -2, 0, 1, 3, 4, 3, 1, 0 }) },
                      { "Jazz", geq ({ 3, 2, 1, 2, -1, -1, 0, 1, 2, 3 }) },
                      { "Electronica", geq ({ 5, 4, 1, 0, -2, 2, 1, 1, 4, 5 }) },
                      { "Hip-hop", geq ({ 6, 5, 2, 3, -1, -1, 1, 0, 2, 3 }) },
                      { "Podcast", geq ({ -8, -4, 0, 1, 2, 3, 3, 2, 0, -2 }) } };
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
        e.params = { ParamSpec::slider ("gateT", "Umbral de puerta", -100.0, 0.0, -90.0, "dB", 0.0, 1),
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
        auto dyn = [] (double gT, double eT, double eR, double cT, double cR, double lT, double knee, double mk, double att, double rel) {
            return ParamValues { { "gateT", gT }, { "expT", eT }, { "expR", eR }, { "compT", cT }, { "compR", cR }, { "limT", lT },
                                 { "knee", knee }, { "makeup", mk }, { "att", att }, { "rel", rel }, { "link", 1 } };
        };
        e.presets = { { "Compresion 2:1 sobre -10 dB", dyn (-100, -100, 1, -10, 2, 0, 4, 2, 10, 150) },
                      { "Compresor suave lento", dyn (-100, -100, 1, -24, 2, 0, 12, 4, 40, 400) },
                      { "Compresor clasico duro", dyn (-100, -100, 1, -18, 6, 0, 0, 6, 2, 80) },
                      { "Voz / radio 4:1", dyn (-70, -55, 2, -22, 4, -1, 6, 6, 3, 100) },
                      { "Limitador clasico duro", dyn (-100, -100, 1, -6, 50, -0.5, 0, 0, 0.5, 60) },
                      { "Limitador clasico suave", dyn (-100, -100, 1, -10, 10, -1, 6, 3, 5, 150) },
                      { "Puerta vocal", dyn (-45, -40, 3, -100 + 100, 1, 0, 2, 0, 1, 80) },
                      { "Puerta de ruido -50 dB", dyn (-50, -50, 1, 0, 1, 0, 0, 0, 1, 60) },
                      { "Expansor (reduce ruido bajo)", dyn (-100, -40, 2, 0, 1, 0, 4, 0, 5, 120) },
                      { "Bateria con pegada", dyn (-60, -60, 1, -20, 4, -0.5, 2, 5, 15, 100) },
                      { "Masterizacion", dyn (-100, -100, 1, -14, 1.6, -0.3, 10, 2, 20, 250) } };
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
        e.presets = { { "Limitar a -0.1 dB", { { "ceil", -0.1 }, { "boost", 0 }, { "look", 7 }, { "rel", 100 }, { "link", 1 } } },
                      { "Limitar a -3 dB", { { "ceil", -3 }, { "boost", 0 }, { "look", 7 }, { "rel", 100 }, { "link", 1 } } },
                      { "Subir 6 dB y limitar", { { "ceil", -0.3 }, { "boost", 6 }, { "look", 7 }, { "rel", 120 }, { "link", 1 } } },
                      { "Masterizacion fuerte (+10 dB)", { { "ceil", -0.3 }, { "boost", 10 }, { "look", 5 }, { "rel", 200 }, { "link", 1 } } },
                      { "Broadcast -1 dB", { { "ceil", -1 }, { "boost", 3 }, { "look", 10 }, { "rel", 300 }, { "link", 1 } } } };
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
        e.presets = { { "Normalizar al 100 % (0 dB)", { { "target", 0.0 }, { "dc", 1 } } },
                      { "Normalizar a -0.1 dB", { { "target", -0.1 }, { "dc", 1 } } },
                      { "Normalizar a -1 dB", { { "target", -1.0 }, { "dc", 1 } } },
                      { "Normalizar a -3 dB", { { "target", -3.0 }, { "dc", 1 } } },
                      { "Normalizar a -6 dB", { { "target", -6.0 }, { "dc", 1 } } } };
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
        e.presets = { { "Slapback", { { "dL", 90 }, { "mL", 40 }, { "dR", 90 }, { "mR", 40 }, { "dry", 100 } } },
                      { "Doblador de voz", { { "dL", 25 }, { "mL", 60 }, { "dR", 35 }, { "mR", 60 }, { "dry", 100 } } },
                      { "Ampliar estereo (Haas)", { { "dL", 0 }, { "mL", 0 }, { "dR", 18 }, { "mR", 80 }, { "dry", 100 } } },
                      { "Eco corto", { { "dL", 150 }, { "mL", 45 }, { "dR", 150 }, { "mR", 45 }, { "dry", 100 } } },
                      { "Eco largo L/R", { { "dL", 375 }, { "mL", 50 }, { "dR", 500 }, { "mR", 50 }, { "dry", 100 } } } };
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
        e.presets = { { "Slap back", { { "dL", 110 }, { "dR", 110 }, { "decay", 10 }, { "init", 55 }, { "damp", 8000 }, { "dry", 100 } } },
                      { "Espacial (spacey)", { { "dL", 420 }, { "dR", 560 }, { "decay", 60 }, { "init", 50 }, { "damp", 4000 }, { "dry", 100 } } },
                      { "Robotico", { { "dL", 12 }, { "dR", 12 }, { "decay", 85 }, { "init", 80 }, { "damp", 20000 }, { "dry", 60 } } },
                      { "Ping-pong estereo", { { "dL", 300 }, { "dR", 300 }, { "decay", 55 }, { "init", 60 }, { "damp", 6000 }, { "pp", 1 }, { "dry", 100 } } },
                      { "Canon (canyon)", { { "dL", 900 }, { "dR", 950 }, { "decay", 50 }, { "init", 45 }, { "damp", 3000 }, { "dry", 100 } } },
                      { "Habitacion pequena", { { "dL", 40 }, { "dR", 55 }, { "decay", 40 }, { "init", 35 }, { "damp", 5000 }, { "dry", 100 } } } };
        return e;
    }

    EffectDef reverb()
    {
        EffectDef e;
        e.name = "Reverberacion rapida (QuickVerb)";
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
        auto rv = [] (double room, double damp, double pre, double wet, double hi) {
            return ParamValues { { "room", room }, { "damp", damp }, { "width", 100 }, { "pre", pre }, { "lo", 80 }, { "hi", hi }, { "wet", wet }, { "dry", 100 } };
        };
        e.presets = { { "Sala de conciertos", rv (85, 35, 30, 35, 9000) },
                      { "Sala grande vacia", rv (95, 15, 45, 45, 12000) },
                      { "Auditorio mediano", rv (75, 40, 25, 30, 8000) },
                      { "Habitacion pequena", rv (40, 60, 5, 25, 7000) },
                      { "Bano", rv (35, 10, 2, 40, 14000) },
                      { "Catedral", rv (100, 20, 60, 50, 7000) },
                      { "Placa (plate) vocal", rv (65, 30, 15, 28, 11000) },
                      { "Ambiente sutil", rv (30, 50, 10, 15, 9000) } };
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
        e.presets = { { "Engrosar (thicken)", { { "voices", 3 }, { "rate", 0.8 }, { "depth", 3 }, { "delay", 12 }, { "fb", 5 }, { "spread", 70 }, { "mix", 40 } } },
                      { "Duo", { { "voices", 2 }, { "rate", 0.5 }, { "depth", 5 }, { "delay", 20 }, { "fb", 0 }, { "spread", 50 }, { "mix", 50 } } },
                      { "Trio", { { "voices", 3 }, { "rate", 0.6 }, { "depth", 6 }, { "delay", 22 }, { "fb", 0 }, { "spread", 80 }, { "mix", 55 } } },
                      { "10 voces (coro)", { { "voices", 8 }, { "rate", 0.4 }, { "depth", 8 }, { "delay", 25 }, { "fb", 10 }, { "spread", 100 }, { "mix", 60 } } },
                      { "Chorus con flanger", { { "voices", 2 }, { "rate", 0.3 }, { "depth", 3 }, { "delay", 4 }, { "fb", 50 }, { "spread", 60 }, { "mix", 50 } } },
                      { "Guitarra limpia", { { "voices", 2 }, { "rate", 1.5 }, { "depth", 2.5 }, { "delay", 8 }, { "fb", 10 }, { "spread", 90 }, { "mix", 45 } } } };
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
        e.presets = { { "Flanger clasico", { { "min", 0.5 }, { "max", 5 }, { "rate", 0.3 }, { "fb", 50 }, { "phase", 90 }, { "mix", 50 } } },
                      { "Despegue de avion (jet)", { { "min", 0.2 }, { "max", 8 }, { "rate", 0.08 }, { "fb", 80 }, { "phase", 0 }, { "mix", 60 } } },
                      { "Barrido", { { "min", 1 }, { "max", 10 }, { "rate", 0.15 }, { "fb", 30 }, { "phase", 180 }, { "shape", 1 }, { "mix", 50 } } },
                      { "Flanger grueso", { { "min", 2 }, { "max", 12 }, { "rate", 0.2 }, { "fb", 70 }, { "phase", 90 }, { "inv", 1 }, { "mix", 55 } } },
                      { "Ciencia ficcion", { { "min", 0.1 }, { "max", 2 }, { "rate", 4 }, { "fb", 90 }, { "phase", 0 }, { "mix", 60 } } } };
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
        e.presets = { { "Subir una octava", { { "mode", 1 }, { "semi", 12 } } },
                      { "Bajar una octava", { { "mode", 1 }, { "semi", -12 } } },
                      { "Ardilla (chipmunk)", { { "mode", 2 }, { "semi", 7 } } },
                      { "Voz grave (monstruo)", { { "mode", 1 }, { "semi", -6 } } },
                      { "Mas lento 50 %", { { "mode", 0 }, { "ratio", 200 } } },
                      { "Mas rapido 25 %", { { "mode", 0 }, { "ratio", 80 } } },
                      { "Cinta lenta (-2 st)", { { "mode", 2 }, { "semi", -2 } } } };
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
