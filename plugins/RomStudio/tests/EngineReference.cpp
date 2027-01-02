// Los motores de la MPC HYBRID contra las maquinas emuladas: la misma muestra por los dos lados, y cuanto queda al restarlos.
//   OTTO: el nucleo ES5506 de la ASR-10 de XStudio. L6028: las mismas cuentas del chip en MAME (BSD-3, R. Belmont y O. Galibert). L4003: la MPC60 entera, con su sistema.
// uso: EngineReference [carpeta con r0..r3, las cuatro ROM de la MPC60 1.12 en el orden de Mpc60Machine::loadSystem]
#include "core/HybridMachine.h"
#include "core/HybridCurves.h"
#include "core/Mpc60Disk.h"
#include "core/Mpc60Machine.h"
#include "../../ASR10Studio/Source/sound_es5506/Es5506.h"
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <random>
using namespace hybrid; static int bad = 0;
static void check (bool ok, const std::string& t, double v) { std::printf ("[%s] %s  %.1f dB\n", ok ? "BIEN" : "MAL", t.c_str(), v); bad += ! ok; }
static SoundPtr noise (double rate, size_t n, float level) { std::mt19937 r (1); auto s = std::make_shared<Sound>(); s->rate = rate; s->l.resize (n); float a = 0; for (auto& x : s->l) { a += 0.5f * (((int) (r() % 20001) - 10000) / 10000.0f - a); x = a * level; } s->end = (int) n; return s; }
static std::vector<float> play (Machine& m, int n) { std::vector<float> o; float q[12]; for (int i = 0; i < n; ++i) { m.tick (q, 0, 0); o.push_back (q[0]); } return o; }
// lo que queda al restar, con el retardo y el nivel que mejor encajan
static double rest (const std::vector<float>& a, const std::vector<float>& b, int most, size_t from = 200)
{
    double best = 1e9; for (int d = -most; d <= most; ++d) { double ab = 0, bb = 0, aa = 0; for (size_t i = from; i + from < a.size(); ++i) { const long j = (long) i + d; if (j < 0 || j >= (long) b.size()) continue; ab += (double) a[i] * b[(size_t) j]; bb += (double) b[(size_t) j] * b[(size_t) j]; aa += (double) a[i] * a[i]; } const double e = aa - ab * ab / std::max (1e-20, bb); best = std::min (best, e / std::max (1e-20, aa)); } return 10 * std::log10 (std::max (1e-14, best));
}
static Pad padOf (SoundPtr s, float tune = 0) { Pad p; Zone z; z.s = s; p.zones = { z }; p.p[PTune] = tune; return p; }
static std::vector<float> otto (const std::vector<int16_t>& d, double step, int n)
{
    asr10::Es5506 c (16934400, 6); c.readMemory = [&] (int, int, uint32_t a) { return (uint16_t) (a < d.size() ? d[a] : 0); }; const auto w = [&] (int reg, uint32_t v) { for (int i = 0; i < 4; ++i) c.write ((uint32_t) (reg * 4 + i), (uint8_t) (v >> (24 - 8 * i))); }; w (15, 0); w (11, 23); w (1, (uint32_t) std::lround (step * 2048)); w (2, 0xffff); w (4, 0xffff); w (6, 0); w (7, 0xfff0); w (9, 0xfff0); w (15, 0x20); w (1, 0); w (2, (uint32_t) (d.size() - 1) << 11); w (3, 0); w (15, 0); w (0, 0x0300);
    std::vector<int32_t> o ((size_t) n * 12); c.generate_samples (o.data(), n); std::vector<float> x; for (int i = 0; i < n; ++i) x.push_back ((float) o[(size_t) i * 12] / (1 << 19)); return x;
}
static std::vector<float> l6028 (const std::vector<int16_t>& d, double step, int n)
{
    std::vector<float> o; const uint32_t s = (uint32_t) std::lround (step * 4096); uint32_t pos = 0, frac = 0; for (int i = 0; i < n; ++i) { pos += frac >> 12; frac &= 0xfff; if (pos >= d.size()) break; double y = 0; if (frac == 0 || d.size() - pos <= 4) y = d[pos]; else { double w[8], t = 0; for (int k = 0; k < 8; ++k) { const double x = M_PI * ((double) frac / 4096 - (k - 3)); w[k] = std::abs (x) < 1e-12 ? 1 : std::sin (x) / x * (1 + std::cos (x / 4)) / 2; t += w[k]; } for (int k = 0; k < 8; ++k) { const long a = (long) pos + k - 3; if (a >= 0) y += d[(size_t) a] * w[k] / t; } y = std::round (y); } o.push_back ((float) (y / 32768)); frac += s; } return o;
}
int main (int c, char** v)
{
    auto mp = std::make_unique<Machine>(); auto& m = *mp; m.fx[0].on = m.fx[1].on = false;
    for (float tune : { 0.0f, 7.0f, -5.0f, -12.0f }) { auto s = noise (44100, 20000, 0.6f); for (int e : { (int) EngMpc3000, (int) EngMpc2000, (int) EngAsr44 }) { prepare (*s, e); m.setEngine (e); m.setPad (0, padOf (s, tune)); m.play (0, 127); const auto x = play (m, 12000); const double r = std::pow (2.0, tune / 12.0); const auto y = e == EngAsr44 ? otto (s->as[(size_t) e]->l, r, 12000) : l6028 (s->as[(size_t) e]->l, r, 12000); const double q = rest (x, y, 4); check (q < -70, std::string (engineName (e)) + " a " + std::to_string ((int) tune) + " semitonos, contra su chip", q); play (m, 60000); } }
    {      // el filtro de la MPC3000 con los registros que escribe su sistema, contra las cuentas del chip en enteros
        for (const auto& [f, r] : { std::pair { 40, 0 }, { 70, 8 }, { 90, 15 } }) { auto s = noise (44100, 20000, 0.2f); prepare (*s, EngMpc3000); m.setEngine (EngMpc3000); auto p = padOf (s); p.p[PCutoff] = (float) f; p.p[PReso] = (float) r * 100 / 15; m.setPad (0, p); m.play (0, 127); const auto x = play (m, 12000); play (m, 44100); std::vector<float> y; int64_t b = 0, l = 0; const int64_t k = curves::mpc3000Cutoff[f] * 2; for (int i = 0; i < 12000; ++i) { const int64_t h = (int64_t) s->as[EngMpc3000]->l[(size_t) i] * 256 - l - b + ((r * b) >> 4); b += (k * h) >> 15; l += (k * b) >> 15; y.push_back ((float) l / 8388608); } const double q = rest (x, y, 2); check (q < -60, "filtro de la MPC3000, Frequency " + std::to_string (f) + " Reson " + std::to_string (r), q); }
    }
    {      // la SP-1200 contra su esquema: la ganancia a cada frecuencia, respecto a 200 Hz, de los circuitos de las hojas 14 y 17 resueltos en corriente alterna
        using C = std::complex<double>; const auto db = [] (double a) { return 20 * std::log10 (std::max (1e-9, a)); };
        const auto tone = [] (double rate, double f) { auto s = std::make_shared<Sound>(); s->rate = rate; s->l.resize ((size_t) rate); for (size_t i = 0; i < s->l.size(); ++i) s->l[i] = (float) (0.5 * std::sin (2 * M_PI * f * (double) i / rate)); s->end = (int) s->l.size(); return s; };
        const auto level = [&] (SoundPtr s, int ch, double f) { prepare (*s, EngSp1200); m.setEngine (EngSp1200); auto p = padOf (s); p.p[PChannel] = (float) ch; m.setPad (0, p); m.play (0, 127); const auto x = play (m, 24000); play (m, 44100); double re = 0, im = 0; for (int i = 4000; i < 20000; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * M_PI * (i - 4000) / 16000.0), a = 2 * M_PI * f * i / 44100; re += x[(size_t) i] * w * std::cos (a); im += x[(size_t) i] * w * std::sin (a); } return std::hypot (re, im); };
        const double R[4][3] = { { 7.5e3, 3.6e3, 6.2e3 }, { 6.2e3, 3e3, 5.1e3 }, { 5.1e3, 2.4e3, 4.3e3 }, { 4.3e3, 2.2e3, 3.9e3 } };
        const auto circuit = [&] (int k, double f) { const C s (0, 2 * M_PI * f); const double a = R[k][0], b = R[k][1], g = R[k][2], c1 = 4700e-12, cf = 1e-8, c2 = 1e-9; const C v3k = 1.0 + s * c2 * g;      /* nudo 2 = v3k * salida */ const C n1 = v3k * (1.0 + b / g + s * cf * b) - b / g - s * cf * b, in = n1 * (1.0 + a / b + s * c1 * a) - v3k * (a / b); return std::abs (1.0 / in / (1.0 + 2.0 * s * c2 * g + s * s * cf * c2 * g * g)); };
        const auto stair = [] (double f) { const double x = M_PI * f / 26040; return std::sin (x) / x; }; double worst = 0;
        for (int ch = 3; ch <= 8; ++ch) { const double base = level (tone (26040, 200), ch, 200); std::printf ("  SP-1200 canal %d:", ch); for (double f : { 1000.0, 4000.0, 7000.0, 9000.0, 11000.0, 12500.0 }) { const double got = db (level (tone (26040, f), ch, f) / base), want = db (stair (f) * (ch < 7 ? circuit (ch - 3, f) : 1.0)); worst = std::max (worst, std::abs (got - want)); std::printf ("  %.1fk %.1f/%.1f", f / 1000, got, want); } std::printf ("\n"); }
        check (worst < 0.3, "SP-1200: canales 3 a 8 contra el circuito, la mayor diferencia", worst);
        const auto sec = [] (C s, double r, double rq, double h, double b, double l) { const C a = s * r * 1e-9; const double d = r / rq; return l * (a * (a + d) / h - a / b + 1 / l) / (a * (a + d) + 1.0); }; const auto input = [&] (double f) { const C s (0, 2 * M_PI * f); return std::abs (sec (s, 19.1e3, 21e3, 107e3, 118e3, 14.7e3) * sec (s, 13.3e3, 43.2e3, 124e3, 402e3, 47.5e3) * sec (s, 12.1e3, 162e3, 6.19e3, 82.5e3, 3.92e3) / (1.0 + s * 31.6e-6)); };
        const double base = level (tone (44100, 200), 8, 200); worst = 0; std::printf ("  SP-1200 entrada:"); for (double f : { 1000.0, 5000.0, 9000.0, 11000.0, 12500.0, 12900.0 }) { const double got = db (level (tone (44100, f), 8, f) / base), want = db (stair (f) * input (f)); worst = std::max (worst, std::abs (got - want)); std::printf ("  %.1fk %.1f/%.1f", f / 1000, got, want); } const double alias = db (level (tone (44100, 15000), 8, 26040 - 15000) / base), awant = db (stair (11040) * input (15000)); std::printf ("  15k doblado %.1f/%.1f\n", alias, awant); check (worst < 0.4 && std::abs (alias - awant) < 1.5, "SP-1200: filtro de entrada contra el circuito, la mayor diferencia", worst);
    }
    if (c > 1)
    {
        const auto rd = [&] (const char* f) { std::ifstream i (std::string (v[1]) + "/" + f, std::ios::binary); return std::vector<uint8_t> { std::istreambuf_iterator<char> (i), {} }; }; auto wp = std::make_unique<rom90::Mpc60Machine>(); auto& w = *wp; if (! w.loadSystem (rd ("r0"), rd ("r1"), rd ("r2"), rd ("r3"))) { std::printf ("faltan las ROM\n"); return 1; }
        float q[2]; const auto wait = [&] (double s) { for (long i = 0; i < (long) (s * 40000); ++i) w.tick (q); }; const auto key = [&] (int k) { w.key (k, true); wait (0.08); w.key (k, false); wait (0.2); }; const auto until = [&] (int row, const char* t, double s) { for (double k = 0; k < s; k += 0.1) { if (w.text (row).find (t) != std::string::npos) { wait (0.4); return true; } wait (0.1); } return false; };
        auto s = noise (40000, 20000, 0.5f); w.reset(); w.disk = rom90::mpc60Blank(); w.diskIn = true; bool ok = until (0, "Play/Record", 30); w.disk = rom90::mpc60Disk ("ALL_SNDS", "SET", rom90::mpc60SoundSet ({ { "RUIDO", rom90::Perc1, s->l } }, true)); wait (0.3); key (0x6d); key (0x4e); ok = ok && until (0, "Save / Load", 3); key (0x4c); ok = ok && until (2, ".SET", 8); key (0x46); ok = ok && until (0, "Load an All", 6); key (0x46); ok = ok && until (0, "Load/View", 30); key (0x6d); std::printf ("MPC60 con su sistema: %s\n", ok ? "lista" : w.text (0).c_str()); w.volume = 1;
        prepare (*s, EngMpc60); m.setEngine (EngMpc60); double ref = 0, mine = 0; for (int vel : { 127, 96, 64, 32 }) { std::vector<float> y; w.pad (0, vel); for (int i = 0; i < 24000; ++i) { w.tick (q); y.push_back (q[0]); } w.pad (0, 0); wait (0.3); size_t a = 0; while (a < y.size() && std::abs (y[a]) < 1e-5f) ++a; y.erase (y.begin(), y.begin() + (long) (a > 20 ? a - 20 : 0)); y.resize (19000); m.setPad (0, padOf (s)); m.play (0, vel); const auto x = play (m, 20000); play (m, 40000); const auto z = resampled (y, 40000, 44100, 0.98); const auto band = [] (const std::vector<float>& q, double rate) { return resampled (resampled (std::vector<float> (q.begin(), q.begin() + 9000), rate, 30000, 0.94), 30000, 352800, 0.99); }; const auto x8 = band (x, 44100), y8 = band (y, 40000);      // hasta 14 kHz: por encima manda el borde del conversor a 44,1
            double left = rest (x8, y8, 900, 4000); for (int f = 1; f < 16; ++f) { auto q = y8; for (size_t i = 0; i + 1 < q.size(); ++i) q[i] += (y8[i + 1] - y8[i]) * (float) f / 16; left = std::min (left, rest (x8, q, 900, 4000)); } check (left < -30, "MPC60 entera, fuerza " + std::to_string (vel), left); double ex = 0, ey = 0; for (size_t i = 2000; i < 16000; ++i) { ex += x[i] * x[i]; ey += z[i] * z[i]; } if (vel == 127) { ref = ey; mine = ex; } else { const double d = 10 * std::log10 (ex / mine) - 10 * std::log10 (ey / ref); check (std::abs (d) < 0.5, "  y el mismo nivel con esa fuerza: diferencia", d); } }
    }
    std::printf (bad ? "%d MAL\n" : "TODO BIEN\n", bad); return bad;
}
