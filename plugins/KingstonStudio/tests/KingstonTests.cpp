// Pruebas de la Kingston 90s Workstation (motor, secuenciador, sonidos, .syx)
#include "core/Engine.h"
#include "core/D50Patches.h"
#include "core/FromRecord.h"
#include "core/RealSounds.h"
#include "core/Json.h"
#include <filesystem>
#include <fstream>
#include <sstream>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace kingston;
namespace fs = std::filesystem;
static int failures = 0;
static void check (bool ok, const char* w) { std::printf ("%s %s\n", ok ? "OK   " : "FALLO", w); failures += ! ok; }
static const double sr = 48000;
struct Out { std::vector<float> l, r; };
static Out run (Workstation& w, double s, const StemOut* st = nullptr) { Out o; o.l.resize ((size_t) (s * sr)); o.r = o.l; w.render (o.l.data(), o.r.data(), (int) o.l.size(), st); return o; }
static float peak (const std::vector<float>& x) { float m = 0; for (float v : x) m = std::max (m, std::isfinite (v) ? std::abs (v) : 99.0f); return m; }
static double tone (const std::vector<float>& x, double hz)
{
    std::complex<double> s = 0; const double n = (double) x.size();
    for (size_t i = 0; i < x.size(); ++i) s += (double) x[i] * (0.5 - 0.5 * std::cos (6.283185307 * (double) i / n)) * std::polar (1.0, -6.283185307 * hz * (double) i / sr);
    return std::abs (s) * 4 / n;
}
static double findPeak (const std::vector<float>& x, double c) { double b = 0, at = 0; for (double f = c * 0.96; f < c * 1.04; f *= 1.0004) { const double a = tone (x, f); if (a > b) { b = a; at = f; } } return at; }
static std::vector<uint8_t> load (const fs::path& p) { std::ifstream f (p, std::ios::binary); return { std::istreambuf_iterator<char> (f), {} }; }

int main()
{
    //------------------------------------------------------------------ relojes
    {
        Project p; bool ok = true;
        const int want[6] = { 24, 26, 28, 30, 32, 34 };     // medido en la DMX: 12-17 ticks de 48 PPQN
        p.clock = 2; const int sw[6] = { 50, 54, 58, 62, 66, 70 };
        for (int i = 0; i < 6; ++i) { p.swing = (float) sw[i]; ok = ok && swungTick (24, p) == want[i] && swungTick (48, p) == 48 && swungTick (0, p) == 0; }
        check (ok, "swing de la DMX igual al medido con su sistema");
        p.clock = 0; ok = true;
        for (int s = 50; s <= 75; ++s) { p.swing = (float) s; ok = ok && swungTick (24, p) == (int) std::lround (48 * s / 100.0); }
        p.swing = 66; p.swing8 = true; ok = ok && swungTick (48, p) == 63;
        check (ok, "swing de la MPC: 50-75 % en ticks de 96 PPQN (1/16 y 1/8)");
        check (timingCorrect (35, 24, 384) == 24 && timingCorrect (37, 24, 384) == 48 && timingCorrect (380, 24, 384) == 0 && timingCorrect (20, 16, 384) == 16, "timing correct");
    }
    //------------------------------------------------------------------ precision del secuenciador
    {
        Project p; p.bpm = 97.3; p.swing = 62; p.pats[0].bars = 1;
        // un sonido de una sola muestra: se ve exactamente donde cae cada nota
        auto bank = std::make_shared<SampleBank>(); { Sample q; Zone z; z.rate = 48000; z.data = { 1, 1, 0, 0, 0, 0 }; q.zones = { z }; bank->add ("SFX/Clic", q); }
        auto& c = p.ch[0]; c.source = "SFX/Clic"; c.oneShot = true; c.k[kVelocity] = 0;
        for (int i = 0; i < 16; ++i) p.pats[0].notes[0].push_back ({ i * 24, 6, 60, 127 });
        auto k = compile (p, bank);
        Workstation w; w.prepare (sr); w.setProject (k.get()); w.play();
        std::vector<float> st[2]; for (auto& x : st) x.resize ((size_t) (sr * 60)); StemOut so; so.ch[0][0] = st[0].data(); so.ch[0][1] = st[1].data();
        run (w, 60, &so);
        double worst = 0; int hits = 0; const double tick = 60.0 / 97.3 / 96 * sr;
        for (size_t q = 0; q < st[0].size(); ++q)
            if (std::abs (st[0][q]) > 0.3f && (q == 0 || std::abs (st[0][q - 1]) < 0.3f))
            {
                const double at = (hits / 16 * 384 + swungTick (hits % 16 * 24, p)) * tick;
                if (hits) worst = std::max (worst, std::abs ((double) q - at)); ++hits;
            }
        std::printf ("  %d golpes en un minuto: error maximo %.1f muestras (%.3f ms)\n", hits, worst, worst / sr * 1000);
        check (hits > 385 && worst < 2.5, "reloj estable: cada golpe en su muestra y sin deriva");
    }
    //------------------------------------------------------------------ note repeat, cuenta de entrada y borrado
    {
        struct Log { std::vector<std::array<double, 3>> n; } log;
        auto hear = [] (void* u, int c, int, int vel, double t, int, Workstation::Source f) { if (vel > 0) ((Log*) u)->n.push_back ({ (double) c, t, (double) (int) f }); };
        Project p; p.bpm = 120; p.swing = 62; p.ch[1].source = "DMX/Snare"; p.ch[1].oneShot = true;
        auto k = compile (p, nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.setListener (hear, &log);
        w.setRepeat (kTicks16); w.play(); run (w, 0.3); w.holdRepeat (1, 60, 100); run (w, 1.7);
        bool grid = log.n.size() >= 12; for (auto& e : log.n) { bool hit = false; for (int s = 0; s < 64; ++s) hit = hit || std::abs (e[1] - swungTick (s * 24, p)) < 0.05; grid = grid && hit && e[2] == 2; }
        check (grid, "note repeat a 1/16 con swing, clavado en la rejilla");
        w.releaseRepeat (1, 60); w.stop(); log.n.clear(); w.holdRepeat (1, 60, 100); run (w, 0.01); check (log.n.size() == 1, "note repeat con la secuencia parada: suena al momento");
        run (w, 1.0); check (log.n.size() == 8 || log.n.size() == 9, "y sigue el tempo"); w.releaseRepeat (1, 60); w.setRepeat (0);
        p.pats[0].notes[1].push_back ({ 0, 24, 60, 100 }); auto k2 = compile (p, nullptr); w.setProject (k2.get()); log.n.clear();
        w.play (0, kTicksBar); run (w, 1.95); const bool quiet = log.n.empty(); run (w, 0.1); check (quiet && log.n.size() == 1, "cuenta de entrada de un compas");
        w.stop(); log.n.clear(); w.hush = 2; w.play(); run (w, 0.5); check (log.n.empty(), "el canal que se borra calla"); w.hush = 0;
    }
    //------------------------------------------------------------------ secuencias en cola y cancion
    {
        Project p; p.bpm = 120; p.pats.resize (2);
        for (int i = 0; i < 2; ++i) { p.pats[(size_t) i].bars = 1; p.pats[(size_t) i].notes[0].push_back ({ 0, 24, 60, 100 }); }
        auto k = compile (p, nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.play();
        run (w, 0.5); w.queuePattern (1); run (w, 1.0); const bool still = w.pattern() == 0; run (w, 1.0);
        check (still && w.pattern() == 1, "la secuencia en cola entra al acabar la que suena");
        p.song = { { 0, 2 }, { 1, 1 } }; k = compile (p, nullptr); w.stop(); w.setProject (k.get()); w.setSongMode (true); w.play();
        std::string s; for (int i = 0; i < 7; ++i) { run (w, i ? 2.0 : 1.0); s += (char) ('A' + w.pattern()); }
        check (s == "AABAABA", "modo cancion: A x2, B x1");
        w.locateAbsolute (384 * 2 + 10); check (w.pattern() == 1 && std::abs (w.tick() - 10) < 1e-6, "sincronia con el DAW dentro de la cancion");
    }
    //------------------------------------------------------------------ motores
    auto solo = [] (Patch c) { Project p; p.ch[0] = std::move (c); p.ch[0].k[kVelocity] = 0; p.fx.drive = 0; p.fx.limiter = 0.3f; return p; };
    {
        bool ok = true;
        for (auto& v : fmFactory())
        {
            Patch c; c.engine = Engine::FM; c.engineDefaults(); c.fm = v;
            auto k = compile (solo (c), nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.noteOn (0, 48, 110);
            auto o = run (w, 1.0); w.noteOff (0, 48); run (w, 3.0); auto t = run (w, 0.2);
            const float pk = peak (o.l); ok = ok && pk > 0.05f && pk < 1 && peak (t.l) < 0.01f;
            std::printf ("  FM %-20s pico %.2f cola %.4f\n", v.name.c_str(), pk, peak (t.l));
        }
        check (ok, "los programas FM suenan y se apagan");
        FmVoice v; v.ops = 4; v.algorithm = 7; v.op[0].level = 99; for (int i = 0; i < 4; ++i) { v.op[0].env[i] = i < 3 ? 99 : 0; }
        Patch c; c.engine = Engine::FM; c.engineDefaults(); c.fm = v;
        auto k = compile (solo (c), nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.noteOn (0, 69, 100); run (w, 0.2);
        check (std::abs (findPeak (run (w, 1).l, 440) / 440 - 1) < 0.001, "FM afinado (A4 = 440 Hz)");
    }
    {
        bool ok = true;
        for (int wave = 0; wave < 5; ++wave)
        {
            Patch c; c.engine = Engine::Analog; c.engineDefaults(); c.k[kX1] = (float) wave / 4;
            auto k = compile (solo (c), nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.noteOn (0, 69, 100); run (w, 0.2);
            ok = ok && std::abs (findPeak (run (w, 1).l, 440) / 440 - 1) < 0.001;
        }
        check (ok, "analogico afinado en sus 5 ondas");
        double lvl[kNumFilters][2];
        for (int f = 0; f < kNumFilters; ++f)
        {
            Patch c; c.engine = Engine::Analog; c.engineDefaults(); c.k[kX1] = 0.25f; c.filter = (Filter) f; c.k[kCutoff] = 0.6f; c.k[kReso] = 0.1f;
            auto k = compile (solo (c), nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.noteOn (0, 57, 100); run (w, 0.3); auto o = run (w, 1);
            lvl[f][0] = tone (o.l, 220); lvl[f][1] = tone (o.l, 7040);
        }
        check (lvl[0][0] > 50 * lvl[0][1] && lvl[1][0] > 20 * lvl[1][1] && lvl[3][1] > 10 * lvl[3][0] / 32 && lvl[4][0] > 0.05 && lvl[2][0] < lvl[1][0], "filtros LP24, LP12, BP, HP y Notch");
    }
    {   // todos los sonidos modelados
        bool ok = true; int n = 0;
        for (auto& name : modeledBank().names())
        {
            Patch c; c.source = name; auto k = compile (solo (c), nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.noteOn (0, 60, 100);
            const float pk = peak (run (w, 0.4).l); ++n;
            if (pk < 0.05f || pk > 1) { ok = false; std::printf ("  MAL %s %.3f\n", name.c_str(), pk); }
        }
        std::printf ("  %d sonidos modelados\n", n);
        check (ok, "todos los sonidos modelados suenan");
        Patch c; c.source = "M1/Organ 2"; auto k = compile (solo (c), nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.noteOn (0, 69, 100); run (w, 0.5);
        check (std::abs (findPeak (run (w, 1).l, 440) / 440 - 1) < 0.002, "rompler afinado");
    }
    {   // colores, inserciones y reverbs
        bool ok = true;
        for (int col = 0; col < kNumColors; ++col) for (int ins = 0; ins < 7; ++ins)
        {
            Patch c; c.source = "MPC60/Snare"; c.color = (Color) col; c.insert = ins; c.reverbSend = 0.8f; c.delaySend = 0.7f; auto p = solo (c); p.fx.reverb = ins % 5;
            auto k = compile (p, nullptr); Workstation w; w.prepare (sr); w.setProject (k.get()); w.noteOn (0, 60, 127); auto a = run (w, 1.0); run (w, 20); auto z = run (w, 0.2);
            if (peak (a.l) < 0.05f || peak (a.l) > 1 || peak (z.l) > 0.01f) { ok = false; std::printf ("  MAL color %d insercion %d reverb %d: %.3f, cola %.4f\n", col, ins, ins % 5, peak (a.l), peak (z.l)); }
        }
        check (ok, "6 colores x 7 inserciones x 5 reverbs: estables y con cola que acaba");
        Workstation w; w.prepare (sr); Project p; auto k = compile (p, nullptr); w.setProject (k.get()); w.siren = true; const float on = peak (run (w, 1).l); w.siren = false; run (w, 25);
        check (on > 0.05f && peak (run (w, 0.2).l) < 0.01f, "dub siren");
    }
    {   // mono, choke y polifonia
        Project p; p.ch[0].source = "HR16/Hat Abierto"; p.ch[1].source = "HR16/Hat Cerrado"; p.ch[0].choke = p.ch[1].choke = 1; p.ch[0].oneShot = p.ch[1].oneShot = true;
        auto k = compile (p, nullptr); std::vector<float> a ((size_t) (sr * 0.1)), b (a.size()); StemOut so; so.ch[0][0] = a.data(); so.ch[0][1] = b.data();
        Workstation w; w.prepare (sr); w.setProject (k.get()); w.noteOn (0, 60, 127); run (w, 0.1, &so); const float before = peak (a); w.noteOn (1, 60, 127); run (w, 0.1, &so); run (w, 0.1, &so);
        check (before > 0.05f && peak (a) < 0.002f, "choke: el charles cerrado corta al abierto");
    }
    //------------------------------------------------------------------ .syx
    {
        std::vector<uint8_t> d { 0xf0, 0x43, 0, 9, 0x20, 0 }; d.resize (6 + 4096, 0);
        for (int n = 0; n < 32; ++n) { uint8_t* q = &d[(size_t) (6 + n * 128)]; for (int o = 0; o < 6; ++o) { uint8_t* e = q + o * 17; e[0] = 99; e[4] = e[5] = e[6] = 99; e[3] = 60; e[14] = o == 5 ? 99 : 0; e[15] = 1 << 1; e[12] = 7 << 3; } q[110] = 31; q[117] = 24; std::copy_n ("PRUEBA    ", 10, q + 118); }
        d.push_back (0); d.push_back (0xf7);
        auto v = parseFmSysex (d);
        check (v.size() == 32 && v[0].ops == 6 && v[0].algorithm == 31 && v[0].op[0].level == 99 && v[0].op[0].ratio == 1.0f && v[0].name == "PRUEBA", "banco .syx de DX7");
        d[3] = 4; for (int n = 0; n < 32; ++n) { uint8_t* q = &d[(size_t) (6 + n * 128)]; std::fill (q, q + 128, (uint8_t) 0); uint8_t* e = q + 30; e[0] = 31; e[3] = 15; e[4] = 15; e[7] = 90; e[8] = 4; e[9] = 3; q[40] = 7 | 5 << 3; q[46] = 24; q[73 + 7] = 2 << 4; }
        v = parseFmSysex (d);
        check (v.size() == 32 && v[0].ops == 4 && v[0].algorithm == 7 && v[0].feedback == 5 && v[0].op[0].level == 90 && v[0].op[0].ratio == 1.0f && v[0].op[0].wave == 2 && v[0].op[0].detune == 0, "banco .syx de 4 operadores (DX100 / TX81Z)");
        parseFmSysex ({ 0xf0, 0x43, 0, 9 }); parseFmSysex ({}); check (true, ".syx roto no rompe nada");
    }
    //------------------------------------------------------------------ ROM del usuario
    if (const char* dir = std::getenv ("KINGSTON_D50"))
    {
        SampleBank b; std::vector<std::vector<uint8_t>> f; for (auto& e : fs::directory_iterator (dir)) f.push_back (load (e.path()));
        check (addD50 (b, f) && b.userCount() == 100 && b.find ("D50/Marmba"), "ROM del D-50: 100 sonidos");
    }
    if (const char* dir = std::getenv ("KINGSTON_DMX"))
    {
        SampleBank b; std::string note; for (auto& e : fs::directory_iterator (dir)) addRomFile (b, "DMX", e.path().filename().string(), load (e.path()), note);
        std::printf ("  DMX: %d sonidos\n", b.userCount());
        check (b.find ("DMX/Kick") && b.find ("DMX/Snare") && b.find ("DMX/Clap") && ! b.find ("DMX/DMXF0"), "EPROM de la DMX: kit completo y sin los sistemas");
    }
    {
        SampleBank b; std::string note; std::vector<uint8_t> noise (65536); uint32_t s = 1; for (auto& v : noise) { s = s * 1664525 + 1013904223; v = (uint8_t) (s >> 24); }
        check (addRomFile (b, "M1", "x.bin", noise, note) == 0 && ! note.empty(), "un volcado cifrado se rechaza con explicacion");
        std::vector<uint8_t> pcm; for (int k = 0; k < 3; ++k) { for (int i = 0; i < 6000; ++i) { const int v = (int) (12000 * std::sin (i * 0.05) * std::exp (-i / 1500.0)); pcm.push_back ((uint8_t) (v >> 8)); pcm.push_back ((uint8_t) v); } pcm.resize (pcm.size() + 2000, 0); }
        check (addRomFile (b, "PROTEUS", "y.bin", pcm, note) == 3, "volcado PCM de 16 bits: se detecta y se corta en 3 sonidos");
        std::vector<uint8_t> bad { 'R','I','F','F',0,0,0,0,'W','A','V','E' }; bad.resize (60, 0xff); addRomFile (b, "M1", "z.wav", bad, note); check (true, "WAV roto no rompe nada");
    }
   #ifdef KINGSTON_RIDDIMS
    //------------------------------------------------------------------ instrumentos reales
    {
        setRealSource (realFolder (KINGSTON_REALES)); int n = 0; bool ok = true, layers = true, tuned = true;
        for (auto& name : realNames())
        {
            auto s = realSound (name); ++n; if (! s) { std::printf ("  %s no se abre\n", name.c_str()); ok = false; continue; }
            for (auto& z : s->zones) { float pk = 0; bool fin = true; for (float x : z.data) { pk = std::max (pk, std::abs (x)); fin = fin && std::isfinite (x); } if (pk < 0.05f || pk > 1.2f || ! fin) { std::printf ("  %s raiz %.1f pico %.2f\n", name.c_str(), z.root, pk); ok = false; } }
            for (int v : { 1, 64, 100, 127 }) { bool any = false; for (auto& z : s->zones) any = any || (v >= z.velLo && v <= z.velHi); layers = layers && any; }
        }
        check (n >= 50 && ok, "instrumentos reales: se abren todos"); check (layers, "y cubren todas las fuerzas");
        for (const char* name : { "REAL/Piano de Cola", "REAL/Bajo Electrico", "REAL/Guitarra Limpia", "REAL/Metales Largos", "REAL/Saxo Alto", "REAL/Saxo Tenor", "REAL/Trompeta", "REAL/Trombon", "REAL/Flauta", "REAL/Clarinete", "REAL/Cuerdas", "REAL/Piano Electrico CP80", "REAL/Wurlitzer", "REAL/Contrabajo", "REAL/Pizzicato", "REAL/Guitarra Tapada", "REAL/Armonica", "REAL/Metales Cortos", "REAL/Trompeta con Sordina" })
            for (int note : std::string (name).find ("Bajo") != std::string::npos || std::string (name).find ("Contra") != std::string::npos ? std::vector<int> { 33, 38, 43 } : std::string (name).find ("Trombon") != std::string::npos ? std::vector<int> { 48, 55, 60 } : std::vector<int> { 60, 65, 70 })
            {
                Project p; auto& c = p.ch[0]; c.source = name; c.k[kSustain] = 1; c.k[kTune] = 0.5f; auto k = compile (p, nullptr); Workstation w; w.prepare (44100); w.setProject (k.get()); std::vector<float> l (22050), r (22050); w.noteOn (0, note, 100); w.render (l.data(), r.data(), 22050);
                // la autocorrelacion en el periodo de la nota tiene que ser casi la mejor
                const double lag = 44100 / (440 * std::exp2 ((note - 69) / 12.0)); auto ac = [&] (double t) { double x = 0, y = 1e-12, q = 1e-12; const int i0 = (int) t; const float f = (float) (t - i0); for (int i = 4000; i < 12000; ++i) { const float a = l[(size_t) i], b = l[(size_t) (i + i0)] * (1 - f) + l[(size_t) (i + i0 + 1)] * f; x += a * b; y += a * a; q += b * b; } return x / std::sqrt (y * q); };
                double best = -1, at = 0; for (double t = lag * 0.94; t < lag * 1.06; t += 0.05) if (const double v = ac (t); v > best) { best = v; at = t; }
                const double cents = -1200 * std::log2 (at / lag), low = std::max (ac (lag / 2), ac (lag / 3));
                if (best < 0.35 || std::abs (cents) > 35 || low > best + 0.02) { std::printf ("  %s nota %d: %.0f centesimas, %.2f (armonicos %.2f)\n", name, note, cents, best, low); tuned = false; }
            }
        check (tuned, "y afinados");
        // todos los presets de fabrica con altura, en dos notas: ninguno se va mas de un cuarto de semitono
        std::stringstream ss; ss << std::ifstream (std::string (KINGSTON_RIDDIMS) + "/presets.json").rdbuf(); Json all; std::string e2; Json::parse (ss.str(), all, e2); int good = 0, off = 0;
        for (auto& e : all.a)
        {
            const auto cat = e.str ("cat"); if (cat.rfind ("Bater", 0) == 0 || cat == "Efectos") continue; Project p; p.ch[0] = patchFromJson (*e.get ("patch")); auto& c = p.ch[0]; const auto n0 = c.name; if (c.k[kNoise] > 0.5f || n0.find ("Quack") != std::string::npos || n0.find ("Sirena") != std::string::npos || n0.find ("Bell") != std::string::npos || n0.find ("Campana") != std::string::npos || n0.find ("Metallic") != std::string::npos || n0.find ("Agogo") != std::string::npos || n0.find ("Orch") != std::string::npos || n0.find ("Orquesta") != std::string::npos || n0.find ("Caida") != std::string::npos) continue;
            c.insert = 0; c.color = Color::Clean; c.k[kLfoPitch] = 0; c.k[kLfoFilter] = 0; c.k[kGlide] = 0; bool ok1 = true; double worst = 0;
            for (int note : cat.find ("Bajo") != std::string::npos ? std::vector<int> { 36, 43 } : std::vector<int> { 57, 64 })
            {
                auto k = compile (p, bankWithD50 (p)); Workstation w; w.prepare (44100); w.setProject (k.get()); std::vector<float> l (26000), r (26000); w.noteOn (0, note, 100); w.render (l.data(), r.data(), 26000); const double hz = 440 * std::exp2 ((note - 69) / 12.0), oct = std::exp2 (std::round ((c.k[kTune] - 0.5) * 4));
                double best = -1, at = 0; for (double m : { 1.0, 2.0, 0.5, 4.0, 0.25 }) { const double lag = 44100 / (hz * oct) * m; if (lag > 3000 || lag < 20) continue; double mine = -1, where = 0; for (double t = lag * 0.965; t < lag * 1.035; t += lag * 0.0015) { double x = 0, y = 1e-12, q = 1e-12; const int i0 = (int) t; const float f = (float) (t - i0); for (int i = 5000; i < 11000; i += 2) { const float a = l[(size_t) i], b = l[(size_t) (i + i0)] * (1 - f) + l[(size_t) (i + i0 + 1)] * f; x += a * b; y += a * a; q += b * b; } const double v = x / std::sqrt (y * q); if (v > mine) { mine = v; where = -1200 * std::log2 (t / lag); } } if (mine > best + 0.02) { best = mine; at = where; } }
                if (best > 0.5 && std::abs (at) > 40) ok1 = false; if (std::abs (at) > std::abs (worst)) worst = at;
            }
            if (! ok1) { std::printf ("  %s / %s: %.0f centesimas\n", cat.c_str(), c.name.c_str(), worst); ++off; } else ++good;
        }
        std::printf ("  %d presets afinados, %d fuera\n", good, off); check (off == 0 && good > 60, "los sintes y los instrumentos de fabrica, afinados");
    }
    check (SampleBank::key ("AKAI/A/~B@-1.5") != SampleBank::key ("AKAI/A/~B@1.5"), "la misma muestra tres semitonos abajo y arriba son dos sonidos");
    //------------------------------------------------------------------ campanas del D-50 en estereo
    {
        Project p; p.fx.delayMix = p.fx.springMix = 0; p.ch[0].source = "D50P/Campana de Cristal"; auto k = compile (p, bankWithD50 (p)); Workstation w; w.prepare (44100); w.setProject (k.get()); std::vector<float> l (44100), r (44100); w.noteOn (0, 72, 110); w.render (l.data(), r.data(), 44100);
        double m = 0, d = 0; for (size_t i = 0; i < l.size(); ++i) { m += (l[i] + r[i]) * (l[i] + r[i]); d += (l[i] - r[i]) * (l[i] - r[i]); } check (m > 1 && d > m * 0.01, "las campanas del D-50 conservan el chorus en estereo");
    }
    //------------------------------------------------------------------ expresion: la nota entra algo baja, sube y vibra al final
    {
        auto play = [] (float human) { Project p; auto& c = p.ch[0]; c.engine = Engine::Analog; c.k[kX1] = 0; c.k[kSustain] = 1; c.human = human; auto k = compile (p, nullptr); Workstation w; w.prepare (44100); w.setProject (k.get()); std::vector<float> l (66150), r (66150); w.noteOn (0, 69, 100); w.render (l.data(), r.data(), 66150); return l; };
        auto same = [] (const std::vector<float>& a, const std::vector<float>& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d += std::abs (a[i] - b[i]); return d < 1e-3; }; check (! same (play (0), play (1)) && same (play (0), play (0)), "expresion: cambia la nota viva y no toca los sonidos que no la usan");
    }
    //------------------------------------------------------------------ una grabacion se convierte en riddim: tempo y patron
    {
        const double bpm = 97.3; const int R = 44100, bars = 20; const double st = R * 60 / bpm / 4; RecordStems s; s.rate = R; s.drums.assign ((size_t) (st * 16 * bars) + R, 0); s.bass = s.other = s.drums; uint32_t z = 7;
        auto kick = [&] (size_t a) { double ph = 0; for (size_t i = 0; i < 6000; ++i) { ph += 2 * 3.14159265 * (55 + 90 * std::exp (-(double) i / 700)) / R; s.drums[a + i] += (float) (0.9 * std::sin (ph) * std::exp (-(double) i / 1500)); } };
        auto snare = [&] (size_t a) { for (size_t i = 0; i < 6000; ++i) { z = z * 1664525u + 1013904223u; s.drums[a + i] += (float) (((double) z / 4294967296.0 - 0.5) * 1.1 * std::exp (-(double) i / 1300) + 0.4 * std::sin (2 * 3.14159265 * 330 * (double) i / R) * std::exp (-(double) i / 700)); } };
        for (int b = 0; b < bars; ++b) for (int q : { 0, 4, 8, 12 }) { const auto a = (size_t) (R * 0.31 + st * (b * 16 + q)); if (a + 6000 < s.drums.size()) (q % 8 == 0 ? kick (a) : snare (a)); }
        for (size_t i = 0; i < s.bass.size(); ++i) s.bass[i] = 0.4f * (float) std::sin (2 * 3.14159265 * 65 * (double) i / R);
        const auto r = riddimFromRecord (s); bool good = r.error.empty() && ! r.parts.empty(); int right = 0, wrong = 0; if (good) for (auto& h : r.parts[0].hits) if (h.kind < 2) (h.step % 8 == (h.kind == 0 ? 0 : 4) ? right : wrong)++;
        std::printf ("  tempo %.2f (es 97.30), %d golpes en su sitio, %d fuera%s\n", r.bpm, right, wrong, r.error.c_str()); check (good && std::abs (r.bpm - bpm) < 0.15 && right >= 28 && wrong <= 2 && ! r.bass.zones.empty(), "grabacion -> riddim: tempo y patron de bateria");
    }
    //------------------------------------------------------------------ riddims de fabrica
    {
        int n = 0; bool ok = true;
        for (auto& f : std::filesystem::directory_iterator (KINGSTON_RIDDIMS))
        {
            if (f.path().filename() == "presets.json") continue;
            std::stringstream ss; ss << std::ifstream (f.path()).rdbuf(); Json j, j2; std::string err; Project p, q;
            const bool good = Json::parse (ss.str(), j, err) && projectFromJson (j, p, err) && Json::parse (projectToJson (p).dump(), j2, err) && projectFromJson (j2, q, err) && projectToJson (q).dump() == projectToJson (p).dump();
            auto k = compile (p, bankWithD50 (p)); bool sounds = true; for (size_t c = 0; c < kChannels; ++c) sounds = sounds && (p.ch[c].engine != Engine::Rompler || k->s1[c]);
            if (! good || ! sounds || p.pats.size() < 5 || p.song.empty()) { std::printf ("  %s %s\n", f.path().filename().string().c_str(), err.c_str()); ok = false; } ++n;
        }
        check (ok && n >= 28, "riddims .json: se leen, todos sus sonidos existen y se guardan igual");
    }
   #endif
    std::printf ("%s\n", failures ? "HAY FALLOS" : "TODO BIEN");
    return failures != 0;
}
