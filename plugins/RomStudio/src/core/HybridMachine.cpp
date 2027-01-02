#include "HybridMachine.h"
#include "HybridCurves.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace hybrid
{
namespace
{
constexpr double kEngineRate[kEngines] = { 40000, 44100, 44100, 52080, 29761, 44100 };      // la SP-1200 va a 26,04 kHz y su convertidor sostiene cada muestra: aqui, dos pasos por muestra
constexpr int kVoices[kEngines] = { 16, 32, 32, 8, 31, 23 }; constexpr float kPi = 3.14159265f;
// Lo que hace cada chip, igual que en las maquinas emuladas de XStudio (y comprobado contra ellas: tests/EngineReference.cpp):
//   L4003 (MPC60): 40 kHz, 12 bits con realce, salta muestras sin interpolar (paso 4.12)
//   L6028 (MPC3000 y MPC2000XL, el mismo chip): 44,1 kHz, 16 bits, lectura de 8 puntos con 4096 posiciones, filtro de estado variable de 12 dB por octava
//   SP-1200: 26,04 kHz, 12 bits lineales, salta muestras; cada pareja de canales con su filtro
//   ES5506 OTTO (ASR-10): 29,761 kHz con 31 voces (44,1 con 23), 16 bits, lectura lineal con 11 bits de fraccion, cuatro polos sin resonancia
struct Sinc8 { float t[4096][8]; Sinc8() { for (int p = 0; p < 4096; ++p) { float sum = 0; for (int i = 0; i < 8; ++i) { const double d = i - 3 - p / 4096.0, w = 0.5 + 0.5 * std::cos (3.14159265358979 * std::clamp (d / 4.0, -1.0, 1.0)); t[p][i] = float ((std::abs (d) < 1e-9 ? 1.0 : std::sin (3.14159265358979 * d) / (3.14159265358979 * d)) * w); sum += t[p][i]; } for (auto& x : t[p]) x /= sum; } } };
const Sinc8& sinc8() { static const Sinc8 s; return s; }
float hz (float cutoff) { return 30.0f * std::pow (2.0f, std::clamp (cutoff, 0.0f, 1.0f) * 9.4f); }
template <size_t N> float along (const uint16_t (&t)[N], float at) { const float x = std::clamp (at, 0.0f, 1.0f) * (float) (N - 1); const size_t i = std::min ((size_t) x, N - 2); return (float) t[i] + ((float) t[i + 1] - (float) t[i]) * (x - (float) i); }
// la fuerza del golpe: lineal en las MPC y la SP (en la MPC3000, su sistema escribe fuerza x 0x81 en el volumen del chip); en la ASR, por su curva de volumen
float strength (int e, float f)
{
    if (e < EngAsr10) return f; const auto amp = [] (size_t i) { const int v = curves::asrVolume[i]; return std::ldexp ((float) (256 + ((v >> 4) & 255)) / 512, (v >> 12) - 15); }; const float x = f * 99; const size_t i = std::min ((size_t) x, (size_t) 98); return f <= 0 ? 0 : (amp (i) + (amp (i + 1) - amp (i)) * (x - (float) i)) / amp (99);
}
}
// el corte como lo escribe cada maquina: 0-100 en la MPC3000 y la 2000XL, 0-150 en la ASR-10; la MPC60 y la SP-1200 no tienen ese mando y va en hercios
std::string cutoffText (int e, float v) { if (e == EngMpc3000 || e == EngMpc2000) return std::to_string ((int) std::lround (v)); if (e == EngAsr10 || e == EngAsr44) return std::to_string ((int) std::lround (v * 1.5f)); if (v > 98.5f) return "abierto"; const float f = hz (v / 100); char t[24]; if (f >= 1000) std::snprintf (t, sizeof (t), "%.1f kHz", f / 1000); else std::snprintf (t, sizeof (t), "%d Hz", (int) std::lround (f)); return t; }
const char* engineName (int e) { static const char* const n[kEngines] = { "MPC60", "MPC3000", "MPC2000XL", "SP-1200", "ASR-10", "ASR-10 44K" }; return n[std::clamp (e, 0, kEngines - 1)]; } const char* seqName (int s) { static const char* const n[kSeqs] = { "MPC", "ASR-10", "SP-1200" }; return n[std::clamp (s, 0, kSeqs - 1)]; }
const char* FaderTarget::name (int t) { static const char* const n[kTargets] = { "", "TUNE", "ATTACK", "DECAY", "FILTER", "NIVEL", "PAN", "ENVIO FX1", "ENVIO FX2", "MASTER", "FX1 P1", "FX2 P1", "SWING", "TEMPO" }; return n[std::clamp (t, 0, int (kTargets) - 1)]; }
const ParamInfo& padParam (int i)
{
    static const ParamInfo p[kPadParams] = { { "Nivel", 0, 100, 80, "%" }, { "Pan", -50, 50, 0, "pan" }, { "Pitch", -24, 24, 0, "st" }, { "Attack", 0, 3000, 0, "ms" }, { "Decay", 0, 100, 100, "%" }, { "Cutoff", 0, 100, 100, "hz" }, { "Res", 0, 100, 0, "%" }, { "Env filtro", -100, 100, 0, "%" }, { "Att filtro", 0, 3000, 0, "ms" }, { "Dec filtro", 0, 3000, 400, "ms" }, { "Vel>nivel", 0, 100, 100, "%" }, { "Vel>filtro", 0, 100, 0, "%" },
        { "Modo", 0, 2, 0, "=ONE SHOT|NOTE ON|LOOP" }, { "Grupo mute", 0, 32, 0, "" }, { "Voces", 0, 1, 0, "=POLY|MONO" }, { "Envio FX1", 0, 100, 0, "%" }, { "Envio FX2", 0, 100, 0, "%" }, { "Bus FX1", 1, 3, 1, "" }, { "Bus FX2", 1, 3, 1, "" }, { "Salida", 0, 3, 0, "=1-2|3-4|5-6|7-8" }, { "Canal SP", 0, 8, 0, "=AUTO|1|2|3|4|5|6|7|8" }, { "EQ", 0, 1, 0, "=NO|SI" }, { "EQ graves", -15, 15, 0, "dB" }, { "EQ graves Hz", 30, 600, 100, "Hz" }, { "EQ medios", -15, 15, 0, "dB" }, { "EQ medios Hz", 150, 8000, 1000, "Hz" }, { "EQ ancho", 0.3f, 6, 0.8f, "" }, { "EQ agudos", -15, 15, 0, "dB" }, { "EQ agudos Hz", 1500, 16000, 8000, "Hz" }, { "Poly-Key a", 0, 4, 0, "=AUTO|OFF|FILTRO|VOLUMEN|VIBRATO" }, { "Presion", -100, 100, 50, "%" }, { "Vib. Hz", 0.5f, 12, 5.5f, "Hz" } }; return p[std::clamp (i, 0, int (kPadParams) - 1)];
}
Pad::Pad() { for (int i = 0; i < kPadParams; ++i) p[(size_t) i] = padParam (i).home; }
//------------------------------------------------------------------------------ los secuenciadores
const std::vector<Timing>& timings (int s)
{
    // MPC: TIMING CORRECT. ASR-10: las nueve de QUANTIZE TO, de su sistema. SP-1200: AUTO CORRECT, a 24 tics por negra
    static const std::vector<Timing> real { { "OFF", 1 }, { "1/8", 48 }, { "1/8T", 32 }, { "1/16", 24 }, { "1/16T", 16 }, { "1/32", 12 }, { "1/32T", 8 } }, asr { { "1/4", 96 }, { "1/4T", 64 }, { "1/8", 48 }, { "1/8T", 32 }, { "1/16", 24 }, { "1/16T", 16 }, { "1/32", 12 }, { "1/32T", 8 }, { "1/64", 6 }, { "1/64T", 4 } }, sp { { "1/4", 96 }, { "1/8", 48 }, { "1/8T", 32 }, { "1/16", 24 }, { "1/16T", 16 }, { "1/32", 12 }, { "1/32T", 8 }, { "HI-RES", 4 } };
    return s == SeqAsr ? asr : s == SeqSp ? sp : real;
}
const std::vector<Timing>& repeatRates() { static const std::vector<Timing> v { { "1/4", 96 }, { "1/4T", 64 }, { "1/8", 48 }, { "1/8T", 32 }, { "1/16", 24 }, { "1/16T", 16 }, { "1/32", 12 }, { "1/32T", 8 } }; return v; }
const std::vector<int>& swings (int s) { static const std::vector<int> mpc = [] { std::vector<int> v; for (int i = 50; i <= 75; ++i) v.push_back (i); return v; }(), none { 50 }, sp { 50, 54, 58, 63, 67, 71 }; return s == SeqAsr ? none : s == SeqSp ? sp : mpc; }
// SHUFFLE de la MPC, medido en la MPC60 con su sistema 1.12: en cada pareja de 1/8 o 1/16 la segunda nota cae en el porcentaje elegido, redondeado al tic (66 % de dos corcheas = 63)
int swung (int g, int step, float swing)
{
    if (swing <= 50.01f || (step != 24 && step != 48) || (g / step) % 2 == 0 || g % step != 0) return g; return g - step + int (std::lround ((float) (2 * step) * swing / 100));
}
// y su correccion: la segunda nota recoge lo que cae a menos de media rejilla de donde queda ella; todo lo demas va a las rectas
int snap (int tick, int step, float swing)
{
    if (step <= 1) return tick; const int pair = step * 2, base = tick / pair * pair, in = tick - base, off = swung (step, step, swing) - step; if (in < step / 2 + off) return base; return in < step + step / 2 + off ? base + step + off : base + pair;
}
// SWING de la SP, medido en la SP-12 con su sistema 2.6: no mueve lo grabado. Al tocar, la corchea del medio de cada negra (y solo ella) llega 1, 2, 3, 4 o 5 tics de 1/24 mas tarde
static int spLate (int sequencer, float swing) { if (sequencer != SeqSp) return 0; const auto& w = swings (SeqSp); int k = 0; for (size_t i = 0; i < w.size(); ++i) if (std::abs ((float) w[i] - swing) < std::abs ((float) w[(size_t) k] - swing)) k = (int) i; return k * kPpq / 24; }
static bool onGrid (int tick, int step, float swing) { if (step <= 1) return tick % 6 == 0; const int base = tick / step * step; for (int g : { base - step, base, base + step }) if (g >= 0 && swung (g, step, swing) == tick) return true; return false; }

//------------------------------------------------------------------------------ cada motor guarda el sonido a su manera
//--- la SP-1200, por su manual de servicio (hojas 14 a 17 del esquema de la placa principal)
// Lo que oye su convertidor de entrada: un paso bajo eliptico de septimo orden, plano hasta 13,02 kHz (la mitad justa de 26,04) y a pico despues.
std::vector<float> sampledBySp1200 (const std::vector<float>& x, double rate)
{
    if (x.empty() || std::abs (rate - 26040) < 60) return x;      // ya viene de una SP-1200
    const int over = (double) x.size() > 60 * rate ? 4 : 8; const double fs = 26040.0 * over; constexpr double pi = 3.14159265358979323846, C = 1e-9; const double K = 2 * pi * 13020 / std::tan (pi * 13020 / fs); auto y = resampled (x, rate, fs, 0.95);
    struct S { double r, rq, hp, bp, lp; }; const S secs[3] = { { 19.1e3, 21.0e3, 107e3, 118e3, 14.7e3 }, { 13.3e3, 43.2e3, 124e3, 402e3, 47.5e3 }, { 12.1e3, 162e3, 6.19e3, 82.5e3, 3.92e3 } };      // R44 R50 R22 R23 R25; R26 R28 R16 R15 R13; R9 R7 R8 R10 R12
    double b[4][3], a[4][3]; const auto digital = [K] (const double* s, double* z) { z[0] = s[2] * K * K + s[1] * K + s[0]; z[1] = 2 * s[0] - 2 * s[2] * K * K; z[2] = s[2] * K * K - s[1] * K + s[0]; };
    for (int i = 0; i < 3; ++i) { const auto& q = secs[i]; const double t = q.r * C, d = q.r / q.rq, n[3] = { 1, q.lp * (t * d / q.hp - t / q.bp), q.lp * t * t / q.hp }, e[3] = { 1, t * d, t * t }; digital (n, b[i]); digital (e, a[i]); }
    { const double t = 31.6e3 * C; b[3][0] = b[3][1] = 1; b[3][2] = 0; a[3][0] = 1 + t * K; a[3][1] = 1 - t * K; a[3][2] = 0; }      // R6 y C51
    for (int i = 0; i < 4; ++i) { const double g = 1 / a[i][0]; double z1 = 0, z2 = 0; for (auto& v : y) { const double in = v, o = b[i][0] * g * in + z1; z1 = b[i][1] * g * in - a[i][1] * g * o + z2; z2 = b[i][2] * g * in - a[i][2] * g * o; v = (float) o; } }
    std::vector<float> o (y.size() / (size_t) over); for (size_t i = 0; i < o.size(); ++i) o[i] = y[i * (size_t) over]; return o;
}
// Los filtros de los canales 3 a 6: cinco polos (hoja 17), cada canal con sus resistencias. El convertidor sostiene la
// muestra, asi que entre paso y paso la entrada es constante y la solucion del circuito es exacta, no una aproximacion.
struct SpFixed { float a[4][5][5], b[4][5]; SpFixed()
{
    constexpr double R[4][3] = { { 7.5e3, 3.6e3, 6.2e3 }, { 6.2e3, 3.0e3, 5.1e3 }, { 5.1e3, 2.4e3, 4.3e3 }, { 4.3e3, 2.2e3, 3.9e3 } }, C1 = 4700e-12, Cf = 0.01e-6, C2 = 1000e-12, T = 1 / kEngineRate[EngSp1200];
    for (int k = 0; k < 4; ++k)
    {
        const double r1 = R[k][0], r2 = R[k][1], r3 = R[k][2]; double m[6][6] {};      // estados: C1, C del realimentado (nudo menos salida), C2, y los dos de la segunda etapa; la sexta fila es la entrada
        // nudo 1 = s0; nudo 2 = s1 + s2; salida de la primera etapa = s2; nudo 3 = s3 + s4; salida = s4
        m[0][0] = -(1 / r1 + 1 / r2) / C1; m[0][1] = m[0][2] = 1 / (r2 * C1); m[0][5] = 1 / (r1 * C1); m[1][0] = 1 / (r2 * Cf); m[1][1] = -(1 / r2 + 1 / r3) / Cf; m[1][2] = -1 / (r2 * Cf); m[2][1] = 1 / (r3 * C2); m[3][2] = 1 / (r3 * Cf); m[3][3] = -2 / (r3 * Cf); m[3][4] = -1 / (r3 * Cf); m[4][3] = 1 / (r3 * C2);
        double e[6][6] {}, p[6][6] {}; for (int i = 0; i < 6; ++i) e[i][i] = p[i][i] = 1;
        for (int n = 1; n < 40; ++n) { double q[6][6] {}; for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) for (int h = 0; h < 6; ++h) q[i][j] += p[i][h] * m[h][j] * T / n; for (int i = 0; i < 6; ++i) for (int j = 0; j < 6; ++j) { p[i][j] = q[i][j]; e[i][j] += q[i][j]; } }
        for (int i = 0; i < 5; ++i) { b[k][i] = (float) e[i][5]; for (int j = 0; j < 5; ++j) a[k][i][j] = (float) e[i][j]; }
    }
} };
const SpFixed& spFixed() { static const SpFixed f; return f; }
std::vector<float> resampled (const std::vector<float>& x, double from, double to, double edge)
{
    if (x.empty() || std::abs (from - to) < 0.5) return x; const size_t n = (size_t) ((double) x.size() * to / from); std::vector<float> o (n); const double ratio = from / to, cut = std::min (1.0, to / from) * edge; const int half = (int) std::ceil (16 / cut); constexpr int P = 256; std::vector<float> t ((size_t) (half * 2 * (P + 1)));
    for (int p = 0; p <= P; ++p) { double sum = 0; for (int i = 0; i < half * 2; ++i) { const double d = i - half + 1 - (double) p / P, w = 0.5 + 0.5 * std::cos (3.14159265358979 * std::clamp (d / half, -1.0, 1.0)), v = (std::abs (d) < 1e-9 ? cut : std::sin (3.14159265358979 * d * cut) / (3.14159265358979 * d)) * w; t[(size_t) (p * half * 2 + i)] = (float) v; sum += v; } for (int i = 0; i < half * 2; ++i) t[(size_t) (p * half * 2 + i)] /= (float) sum; }
    for (size_t k = 0; k < n; ++k) { const double at = (double) k * ratio; const int64_t i0 = (int64_t) at; const int p = (int) std::lround ((at - (double) i0) * P); const float* c = &t[(size_t) (p * half * 2)]; float s = 0; for (int i = 0; i < half * 2; ++i) { const int64_t q = i0 + i - half + 1; if (q >= 0 && q < (int64_t) x.size()) s += x[(size_t) q] * c[i]; } o[k] = s; } return o;
}
void prepare (const Sound& s, int e)
{
    if (e < 0 || e >= kEngines || s.as[(size_t) e] != nullptr) return; auto r = std::make_shared<Render>(); r->rate = e == EngMpc60 ? 40000 : e == EngSp1200 ? 26040 : e == EngAsr10 ? 29761 : 44100;
    const auto take = [&] (const std::vector<float>& q) { return e == EngSp1200 ? sampledBySp1200 (q, s.rate) : resampled (q, s.rate, r->rate, e == EngAsr10 ? 0.985 : 0.95); }; auto x = take (s.l), y = take (s.r); float top = 1e-6f;
    if (e == EngMpc60)      // el realce de grabacion, inverso exacto del filtro con que lee su chip
    {
        constexpr float a = (float) 0x9e227 / (1 << 20), b0 = (float) 0x5b708 / (1 << 20), b1 = (float) 0x645d / (1 << 20), k = 19.0f / 16; for (auto* q : { &x, &y }) { float yp = 0, xp = 0; for (auto& v : *q) { const float z = v; xp = ((z - a * yp) / k - b1 * xp) / b0; yp = z; v = xp; top = std::max (top, std::abs (xp)); } }
        if (top > 0.99f) { r->gain = top / 0.99f; for (auto* q : { &x, &y }) for (auto& v : *q) v /= r->gain; }      // si los agudos realzados no caben en 12 bits se graba mas bajo y se sube al tocar, como con el nivel de entrada
    }
    const bool twelve = e == EngMpc60 || e == EngSp1200; const auto store = [twelve] (const std::vector<float>& in) { std::vector<int16_t> o (in.size()); for (size_t i = 0; i < in.size(); ++i) o[i] = twelve ? (int16_t) (std::clamp<long> (std::lround (in[i] * 2047), -2048, 2047) * 16) : (int16_t) std::clamp<long> (std::lround (in[i] * 32767), -32768, 32767); return o; };
    r->l = store (x); if (! s.r.empty()) r->r = store (y); s.as[(size_t) e] = r;
}

//------------------------------------------------------------------------------ maquina
Machine::Machine()
{
    for (int e = 0; e < kEngines; ++e) conv[(size_t) e].prepare (kEngineRate[e], kRate, 0.97, 32);      // hasta el borde de cada maquina: 14,8 kHz en la ASR, 18 en la MPC60
    for (auto& m : meter) m = 0; for (auto& m : slotMeter) m = 0; for (auto& l : lit) l = 0; slotLevel.fill (0.8f); fx[1].choose (fxByName ("DUAL DELAYS"), 0); fx[0].choose (fxByName ("HALL REVERB"), 0); reset(); past.reserve (40); future.reserve (40); kept.reserve (512); timing = 3;
}
void Machine::reset() { for (int i = 0; i < kSequences; ++i) { seq[(size_t) i] = {}; seq[(size_t) i].name = i == 0 ? "Secuencia 1" : ""; } for (int i = 0; i < kTracks; ++i) seq[0].track[(size_t) i].name = ""; seq[0].track[0].name = "Bateria"; for (auto& s : song) s = {}; program = {}; seqNow = songNow = trackNow = padNow = bank = 0; songMode = false; past.clear(); future.clear(); for (auto& v : voice) v.on = false; }
void Machine::setSequencer (int s) { if (s == sequencer) return; const int ticks = timings (sequencer)[(size_t) std::clamp (timing, 0, (int) timings (sequencer).size() - 1)].ticks; sequencer = std::clamp (s, 0, kSeqs - 1); const auto& t = timings (sequencer); timing = 0; for (size_t i = 0; i < t.size(); ++i) if (std::abs (t[i].ticks - ticks) < std::abs (t[(size_t) timing].ticks - ticks)) timing = (int) i; const auto& w = swings (sequencer); int best = w[0]; for (int x : w) if (std::abs ((float) x - swing) < std::abs ((float) best - swing)) best = x; swing = (float) best; if (trackNow >= tracks()) trackNow = 0; }
void Machine::setEngine (int e) { engine = std::clamp (e, 0, kEngines - 1); }      // las voces que suenan acaban en su motor; las nuevas salen ya del otro
void Machine::tidyInto (std::vector<SoundPtr>& out) { for (auto& s : kept) { bool sounding = false; if (s != nullptr) for (auto& v : voice) if (v.on) for (auto& r : s->as) sounding = sounding || r.get() == v.r; if (! sounding) { out.push_back (std::move (s)); s = nullptr; } } kept.erase (std::remove (kept.begin(), kept.end(), nullptr), kept.end()); }
void Machine::copySettings (const Machine& o)
{
    seqNow = o.seqNow; songNow = o.songNow; trackNow = o.trackNow; padNow = o.padNow; bank = o.bank; engine = o.engine; sequencer = o.sequencer; timing = o.timing; swing = o.swing; shiftLate = o.shiftLate; fader = o.fader; faderPad = o.faderPad; faderValue = o.faderValue; faderAfter = o.faderAfter; songMode = o.songMode; metronome = o.metronome; metroPlay = o.metroPlay; metroLevel = o.metroLevel; levelsType = o.levelsType; change = o.change; repeatRate = o.repeatRate; slotNote = o.slotNote; master = o.master; fxSeries = o.fxSeries; comp = o.comp; eq = o.eq; slotLevel = o.slotLevel; slotPan = o.slotPan; slotFx1 = o.slotFx1; slotFx2 = o.slotFx2; for (size_t i = 0; i < fx.size(); ++i) { fx[i].restore (o.fx[i].algo(), o.fx[i].variation(), o.fx[i].values()); fx[i].on = o.fx[i].on; fx[i].insert = o.fx[i].insert; }
}
void Machine::setPad (int i, Pad p) { if (i < 0 || i >= kPads) return; for (auto& v : voice) if (v.on && v.pad == i) v.on = false; for (auto& z : program.pad[(size_t) i].zones) keep (z.s); program.pad[(size_t) i] = std::move (p); }
int Machine::sounding() const { int n = 0; for (auto& v : voice) n += v.on; return n; }
void Machine::silence() { for (auto& v : voice) if (v.on) v.choke = 1; ringOff (true); for (auto& h : held) h.on = false; for (auto& h : heldKey) h.on = false; }

int Machine::play (int i, int vel, int key, int len, int var, int val, int trk)
{
    if (i < 0 || i >= kPads || vel <= 0) return -1; const auto& p = program.pad[(size_t) i]; if (p.zones.empty()) return -1; const int note = std::clamp (p.note + key, 0, 127); int first = -1;
    if (const int g = (int) p.p[PChoke]; g > 0) for (auto& v : voice) if (v.on && (int) program.pad[(size_t) v.pad].p[PChoke] == g) v.choke = std::max (v.choke, 0.001f);
    if (p.p[PPoly] > 0.5f) for (auto& v : voice) if (v.on && v.pad == i && v.key != key) v.choke = std::max (v.choke, 0.001f); else if (v.on && v.pad == i) v.choke = std::max (v.choke, 0.001f);
    int channel = (int) p.p[PChannel] - 1; if (channel < 0) channel = i % 8; if (engine == EngSp1200) for (auto& v : voice) if (v.on && v.e == EngSp1200 && v.slot == channel) v.choke = std::max (v.choke, 0.001f);      // cada canal de la SP da una sola voz
    for (const auto& z : p.zones)
    {
        if (z.s == nullptr || note < z.lo || note > z.hi || vel < z.vlo || vel > z.vhi) continue; const Render* r = z.s->as[(size_t) engine].get(); if (r == nullptr || r->l.size() < 4) continue;
        int pick = -1, count = 0; for (size_t k = 0; k < voice.size(); ++k) { if (! voice[k].on) { if (pick < 0) pick = (int) k; } else if (voice[k].e == engine) ++count; } if (pick < 0 || count >= kVoices[engine]) { uint32_t old = ~0u; pick = -1; for (size_t k = 0; k < voice.size(); ++k) if (voice[k].on && (voice[k].e == engine || pick < 0) && voice[k].age < old) { old = voice[k].age; pick = (int) k; } } if (pick < 0) continue;
        auto& v = voice[(size_t) pick]; v = {}; v.e = engine; v.pad = i; v.key = key; v.track = trk; v.slot = channel; v.age = ++clock; v.r = r; const double er = engine == EngSp1200 ? 26040 : kEngineRate[engine], ratio = r->rate / z.s->rate; const double n = (double) r->l.size(); const int s0 = z.start >= 0 ? z.start : z.s->start, e0 = z.end > 0 ? z.end : z.s->end, l0 = z.loop >= 0 ? z.loop : z.s->loop; v.pos = v.first = std::clamp (s0 * ratio, 0.0, n - 2); v.end = e0 > 0 ? std::clamp (e0 * ratio, v.pos + 1, n) : n; const int mode = (int) p.p[PMode]; v.loop = mode == 2 || (mode == 1 && l0 >= 0) ? std::clamp ((l0 >= 0 ? l0 : s0) * ratio, 0.0, v.end - 2) : -1; v.oneShot = mode == 0;
        float semis = (float) note - z.root + p.p[PTune] + bend * bendRange, attack = p.p[PAttack], decay = p.p[PDecay], cut = p.p[PCutoff] / 100; const float x = (float) val / 127;
        if (var == VarTune) semis += (float) (val - 64) / 64 * 12; else if (var == VarAttack) attack = x * x * 3000; else if (var == VarDecay) decay = x * 100; else if (var == VarFilter) cut += (float) (val - 64) / 64 * 0.7f;
        v.step = std::pow (2.0, semis / 12.0) * r->rate / er; if (engine <= EngMpc2000) v.step = std::round (v.step * 4096) / 4096; else if (engine == EngSp1200) v.step = std::max (1.0, std::round (v.step * 128)) / 128; else v.step = std::round (v.step * 2048) / 2048; if (std::abs (semis) < 0.001f) v.step = r->rate / er; v.step0 = (float) v.step; v.keys = fromKeys || key != 0;
        const float f = (float) vel / 127, sens = p.p[PVelLevel] / 100; v.vel = (1 - sens + sens * strength (engine, f)) * z.gain * r->gain; v.attack = attack > 0.5f ? 1000.0f / (attack * (float) kEngineRate[engine]) : 0; v.amp = v.attack > 0 ? 0.0f : 1.0f; v.stage = v.attack > 0 ? 0 : 1;
        v.fall = decay < 99.5f ? 1.0f / ((float) kEngineRate[engine] * 0.006f * std::pow (700.0f, decay / 100)) : 0; v.cutoff = cut + p.p[PVelFilter] / 100 * (f - 1); v.reso = p.p[PReso] / 100; v.famt = p.p[PFEnv] / 100; const float fa = p.p[PFAttack], fd = p.p[PFDecay]; v.fatt = fa > 0.5f ? 1000.0f / (fa * (float) kEngineRate[engine]) : 1; v.fdec = 1000.0f / (std::max (1.0f, fd) * (float) kEngineRate[engine]); v.fenv = fa > 0.5f ? 0.0f : 1.0f; v.fstage = fa > 0.5f ? 0 : 1; if (len > 0) v.left = (int64_t) ((double) len * 60 / (std::max (20.0, now().bpm) * kPpq) * kEngineRate[engine]);
        v.gl = 1 - std::max (0.0f, z.pan / 50); v.gr = 1 + std::min (0.0f, z.pan / 50); v.on = true; gains (v); std::copy (v.want, v.want + kBuses, v.g); if (first < 0) first = pick;
    }
    if (first >= 0) { for (auto& f : fx) if (auto* c = f.asr()) c->midi (0x90, std::clamp (60 + key, 0, 127), std::clamp (vel, 1, 127)); lit[(size_t) i] = 1 + vel; if (heard) heard (i, vel, true); } return first;
}
Eq3 Machine::eqOf (const Pad& x) { Eq3 e; const auto& p = x.p; e.on = p[PEqOn] > 0.5f; e.low = p[PEqLow]; e.lowHz = p[PEqLowHz]; e.mid = p[PEqMid]; e.midHz = p[PEqMidHz]; e.midQ = p[PEqMidQ]; e.high = p[PEqHigh]; e.highHz = p[PEqHighHz]; return e; } void Machine::eqTo (Pad& x, const Eq3& e) { auto& p = x.p; p[PEqOn] = e.on; p[PEqLow] = e.low; p[PEqLowHz] = e.lowHz; p[PEqMid] = e.mid; p[PEqMidHz] = e.midHz; p[PEqMidQ] = e.midQ; p[PEqHigh] = e.high; p[PEqHighHz] = e.highHz; }
void Machine::release (int i, int key) { for (auto& f : fx) if (auto* c = f.asr()) c->midi (0x80, std::clamp (60 + key, 0, 127), 0); for (auto& v : voice) if (v.on && v.pad == i && v.key == key && ! v.oneShot) v.gateOn = false; if (heard) heard (i, 0, false); }
// el sonido se reparte: lo que entra entero en un efecto (insercion, o la ASR) deja de ir directo, y con los dos asi no se suma dos veces
std::array<float, 3> Machine::shares (float a, float b) const { const bool x = fx[0].whole(), y = fx[1].whole(); if (x && y) { if (fxSeries) { b *= 1 - a; return { a, b, 1 - a - b }; } const float s = std::max (1.0f, a + b); return { a / s, b / s, std::max (0.0f, 1 - a - b) }; } return { a, b, x ? 1 - a : y ? 1 - b : 1.0f }; }
void Machine::gains (Voice& v)
{
    const auto& p = program.pad[(size_t) v.pad]; std::fill (v.want, v.want + kBuses, 0.0f); if (p.mute || (anySolo && ! p.solo)) return; float l = p.p[PLevel] / 80, pan = p.p[PPan] / 50; l *= l; if (v.track >= 0) { const auto& t = now().track[(size_t) v.track]; l *= t.level; pan = std::clamp (pan + t.pan, -1.0f, 1.0f); } const float a = l * v.vel * v.gl * std::min (1.0f, 1 - pan) * 0.7f, b = l * v.vel * v.gr * std::min (1.0f, 1 + pan) * 0.7f;
    const auto share = shares (p.p[PFx1] / 100, p.p[PFx2] / 100); const float dry = share[2]; for (int k = 0; k < 2; ++k) { const float s = share[(size_t) k]; const int bus = 2 + k * 6 + (std::clamp ((int) p.p[(size_t) (PBus1 + k)], 1, 3) - 1) * 2; v.want[bus] = a * s; v.want[bus + 1] = b * s; } const int out = (int) p.p[POut], at = out > 0 ? 14 + (out - 1) * 2 : 0; v.want[at] = a * dry; v.want[at + 1] = b * dry;
}
void Machine::voiceStep (Voice& v, float* bus)
{
    if ((++v.age32 & 31) == 1)
    {
        // Poly-Key: la presion de su tecla mueve el filtro, el volumen o un vibrato. En AUTO, como los sonidos de la ASR: vibrato en las notas del teclado
        const auto& pk = program.pad[(size_t) v.pad].p; v.touchNow += (v.touch - v.touchNow) * 0.12f; int to = (int) pk[PKeyTo]; if (to == 0) to = v.e >= EngAsr10 && v.keys ? 4 : 1; const float much = to == 1 ? 0.0f : v.touchNow * pk[PKeyAmt] / 100;
        if (to == 4) { v.lfo += pk[PKeyRate] * 32 / (float) kEngineRate[v.e]; v.lfo -= std::floor (v.lfo); if (std::abs (much) > 0.0005f) v.step = v.step0 * std::exp2 (much * std::sin (2 * kPi * v.lfo) / 12); else if (v.touch <= 0) v.step = (double) v.step0; }
        gains (v); if (to == 3) for (auto& w : v.want) w *= std::max (0.0f, 1 + much); const float open = v.cutoff + (to == 2 ? much : 0.0f); for (int i = 0; i < kBuses; ++i) v.g[i] += (v.want[i] - v.g[i]) * (v.age32 == 1 ? 1.0f : 0.35f); if (v.e == EngMpc3000 || v.e == EngMpc2000) { const float a = along (curves::mpc3000Cutoff, open), b = along (curves::mpc3000Cutoff, open + v.famt); v.cf = (a + (b - a) * v.fenv) / 16384; if (v.cf > 0.9998f && v.reso < 0.033f) v.cf = 0; }      // la envolvente va recta en el registro del chip; abierto del todo y sin resonancia, el filtro devuelve la entrada
        else if (v.e >= EngAsr10) v.cf = std::max (1e-6f, along (curves::asrCutoff, open + v.famt * v.fenv) / 65536); else { const float c = std::clamp (open + v.famt * v.fenv, 0.0f, 1.0f); v.cf = c > 0.985f && open > 0.985f ? 0.0f : std::tan (kPi * std::min (hz (c), (float) kEngineRate[v.e] * 0.45f) / (float) kEngineRate[v.e]); } v.q = v.reso;
        if ((v.age32 & 255) == 1) { auto e = eqOf (program.pad[(size_t) v.pad]); v.eqOn = e.on && ! e.flat(); if (v.eqOn) { e.update ((float) kEngineRate[v.e]); for (int i = 0; i < 3; ++i) std::copy (e.b[i].c, e.b[i].c + 5, v.eq[i].c); } }
        auto& m = meter[(size_t) v.pad]; if (v.peak > m.load (std::memory_order_relaxed)) m.store (v.peak, std::memory_order_relaxed); v.peak = 0;
    }
    float x[2]; const int chans = v.r->r.empty() ? 1 : 2; bool over = false;
    if (v.e == EngSp1200 && v.hold) { v.hold = 0; x[0] = v.held[0]; x[1] = v.held[1]; }
    else
    {
        const int64_t i = (int64_t) v.pos; const float f = (float) (v.pos - (double) i); const int64_t n = (int64_t) v.r->l.size();
        for (int c = 0; c < chans; ++c)
        {
            const auto& d = c ? v.r->r : v.r->l; const auto at = [&] (int64_t k) { if (v.loop >= 0 && (double) k >= v.end) k -= (int64_t) (v.end - v.loop); return k < (int64_t) v.first || k >= n ? 0.0f : (float) d[(size_t) k] / 32768; };
            switch (v.e)
            {
                case EngMpc60: { const float s = at (i) , t = s + v.zf[c] * ((float) 0x9e227 / (1 << 20)); x[c] = std::clamp ((t * ((float) 0x5b708 / (1 << 20)) + v.zf[c] * ((float) 0x645d / (1 << 20))) * (19.0f / 16), -1.0f, 1.0f); v.zf[c] = t; break; }      // sin interpolar, y su deenfasis
                case EngMpc3000: case EngMpc2000: { const int k = (int) (f * 4096); if (k == 0 || (v.loop < 0 && v.end - (double) i <= 4)) { x[c] = at (i); break; } const float* a = sinc8().t[k]; float y = 0; for (int j = 0; j < 8; ++j) y += at (i + j - 3) * a[j]; x[c] = y; break; }
                case EngAsr10: case EngAsr44: { const int a = (int) (f * 2048), y = (int) (at (i) * 65536), z = (int) (at (i + 1) * 65536); x[c] = (float) ((y * (int64_t) (2048 - a) + z * (int64_t) a) >> 11) / 65536; break; }
                default: x[c] = at (i); break;
            }
        }
        if (chans == 1) x[1] = x[0]; v.pos += v.step; if (v.pos >= v.end) { if (v.loop >= 0) v.pos = v.loop + std::fmod (v.pos - v.end, std::max (1.0, v.end - v.loop)); else over = true; } if (v.e == EngSp1200) { v.hold = 1; v.held[0] = x[0]; v.held[1] = x[1]; }
    }
    // envolvente de volumen: con ataque 0 el golpe sale entero desde la primera muestra
    if (v.stage == 0) { v.amp += v.attack; if (v.amp >= 1) { v.amp = 1; v.stage = 1; } } else if (v.fall > 0 && (v.oneShot || ! v.gateOn)) { v.amp -= v.fall; if (v.amp <= 0) { v.on = false; return; } } if (v.left >= 0 && --v.left < 0 && ! v.oneShot) v.gateOn = false;
    if (! v.gateOn && ! v.oneShot && v.fall <= 0) { v.amp -= 1.0f / (float) (kEngineRate[v.e] * 0.008); if (v.amp <= 0) { v.on = false; return; } } float g = v.amp; if (v.choke > 0) { v.choke += 1.0f / (float) (kEngineRate[v.e] * 0.0015); if (v.choke >= 1) { v.on = false; return; } g *= 1 - v.choke; }
    if (v.fstage == 0) { v.fenv += v.fatt; if (v.fenv >= 1) { v.fenv = 1; v.fstage = 1; } } else v.fenv = std::max (0.0f, v.fenv - v.fdec);
    // filtros
    if (v.e == EngSp1200)
    {
        constexpr float rate = (float) kEngineRate[EngSp1200];
        if (v.slot < 2)      // canales 1-2: SSM2044 (hoja 16). El disparo llega 0,27 ms antes que la voz (de ahi los 4,08 V del principio). Cada golpe descarga C111 (10 uF) durante 9 ms, medido en su sistema, y luego se carga por R135 (30K): el filtro se abre del todo y se cierra hacia los 633 Hz de su ajuste de fabrica (oscilando, 1,0 kHz)
        {
            constexpr float rest = 5.086f, low = 0.85f, oct = 1 / (15e3f * 2.66096e-3f * 0.019f); static const float fill = 1 - std::exp (-1 / (0.10172f * rate)), drain = 1 - std::exp (-1 / (0.001f * rate));
            v.env += v.age32 < (int) (rate * 0.0088f) ? (low - v.env) * drain : (rest - v.env) * fill; if ((v.age32 & 7) == 1) { const float f = 633 * std::exp2 ((rest - v.env) * oct); const auto pole = [] (float h) { const float w = std::tan (kPi * std::min (h, 46000.0f) / (2 * rate)); return w / (1 + w); }; v.pole[0] = pole (f); v.pole[1] = pole (f * 12.195f); }      // C119 es de 820 pF: el cuarto polo va doce veces mas arriba
            for (int c = 0; c < chans; ++c) { const float drive = std::tanh (x[c] * 0.29f) / 0.29f; for (int n = 0; n < 2; ++n) { float in = drive; for (int j = 0; j < 4; ++j) { auto& q = v.out[c][j]; const float d = (in - q) * v.pole[j == 3]; in = q + d; q = in + d; } x[c] = in; } }      // 2,5 V por 33K y 200 ohmios: 15 mV en su par de entrada
        }
        else if (v.slot < 6) { const auto& f = spFixed(); const auto& a = f.a[v.slot - 2]; const auto& b = f.b[v.slot - 2]; for (int c = 0; c < chans; ++c) { float n[5]; auto* q = v.out[c]; for (int i = 0; i < 5; ++i) n[i] = a[i][0] * q[0] + a[i][1] * q[1] + a[i][2] * q[2] + a[i][3] * q[3] + a[i][4] * q[4] + b[i] * x[c]; std::copy (n, n + 5, q); x[c] = q[4]; } }
        else for (int c = 0; c < chans; ++c) { auto* q = v.out[c]; const float y = 0.8806f * q[1] + 0.0696f * (q[0] + q[2]) - 0.0099f * (x[c] + q[3]); q[3] = q[2]; q[2] = q[1]; q[1] = q[0]; q[0] = x[c]; x[c] = y; }      // canales 7-8: la escalera del convertidor sin filtrar; esto solo corrige lo que falta al representarla con dos pasos por muestra
        if (chans == 1) x[1] = x[0];
    }
    if (v.cf > 0 || v.e >= EngAsr10)      // en la ASR el filtro nunca sale del camino: abierto del todo, su coeficiente es 0xfff0
    {
        if (v.e == EngMpc60 || v.e == EngSp1200)      // 4 polos con saturacion, como un chip analogico de la epoca
        {
            const float k = v.q * 3.9f, a = v.cf / (1 + v.cf); for (int c = 0; c < chans; ++c) { auto* s = v.s[c] + 2; float fb = s[3] ; float in = std::tanh ((x[c] * (1 + k * 0.25f) - k * fb) * 0.9f) / 0.9f; for (int j = 0; j < 4; ++j) { s[j] += 2 * a * (in - s[j]) * (1 - a * 0.5f); in = s[j]; } x[c] = s[3]; }
        }
        else if (v.e >= EngAsr10)      // los cuatro polos del OTTO, sin resonancia
        {
            const float k = v.cf > 0 ? v.cf : 4095.0f / 4096; for (int c = 0; c < chans; ++c) { auto* q = v.s[c]; float in = x[c]; for (int j = 0; j < 4; ++j) { q[j] += k * (in - q[j]); in = q[j]; } x[c] = in; }
        }
        else      // el del L7A1045: dos polos, tal como los calcula el chip, con la resonancia en 16 pasos
        {
            const float damp = 1 - std::round (v.q * 15) / 16; for (int c = 0; c < chans; ++c) { auto* s = v.s[c]; s[0] += v.cf * (x[c] - s[1] - damp * s[0]); s[1] += v.cf * s[0]; x[c] = s[1]; }
        }
        if (chans == 1) x[1] = x[0];
    }
    if (v.eqOn) for (int c = 0; c < 2; ++c) x[c] = v.eq[2].run (v.eq[1].run (v.eq[0].run (x[c], c), c), c);
    const float l = x[0] * g, r = x[1] * g; v.peak = std::max (v.peak, std::max (std::abs (l), std::abs (r)) * v.vel); for (int i = 0; i < kBuses; i += 2) { bus[i] += l * v.g[i]; bus[i + 1] += r * v.g[i + 1]; } if (over) v.on = false;
}
void Machine::renderEngine (int e, float* bus)
{
    bool any = false; for (auto& v : voice) any = any || (v.on && v.e == e); if (any) tail[(size_t) e] = 200; else if (tail[(size_t) e] <= 0) return; else --tail[(size_t) e];
    const auto gen = [this, e] (float* c) { std::fill (c, c + kBuses, 0.0f); for (auto& v : voice) if (v.on && v.e == e) voiceStep (v, c); }; float o[kBuses]; if (kEngineRate[e] == kRate) gen (o); else conv[(size_t) e].next (o, gen); for (int i = 0; i < kBuses; ++i) bus[i] += o[i];
}
void Machine::tick (float* out, float inL, float inR)
{
    // el reloj: 96 tics por negra, a la muestra
    frac += now().bpm * kPpq / 60.0 / kRate; if (lastTick < 0) { lastTick = 0; if (playing && countIn <= 0) sequencerTick (position); } while (frac >= 1) { frac -= 1; clockTick(); }
    float bus[kBuses] {}; bool solo = false; if ((clock++ & 63) == 0) { for (auto& p : program.pad) solo = solo || p.solo; anySolo = solo; } for (int e = 0; e < kEngines; ++e) renderEngine (e, bus);
    for (int s = 0; s < kSlots; ++s) { const float a = slotIn[(size_t) s * 2], b = slotIn[(size_t) s * 2 + 1]; if (a == 0 && b == 0) continue; float l = slotLevel[(size_t) s]; if (slotWhole (s)) l *= l * 1.5f; const auto part = shares (slotFx1[(size_t) s], slotFx2[(size_t) s]); if (slotWhole (s)) { const float dry = part[2], q = slotPan[(size_t) s]; bus[0] += a * l * dry * std::min (1.0f, 1 - q); bus[1] += b * l * dry * std::min (1.0f, 1 + q); } bus[2] += a * l * part[0]; bus[3] += b * l * part[0]; bus[8] += a * l * part[1]; bus[9] += b * l * part[1]; }
    const int la = fx[0].late(), lb = fx[1].late(), late = fxSeries ? la + lb : std::max (la, lb); if (late > 0 || lateFor > 0) lateFor = late > 0 ? 1024 : lateFor - 1; lateAt = (lateAt + 1) & 511; const bool waits = lateFor > 0; const auto hold = [&] (int c, float& x, int n) { if (! waits) return; auto& q = lateRing[(size_t) c]; q[(size_t) lateAt] = x; if (n > 0) x = q[(size_t) ((lateAt - n) & 511)]; };      // lo que no pasa por el chip de la ASR espera al que si pasa
    if (waits) { hold (0, bus[0], late); hold (1, bus[1], late); for (int c = 14; c < kBuses; ++c) hold (c - 12, bus[c], late); for (int c = 8; c < 14; ++c) hold (c, bus[c], fxSeries ? la : 0); }
    float w[2], l = bus[0], r = bus[1]; for (auto& f : fx) { f.wheel = wheel; f.pressure = press; f.bend = bend; } const auto outside = [&] (int k) { for (int c = 0; c < 2; ++c) { out[8 + k * 2 + c] = fx[(size_t) k].external ? bus[2 + k * 6 + c] + bus[4 + k * 6 + c] + bus[6 + k * 6 + c] : 0.0f; if (fx[(size_t) k].external) w[c] = 0; } }; if (! fx[0].external) fx[0].process (bus + 2, w); outside (0); if (fxSeries) { bus[8] += w[0]; bus[9] += w[1]; } else { hold (14, w[0], late - la); hold (15, w[1], late - la); l += w[0]; r += w[1]; } if (! fx[1].external) fx[1].process (bus + 8, w); outside (1); if (! fxSeries) { hold (16, w[0], late - lb); hold (17, w[1], late - lb); } l += w[0]; r += w[1];
    if (click > 0) { --click; clickPhase += clickHz / (float) kRate; const float c = std::sin (2 * kPi * clickPhase) * (float) click / 1400 * metroLevel * 0.5f; l += c; r += c; }
    auto& s = sampling; float il = s.source == 1 ? l : inL, ir = s.source == 1 ? r : inR; if (s.source == 2) { il = ir = 0; for (size_t k = 0; k < kSlots; ++k) { il += slotIn[k * 2] * slotLevel[k]; ir += slotIn[k * 2 + 1] * slotLevel[k]; } } if (s.state != Sampling::Off || (s.monitor && s.source == 0))
    {
        const float a = il * s.gain, b = ir * s.gain, pk = std::max (std::abs (a), std::abs (b)); if (pk > inputMeter.load (std::memory_order_relaxed)) inputMeter.store (pk, std::memory_order_relaxed);
        if (s.state == Sampling::Waiting && pk > s.threshold) s.state = Sampling::On; if (s.state == Sampling::On) { if (s.n < s.l.size()) { s.l[s.n] = s.stereo ? a : (a + b) * 0.5f; if (s.n < s.r.size()) s.r[s.n] = b; ++s.n; } else s.state = Sampling::Done; }
        if (s.monitor && s.source != 1 && s.state != Sampling::Off && s.state != Sampling::Done) { l += a; r += b; }
    }
    float m[2] = { l, r }; comp.process (m); l = m[0] * master; r = m[1] * master; const auto soft = [] (float x) { const float a = std::abs (x); return a < 0.85f ? x : (x < 0 ? -1.0f : 1.0f) * (0.85f + 0.15f * std::tanh ((a - 0.85f) / 0.15f)); }; out[0] = soft (l); out[1] = soft (r); for (int i = 0; i < 6; ++i) out[2 + i] = bus[14 + i] * master;
    if (std::abs (l) > meterL.load (std::memory_order_relaxed)) meterL.store (std::abs (l), std::memory_order_relaxed); if (std::abs (r) > meterR.load (std::memory_order_relaxed)) meterR.store (std::abs (r), std::memory_order_relaxed);
}
//------------------------------------------------------------------------------ reloj y secuencia
void Machine::start (bool top) { if (playing) return; if (top) { position = 0; if (songMode) { songAt = -1; for (size_t i = 0; i < song[(size_t) songNow].step.size(); ++i) if (songAt < 0) { songAt = (int) i; songRep = 0; seqNow = std::clamp (song[(size_t) songNow].step[i].first, 0, kSequences - 1); } } } if (position >= now().ticks()) position = 0; playing = true; countIn = rec != RecOff && metronome ? now().bar() : 0; frac = 0; lastTick = -1; justWritten.clear(); if (rec != RecOff) { track().ev.reserve (track().ev.size() + 8192); track().touch.reserve (track().touch.size() + 32768); } if (countIn > 0) click_ (true); }
void Machine::stop() { for (size_t i = 0; i < held.size(); ++i) if (held[i].on) finish (held[i], (int) i, trackNow); for (size_t i = 0; i < heldKey.size(); ++i) if (heldKey[i].on) finish (heldKey[i], padNow, trackNow); if (! playing) silence(); playing = false; rec = RecOff; countIn = 0; queued = -1; ringOff (true); for (auto& v : voice) if (v.on && ! v.oneShot) v.gateOn = false; }
void Machine::record (Rec r) { rec = r; if (r != RecOff) { track().ev.reserve (track().ev.size() + 8192); track().touch.reserve (track().touch.size() + 32768); } } void Machine::jump (int n)
{
    n = std::clamp (n, 0, kSequences - 1); songMode = false; if (! playing || countIn > 0) { seqNow = n; position = 0; queued = -1; return; } if (n == seqNow) { queued = -1; return; } if (change != AtOnce) { queued = n; return; }
    const int bar = std::max (1, now().bar()), in = position % bar, at = position / bar; seqNow = n; queued = -1; const auto& q = now(); position = (at % std::max (1, q.bars)) * q.bar() + in % std::max (1, q.bar());      // sigue en el mismo punto del compas
}
void Machine::locate (int t) { position = std::clamp (t, 0, std::max (0, now().ticks() - 1)); if (playing) { frac = 0; lastTick = -1; } }
void Machine::ringOff (bool all) { for (auto& r : ring) if (r.on && (all || freeTick >= r.end)) { r.on = false; if (midi) midi (r.slot, r.note, 0, false, r.track); } }
void Machine::wrap()
{
    if (songMode && songAt >= 0) { const auto& s = song[(size_t) songNow].step; if (++songRep >= std::max (1, songAt < (int) s.size() ? s[(size_t) songAt].second : 1)) { songRep = 0; if (++songAt >= (int) s.size()) { stop(); songAt = 0; if (! s.empty()) seqNow = s[0].first; position = 0; return; } } if (songAt < (int) s.size()) seqNow = std::clamp (s[(size_t) songAt].first, 0, kSequences - 1); position = 0; return; }
    if (queued >= 0) { seqNow = queued; queued = -1; position = 0; return; } if (! now().loop) { stop(); position = 0; return; } position = 0; if (rec == RecReplace) rec = RecOver;      // la segunda vuelta ya graba encima, como en la MPC
}
void Machine::clockTick()
{
    ++freeTick; ringOff (false); if (playing)
    {
        if (countIn > 0) { --countIn; if (countIn > 0) { const int done = now().bar() - countIn, beat = kPpq * 4 / now().den; if (done % beat == 0) click_ (done % now().bar() == 0); return; } sequencerTick (position); return; }
        ++position; if (queued >= 0 && change == AtBar && position < now().ticks() && position % std::max (1, now().bar()) == 0) { seqNow = queued; queued = -1; position = 0; } if (position >= now().ticks()) { wrap(); if (! playing) return; } sequencerTick (position);
    }
    else if (repeat) { ++repTick; repeatHeld (repTick, false); }
}
int Machine::pendingVar (int pad, int& val) const { if (fader < VarTune || fader > VarFilter) return 0; if ((faderPad >= 0 ? faderPad : padNow) != pad) return 0; val = std::clamp ((int) std::lround (faderValue * 127), 0, 127); return fader; }
void Machine::sequencerTick (int t)
{
    auto& q = now(); if (metroPlay || rec != RecOff) if (metronome) { const int beat = kPpq * 4 / q.den; if (t % beat == 0) click_ (t % q.bar() == 0); }
    bool solo = false; for (auto& x : q.track) solo = solo || x.solo;
    if (rec == RecReplace || rec == RecWrite) { auto& p = track().touch; p.erase (std::remove_if (p.begin(), p.end(), [t] (const Touch& x) { return x.tick == t; }), p.end()); auto& e = track().ev; e.erase (std::remove_if (e.begin(), e.end(), [&] (const Event& x) { if (x.tick != t) return false; for (auto& w : justWritten) if (w.tick == x.tick && w.pad == x.pad && w.key == x.key) return false; return true; }), e.end()); }
    if (erase) for (size_t i = 0; i < held.size(); ++i) if (held[i].on) { auto& p = track().touch; p.erase (std::remove_if (p.begin(), p.end(), [t, i] (const Touch& x) { return x.tick == t && x.pad == i; }), p.end()); auto& e = track().ev; e.erase (std::remove_if (e.begin(), e.end(), [&] (const Event& x) { return x.tick == t && (x.pad == i || (x.pad == 255 && x.key == held[i].key)); }), e.end()); }
    for (int k = 0; k < kTracks; ++k)
    {
        auto& tr = q.track[(size_t) k]; if (tr.mute || (solo && ! tr.solo)) continue; if (! tr.touch.empty()) for (auto it = std::lower_bound (tr.touch.begin(), tr.touch.end(), t, [] (const Touch& a, int b) { return a.tick < b; }); it != tr.touch.end() && it->tick == t; ++it) { if (tr.slot < 0) touchVoices (k, it->pad, it->key, (float) it->val / 127); else if (midiTouch) midiTouch (tr.slot, std::clamp (60 + it->key, 0, 127), it->val); }
        if (tr.ev.empty()) continue;
        const int late = spLate (sequencer, swing); for (int pass = 0; pass < (late > 0 ? 2 : 1); ++pass)
        {
        const int from = pass == 0 ? t : t - late; if (late > 0 && ((pass == 0) == (((from % kPpq) + kPpq) % kPpq == kPpq / 2))) continue;
        for (auto it = std::lower_bound (tr.ev.begin(), tr.ev.end(), from, [] (const Event& a, int b) { return a.tick < b; }); it != tr.ev.end() && it->tick == from; ++it)
        {
            bool skip = false; for (size_t w = 0; w < justWritten.size(); ++w) if (k == trackNow && justWritten[w].tick == from && justWritten[w].pad == it->pad && justWritten[w].key == it->key) { justWritten.erase (justWritten.begin() + (long) w); skip = true; break; } if (skip) continue;
            if (tr.slot >= 0) { const int note = std::clamp ((it->pad < kPads ? program.pad[it->pad].note : 60) + it->key, 0, 127); for (auto& r : ring) if (! r.on) { r = { tr.slot, note, freeTick + std::max (1, it->len), k, true }; break; } if (midi) midi (tr.slot, note, it->vel, true, k); }
            else { int var = it->var, val = it->val; if (faderAfter) { int v2 = 64; if (const int p = pendingVar (it->pad, v2); p != 0) { var = p; val = v2; if (rec == RecOver && k == trackNow) { it->var = (uint8_t) var; it->val = (uint8_t) val; } } } play (it->pad, it->vel, it->key, it->len, var, val, k); }
        }
        }
    }
    if (repeat && ! erase) repeatHeld (t, true);
}
// NOTE REPEAT: lo que se mantiene pulsado, a su propia velocidad (1/4 a 1/32T), sea un pad, una tecla o un VST
void Machine::repeatHeld (int t, bool inSequence)
{
    const int step = repeatRates()[(size_t) std::clamp (repeatRate, 0, (int) repeatRates().size() - 1)].ticks; if (! onGrid (t, step, sequencer == SeqMpc ? swing : 50)) return; const auto one = [&] (Held& h, int pad)
    {
        const int v = press > 0.02f ? std::clamp ((int) (press * 127), 1, 127) : h.vel; Event e; e.tick = t; e.vel = (uint8_t) v; e.key = (int8_t) h.key; e.len = std::max (1, step * 3 / 4);
        if (h.slot >= 0) { const int note = std::clamp (60 + h.key, 0, 127); for (auto& r : ring) if (! r.on) { r = { h.slot, note, freeTick + e.len, trackNow, true }; break; } if (midi) midi (h.slot, note, v, true, trackNow); e.pad = 255; }
        else { int val = h.val, var = h.var; if (var == 0) var = pendingVar (pad, val); play (pad, v, h.key, inSequence ? step : -1, var, val, inSequence ? trackNow : -1); e.pad = (uint8_t) pad; e.var = (uint8_t) var; e.val = (uint8_t) val; e.len = std::max (1, step - 1); }
        if (inSequence && rec != RecOff) { auto& ev = track().ev; for (auto& x : ev) if (x.tick == e.tick && x.pad == e.pad && x.key == e.key) { x = e; return; } ev.insert (std::upper_bound (ev.begin(), ev.end(), e, [] (const Event& a, const Event& b) { return a.tick < b.tick; }), e); }
    };
    for (auto& h : held) if (h.on) one (h, h.out); for (auto& h : heldKey) if (h.on) one (h, h.out);
}
int Machine::recordTick (int raw) const { const auto& q = seq[(size_t) seqNow]; int t = raw; if (sequencer != SeqAsr) t = snap (raw, timings (sequencer)[(size_t) timing].ticks, sequencer == SeqMpc ? swing : 50) + (timings (sequencer)[(size_t) timing].ticks > 1 ? shiftLate : 0); const int n = q.ticks(); if (t >= n) t -= n; if (t < 0) t += n; return t; }      // la ASR graba tal cual y cuantiza despues
void Machine::write (int pad, int vel, int key, int trk)
{
    if (! playing || rec == RecOff) return; const auto& q = now(); int raw = position + (frac >= 0.5 ? 1 : 0); if (countIn > 0) { if (countIn > 12) return; raw = 0; } Event e; e.tick = recordTick (raw >= q.ticks() ? raw - q.ticks() : raw); e.pad = (uint8_t) pad; e.key = (int8_t) key; e.vel = (uint8_t) vel; int val = 64; e.var = (uint8_t) (pad < kPads ? pendingVar (pad, val) : 0); e.val = (uint8_t) val;
    auto& ev = now().track[(size_t) trk].ev; for (auto& x : ev) if (x.tick == e.tick && x.pad == e.pad && x.key == e.key) { x = e; if (e.tick > position || countIn > 0 || lastTick < 0) justWritten.push_back (e); return; } ev.insert (std::upper_bound (ev.begin(), ev.end(), e, [] (const Event& a, const Event& b) { return a.tick < b.tick; }), e); if (e.tick > position || countIn > 0 || lastTick < 0 || (raw > position && e.tick == 0)) justWritten.push_back (e);
}
void Machine::finish (Held& h, int pad, int trk) { h.on = false; if (h.slot >= 0) { if (midi) midi (h.slot, 60 + h.key, 0, false, trk); pad = 255; } if (h.tick < 0) return; const int len = std::max (1, freeTick - h.tick); auto& ev = now().track[(size_t) trk].ev; for (auto& x : ev) if (x.pad == pad && x.key == h.key && (int) h.at == x.tick) x.len = std::min (len, now().ticks()); }
int Machine::levelsOf (int p, int& vel, int& key, int& var, int& val) const
{
    const int i = p & 15; switch (levelsType) { case 0: vel = std::clamp ((i + 1) * 8 - 1, 1, 127); break; case 1: key = i - 3; break; case 2: var = VarAttack; val = i * 8; break; case 3: var = VarDecay; val = (i + 1) * 8 - 1; break; default: var = VarFilter; val = (i + 1) * 8 - 1; break; } return padNow;
}
void Machine::hit (int pad, int vel, int key, bool keys)
{
    if (pad < 0 || pad >= kPads) return; if (full) vel = 127; const int raw = key; int var = 0, val = 64, out = pad; auto& tr = track(); const bool vst = tr.slot >= 0; if (levels && ! keys && ! vst) out = levelsOf (pad, vel, key, var, val); if (keys && ! vst) key += 60 - program.pad[(size_t) pad].note; auto& h = keys ? heldKey[(size_t) std::clamp (raw + 60, 0, 127)] : held[(size_t) pad]; if (h.on) finish (h, h.out, trackNow);
    bool first = true; for (auto& x : held) first = first && ! x.on; for (auto& x : heldKey) first = first && ! x.on; h = {}; h.on = true; h.vel = vel; h.key = key; h.keys = keys; h.out = out; h.var = var; h.val = val; h.tick = -1;
    // en una pista de VST, los 16 LEVELS reparten la nota elegida: 16 fuerzas, o 16 alturas con el pad 4 en la suya
    if (vst) { int note = keys ? std::clamp (60 + key, 0, 127) : std::min (127, 36 + pad); if (levels && ! keys) { const int i = pad & 15; note = slotNote; if (levelsType == 1) note = std::clamp (slotNote + i - 3, 0, 127); else h.vel = vel = std::clamp ((i + 1) * 8 - 1, 1, 127); } else slotNote = note; h.key = note - 60; }
    if (erase) { if (! playing) { remember(); const int k = h.key; tr.ev.erase (std::remove_if (tr.ev.begin(), tr.ev.end(), [&] (const Event& x) { return vst ? x.pad == 255 && x.key == k : x.pad == pad; }), tr.ev.end()); } if (vst) h.slot = -1; return; } const bool writing = playing && rec != RecOff; if (repeat && ! playing && first) repTick = 0;
    if (vst) { h.slot = tr.slot; if (repeat && (playing || ! first)) return; if (midi) midi (tr.slot, 60 + h.key, vel, true, trackNow); if (writing) { write (255, vel, h.key, trackNow); h.tick = freeTick; h.at = (size_t) recordTick (countIn > 0 ? 0 : (position + (frac >= 0.5 ? 1 : 0)) % now().ticks()); } return; }
    if (! keys && ! levels) padNow = pad; if (repeat) { if (! playing && first) play (out, vel, key, -1, var, val); return; } if (var == 0) var = pendingVar (out, val); fromKeys = keys; play (out, vel, key, -1, var, val, trackNow); fromKeys = false; if (writing) { write (out, vel, key, trackNow); h.tick = freeTick; h.at = (size_t) recordTick (countIn > 0 ? 0 : (position + (frac >= 0.5 ? 1 : 0)) % now().ticks()); if (var != 0) for (auto& x : tr.ev) if (x.tick == (int) h.at && x.pad == out && x.key == key) { x.var = (uint8_t) var; x.val = (uint8_t) val; } }
}
void Machine::lift (int pad, int key, bool keys) { auto& h = keys ? heldKey[(size_t) std::clamp (key + 60, 0, 127)] : held[(size_t) std::clamp (pad, 0, kPads - 1)]; if (! h.on) return; const int out = h.out, k = h.key, slot = h.slot; finish (h, out, trackNow); if (slot < 0) release (out, k); }
void Machine::pressure (float v) { press = v; for (size_t i = 0; i < held.size(); ++i) if (held[i].on) touch ((int) i, 0, false, v); for (size_t i = 0; i < heldKey.size(); ++i) if (heldKey[i].on) touch (0, (int) i - 60, true, v); }
void Machine::touchVoices (int trk, int pad, int key, float v) { for (auto& x : voice) if (x.on && x.pad == pad && x.key == key && (trk < 0 || x.track == trk)) x.touch = v; }
// la presion de una tecla: solo cambia su nota, y grabando se escribe en la pista sin cuantizar, como en la ASR
void Machine::touch (int pad, int key, bool keys, float v)
{
    v = std::clamp (v, 0.0f, 1.0f); auto& h = keys ? heldKey[(size_t) std::clamp (key + 60, 0, 127)] : held[(size_t) std::clamp (pad, 0, kPads - 1)]; if (! h.on) return; if (h.slot >= 0) { if (midiTouch) midiTouch (h.slot, std::clamp (60 + h.key, 0, 127), (int) std::lround (v * 127)); } else touchVoices (-1, h.out, h.key, v);
    if (! playing || rec == RecOff || countIn > 0) return; Touch t; t.tick = position; t.pad = (uint8_t) (h.slot >= 0 ? 255 : h.out); t.key = (int8_t) h.key; t.val = (uint8_t) std::lround (v * 127); auto& l = track().touch; auto it = std::lower_bound (l.begin(), l.end(), t, [] (const Touch& a, const Touch& b) { return a.tick < b.tick; }); for (auto x = it; x != l.end() && x->tick == t.tick; ++x) if (x->pad == t.pad && x->key == t.key) { x->val = t.val; return; } if (l.size() < l.capacity()) l.insert (it, t);
}
void Machine::moveFader (float v)
{
    faderValue = std::clamp (v, 0.0f, 1.0f); const int i = faderPad >= 0 ? faderPad : padNow; auto& p = program.pad[(size_t) i];
    switch (fader) { case FaderTarget::Filter: for (auto& x : voice) if (x.on && x.pad == i) x.cutoff = std::clamp (p.p[PCutoff] / 100 + (v - 0.5f) * 1.4f, 0.0f, 1.0f); break; case FaderTarget::Level: p.p[PLevel] = v * 100; break; case FaderTarget::Pan: p.p[PPan] = v * 100 - 50; break; case FaderTarget::Fx1: p.p[PFx1] = v * 100; break; case FaderTarget::Fx2: p.p[PFx2] = v * 100; break; case FaderTarget::Master: master = v; break;
        case FaderTarget::FxParam1: case FaderTarget::FxParam2: { auto& f = fx[fader == FaderTarget::FxParam2]; const auto& q = fxAlgos()[(size_t) f.algo()].params[0]; f.set (0, q.lo + (int) std::lround (v * (float) (q.hi - q.lo))); break; } case FaderTarget::Swing: { const auto& w = swings (sequencer); swing = (float) w[(size_t) std::lround (v * (float) (w.size() - 1))]; break; } case FaderTarget::Tempo: now().bpm = std::round ((40 + v * 200) * 10) / 10; break; default: break; }
}
//------------------------------------------------------------------------------ edicion
void Machine::sort (Track& t) { std::stable_sort (t.ev.begin(), t.ev.end(), [] (const Event& a, const Event& b) { return a.tick < b.tick; }); }
void Machine::quantize (Track& t, int step, float sw) { if (sequencer != SeqMpc) sw = 50; const int n = now().ticks(); for (auto& e : t.ev) { int base = e.tick; for (int g = e.tick / 24 * 24 - 24; g <= e.tick; g += 24) if (sequencer == SeqMpc && g >= 0 && swung (g, 24, swing) == e.tick) base = g; e.tick = snap (sw <= 50.01f ? base : e.tick, step, sw) % n; } sort (t); std::vector<Event> o; for (auto& e : t.ev) { bool twin = false; for (auto& x : o) if (x.tick == e.tick && x.pad == e.pad && x.key == e.key) { x.vel = std::max (x.vel, e.vel); twin = true; } if (! twin) o.push_back (e); } t.ev = std::move (o); t.ev.reserve (t.ev.size() + 512); }
void Machine::toggle (int tr, int pad, int st, int vel) { auto& t = now().track[(size_t) tr]; const int step = 24, g = st * step; if (g >= now().ticks()) return; const size_t n = t.ev.size(); t.ev.erase (std::remove_if (t.ev.begin(), t.ev.end(), [&] (const Event& e) { return e.pad == pad && e.tick >= g - 11 && e.tick < g + 13; }), t.ev.end()); if (t.ev.size() != n) return; Event e; e.tick = swung (g, 24, sequencer == SeqMpc ? swing : 50); e.pad = (uint8_t) pad; e.vel = (uint8_t) vel; e.len = 20; t.ev.push_back (e); sort (t); }
void Machine::remember (int q) { if (q < 0) q = seqNow; future.clear(); if (past.size() >= 24) past.erase (past.begin()); past.push_back ({ q, seq[(size_t) q] }); }
bool Machine::undo() { if (past.empty()) return false; const int q = past.back().first; future.push_back ({ q, std::move (seq[(size_t) q]) }); seq[(size_t) q] = std::move (past.back().second); past.pop_back(); if (! playing) { seqNow = q; position = std::min (position, std::max (0, now().ticks() - 1)); } return true; }
bool Machine::redo() { if (future.empty()) return false; const int q = future.back().first; past.push_back ({ q, std::move (seq[(size_t) q]) }); seq[(size_t) q] = std::move (future.back().second); future.pop_back(); if (! playing) { seqNow = q; position = std::min (position, std::max (0, now().ticks() - 1)); } return true; }
void Machine::copySequence (int a, int b, const std::string& n) { if (a == b) return; remember (b); seq[(size_t) b] = seq[(size_t) a]; seq[(size_t) b].name = n; if (b == seqNow) position = std::min (position, std::max (0, now().ticks() - 1)); }
void Machine::copyTrack (int a, int ta, int b, int tb) { if (a == b && ta == tb) return; remember (b); auto t = seq[(size_t) a].track[(size_t) ta]; const int n = seq[(size_t) b].ticks(); t.ev.erase (std::remove_if (t.ev.begin(), t.ev.end(), [n] (const Event& e) { return e.tick >= n; }), t.ev.end()); seq[(size_t) b].track[(size_t) tb] = std::move (t); }
bool Machine::copyBars (int a, int first, int last, int b, int after)
{
    const auto from = seq[(size_t) a]; auto& to = seq[(size_t) b]; if (to.empty()) { remember (b); const auto keep = to.name; const bool was = to.bars <= 0 || to.num != from.num || to.den != from.den; if (was) { to.num = from.num; to.den = from.den; } to.name = keep; } else if (to.num != from.num || to.den != from.den) return false; else remember (b);
    first = std::clamp (first, 1, from.bars); last = std::clamp (last, first, from.bars); after = std::clamp (after, 0, to.bars); const int n = last - first + 1, bar = from.bar(), t0 = (first - 1) * bar, t1 = last * bar, at = after * bar; if (to.bars + n > 999) { past.pop_back(); return false; }
    for (size_t t = 0; t < kTracks; ++t) { auto& x = to.track[t]; const auto& y = from.track[t]; for (auto& e : x.ev) if (e.tick >= at) e.tick += n * bar; if (x.ev.empty() && x.name.empty()) { x.name = y.name; x.slot = y.slot; x.mute = y.mute; x.solo = y.solo; x.level = y.level; x.pan = y.pan; } for (auto e : y.ev) if (e.tick >= t0 && e.tick < t1) { e.tick += at - t0; x.ev.push_back (e); } sort (x); } to.bars += n; return true;
}
void Machine::setBars (int b, bool repeat)
{
    b = std::clamp (b, 1, 999); auto& s = now(); if (b == s.bars) return; remember(); const int was = s.ticks(); s.bars = b; const int n = s.ticks(); for (auto& t : s.track) { if (n < was) t.ev.erase (std::remove_if (t.ev.begin(), t.ev.end(), [n] (const Event& e) { return e.tick >= n; }), t.ev.end()); else if (repeat) { const auto base = t.ev; for (int off = was; off < n; off += was) for (auto e : base) if (e.tick + off < n) { e.tick += off; t.ev.push_back (e); } } } if (position >= n) position = 0;
}
void Machine::setSignature (int a, int b) { remember(); now().num = a; now().den = b; position = 0; const int n = now().ticks(); for (auto& t : now().track) t.ev.erase (std::remove_if (t.ev.begin(), t.ev.end(), [n] (const Event& e) { return e.tick >= n; }), t.ev.end()); }
void Machine::arm (std::vector<float> l, std::vector<float> r) { sampling.l = std::move (l); sampling.r = std::move (r); sampling.n = 0; sampling.state = Sampling::Waiting; } void Machine::startSampling() { if (sampling.state == Sampling::Waiting) sampling.state = Sampling::On; } void Machine::stopSampling() { if (sampling.state == Sampling::On) sampling.state = Sampling::Done; else if (sampling.state == Sampling::Waiting) sampling.state = Sampling::Off; }
}
