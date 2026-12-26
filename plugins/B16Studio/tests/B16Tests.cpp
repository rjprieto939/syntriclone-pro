// Pruebas de la B-16: cifras del manual de servicio, Dolby C reversible, transporte, pinchado y retorno a cero
#include "core/Machine.h"
#include <chrono>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace b16;
static int bad = 0; static void ok (bool c, const char* what) { std::printf ("%s %s\n", c ? "OK   " : "FALLO", what); bad += ! c; }
static constexpr double SR = 48000, PI = 3.14159265358979323846; static constexpr int B = 480;
static double level (const std::vector<float>& x, double f, size_t from, size_t to) { std::complex<double> c = 0; const double n = (double) (to - from); for (size_t i = from; i < to; ++i) c += (double) x[i] * (0.5 - 0.5 * std::cos (2 * PI * (double) (i - from) / n)) * std::polar (1.0, -2 * PI * f * (double) i / SR); return std::abs (c) * 4 / n; }
struct Rig
{
    std::shared_ptr<Tape> tape = std::make_shared<Tape>(); Machine m { tape }; Controls c; std::vector<std::vector<float>> in, out; std::vector<float> l, r, recorded; std::array<const float*, kTracks> ip {}; std::array<float*, kTracks> op {}; double t = 0; bool feedIn = true;
    Rig() : in (kTracks, std::vector<float> (B)), out (kTracks, std::vector<float> (B)), l (B), r (B) { for (size_t i = 0; i < kTracks; ++i) { ip[i] = in[i].data(); op[i] = out[i].data(); } m.prepare (SR, B); c.tape.wow = c.tape.flutter = 0; c.tape.hiss = -60; }
    void run (double s, double f = 0, float a = kVu) { for (int k = 0; k < (int) (s * SR / B); ++k) { for (size_t i = 0; i < kTracks; ++i) for (size_t j = 0; j < B; ++j) in[i][j] = f > 0 ? a * (float) std::sin (2 * PI * f * (double) (i + 1) * (t + (double) j / SR)) : 0; t += B / SR; m.set (c); m.feed(); m.process (feedIn ? ip.data() : none.data(), op.data(), B); if (c.desk) m.record (feedIn ? ip.data() : none.data(), B); for (size_t j = 0; j < B; ++j) { l[j] = 0; for (auto& o : out) l[j] += o[j]; } recorded.insert (recorded.end(), out[0].begin(), out[0].end()); } }
    std::array<const float*, kTracks> none {}; void press (Command::Kind k, double v = 0) { m.send ({ k, v }); }
};
int main()
{
    {
        DolbyC a, b; a.prepare (SR); b.prepare (SR); double e = 0, s = 0; unsigned q = 1; float lp = 0; for (int i = 0; i < 96000; ++i) { q = q * 1664525u + 1013904223u; lp += ((float) (int) q * 4.6e-10f * (float) std::pow (std::sin (i * 0.0002), 4) - lp) * 0.4f; const float y = b.decode (a.encode (lp * 0.5f)); e += (y - lp * 0.5) * (y - lp * 0.5); s += lp * lp * 0.25; }
        std::printf ("  error %.0f dB\n", 10 * std::log10 (e / s)); ok (e / s < 1e-7, "Dolby C: el decodificador deshace exacto el codificador");
        DolbyC d; d.prepare (SR); std::vector<float> y (48000); for (size_t i = 0; i < y.size(); ++i) y[i] = d.encode (kVu * db (-60) * (float) std::sin (2 * PI * 2000 * (double) i / SR)); const double g = 20 * std::log10 (level (y, 2000, 24000, 48000) / (kVu * db (-60))); std::printf ("  realce a -60 dB: %.1f dB\n", g); ok (g > 16 && g < 21, "Dolby C: unos 20 dB de realce en lo flojo");
    }
    {
        Rig g; g.run (1, 1000); std::vector<float> v (g.recorded.end() - 24000, g.recorded.end()); const double f1 = level (v, 1000, 0, 24000); std::printf ("  0 VU a 1 kHz: %+.2f dB\n", 20 * std::log10 (f1 / kVu)); ok (std::abs (20 * std::log10 (f1 / kVu)) < 0.5, "entrada en vivo: 0 VU entra y sale");
        ok (std::abs (g.m.meter (0)) < 0.8f, "medidor en 0 VU");
        const double x = 20 * std::log10 (level (v, 2000, 0, 24000) / f1); std::printf ("  diafonia de la pista 2 en la 1: %.1f dB\n", x); ok (x < -45 && x > -62, "diafonia de unos 55 dB");
    }
    {
        Rig g; g.c.monitorAll = false; g.c.track[0].armed = true; g.press (Command::record); g.run (0.1); ok (g.m.recording() && g.m.mode() == Mode::stop, "REC parado: espera a PLAY"); g.press (Command::play); g.run (3, 500); ok (g.m.recording() && g.m.mode() == Mode::play && std::abs (g.m.speed() - 1) < 1e-4, "PLAY graba a 15 ips"); g.press (Command::stop); g.run (0.6); ok (g.m.mode() == Mode::stop && g.m.speed() == 0, "STOP frena la cinta");
        ok (g.tape->has (0) && ! g.tape->has (1), "solo se graba la pista armada"); const double here = g.m.seconds(); std::printf ("  posicion %.2f s\n", here); ok (here > 2.8 && here < 3.2, "contador");
        g.c.track[0].armed = false; g.press (Command::zero); g.run (3); std::printf ("  tras ZERO: %.3f s\n", g.m.seconds()); ok (std::abs (g.m.seconds()) < 0.01 && g.m.mode() == Mode::stop, "ZERO RETURN para en cero");
        g.recorded.clear(); g.press (Command::play); g.run (2.5); const double f = level (g.recorded, 500, 48000, 96000); std::printf ("  reproduce a %+.2f dB\n", 20 * std::log10 (f / kVu)); ok (std::abs (20 * std::log10 (f / kVu)) < 0.6, "reproduce lo grabado a su nivel");
        g.press (Command::stop); g.run (0.5); g.press (Command::zero); g.run (3); g.c.tape.pitchOn = true; g.c.tape.pitch = 0.1f; g.recorded.clear(); g.press (Command::play); g.run (2); ok (level (g.recorded, 550, 48000, 90000) > kVu * 0.8 && level (g.recorded, 500, 48000, 90000) < kVu * 0.05, "PITCH +10 % sube el tono");
        g.c.tape.pitchOn = false; g.c.tape.slow = true; g.press (Command::stop); g.run (0.5); g.press (Command::zero); g.run (3); g.recorded.clear(); g.press (Command::play); g.run (3); ok (level (g.recorded, 250, 60000, 120000) > kVu * 0.6, "7,5 ips: una octava abajo");
    }
    {
        // pinchar en mitad de un tono: sin saltos
        Rig g; g.c.monitorAll = false; g.c.tape.nr = false; g.c.track[0].armed = true; g.press (Command::record); g.press (Command::play); g.run (4, 100); g.press (Command::stop); g.run (0.5); g.press (Command::zero); g.run (3); g.press (Command::play); g.run (1, 100, 0); g.press (Command::record); g.run (1, 100, 0.001f); g.press (Command::record); g.run (1, 100, 0); g.press (Command::stop); g.run (0.5);
        float jump = 0; bool hole = false; for (int64_t i = 24000; i < 130000; ++i) jump = std::max (jump, std::abs (g.tape->at (0, i + 1) - g.tape->at (0, i))); float q = 0; for (int64_t i = 70000; i < 80000; ++i) q = std::max (q, std::abs (g.tape->at (0, i))); hole = q < kVu * 0.05f; std::printf ("  salto maximo %.4f (el tono solo: %.4f)\n", jump, kVu * 2 * PI * 100 / SR); ok (jump < kVu * 2 * PI * 100 / SR * 1.6 && hole, "pinchado de entrada y salida sin chasquidos");
    }
    {
        Rig g; g.m.jump (300); g.press (Command::zero); double s = 0; while (g.m.returning() || s < 0.2) { g.run (0.1); s += 0.1; if (s > 200) break; } std::printf ("  5 minutos rebobinados en %.0f s, queda en %.3f\n", s, g.m.seconds()); ok (std::abs (g.m.seconds()) < 0.01 && s > 15 && s < 60, "retorno a cero: rapida, media a 1 min, lenta a 10 s");
        g.press (Command::forward); g.run (4); ok (g.m.speed() > 19 && g.m.mode() == Mode::forward, "FAST FWD a unas 19 veces"); g.press (Command::play); g.run (0.1); ok (g.m.speed() > 2, "frena antes de enganchar"); g.run (2); ok (g.m.mode() == Mode::play && std::abs (g.m.speed() - 1) < 0.01, "de FAST a PLAY sin pasar por STOP");
        g.press (Command::pause); g.run (0.5); ok (g.m.mode() == Mode::pause && g.m.speed() == 0, "PAUSE"); g.press (Command::pause); g.run (0.5); ok (g.m.mode() == Mode::play, "PAUSE otra vez sigue"); g.press (Command::resetCounter); g.run (1); ok (std::abs (g.m.counter() - 1) < 0.05, "RESET del contador");
        g.m.send ({ Command::locate, 100 }); g.run (30); ok (g.m.seconds() > 100 && g.m.mode() == Mode::play, "LOCATE sonando: va y sigue");
    }
    {
        Rig g; g.c.follow = true; g.c.monitorAll = false; g.c.track[0].armed = true; g.m.set (g.c); g.press (Command::record); double p = 10; g.m.host (true, p); for (int k = 0; k < 200; ++k) { g.m.host (true, p); p += B / SR; g.run (B / SR + 1e-9, 300); } g.m.host (false, p); g.run (0.1); ok (g.tape->end (0) > 11.9 * SR && g.tape->end (0) < 12.1 * SR && g.tape->at (0, (int64_t) (9.9 * SR)) == 0, "sigue la posicion del DAW y graba en su sitio");
    }
    {
        Rig g; std::vector<float> w (96000); for (size_t i = 0; i < w.size(); ++i) w[i] = kVu * (float) std::sin (2 * PI * 440 * (double) i / SR); Shared h; h.set (SR, g.c.tape); ok (Machine::lay (*g.tape, 3, w.data(), 96000, 1.0, h) && g.tape->end (3) == 144000, "WAV a la cinta"); g.c.monitorAll = false; for (int t = 0; t < kTracks; ++t) Machine::lay (*g.tape, t, w.data(), 96000, 0, h);
        g.c.tape.wow = g.c.tape.flutter = 0.3f; g.c.tape.hiss = 0; g.press (Command::play); const auto t0 = std::chrono::steady_clock::now(); g.run (2); const double e = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 2; std::printf ("  16 pistas de cinta: %.1f %% de un nucleo\n", e * 100); g.c.monitorAll = true; const auto t1 = std::chrono::steady_clock::now(); g.run (2, 200); std::printf ("  16 pistas en vivo: %.1f %%\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count() * 50); bool finite = true; for (float x : g.l) finite = finite && std::isfinite (x); ok (finite, "mezcla de las 16 estable");
        for (float s : { 0.0f, 1.0f }) for (int f = 0; f < 3; ++f) { g.c.tape.saturation = g.c.tape.wear = s; g.c.tape.formula = f; g.c.tape.bias = s * 2 - 1; g.c.tape.drive = 15; g.run (0.5, 5000, 1.0f); for (float x : g.l) finite = finite && std::abs (x) < 60; } ok (finite, "mandos al tope: estable");
    }
    {
        Rig g; g.m.set (g.c); g.c.monitorAll = false; g.c.track[4].armed = true; g.m.set (g.c); g.m.jump (5); g.m.feed(); g.m.startAt (5, true); g.run (1, 200); g.press (Command::stop); g.run (0.6); ok (g.tape->end (4) > 6 * SR && std::abs (g.tape->at (4, (int64_t) (5 * SR) + 12)) > 0.1f, "arranque inmediato: el primer golpe queda entero");
    }
    {
        // tras la consola: lo que se toca encima de la cinta queda donde se oyo
        Rig g; g.c.tape.nr = false; g.c.desk = true; g.c.track[0].armed = true; g.m.set (g.c); g.press (Command::record); g.press (Command::play); g.run (1, 0); double heard = 0; g.recorded.clear(); g.c.track[1].armed = false; g.run (1, 0); (void) heard; g.press (Command::stop); g.run (0.5);
        Shared h; h.set (SR, g.c.tape); std::vector<float> click (48000, 0.0f); for (size_t i = 24000; i < 24100; ++i) click[i] = kVu; Machine::lay (*g.tape, 2, click.data(), 48000, 0, h); g.c.track[0].armed = false; g.press (Command::zero); g.run (3); g.c.track[1].armed = true; g.press (Command::record); g.press (Command::play); std::vector<float> back (B); for (int k = 0; k < 130; ++k) { g.m.set (g.c); g.m.feed(); g.m.process (g.none.data(), g.op.data(), B); std::array<const float*, kTracks> in {}; in[1] = g.out[2].data(); g.m.record (in.data(), B); } int64_t a = 0, b = 0; float pa = 0, pb = 0; for (int64_t i = 20000; i < 30000; ++i) { if (std::abs (g.tape->at (2, i)) > pa) { pa = std::abs (g.tape->at (2, i)); a = i; } if (std::abs (g.tape->at (1, i)) > pb) { pb = std::abs (g.tape->at (1, i)); b = i; } } std::printf ("  copiar la pista 3 a la 2: %lld muestras de diferencia\n", (long long) (b - a)); ok (pb > 0.05f && std::llabs (b - a) < 60, "grabar encima queda alineado con lo grabado");
    }
    std::puts (bad ? "HAY FALLOS" : "TODO BIEN"); return bad != 0;
}
