// Efectos clasicos de Cool Edit Pro 2.1 (Hito 11): definiciones, parametros, graficas y preajustes.
#include "dsp/EffectsRegistry.h"
#include "dsp/ClassicDsp.h"
#include "ui/ClassicPanels.h"
#include "app/CommandIDs.h"

namespace syntri
{
using namespace juce;
namespace cl = dsp::classic;

namespace
{
    double v (const ParamValues& p, const String& id, double def = 0.0) { auto it = p.find (id); return it != p.end() ? it->second : def; }
    bool on (const ParamValues& p, const String& id) { return v (p, id) > 0.5; }
    float f (const ParamValues& p, const String& id, double def = 0.0) { return (float) v (p, id, def); }

    void addPoints (EffectDef& e, const String& prefix, int n, double lo, double hi, double def)
    {
        for (int i = 0; i < n; ++i)
            e.params.push_back (ParamSpec::slider (prefix + String (i), prefix + String (i), lo, hi, def).asHidden());
    }
    ParamValues pts (const String& prefix, std::initializer_list<double> values, ParamValues extra = {})
    {
        int i = 0;
        for (double x : values) extra[prefix + String (i++)] = x;
        return extra;
    }

    // =================================================================== Amplitud
    EffectDef channelMixer()
    {
        EffectDef e;
        e.name = "Mezclador de canales (Channel Mixer)";
        e.params = { ParamSpec::slider ("ll", "Nuevo izquierdo: % de L", -100, 100, 100, "%", 0, 0),
                     ParamSpec::slider ("lr", "Nuevo izquierdo: % de R", -100, 100, 0, "%", 0, 0),
                     ParamSpec::check ("il", "Invertir izquierdo", false),
                     ParamSpec::slider ("rl", "Nuevo derecho: % de L", -100, 100, 0, "%", 0, 0),
                     ParamSpec::slider ("rr", "Nuevo derecho: % de R", -100, 100, 100, "%", 0, 0),
                     ParamSpec::check ("ir", "Invertir derecho", false) };
        auto pr = [] (double ll, double lr, double rl, double rr, double il = 0, double ir = 0) {
            return ParamValues { { "ll", ll }, { "lr", lr }, { "rl", rl }, { "rr", rr }, { "il", il }, { "ir", ir } };
        };
        e.presets = { { "Identidad", pr (100, 0, 0, 100) }, { "Intercambiar canales", pr (0, 100, 100, 0) },
                      { "Mono (suma)", pr (50, 50, 50, 50) }, { "Solo izquierdo en ambos", pr (100, 0, 100, 0) },
                      { "Solo derecho en ambos", pr (0, 100, 0, 100) },
                      { "Quitar voz (karaoke)", pr (100, -100, -100, 100) },
                      { "Ampliar estereo", pr (100, -30, -30, 100) }, { "Estrechar estereo", pr (75, 25, 25, 75) },
                      { "Invertir solo L", pr (100, 0, 0, 100, 1, 0) } };
        e.process = [] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            cl::channelMixer (b, f (p, "ll", 100), f (p, "lr"), f (p, "rl"), f (p, "rr", 100), on (p, "il"), on (p, "ir"));
        };
        return e;
    }

    EffectDef envelope()
    {
        EffectDef e;
        e.name = "Envolvente (Envelope)";
        e.params = { ParamSpec::check ("spline", "Curvas suaves (splines)", true),
                     ParamSpec::slider ("amp", "Amplificacion maxima", 50, 400, 100, "%", 0, 0) };
        addPoints (e, "e", 11, 0.0, 1.0, 1.0);
        e.makeExtra = [] (ParamDialog& d) { return std::make_unique<CurveGraph> (d, "e", 11, CurveGraph::XAxis::time, 0.0f, 1.0f, "ganancia", true); };
        e.extraHeight = 220;
        e.presets = { { "Plano", pts ("e", { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }) },
                      { "Entrada y salida suaves", pts ("e", { 0, 0.6, 0.9, 1, 1, 1, 1, 1, 0.9, 0.6, 0 }) },
                      { "Pulso (Bell)", pts ("e", { 0, 1, 0.5, 0.25, 0.12, 0.06, 0.03, 0.015, 0.01, 0, 0 }) },
                      { "Crescendo", pts ("e", { 0.1, 0.19, 0.28, 0.37, 0.46, 0.55, 0.64, 0.73, 0.82, 0.91, 1 }) },
                      { "Diminuendo", pts ("e", { 1, 0.91, 0.82, 0.73, 0.64, 0.55, 0.46, 0.37, 0.28, 0.19, 0.1 }) },
                      { "Tremolo lento", pts ("e", { 1, 0.3, 1, 0.3, 1, 0.3, 1, 0.3, 1, 0.3, 1 }) },
                      { "Agujero central", pts ("e", { 1, 1, 1, 0.5, 0.1, 0, 0.1, 0.5, 1, 1, 1 }) },
                      { "Swell (oleaje)", pts ("e", { 0.2, 0.5, 1, 0.5, 0.2, 0.5, 1, 0.5, 0.2, 0.5, 1 }) } };
        for (auto& p : e.presets) p.values["spline"] = 1;
        e.process = [] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            auto g = CurveGraph::pointsFrom (p, "e", 11, 1.0f);
            for (auto& x : g) x *= f (p, "amp", 100) * 0.01f;
            cl::envelope (b, g, on (p, "spline"));
        };
        return e;
    }

    EffectDef panExpand()
    {
        EffectDef e;
        e.name = "Panear / Expandir (Pan/Expand)";
        e.params = { ParamSpec::slider ("pan", "Paneo del canal central", -100, 100, 0, "% (izq/der)", 0, 0),
                     ParamSpec::slider ("exp", "Expansion estereo", 0, 300, 100, "%", 100, 0) };
        e.presets = { { "Sin cambios", { { "pan", 0 }, { "exp", 100 } } }, { "Mono (sin estereo)", { { "pan", 0 }, { "exp", 0 } } },
                      { "Ensanchar 150 %", { { "exp", 150 } } }, { "Super ancho 250 %", { { "exp", 250 } } },
                      { "Centro a la izquierda", { { "pan", -60 }, { "exp", 100 } } }, { "Centro a la derecha", { { "pan", 60 }, { "exp", 100 } } },
                      { "Solo ambiente (lados)", { { "pan", -100 }, { "exp", 200 } } } };
        e.process = [] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            cl::panExpand (b, f (p, "pan") / 100.0f, f (p, "exp", 100));
        };
        return e;
    }

    // =================================================================== Retardos
    EffectDef multiTap()
    {
        EffectDef e;
        e.name = "Retardo multi-toma (Multi-Tap Delay)";
        for (int t = 1; t <= 6; ++t)
        {
            const String n (t);
            e.params.push_back (ParamSpec::check ("on" + n, "Toma " + n + " activa", t <= 3));
            e.params.push_back (ParamSpec::slider ("ms" + n, "Toma " + n + " - retardo", 1, 3000, 125.0 * t, "ms", 500, 1));
            e.params.push_back (ParamSpec::slider ("g" + n, "Toma " + n + " - nivel", -40, 0, -3.0 * t, "dB", 0, 1));
            e.params.push_back (ParamSpec::slider ("p" + n, "Toma " + n + " - paneo", -100, 100, t % 2 ? -50 : 50, "", 0, 0));
        }
        e.params.push_back (ParamSpec::slider ("fb", "Realimentacion (ultima toma)", 0, 95, 20, "%", 0, 0));
        e.params.push_back (ParamSpec::slider ("lp", "Filtro de realimentacion", 500, 20000, 8000, "Hz", 4000, 0));
        e.params.push_back (ParamSpec::slider ("dry", "Senal original", 0, 100, 100, "%", 0, 0));
        e.params.push_back (ParamSpec::slider ("wet", "Senal retardada", 0, 100, 60, "%", 0, 0));
        auto pr = [] (std::vector<std::array<double, 3>> taps, double fb, double wet) {
            ParamValues pv { { "fb", fb }, { "wet", wet } };
            for (int t = 0; t < 6; ++t)
            {
                const String n (t + 1);
                pv["on" + n] = t < (int) taps.size() ? 1 : 0;
                if (t < (int) taps.size()) { pv["ms" + n] = taps[(size_t) t][0]; pv["g" + n] = taps[(size_t) t][1]; pv["p" + n] = taps[(size_t) t][2]; }
            }
            return pv;
        };
        e.presets = { { "Eco ritmico 1/8 (120 BPM)", pr ({ { 250, -4, -60 }, { 500, -8, 60 }, { 750, -12, -30 } }, 25, 60) },
                      { "Ping-pong de tomas", pr ({ { 200, -3, -100 }, { 400, -6, 100 }, { 600, -9, -100 }, { 800, -12, 100 } }, 30, 60) },
                      { "Slapback doble", pr ({ { 90, -6, -40 }, { 130, -8, 40 } }, 0, 70) },
                      { "Estadio", pr ({ { 180, -6, -70 }, { 330, -9, 70 }, { 520, -12, -20 }, { 760, -15, 20 }, { 1050, -18, 0 } }, 40, 55) },
                      { "Puntillo (3/16)", pr ({ { 375, -5, -50 }, { 750, -10, 50 } }, 35, 55) },
                      { "Espacio grande", pr ({ { 60, -9, -80 }, { 110, -10, 80 }, { 170, -12, -40 }, { 240, -14, 40 }, { 320, -16, -10 }, { 410, -18, 10 } }, 50, 50) } };
        e.tailSeconds = [] (const ParamValues& p) {
            double mx = 0;
            for (int t = 1; t <= 6; ++t) if (on (p, "on" + String (t))) mx = jmax (mx, v (p, "ms" + String (t)) / 1000.0);
            const double fb = v (p, "fb") / 100.0;
            return mx * (1.0 + (fb > 0.01 ? std::log (0.001) / std::log (fb) : 0.0));
        };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            std::vector<cl::Tap> taps;
            for (int t = 1; t <= 6; ++t)
            {
                const String n (t);
                taps.push_back ({ f (p, "ms" + n), f (p, "g" + n), f (p, "p" + n) / 100.0f, on (p, "on" + n) });
            }
            cl::multiTapDelay (b, sr, taps, f (p, "fb"), f (p, "lp", 8000), f (p, "dry", 100), f (p, "wet", 60));
        };
        return e;
    }

    cl::Room roomFrom (const ParamValues& p)
    {
        cl::Room r;
        r.width = f (p, "w", 8); r.length = f (p, "l", 10); r.height = f (p, "h", 3);
        r.absorption = f (p, "abs", 30) / 100.0f;
        r.srcX = f (p, "sx", 30) / 100.0f; r.srcY = f (p, "sy", 30) / 100.0f;
        r.micX = f (p, "mx", 60) / 100.0f; r.micY = f (p, "my", 70) / 100.0f;
        r.micSpread = f (p, "spread", 1);
        r.order = (int) v (p, "order", 3);
        return r;
    }

    EffectDef echoChamber()
    {
        EffectDef e;
        e.name = "Camara de eco (Echo Chamber)";
        e.params = { ParamSpec::slider ("w", "Ancho de la sala", 1, 60, 8, "m", 10, 1),
                     ParamSpec::slider ("l", "Largo de la sala", 1, 80, 10, "m", 12, 1),
                     ParamSpec::slider ("h", "Alto de la sala", 1.5, 40, 3, "m", 6, 1),
                     ParamSpec::slider ("abs", "Absorcion de las paredes", 0, 95, 30, "%", 0, 0),
                     ParamSpec::slider ("sx", "Fuente: posicion X", 2, 98, 30, "%", 0, 0),
                     ParamSpec::slider ("sy", "Fuente: posicion Y", 2, 98, 30, "%", 0, 0),
                     ParamSpec::slider ("mx", "Microfonos: posicion X", 2, 98, 60, "%", 0, 0),
                     ParamSpec::slider ("my", "Microfonos: posicion Y", 2, 98, 70, "%", 0, 0),
                     ParamSpec::slider ("spread", "Separacion de microfonos", 0, 5, 1, "m", 0, 2),
                     ParamSpec::slider ("order", "Reflexiones (orden)", 1, 6, 3, "", 0, 0, 1),
                     ParamSpec::slider ("dry", "Senal original", 0, 100, 100, "%", 0, 0),
                     ParamSpec::slider ("wet", "Senal de la sala", 0, 200, 60, "%", 0, 0) };
        auto pr = [] (double w, double l, double h, double ab, double o, double wet) {
            return ParamValues { { "w", w }, { "l", l }, { "h", h }, { "abs", ab }, { "order", o }, { "wet", wet } };
        };
        e.presets = { { "Bano de azulejos", pr (2.5, 3, 2.5, 8, 5, 70) }, { "Habitacion pequena", pr (4, 5, 2.7, 35, 3, 50) },
                      { "Sala de estar", pr (6, 8, 3, 45, 3, 45) }, { "Gimnasio", pr (25, 40, 10, 15, 4, 60) },
                      { "Iglesia de piedra", pr (18, 45, 20, 10, 5, 70) }, { "Hueco de escalera", pr (3, 3, 20, 12, 6, 65) },
                      { "Estudio tratado", pr (5, 6, 3, 75, 2, 30) }, { "Coche", pr (1.5, 2.5, 1.5, 55, 3, 40) } };
        e.tailSeconds = [] (const ParamValues& p) { return (v (p, "order", 3) + 1) * std::sqrt (std::pow (v (p, "w", 8), 2) + std::pow (v (p, "l", 10), 2) + std::pow (v (p, "h", 3), 2)) / 343.0; };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& pg) {
            cl::echoChamber (b, sr, roomFrom (p), f (p, "dry", 100), f (p, "wet", 60), pg);
        };
        return e;
    }

    EffectDef fullReverb()
    {
        EffectDef e;
        e.name = "Reverberacion completa (Full Reverb)";
        e.params = { ParamSpec::slider ("decay", "Tiempo de decaimiento (RT60)", 0.1, 20, 2, "s", 2.5, 2),
                     ParamSpec::slider ("pre", "Pre-retardo", 0, 300, 20, "ms", 50, 0),
                     ParamSpec::slider ("size", "Tamano de la sala", 0, 100, 60, "%", 0, 0),
                     ParamSpec::slider ("diff", "Difusion", 0, 100, 70, "%", 0, 0),
                     ParamSpec::slider ("hf", "Amortiguacion de agudos", 1000, 20000, 6000, "Hz", 6000, 0),
                     ParamSpec::slider ("lc", "Corte de graves", 20, 1000, 80, "Hz", 150, 0),
                     ParamSpec::slider ("width", "Anchura estereo", 0, 100, 100, "%", 0, 0),
                     ParamSpec::slider ("dry", "Senal original", 0, 100, 90, "%", 0, 0),
                     ParamSpec::slider ("early", "Primeras reflexiones", 0, 100, 30, "%", 0, 0),
                     ParamSpec::slider ("tail", "Cola de reverberacion", 0, 100, 35, "%", 0, 0) };
        auto pr = [] (double d, double pre, double sz, double hf, double early, double tail, double dry = 90) {
            return ParamValues { { "decay", d }, { "pre", pre }, { "size", sz }, { "hf", hf }, { "early", early }, { "tail", tail }, { "dry", dry } };
        };
        e.presets = { { "Sala de conciertos", pr (2.4, 25, 75, 6500, 25, 35) }, { "Catedral", pr (7.5, 60, 100, 4500, 20, 45) },
                      { "Habitacion", pr (0.6, 5, 25, 8000, 35, 25) }, { "Placa vocal", pr (1.8, 15, 40, 11000, 10, 40) },
                      { "Auditorio", pr (3.2, 35, 85, 5500, 25, 38) }, { "Club de jazz", pr (1.2, 12, 45, 7000, 30, 28) },
                      { "Cueva", pr (5.0, 80, 90, 3000, 40, 45) }, { "Ambiente sutil", pr (0.9, 8, 35, 9000, 20, 15) },
                      { "Solo reverberacion (100 % humedo)", pr (2.5, 25, 70, 6000, 35, 60, 0) } };
        e.tailSeconds = [] (const ParamValues& p) { return v (p, "decay", 2) * 1.2 + v (p, "pre", 20) / 1000.0; };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& pg) {
            cl::FullReverbSettings s;
            s.decaySec = f (p, "decay", 2); s.preDelayMs = f (p, "pre", 20); s.roomSize = f (p, "size", 60) / 100.0f;
            s.diffusion = f (p, "diff", 70) / 100.0f; s.hfDampHz = f (p, "hf", 6000); s.lowCutHz = f (p, "lc", 80);
            s.width = f (p, "width", 100) / 100.0f; s.dryPct = f (p, "dry", 90); s.earlyPct = f (p, "early", 30); s.tailPct = f (p, "tail", 35);
            cl::fullReverb (b, sr, s, pg);
        };
        return e;
    }

    EffectDef phaser()
    {
        EffectDef e;
        e.name = "Phaser de barrido (Sweeping Phaser)";
        e.params = { ParamSpec::slider ("stages", "Etapas pasa-todo", 2, 24, 8, "", 0, 0, 2),
                     ParamSpec::slider ("rate", "Velocidad de barrido", 0.01, 10, 0.5, "Hz", 1, 2),
                     ParamSpec::slider ("lo", "Frecuencia minima", 20, 5000, 200, "Hz", 500, 0),
                     ParamSpec::slider ("hi", "Frecuencia maxima", 100, 20000, 4000, "Hz", 3000, 0),
                     ParamSpec::slider ("fb", "Realimentacion", -95, 95, 50, "%", 0, 0),
                     ParamSpec::slider ("mix", "Mezcla", 0, 100, 50, "%", 0, 0),
                     ParamSpec::slider ("phase", "Desfase estereo", 0, 180, 90, "grados", 0, 0),
                     ParamSpec::choice ("lfo", "Forma del barrido", { "Seno", "Triangulo" }, 0) };
        auto pr = [] (double st, double r, double lo, double hi, double fb, double ph) {
            return ParamValues { { "stages", st }, { "rate", r }, { "lo", lo }, { "hi", hi }, { "fb", fb }, { "phase", ph }, { "mix", 50 } };
        };
        e.presets = { { "Phaser clasico", pr (4, 0.4, 300, 3000, 40, 90) }, { "Barrido lento profundo", pr (12, 0.08, 100, 8000, 70, 120) },
                      { "Jet", pr (8, 0.15, 150, 12000, 85, 0) }, { "Rotativo", pr (6, 5.5, 400, 2500, 30, 180) },
                      { "Burbujas", pr (16, 2.0, 500, 6000, 60, 90) }, { "Sutil estereo", pr (4, 0.25, 400, 2000, 20, 180) } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            cl::sweepingPhaser (b, sr, (int) v (p, "stages", 8), f (p, "rate", 0.5), f (p, "lo", 200), f (p, "hi", 4000),
                                f (p, "fb", 50), f (p, "mix", 50), f (p, "phase", 90), v (p, "lfo") < 0.5);
        };
        return e;
    }

    // =================================================================== Filtros
    EffectDef dynamicEq()
    {
        EffectDef e;
        e.name = "Ecualizacion dinamica (Dynamic EQ)";
        e.params = { ParamSpec::slider ("freq", "Frecuencia", 20, 20000, 6000, "Hz", 1000, 0),
                     ParamSpec::slider ("q", "Q (anchura)", 0.3, 20, 3, "", 2, 2),
                     ParamSpec::slider ("thr", "Umbral", -80, 0, -30, "dB", 0, 1),
                     ParamSpec::slider ("ratio", "Relacion", 1, 20, 4, ":1", 4, 1),
                     ParamSpec::slider ("range", "Ganancia maxima", 0, 36, 12, "dB", 0, 1),
                     ParamSpec::choice ("mode", "Modo", { "Recortar la banda cuando es fuerte", "Realzar la banda cuando es fuerte" }, 0),
                     ParamSpec::slider ("att", "Ataque", 0.1, 200, 3, "ms", 20, 1),
                     ParamSpec::slider ("rel", "Liberacion", 5, 2000, 80, "ms", 200, 0) };
        auto pr = [] (double fr, double q, double thr, double ratio, double range, double mode) {
            return ParamValues { { "freq", fr }, { "q", q }, { "thr", thr }, { "ratio", ratio }, { "range", range }, { "mode", mode } };
        };
        e.presets = { { "De-esser (sibilancias)", pr (6500, 2.5, -32, 6, 15, 0) }, { "Controlar retumbe de graves", pr (120, 1.2, -24, 3, 9, 0) },
                      { "Domar dureza 3 kHz", pr (3000, 2, -30, 4, 8, 0) }, { "Quitar resonancia nasal", pr (1000, 3, -28, 3, 6, 0) },
                      { "Realce de presencia dinamico", pr (4000, 1, -36, 2, 6, 1) }, { "Bombo con pegada", pr (60, 1.5, -30, 2, 6, 1) },
                      { "Plosivas (P, B)", pr (90, 0.8, -20, 8, 18, 0) } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            cl::DynEqSettings s;
            s.freq = f (p, "freq", 6000); s.q = f (p, "q", 3); s.thresholdDb = f (p, "thr", -30); s.ratio = f (p, "ratio", 4);
            s.rangeDb = f (p, "range", 12); s.boost = v (p, "mode") > 0.5; s.attackMs = f (p, "att", 3); s.releaseMs = f (p, "rel", 80);
            cl::dynamicEq (b, sr, s);
        };
        return e;
    }

    constexpr int fftPts = 24;
    EffectDef fftFilter (double sr)
    {
        EffectDef e;
        e.name = "Filtro FFT (FFT Filter)";
        e.params = { ParamSpec::choice ("size", "Tamano de la FFT", { "512", "1024", "2048", "4096", "8192", "16384", "32768" }, 3) };
        addPoints (e, "c", fftPts, -60.0, 20.0, 0.0);
        e.makeExtra = [sr] (ParamDialog& d) {
            return std::make_unique<CurveGraph> (d, "c", fftPts, CurveGraph::XAxis::logFreq, -60.0f, 20.0f, "dB", true, sr);
        };
        e.extraHeight = 260;
        // Curvas en 24 puntos log (20 Hz .. Nyquist): aprox. 20, 27, 36, 49, 66, 88, 119, 160, 216, 291, 392, 528, 711,
        // 958, 1290, 1738, 2341, 3153, 4248, 5722, 7708, 10383, 13987, 22050 Hz
        auto curve = [] (std::function<double (double)> fn) {
            ParamValues pv { { "size", 3 } };
            for (int i = 0; i < fftPts; ++i)
            {
                const double fr = 20.0 * std::pow (22050.0 / 20.0, (double) i / (fftPts - 1));
                pv["c" + String (i)] = jlimit (-60.0, 20.0, fn (fr));
            }
            return pv;
        };
        e.presets = { { "Plano", curve ([] (double) { return 0.0; }) },
                      { "Telefono (Telephone)", curve ([] (double fr) { return fr < 300 || fr > 3400 ? -60.0 : fr < 400 || fr > 3000 ? -12.0 : 0.0; }) },
                      { "Radio AM (Radio)", curve ([] (double fr) { return fr < 150 ? -60.0 : fr > 5000 ? -60.0 : (fr > 1000 && fr < 3000 ? 4.0 : 0.0); }) },
                      { "Quitar retumbe del microfono (Kill The Mic Rumble)", curve ([] (double fr) { return fr < 60 ? -60.0 : fr < 90 ? -24.0 : 0.0; }) },
                      { "Paso bajo 1 kHz", curve ([] (double fr) { return fr < 1000 ? 0.0 : -60.0; }) },
                      { "Paso alto 1 kHz", curve ([] (double fr) { return fr > 1000 ? 0.0 : -60.0; }) },
                      { "Paso banda vocal 300 Hz - 3 kHz", curve ([] (double fr) { return fr > 300 && fr < 3000 ? 0.0 : -60.0; }) },
                      { "Eliminar banda media (1-4 kHz)", curve ([] (double fr) { return fr > 1000 && fr < 4000 ? -60.0 : 0.0; }) },
                      { "Megafono", curve ([] (double fr) { return fr < 500 || fr > 4500 ? -50.0 : (fr > 1500 && fr < 2500 ? 10.0 : 3.0); }) },
                      { "Debajo del agua", curve ([] (double fr) { return fr < 600 ? 3.0 : -45.0; }) } };
        e.process = [] (AudioBuffer<float>& b, double rate, const ParamValues& p, const ProgressFn& pg) {
            cl::fftFilter (b, rate, CurveGraph::pointsFrom (p, "c", fftPts, 0.0f), 9 + (int) v (p, "size", 3), pg);
        };
        return e;
    }

    EffectDef notch()
    {
        EffectDef e;
        e.name = "Filtro de muesca (Notch Filter)";
        for (int i = 1; i <= 6; ++i)
        {
            const String n (i);
            e.params.push_back (ParamSpec::check ("on" + n, "Muesca " + n, i == 1));
            e.params.push_back (ParamSpec::slider ("f" + n, "Frecuencia " + n, 10, 20000, 60.0 * i, "Hz", 500, 1));
        }
        e.params.push_back (ParamSpec::slider ("att", "Atenuacion", 0, 120, 60, "dB", 0, 0));
        e.params.push_back (ParamSpec::choice ("width", "Anchura", { "Super estrecha", "Estrecha", "Media", "Ancha" }, 1));
        e.params.push_back (ParamSpec::check ("dbl", "Doble etapa (mas profundo)", true));
        auto pr = [] (std::vector<double> fr, double att = 60, double w = 1) {
            ParamValues pv { { "att", att }, { "width", w } };
            for (int i = 0; i < 6; ++i)
            {
                pv["on" + String (i + 1)] = i < (int) fr.size() ? 1 : 0;
                if (i < (int) fr.size()) pv["f" + String (i + 1)] = fr[(size_t) i];
            }
            return pv;
        };
        e.presets = { { "Zumbido 60 Hz + armonicos", pr ({ 60, 120, 180, 240, 300, 360 }) },
                      { "Zumbido 50 Hz + armonicos", pr ({ 50, 100, 150, 200, 250, 300 }) },
                      { "Quitar tonos DTMF (grupo bajo)", pr ({ 697, 770, 852, 941 }, 60, 0) },
                      { "Quitar tonos DTMF (grupo alto)", pr ({ 1209, 1336, 1477, 1633 }, 60, 0) },
                      { "Pitido de 1 kHz", pr ({ 1000 }, 90, 0) },
                      { "Silbido de TV (15.7 kHz)", pr ({ 15734 }, 60, 0) },
                      { "De-esser estatico", pr ({ 6000, 8000 }, 12, 3) } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            std::vector<cl::Notch> ns;
            for (int i = 1; i <= 6; ++i) ns.push_back ({ f (p, "f" + String (i)), on (p, "on" + String (i)) });
            static const float qs[] = { 30.0f, 12.0f, 5.0f, 1.5f };
            cl::notchFilter (b, sr, ns, f (p, "att", 60), qs[jlimit (0, 3, (int) v (p, "width", 1))], on (p, "dbl"));
        };
        return e;
    }

    EffectDef scientific()
    {
        EffectDef e;
        e.name = "Filtros cientificos (Scientific Filters)";
        e.params = { ParamSpec::choice ("fam", "Tipo", { "Butterworth (plano)", "Chebyshev (pendiente pronunciada)", "Bessel (fase lineal)" }, 0),
                     ParamSpec::choice ("resp", "Respuesta", { "Paso bajo", "Paso alto", "Paso banda", "Elimina banda" }, 0),
                     ParamSpec::slider ("order", "Orden", 1, 16, 6, "", 0, 0, 1),
                     ParamSpec::slider ("f1", "Corte / frecuencia inferior", 10, 22000, 1000, "Hz", 1000, 0),
                     ParamSpec::slider ("f2", "Frecuencia superior (banda)", 10, 22000, 4000, "Hz", 3000, 0),
                     ParamSpec::slider ("ripple", "Rizado (Chebyshev)", 0.01, 6, 0.5, "dB", 1, 2),
                     ParamSpec::slider ("gain", "Ganancia", -24, 24, 0, "dB", 0, 1) };
        auto pr = [] (double fam, double resp, double order, double f1, double f2 = 4000) {
            return ParamValues { { "fam", fam }, { "resp", resp }, { "order", order }, { "f1", f1 }, { "f2", f2 } };
        };
        e.presets = { { "Paso bajo Butterworth 8 kHz", pr (0, 0, 6, 8000) }, { "Paso alto Butterworth 80 Hz", pr (0, 1, 4, 80) },
                      { "Corte de subgraves 30 Hz", pr (0, 1, 8, 30) }, { "Antialias 20 kHz (Chebyshev)", pr (1, 0, 10, 19500) },
                      { "Banda telefonica (Chebyshev)", pr (1, 2, 6, 300, 3400) }, { "Banda vocal (Bessel)", pr (2, 2, 4, 100, 8000) },
                      { "Paso bajo Bessel 2 kHz (sin ringing)", pr (2, 0, 8, 2000) }, { "Eliminar 50-60 Hz (banda)", pr (1, 3, 4, 45, 65) } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            cl::scientificFilter (b, sr, (cl::Family) (int) v (p, "fam"), (cl::Response) (int) v (p, "resp"), (int) v (p, "order", 6),
                                  v (p, "f1", 1000), v (p, "f2", 4000), v (p, "ripple", 0.5), f (p, "gain"));
        };
        return e;
    }

    // =================================================================== Restauracion
    EffectDef clickPop()
    {
        EffectDef e;
        e.name = "Eliminador de clics y pops (Click/Pop Eliminator)";
        e.params = { ParamSpec::slider ("sens", "Sensibilidad de deteccion", 0, 100, 50, "", 0, 0),
                     ParamSpec::slider ("max", "Tamano maximo del clic", 0.1, 10, 2, "ms", 2, 1),
                     ParamSpec::slider ("passes", "Pasadas", 1, 4, 1, "", 0, 0, 1) };
        e.presets = { { "Suave (pocos clics)", { { "sens", 30 }, { "max", 1 }, { "passes", 1 } } },
                      { "Medio", { { "sens", 50 }, { "max", 2 }, { "passes", 1 } } },
                      { "Vinilo con crepitado", { { "sens", 70 }, { "max", 1.5 }, { "passes", 2 } } },
                      { "Vinilo muy danado", { { "sens", 85 }, { "max", 4 }, { "passes", 3 } } },
                      { "Pops grandes", { { "sens", 40 }, { "max", 8 }, { "passes", 1 } } } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& pg) {
            const int passes = jlimit (1, 4, (int) v (p, "passes", 1));
            for (int i = 0; i < passes; ++i)
                cl::clickPopEliminator (b, sr, f (p, "sens", 50), f (p, "max", 2),
                                        [&] (double x) { return ! pg || pg ((i + x) / passes); });
        };
        return e;
    }

    EffectDef clipRestore()
    {
        EffectDef e;
        e.name = "Restaurar recortes (Clip Restoration)";
        e.params = { ParamSpec::slider ("att", "Atenuacion previa", 0, 12, 3, "dB", 0, 1),
                     ParamSpec::slider ("thr", "Nivel considerado recorte", 90, 100, 98, "% del pico", 0, 1),
                     ParamSpec::slider ("run", "Muestras minimas recortadas", 2, 20, 3, "", 0, 0, 1) };
        e.presets = { { "Normal", { { "att", 3 }, { "thr", 98 }, { "run", 3 } } }, { "Recorte digital fuerte", { { "att", 6 }, { "thr", 99.5 }, { "run", 2 } } },
                      { "Recorte analogico suave", { { "att", 4 }, { "thr", 95 }, { "run", 4 } } } };
        e.process = [] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            cl::clipRestoration (b, f (p, "thr", 98), (int) v (p, "run", 3), f (p, "att", 3));
        };
        return e;
    }

    EffectDef hiss()
    {
        EffectDef e;
        e.name = "Reduccion de siseo (Hiss Reduction)";
        e.params = { ParamSpec::slider ("red", "Reducir siseo en", 0, 60, 20, "dB", 0, 1),
                     ParamSpec::slider ("floor", "Ajuste del piso de ruido", -20, 20, 0, "dB", 0, 1),
                     ParamSpec::slider ("cut", "Solo por encima de", 500, 12000, 3000, "Hz", 3000, 0),
                     ParamSpec::choice ("fft", "Resolucion FFT", { "512", "1024", "2048", "4096", "8192" }, 2) };
        e.presets = { { "Cinta de casete", { { "red", 18 }, { "floor", 2 }, { "cut", 3000 }, { "fft", 2 } } },
                      { "Siseo ligero", { { "red", 10 }, { "floor", 0 }, { "cut", 4000 }, { "fft", 2 } } },
                      { "Siseo fuerte", { { "red", 30 }, { "floor", 5 }, { "cut", 2000 }, { "fft", 3 } } },
                      { "Grabacion antigua", { { "red", 24 }, { "floor", 6 }, { "cut", 1500 }, { "fft", 3 } } },
                      { "Preamplificador ruidoso", { { "red", 15 }, { "floor", 3 }, { "cut", 5000 }, { "fft", 2 } } } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& pg) {
            cl::hissReduction (b, sr, f (p, "red", 20), f (p, "floor"), f (p, "cut", 3000), 9 + (int) v (p, "fft", 2), pg);
        };
        return e;
    }

    // =================================================================== Tiempo / tono
    EffectDef pitchBender()
    {
        EffectDef e;
        e.name = "Doblar tono (Pitch Bender)";
        e.params = { ParamSpec::slider ("range", "Rango de la grafica", 1, 24, 12, "semitonos", 0, 0, 1) };
        addPoints (e, "b", 11, -24.0, 24.0, 0.0);
        e.makeExtra = [] (ParamDialog& d) { return std::make_unique<CurveGraph> (d, "b", 11, CurveGraph::XAxis::time, -24.0f, 24.0f, "semitonos", true); };
        e.extraHeight = 230;
        e.presets = { { "Sin cambio", pts ("b", { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }) },
                      { "Cinta que se detiene", pts ("b", { 0, 0, 0, 0, 0, -1, -2.5, -5, -9, -15, -24 }) },
                      { "Cinta que arranca", pts ("b", { -24, -15, -9, -5, -2.5, -1, 0, 0, 0, 0, 0 }) },
                      { "Subida de una octava", pts ("b", { 0, 1.2, 2.4, 3.6, 4.8, 6, 7.2, 8.4, 9.6, 10.8, 12 }) },
                      { "Bajada de una octava", pts ("b", { 0, -1.2, -2.4, -3.6, -4.8, -6, -7.2, -8.4, -9.6, -10.8, -12 }) },
                      { "Vibrato lento", pts ("b", { 0, 1, 0, -1, 0, 1, 0, -1, 0, 1, 0 }) },
                      { "Disco rayado (wow)", pts ("b", { 0, -2, 0, 2, 0, -2, 0, 2, 0, -2, 0 }) } };
        e.process = [] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            b = cl::pitchBend (b, CurveGraph::pointsFrom (p, "b", 11, 0.0f));
        };
        return e;
    }

    EffectDef doppler()
    {
        EffectDef e;
        e.name = "Efecto Doppler (Doppler Shifter)";
        e.params = { ParamSpec::choice ("path", "Trayectoria", { "Linea recta", "Circular" }, 0),
                     ParamSpec::slider ("dist", "Distancia minima / radio", 0.5, 200, 10, "m", 20, 1),
                     ParamSpec::slider ("speed", "Velocidad", 1, 300, 30, "m/s", 50, 0),
                     ParamSpec::slider ("pass", "Punto de paso (mas cerca)", 0, 100, 50, "%", 0, 0),
                     ParamSpec::slider ("angle", "Angulo", 0, 360, 0, "grados", 0, 0),
                     ParamSpec::check ("vol", "Ajustar volumen con la distancia", true),
                     ParamSpec::check ("pan", "Ajustar paneo segun la direccion", true) };
        auto pr = [] (double path, double dist, double speed, double pass = 50, double angle = 0) {
            return ParamValues { { "path", path }, { "dist", dist }, { "speed", speed }, { "pass", pass }, { "angle", angle }, { "vol", 1 }, { "pan", 1 } };
        };
        e.presets = { { "Coche pasando", pr (0, 8, 28) }, { "Tren rapido", pr (0, 15, 55) }, { "Avion a reaccion", pr (0, 120, 250) },
                      { "Ambulancia lejana", pr (0, 30, 20) }, { "Moto girando", pr (1, 12, 25) }, { "Mosquito alrededor", pr (1, 0.6, 3) },
                      { "Carrera F1", pr (0, 5, 90, 50, 0) } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            cl::DopplerSettings s;
            s.path = (int) v (p, "path"); s.distance = f (p, "dist", 10); s.speed = f (p, "speed", 30); s.passPoint = f (p, "pass", 50) / 100.0f;
            s.angle = f (p, "angle"); s.adjustVolume = on (p, "vol"); s.adjustPan = on (p, "pan");
            cl::doppler (b, sr, s);
        };
        return e;
    }

    // =================================================================== Especiales
    EffectDef brainwave()
    {
        EffectDef e;
        e.name = "Sincronizador de ondas cerebrales (Brainwave Synchronizer)";
        e.params = { ParamSpec::slider ("int", "Intensidad", 0, 100, 60, "%", 0, 0),
                     ParamSpec::slider ("center", "Centrado", -100, 100, 0, "%", 0, 0),
                     ParamSpec::check ("bin", "Anadir tono binaural (para auriculares)", false),
                     ParamSpec::slider ("car", "Portadora binaural", 60, 1000, 200, "Hz", 250, 0),
                     ParamSpec::slider ("tone", "Nivel del tono", -48, 0, -18, "dB", 0, 1) };
        addPoints (e, "w", 9, 0.5, 40.0, 10.0);
        e.makeExtra = [] (ParamDialog& d) { return std::make_unique<CurveGraph> (d, "w", 9, CurveGraph::XAxis::time, 0.5f, 40.0f, "Hz", true); };
        e.extraHeight = 210;
        auto pr = [] (std::initializer_list<double> fr, double in = 60) { return pts ("w", fr, { { "int", in } }); };
        e.presets = { { "Alfa (relajacion, 10 Hz)", pr ({ 10, 10, 10, 10, 10, 10, 10, 10, 10 }) },
                      { "Beta (concentracion, 18 Hz)", pr ({ 18, 18, 18, 18, 18, 18, 18, 18, 18 }) },
                      { "Theta (meditacion, 6 Hz)", pr ({ 10, 8, 7, 6, 6, 6, 6, 6, 6 }) },
                      { "Delta (sueno profundo)", pr ({ 10, 7, 5, 3, 2, 1.5, 1.5, 1.5, 1.5 }) },
                      { "Gamma (40 Hz)", pr ({ 40, 40, 40, 40, 40, 40, 40, 40, 40 }) },
                      { "Descenso alfa a theta", pr ({ 12, 11, 10, 9, 8, 7, 6, 5.5, 5 }) } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn&) {
            cl::BrainwaveSettings s;
            s.freqCurve = CurveGraph::pointsFrom (p, "w", 9, 10.0f);
            s.intensity = f (p, "int", 60) / 100.0f; s.centering = f (p, "center") / 100.0f;
            s.binaural = on (p, "bin"); s.carrierHz = f (p, "car", 200); s.toneDb = f (p, "tone", -18);
            cl::brainwave (b, sr, s);
        };
        return e;
    }

    EffectDef convolution()
    {
        EffectDef e;
        e.name = "Convolucion (Convolution)";
        StringArray srcs { "Impulso cargado (archivo)" };
        srcs.addArray (cl::syntheticImpulseNames());
        e.params = { ParamSpec::choice ("src", "Impulso", srcs, 1),
                     ParamSpec::slider ("mix", "Mezcla (humedo)", 0, 100, 40, "%", 0, 0),
                     ParamSpec::slider ("gain", "Ganancia de salida", -24, 24, 0, "dB", 0, 1),
                     ParamSpec::check ("norm", "Normalizar el impulso", true) };
        e.makeExtra = [] (ParamDialog& d) { return std::make_unique<ImpulsePanel> (d); };
        e.extraHeight = 150;
        for (int i = 0; i < cl::syntheticImpulseNames().size(); ++i)
            e.presets.push_back ({ cl::syntheticImpulseNames()[i], { { "src", i + 1 }, { "mix", i == 4 || i == 5 ? 100 : 40 }, { "norm", 1 } } });
        e.validate = [] {
            return String();
        };
        e.tailSeconds = [] (const ParamValues& p) {
            const int src = (int) v (p, "src", 1);
            if (src == 0) return convolutionImpulse().getNumSamples() / 44100.0;
            static const double lens[] = { 0.8, 3.0, 2.5, 6.0, 0.02, 0.02, 3.5, 1.5 };
            return lens[jlimit (0, 7, src - 1)];
        };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& pg) {
            const int src = (int) v (p, "src", 1);
            const AudioBuffer<float> ir = src == 0 ? convolutionImpulse() : cl::syntheticImpulse (src - 1, sr);
            cl::convolve (b, ir, f (p, "mix", 40), f (p, "gain"), on (p, "norm"), pg);
        };
        return e;
    }

    constexpr int distPts = 11;
    EffectDef distortion()
    {
        EffectDef e;
        e.name = "Distorsion (Distortion)";
        e.params = { ParamSpec::slider ("drive", "Ganancia de entrada", 0, 40, 6, "dB", 0, 1),
                     ParamSpec::slider ("bias", "Asimetria (valvula)", -0.5, 0.5, 0, "", 0, 2),
                     ParamSpec::slider ("out", "Nivel de salida", -40, 6, -6, "dB", 0, 1),
                     ParamSpec::slider ("mix", "Mezcla", 0, 100, 100, "%", 0, 0) };
        addPoints (e, "t", distPts, 0.0, 1.0, 0.0);
        e.makeExtra = [] (ParamDialog& d) {
            auto g = std::make_unique<CurveGraph> (d, "t", distPts, CurveGraph::XAxis::amplitude, 0.0f, 1.0f, "salida", true);
            g->showIdentity = true;
            return g;
        };
        e.extraHeight = 240;
        auto shape = [] (std::function<double (double)> fn, double drive, double out) {
            ParamValues pv { { "drive", drive }, { "out", out }, { "bias", 0 }, { "mix", 100 } };
            for (int i = 0; i < distPts; ++i) pv["t" + String (i)] = jlimit (0.0, 1.0, fn ((double) i / (distPts - 1)));
            return pv;
        };
        e.presets = { { "Lineal (sin distorsion)", shape ([] (double x) { return x; }, 0, 0) },
                      { "Saturacion suave", shape ([] (double x) { return std::tanh (2.0 * x) / std::tanh (2.0); }, 6, -4) },
                      { "Recorte duro", shape ([] (double x) { return jmin (x * 2.0, 0.7); }, 6, -2) },
                      { "Fuzz", shape ([] (double x) { return std::pow (x, 0.25); }, 18, -10) },
                      { "Overdrive de valvula", shape ([] (double x) { return 1.0 - std::exp (-3.0 * x); }, 10, -6) },
                      { "Plegado (foldback)", shape ([] (double x) { return std::abs (std::sin (x * 3.0)); }, 3, -6) },
                      { "Bitcrusher (escalones)", shape ([] (double x) { return std::floor (x * 4.0 + 0.5) / 4.0; }, 0, -3) },
                      { "Expansor de picos", shape ([] (double x) { return x * x; }, 6, 0) } };
        e.presets[4].values["bias"] = 0.15;
        e.process = [] (AudioBuffer<float>& b, double, const ParamValues& p, const ProgressFn&) {
            auto t = CurveGraph::pointsFrom (p, "t", distPts, 0.0f);
            bool allZero = true;
            for (auto x : t) allZero = allZero && x == 0.0f;
            if (allZero) for (int i = 0; i < distPts; ++i) t[(size_t) i] = (float) i / (distPts - 1);
            cl::distortion (b, t, f (p, "drive", 6), f (p, "bias"), f (p, "out", -6), f (p, "mix", 100));
        };
        return e;
    }

    EffectDef vocoder()
    {
        EffectDef e;
        e.name = "Vocoder";
        e.params = { ParamSpec::choice ("car", "Portadora", { "Canal derecho (voz en el izquierdo)", "Sierra", "Ruido (susurro)", "Pulso", "Acorde (quinta + octava)" }, 1),
                     ParamSpec::slider ("note", "Tono de la portadora", 30, 1000, 110, "Hz", 150, 1),
                     ParamSpec::slider ("bands", "Bandas", 4, 64, 16, "", 16, 0, 1),
                     ParamSpec::slider ("bw", "Anchura de banda", 0.3, 4, 1, "x", 1, 2),
                     ParamSpec::slider ("att", "Ataque", 0.5, 100, 5, "ms", 10, 1),
                     ParamSpec::slider ("rel", "Liberacion", 5, 500, 40, "ms", 60, 0),
                     ParamSpec::slider ("mix", "Mezcla", 0, 100, 100, "%", 0, 0),
                     ParamSpec::slider ("out", "Salida", -24, 12, 0, "dB", 0, 1) };
        auto pr = [] (double car, double note, double bands, double att, double rel) {
            return ParamValues { { "car", car }, { "note", note }, { "bands", bands }, { "att", att }, { "rel", rel }, { "mix", 100 } };
        };
        e.presets = { { "Robot clasico", pr (1, 110, 16, 5, 40) }, { "Robot grave", pr (1, 55, 20, 5, 40) },
                      { "Coro sintetico", pr (4, 130.8, 24, 8, 80) }, { "Susurro", pr (2, 110, 32, 3, 30) },
                      { "Voz de daft", pr (3, 98, 12, 3, 25) }, { "Alta definicion (64 bandas)", pr (1, 110, 64, 2, 30) },
                      { "Usar canal derecho como portadora", pr (0, 110, 24, 5, 40) } };
        e.process = [] (AudioBuffer<float>& b, double sr, const ParamValues& p, const ProgressFn& pg) {
            cl::VocoderSettings s;
            s.carrier = (int) v (p, "car", 1); s.carrierHz = f (p, "note", 110); s.bands = (int) v (p, "bands", 16);
            s.bandwidth = f (p, "bw", 1); s.attackMs = f (p, "att", 5); s.releaseMs = f (p, "rel", 40);
            s.mixPct = f (p, "mix", 100); s.outDb = f (p, "out");
            cl::vocoder (b, sr, s, pg);
        };
        return e;
    }

    // =================================================================== Generadores
    EffectDef dtmfGen()
    {
        EffectDef e;
        e.name = "Senales DTMF";
        e.params = { ParamSpec::slider ("tone", "Duracion del tono", 20, 1000, 100, "ms", 150, 0),
                     ParamSpec::slider ("gap", "Pausa entre tonos", 0, 1000, 80, "ms", 150, 0),
                     ParamSpec::slider ("amp", "Volumen", -48, 0, -6, "dB", 0, 1),
                     ParamSpec::slider ("twist", "Twist (grupo alto)", -6, 6, 0, "dB", 0, 1) };
        for (int i = 0; i < DtmfPanel::maxDigits; ++i)
            e.params.push_back (ParamSpec::slider ("d" + String (i), "d", -1, 16, i < 7 ? (double) cl::dtmfCode ("5551234"[i]) : -1.0).asHidden());
        e.makeExtra = [] (ParamDialog& d) { return std::make_unique<DtmfPanel> (d); };
        e.extraHeight = 70;
        auto digits = [] (const char* s, double tone, double gap) {
            ParamValues pv { { "tone", tone }, { "gap", gap } };
            int k = 0;
            for (; s[k] != 0 && k < DtmfPanel::maxDigits; ++k) pv["d" + String (k)] = cl::dtmfCode ((juce_wchar) s[k]);
            for (; k < DtmfPanel::maxDigits; ++k) pv["d" + String (k)] = -1;
            return pv;
        };
        e.presets = { { "Marcacion rapida", digits ("5551234", 70, 50) }, { "Marcacion normal", digits ("5551234", 100, 80) },
                      { "Todos los tonos", digits ("123A456B789C*0#D", 120, 80) }, { "Numero de emergencia", digits ("911", 150, 150) } };
        e.generate = [] (double sr, int chans, const ParamValues& p) {
            return cl::dtmf (sr, chans, DtmfPanel::codesFrom (p), f (p, "tone", 100), f (p, "gap", 80), f (p, "amp", -6), f (p, "twist"));
        };
        return e;
    }

    EffectDef musicGen()
    {
        EffectDef e;
        e.name = "Musica";
        e.params = { ParamSpec::choice ("root", "Tonica", { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" }, 0),
                     ParamSpec::slider ("oct", "Octava", 1, 7, 4, "", 0, 0, 1),
                     ParamSpec::choice ("scale", "Escala", cl::musicScaleNames(), 0),
                     ParamSpec::choice ("pattern", "Patron", { "Escala ascendente", "Escala descendente", "Sube y baja", "Arpegio", "Acordes (I-IV-V)", "Melodia aleatoria" }, 0),
                     ParamSpec::slider ("notes", "Numero de notas", 1, 128, 16, "", 0, 0, 1),
                     ParamSpec::slider ("bpm", "Tempo", 30, 300, 120, "BPM", 0, 0),
                     ParamSpec::choice ("len", "Duracion de nota", { "Redonda", "Blanca", "Negra", "Corchea", "Semicorchea" }, 3),
                     ParamSpec::slider ("legato", "Legato", 5, 100, 90, "%", 0, 0),
                     ParamSpec::choice ("wave", "Timbre", { "Seno", "Triangulo", "Cuadrada", "Sierra", "Organo" }, 0),
                     ParamSpec::slider ("att", "Ataque", 0, 500, 5, "ms", 50, 0),
                     ParamSpec::slider ("rel", "Liberacion", 5, 3000, 150, "ms", 300, 0),
                     ParamSpec::slider ("amp", "Volumen", -48, 0, -9, "dB", 0, 1),
                     ParamSpec::slider ("seed", "Semilla (aleatoria)", 1, 999, 1, "", 0, 0, 1) };
        auto pr = [] (double scale, double pattern, double notes, double bpm, double len, double wave) {
            return ParamValues { { "scale", scale }, { "pattern", pattern }, { "notes", notes }, { "bpm", bpm }, { "len", len }, { "wave", wave } };
        };
        e.presets = { { "Escala de Do mayor", pr (0, 0, 8, 100, 2, 0) }, { "Arpegio de organo", pr (0, 3, 24, 140, 4, 4) },
                      { "Acordes I-IV-V", pr (0, 4, 8, 90, 1, 1) }, { "Blues aleatorio", pr (4, 5, 32, 110, 3, 3) },
                      { "Pentatonica oriental", pr (3, 2, 16, 80, 3, 1) }, { "Escala cromatica", pr (7, 0, 13, 160, 4, 2) } };
        e.generate = [] (double sr, int chans, const ParamValues& p) {
            cl::MusicSettings s;
            static const float beats[] = { 4, 2, 1, 0.5f, 0.25f };
            s.root = (int) v (p, "root"); s.octave = (int) v (p, "oct", 4); s.scale = (int) v (p, "scale"); s.pattern = (int) v (p, "pattern");
            s.notes = (int) v (p, "notes", 16); s.bpm = f (p, "bpm", 120); s.noteBeats = beats[jlimit (0, 4, (int) v (p, "len", 3))];
            s.legato = f (p, "legato", 90) / 100.0f; s.waveform = (int) v (p, "wave"); s.attackMs = f (p, "att", 5);
            s.releaseMs = f (p, "rel", 150); s.ampDb = f (p, "amp", -9); s.seed = (int) v (p, "seed", 1);
            return cl::music (sr, chans, s);
        };
        return e;
    }
}

void registerClassicEffects (std::map<int, EffectDef>& reg)
{
    reg[cmd::fxChannelMixer] = channelMixer();
    reg[cmd::fxEnvelope] = envelope();
    reg[cmd::fxPanExpand] = panExpand();
    reg[cmd::fxMultiTap] = multiTap();
    reg[cmd::fxEchoChamber] = echoChamber();
    reg[cmd::fxFullReverb] = fullReverb();
    reg[cmd::fxPhaser] = phaser();
    reg[cmd::fxDynamicEQ] = dynamicEq();
    reg[cmd::fxFFTFilter] = fftFilter (44100.0);
    reg[cmd::fxNotch] = notch();
    reg[cmd::fxScientific] = scientific();
    reg[cmd::fxClickPop] = clickPop();
    reg[cmd::fxClipRestore] = clipRestore();
    reg[cmd::fxHiss] = hiss();
    reg[cmd::fxPitchBend] = pitchBender();
    reg[cmd::fxDoppler] = doppler();
    reg[cmd::fxBrainwave] = brainwave();
    reg[cmd::fxConvolution] = convolution();
    reg[cmd::fxDistortion] = distortion();
    reg[cmd::fxVocoder] = vocoder();
    reg[cmd::genDTMF] = dtmfGen();
    reg[cmd::genMusic] = musicGen();
}
}
