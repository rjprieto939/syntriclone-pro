// Pruebas del motor del XS-01
#include "dsp/Xs01Presets.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <vector>

using namespace xs01;
static int failures = 0;
static void check (bool ok, const char* w) { std::printf ("%s %s\n", ok ? "OK   " : "FALLO", w); failures += ! ok; }
static const double sr = 48000.0;

static std::vector<float> run (Engine& e, double secs)
{
    std::vector<float> l ((size_t) (secs * sr)), r (l.size());
    e.render (l.data(), r.data(), (int) l.size());
    return l;
}
static float peak (const std::vector<float>& x) { float m = 0; for (float v : x) m = std::max (m, std::abs (v)); return m; }
static double rms (const std::vector<float>& x) { double s = 0; for (float v : x) s += v * v; return std::sqrt (s / (double) x.size()); }
// amplitud de una frecuencia (ventana de Hann)
static double tone (const std::vector<float>& x, double hz)
{
    std::complex<double> s = 0; const double n = (double) x.size();
    for (size_t i = 0; i < x.size(); ++i) s += (double) x[i] * (0.5 - 0.5 * std::cos (2 * M_PI * (double) i / n)) * std::polar (1.0, -2 * M_PI * hz * (double) i / sr);
    return std::abs (s) * 4.0 / n;
}
static double findPeak (const std::vector<float>& x, double lo, double hi, double step)
{
    double best = 0, at = 0;
    for (double f = lo; f <= hi; f += step) { const double a = tone (x, f); if (a > best) { best = a; at = f; } }
    return at;
}

int main()
{
    Params open; open.cutoff = 1; open.reso = 0; open.vcfEg = 0; open.s = 1; open.volume = 1;
    {   // afinacion en todas las octavas y ondas
        bool ok = true;
        static const double mult[4] = { 0.25, 0.5, 1, 2 };
        for (int w = 0; w < 4; ++w) for (int f = 0; f < 4; ++f)
        {
            Engine e; e.prepare (sr); auto p = open; p.wave = w; p.feet = f; e.setParams (p);
            e.noteOn (69); run (e, 0.2);
            const double want = 440 * mult[f], got = findPeak (run (e, 1.0), want * 0.97, want * 1.03, want * 0.0005);
            if (std::abs (got / want - 1) > 0.001) { ok = false; std::printf ("  onda %d pies %d: %.2f (esperado %.2f)\n", w, f, got, want); }
        }
        check (ok, "afinacion: 4 ondas x 32', 16', 8', 4'");
    }
    {   // aliasing: sierra aguda, energia fuera de los armonicos
        Engine e; e.prepare (sr); auto p = open; p.wave = Sawtooth; p.feet = F4; e.setParams (p);
        e.noteOn (88); run (e, 0.2);
        auto x = run (e, 0.5);
        const double f0 = 440 * std::exp2 ((88 + 12 - 69) / 12.0);
        double worst = 0;
        for (double f = 200; f < 15000; f += 37)
        {
            const double d = std::abs (f / f0 - std::round (f / f0)) * f0;
            if (d > 60) worst = std::max (worst, tone (x, f));
        }
        const double db = 20 * std::log10 (worst / tone (x, f0));
        std::printf ("  peor alias: %.1f dB\n", db);
        check (db < -45, "sierra a 2,6 kHz con poco aliasing");
    }
    {   // pendiente del filtro: 12 y 24 dB por octava
        double att[2];
        for (int m = 0; m < 2; ++m)
        {
            auto p = open; p.feet = WhiteNoise; p.slope24 = m == 1; p.cutoff = std::log (500.0f / 20.0f) / std::log (900.0f);
            Engine e; e.prepare (sr); e.setParams (p); e.noteOn (60); run (e, 0.2);
            double a = 0, b = 0;
            for (int k = 0; k < 6; ++k)
            {
                auto x = run (e, 1.0);
                for (double f = 1900; f < 2100; f += 5) a += std::pow (tone (x, f), 2);
                for (double f = 3800; f < 4200; f += 10) b += std::pow (tone (x, f), 2);
            }
            att[m] = 10 * std::log10 (a / b);
        }
        std::printf ("  caida por octava: %.1f y %.1f dB\n", att[0], att[1]);
        check (std::abs (att[0] - 12) < 2 && std::abs (att[1] - 24) < 3, "filtro de 12 dB (CS01) y 24 dB (CS01 II)");
    }
    {   // auto-oscilacion controlada
        bool ok = true;
        for (int m = 0; m < 2; ++m)
        {
            auto p = open; p.reso = 1; p.slope24 = m == 1; p.feet = F32; p.wave = Triangle; p.cutoff = std::log (1000.0f / 20.0f) / std::log (900.0f);
            Engine e; e.prepare (sr); e.setParams (p); e.noteOn (41); run (e, 1.0);
            auto x = run (e, 1.0);
            const double f = findPeak (x, 800, 1250, 2), a = tone (x, f);
            std::printf ("  %s: %.0f Hz, nivel %.3f, pico %.2f\n", m ? "24 dB" : "12 dB", f, a, peak (x));
            ok = ok && std::abs (f - 1000) < 80 && a > 0.02 && peak (x) < 2.0f;
        }
        check (ok, "resonancia a tope: oscila en el corte y no se dispara");
    }
    {   // MONO y POLY 4
        auto p = open; p.wave = Triangle; Engine e; e.prepare (sr); e.setParams (p);
        e.noteOn (60); e.noteOn (64); e.noteOn (67); run (e, 0.3);
        auto x = run (e, 1.0);
        const bool mono = tone (x, 392.0) > 20 * tone (x, 261.63) && e.activeVoices() == 1;
        e.noteOff (67); run (e, 0.3); auto y = run (e, 1.0);
        const bool back = tone (y, 329.63) > 20 * tone (y, 392.0);
        p.lowPriority = true; e.setParams (p); e.noteOn (72); run (e, 0.3); auto z = run (e, 0.5);
        e.noteOff (72); e.noteOn (50); run (e, 0.2); auto z2 = run (e, 0.5);
        check (mono && back, "MONO: manda la ultima nota y al soltarla vuelve la anterior");
        check (tone (z2, 146.83) > 0.1, "MONO con prioridad de nota baja");
        p.poly = true; p.lowPriority = false; e.setParams (p); run (e, 2.0);
        for (int n : { 60, 64, 67, 71 }) e.noteOn (n);
        run (e, 0.3); auto q = run (e, 1.0);
        double lo = 1e9; for (double f : { 261.63, 329.63, 392.0, 493.88 }) { double m = 0; for (double d = -2; d <= 2; d += 0.25) m = std::max (m, tone (q, f + d)); lo = std::min (lo, m); }
        check (e.activeVoices() == 4 && lo > 0.05, "POLY 4: suenan las cuatro notas del acorde");
        e.sustain (true); for (int n : { 60, 64, 67, 71 }) e.noteOff (n); run (e, 1.0);
        const bool held = e.activeVoices() == 4;
        e.sustain (false); run (e, 2.0);
        check (held && e.activeVoices() == 0, "pedal de sostenido");
    }
    {   // soplido
        auto p = open; p.wave = Sawtooth; p.breathVca = true; Engine e; e.prepare (sr); e.setParams (p);
        e.noteOn (60); run (e, 0.2); const double off = rms (run (e, 0.3));
        e.setBreath (1); run (e, 0.2); const double on = rms (run (e, 0.3));
        check (off < 1e-4 && on > 0.05, "BREATH > VCA: el soplido es el volumen");
        p.breathVca = false; p.breathVcf = true; p.cutoff = 0.2f; e.setParams (p);
        e.setBreath (0); run (e, 0.3); const double dark = tone (run (e, 0.5), 2093); e.setBreath (1); run (e, 0.3);
        check (tone (run (e, 0.5), 2093) > 20 * dark, "BREATH > VCF abre el filtro");
        p = open; p.wave = Triangle; p.breathPitch = true; e.setParams (p); run (e, 0.3);
        check (std::abs (findPeak (run (e, 1.0), 265, 290, 0.2) - 277.18) < 0.6, "BREATH > PITCH sube un semitono");
    }
    {   // todos los presets a varias frecuencias de muestreo
        bool ok = presets().size() == 24;
        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (auto& pr : presets())
            {
                Engine e; e.prepare (rate); auto p = pr.p; e.setParams (p);
                for (int n : { 48, 55, 60, 64 }) e.noteOn (n);
                std::vector<float> l ((size_t) rate), r (l.size());
                e.render (l.data(), r.data(), (int) l.size());
                const float pk = peak (l);
                bool fin = true; for (float v : l) fin = fin && std::isfinite (v);
                if (rate == 48000.0) std::printf ("  %-28s pico %.2f\n", pr.name, pk);
                if (! fin || pk < 0.02f || pk > 1.2f) { ok = false; std::printf ("  MAL %s a %.0f: %.3f\n", pr.name, rate, pk); }
            }
        check (ok, "los 24 presets suenan sin saturar ni NaN");
    }
    std::printf ("%s\n", failures ? "HAY FALLOS" : "TODO BIEN");
    return failures != 0;
}
