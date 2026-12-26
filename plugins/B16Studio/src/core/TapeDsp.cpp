#include "core/TapeDsp.h"

namespace b16
{
static constexpr double kPi = 3.14159265358979323846;
Biquad Biquad::peak (double sr, double f, double q, double gain)
{
    const double A = std::pow (10.0, gain / 40), w = 2 * kPi * std::min (f, sr * 0.45) / sr, al = std::sin (w) / (2 * q), a0 = 1 + al / A; Biquad b; b.b0 = (float) ((1 + al * A) / a0); b.b1 = b.a1 = (float) (-2 * std::cos (w) / a0); b.b2 = (float) ((1 - al * A) / a0); b.a2 = (float) ((1 - al / A) / a0); return b;
}
Biquad Biquad::low (double sr, double f, double q)
{
    const double w = 2 * kPi * std::min (f, sr * 0.47) / sr, al = std::sin (w) / (2 * q), a0 = 1 + al, c = std::cos (w); Biquad b; b.b0 = b.b2 = (float) ((1 - c) / 2 / a0); b.b1 = (float) ((1 - c) / a0); b.a1 = (float) (-2 * c / a0); b.a2 = (float) ((1 - al) / a0); return b;
}
Biquad Biquad::high (double sr, double f, double q)
{
    const double w = 2 * kPi * f / sr, al = std::sin (w) / (2 * q), a0 = 1 + al, c = std::cos (w); Biquad b; b.b0 = b.b2 = (float) ((1 + c) / 2 / a0); b.b1 = (float) (-(1 + c) / a0); b.a1 = (float) (-2 * c / a0); b.a2 = (float) ((1 - al) / a0); return b;
}
void Shelf::set (double sr, double f, double top)
{
    const double t = std::tan (kPi * std::min (f, sr * 0.4) / sr), a0 = 1 + t; b0 = (float) ((top + t) / a0); b1 = (float) ((t - top) / a0); a1 = (float) ((t - 1) / a0);
}
void NrStage::prepare (double sr, float threshold) { thr = threshold; k0 = (float) (kPi * 375 / sr); up = (float) (1 - std::exp (-1 / (0.0015 * sr))); down = (float) (1 - std::exp (-1 / (0.045 * sr))); }
void DolbyC::prepare (double sr) { high.prepare (sr, kVu * db (-30)); low.prepare (sr, kVu * db (-50)); skew.set (sr, 13000, 0.5); }

float langevin (float x)
{
    static const auto table = [] { std::array<float, 2050> t {}; for (size_t i = 0; i < t.size(); ++i) { const double v = (double) i / 64; t[i] = (float) (v < 1e-3 ? v : 3 * (1 / std::tanh (v) - 1 / v)); } return t; }();
    const float a = std::min (std::abs (x) * 64, 2047.0f); const auto i = (size_t) a; const float f = a - (float) i, y = table[i] + f * (table[i + 1] - table[i]); return x < 0 ? -y : y;
}
static const float kA[4] { 0.07711507983241622f, 0.4820706250610472f, 0.7968204713315797f, 0.9412514277740471f }, kB[4] { 0.2659685265210946f, 0.6651041532634957f, 0.8841015085506159f, 0.9820054141886075f };

void Shared::set (double rate, const Settings& n)
{
    sr = rate; s = n; nr = n.nr; slow = n.slow; const double v = n.slow ? 0.5 : 1; const float w = std::clamp (n.wear, 0.0f, 1.0f), b = std::clamp (n.bias, -1.0f, 1.0f);
    // Ampex 456: 330 Oe, 1460 G, 3 % de tercer armonico a +12,3 dB sobre 260 nWb/m (+10,5 sobre los 320 de la B-16), copia entre
    // vueltas a -55 dB y ruido de modulacion a -76 dB. La 499 (350 Oe, 1650 G) y la GP9 (370 Oe, 1600 G) aguantan unos 3 dB mas.
    static const float knee[3] { 2.42f, 1.74f, 1.65f }, noise[3] { 0, 0.5f, 0 }, tone[3] { 0, 0.4f, 0.8f };
    const int f = std::clamp (n.formula, 0, 2); in = db (n.drive); k = knee[f] * std::pow (9.0f, (n.saturation - 0.5f) * (n.saturation < 0.5f ? 1.2f : 1.0f)) * (1 - 0.2f * b); hyst = 0.028f + 0.24f * std::max (0.0f, -b);
    pre.set (sr, 1 / (2 * kPi * 35e-6), 2.6); biasEq.set (sr, 6500, db (2.6f + tone[f] - 3.0f * b));
    bump = Biquad::peak (sr, 56 * v, 1.0, 2.2); dip = Biquad::peak (sr, 115 * v, 1.4, -0.9); rumble = Biquad::high (sr, 22 * std::sqrt (v), 0.7);
    gap = Biquad::low (sr, n.slow ? 14500 : 22400, n.slow ? 0.7 : 1.1); wear = Biquad::low (sr, 21000 * std::pow (0.27, w), 0.6); slowLp = Biquad::low (sr, sr * 0.2, 0.7);
    // el ruido: el de cinta es blanco antes del ecualizador; el grave (zumbido de motores y cabeza) es el que deja 60 dB sin ponderar
    const float h = n.hiss <= -59 ? 0.0f : db (n.hiss + noise[f] + 6 * w + (n.slow ? 3.0f : 0.0f)); hiss = h * kVu * db (-50.3f) * (float) std::sqrt (sr / 48000); lf = h * kVu * db (-41.7f);
    calUp = db (n.calibrate); calDn = 1 / calUp; crossHi = db (-55); crossLo = db (-46); print = db (-55 + 12 * w); xlK = (float) (1 - std::exp (-2 * kPi * 180 / sr)); dropRate = w > 0.02f ? (float) (w * w * 5 / sr) : 0;
}
void RecordPath::reset() { nr.reset(); pre.x = pre.y = biasEq.x = biasEq.y = dcX = dcY = irr = lastH = dnHold = 0; upA = upB = dnA = dnB = {}; for (auto& b : slowLp) b.z1 = b.z2 = 0; }
void RecordPath::run (const float* in, float* flux, int n, const Shared& h)
{
    pre.b0 = h.pre.b0; pre.b1 = h.pre.b1; pre.a1 = h.pre.a1; biasEq.b0 = h.biasEq.b0; biasEq.b1 = h.biasEq.b1; biasEq.a1 = h.biasEq.a1; for (auto& b : slowLp) b.copy (h.slowLp);
    const float k = h.k, inv = 1 / k, hy = h.hyst;
    auto magnet = [&] (float x)      // con bias de 100 kHz la cinta sigue la curva anhisteretica; una parte se queda atras (Jiles-Atherton)
    {
        const float H = x * k + 0.035f, man = langevin (H), d = std::abs (H - lastH); lastH = H; irr += (man - irr) * (d / (d + 0.06f)); return (man + (irr - man) * hy) * inv;
    };
    for (int i = 0; i < n; ++i)
    {
        float x = in[i] * h.in + 1e-15f; if (h.nr) x = nr.encode (x); x = pre.run (biasEq.run (x));
        const float a = magnet (upA.pass (x, kA)), b = magnet (upB.pass (x, kB)); float y = 0.5f * (dnA.pass (b, kA) + dnHold); dnHold = dnB.pass (a, kB);
        const float o = y - dcX + 0.9995f * dcY; dcX = y; dcY = o; y = o; if (h.slow) y = slowLp[1].run (slowLp[0].run (y)); flux[i] = y;
    }
}
void PlayPath::reset() { nr.reset(); post.x = post.y = n1 = m1 = xl = 0; for (auto* b : { &bump, &dip, &rumble, &gap, &wear }) b->z1 = b->z2 = 0; drop = dropTo = 1; dropLeft = 0; }
void PlayPath::run (float* io, int n, const Shared& h, bool moving)
{
    post.b0 = h.pre.b0; post.b1 = h.pre.b1; post.a1 = h.pre.a1; bump.copy (h.bump); dip.copy (h.dip); rumble.copy (h.rumble); gap.copy (h.gap); wear.copy (h.wear); const bool worn = h.s.wear > 0.01f;
    auto white = [this] { seed = seed * 1664525u + 1013904223u; return (float) (int) seed * 4.6566e-10f; };
    for (int i = 0; i < n; ++i)
    {
        float x = io[i];
        if (h.dropRate > 0) { if (--dropLeft <= 0 && dropLeft > -1) dropTo = 1; if (dropLeft <= 0 && (white() + 1) * 0.5f < h.dropRate) { dropTo = 1 - (0.25f + 0.7f * std::abs (white())) * h.s.wear; dropLeft = (int) (h.sr * (0.004 + 0.03 * std::abs (white()))); } drop += (dropTo - drop) * 0.004f; x *= drop; } else drop = 1;
        x = post.undo (x);
        if (moving && h.hiss > 0) { const float w = white(); n1 += (white() - n1) * 0.006f; x += w * h.hiss + n1 * h.lf * 12; m1 += (w - m1) * 0.08f; x += x * m1 * 0.0010f; }
        x = gap.run (dip.run (bump.run (rumble.run (x)))); if (worn) x = wear.run (x);
        if (h.nr) x = nr.decode (x * h.calUp) * h.calDn; io[i] = x + 1e-15f;
    }
}
}
