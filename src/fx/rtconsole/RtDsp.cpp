#include "fx/rtconsole/RtDsp.h"

namespace syntri::rtc
{
using namespace juce;

const std::vector<double>& Chrome2x::upKernel()
{
    static const std::vector<double> k = [] {
        std::vector<double> v (128);
        const double alpha = 0.16, a0 = 0.5 * (1 - alpha), a1 = 0.5, a2 = 0.5 * alpha;
        const int n = 128, half = 64; const double off = -0.5;
        for (int i = 0; i < n; ++i)
        {
            const double s = kPi * (i - half - off);
            const double sinc = s == 0 ? 1.0 : std::sin (s) / s;
            const double x = (i - off) / n;
            v[(size_t) i] = sinc * (a0 - a1 * std::cos (2 * kPi * x) + a2 * std::cos (4 * kPi * x));
        }
        return v;
    }();
    return k;
}

const std::vector<double>& Chrome2x::downKernel()
{
    static const std::vector<double> k = [] {
        std::vector<double> v (256, 0.0);
        const double alpha = 0.16, a0 = 0.5 * (1 - alpha), a1 = 0.5, a2 = 0.5 * alpha;
        const int n = 256, half = 128;
        for (int i = 1; i < n; i += 2)
        {
            const double s = 0.5 * kPi * (i - half);
            double sinc = s == 0 ? 1.0 : std::sin (s) / s;
            sinc *= 0.5;
            const double x = (double) i / n;
            v[(size_t) i] = sinc * (a0 - a1 * std::cos (2 * kPi * x) + a2 * std::cos (4 * kPi * x));
        }
        return v;
    }();
    return k;
}

AudioBuffer<float> noiseImpulse (double sr, double seconds, double decay, int64 seed)
{
    const int len = jmax (1, (int) std::floor (sr * seconds));
    AudioBuffer<float> b (2, len);
    Random r (seed);
    for (int c = 0; c < 2; ++c)
    {
        float* d = b.getWritePointer (c);
        for (int i = 0; i < len; ++i) d[i] = (r.nextFloat() * 2.0f - 1.0f) * (float) std::pow (1.0 - (double) i / len, decay);
    }
    return b;
}

AudioBuffer<float> springImpulse (double sr, int64 seed)
{
    const int len = (int) std::floor (sr * 1.6);
    AudioBuffer<float> b (2, len);
    Random r (seed);
    for (int c = 0; c < 2; ++c)
    {
        float* x = b.getWritePointer (c);
        for (int i = 0; i < len; ++i)
        {
            const double t = i / sr;
            x[i] = (float) ((r.nextFloat() * 2.0 - 1.0) * std::exp (-t * 3.2) * (0.6 + 0.4 * std::sin (2 * kPi * (380 + 140 * c) * t * (1 + t))));
        }
    }
    return b;
}

// ---------------------------------------------------------------------------------------------- valvula
void TubeStage::prepare (double s, int block, bool isBus)
{
    sr = s; bus = isBus;
    ws.prepare (s, block);
    low.prepare (s); high.prepare (s);
    low.set (BQ::lowshelf, 75, 1, 0); high.set (BQ::highshelf, 14000, 1, 0);
    for (auto* p : { &wet, &dry, &lowG, &highG, &xt }) p->prepare (s);
    wet.jump (0); dry.jump (1); lowG.jump (0); highG.jump (0); xt.jump (0);
    last = -1;
}

void TubeStage::set (float amount)
{
    const float a = jlimit (0.0f, 1.0f, amount / 100.0f);
    if (std::abs (a - last) > 0.01f)
    {
        const double k = 1 + a * (bus ? 0.8 : 1.5), bias = 0.08 * a, n0 = std::tanh (k * bias);
        ws.curve.resize (4096);
        for (int i = 0; i < 4096; ++i)
        {
            const double x = i / 2047.5 - 1;
            ws.curve[(size_t) i] = (float) ((std::tanh (k * (x + bias)) - n0) / k);
        }
        last = a;
        ws.os2 = bus || a > 0.5f;
    }
    lowG.set (a * (bus ? 0.8f : 1.4f));
    highG.set (-a * (bus ? 1.0f : 1.8f));
    wet.set (a > 0.001f ? 1.0f : 0.0f);
    dry.set (a > 0.001f ? 0.0f : 1.0f);
    if (bus) xt.set (a * 0.004f);
}

void TubeStage::process (float* const* ch, bool& mono, int n, AudioBuffer<float>& tmp)
{
    const int nch = mono ? 1 : 2;
    if (! wet.moving() && wet.v == 0.0f) { dry.advance (n); lowG.advance (n); highG.advance (n); xt.advance (n); return; }
    for (int c = 0; c < nch; ++c) tmp.copyFrom (c, 0, ch[c], n);
    float* t[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
    ws.process (t, nch, n);
    for (int s = 0; s < n; s += 16)
    {
        const int m = jmin (16, n - s);
        low.set (BQ::lowshelf, 75, 1, lowG.advance (m));
        high.set (BQ::highshelf, 14000, 1, highG.advance (m));
        for (int c = 0; c < nch; ++c) { low.process (t[c] + s, c, m); high.process (t[c] + s, c, m); }
    }
    if (bus && ! mono)
        for (int i = 0; i < n; ++i)
        {
            const float g = xt.next(), l = t[0][i], r = t[1][i];
            t[0][i] = l + r * g; t[1][i] = r + l * g;
        }
    for (int i = 0; i < n; ++i)
    {
        const float wg = wet.next(), dg = dry.next();
        for (int c = 0; c < nch; ++c) ch[c][i] = dg * ch[c][i] + wg * t[c][i];
    }
}

// ---------------------------------------------------------------------------------------------- color del EQ
void EqDrive::prepare (double s, int block)
{
    ws.prepare (s, block);
    ws.os2 = false;
    const double R = 2.4;
    ws.curve.resize (4096);
    for (int i = 0; i < 4096; ++i)
    {
        const double u = (i / 2047.5 - 1) * R;
        ws.curve[(size_t) i] = (float) ((u + 0.05 * u * u - 0.04 * u * u * u) / R);
    }
    dc.prepare (s); dc.set (BQ::highpass, 8, 0.5f, 0);
    for (auto* p : { &pre, &post, &wet, &dry }) p->prepare (s);
    pre.jump (1.0f / 2.4f); post.jump (2.4f); wet.jump (0); dry.jump (1);
}

void EqDrive::set (float color, float boostDb)
{
    const float a = jlimit (0.0f, 1.0f, color / 100.0f) * (0.55f + 0.45f * jmin (1.0f, boostDb / 18.0f));
    const float drive = 1 + a * 1.4f, R = 2.4f;
    pre.set (drive / R); post.set (R / drive);
    const float w = a > 0.002f ? jmin (1.0f, 0.35f + a) : 0.0f;
    wet.set (w); dry.set (a > 0.002f ? 1.0f - jmin (1.0f, 0.35f + a) : 1.0f);
}

void EqDrive::process (float* const* ch, int nch, int n, AudioBuffer<float>& tmp)
{
    if (! wet.moving() && wet.v == 0.0f) { pre.advance (n); post.advance (n); dry.advance (n); return; }
    float* t[2] = { tmp.getWritePointer (0), tmp.getWritePointer (1) };
    Smooth preS = pre;
    for (int c = 0; c < nch; ++c)
    {
        Smooth p = preS;
        for (int i = 0; i < n; ++i) t[c][i] = ch[c][i] * p.next();
        if (c == nch - 1) pre = p;
    }
    ws.process (t, nch, n);
    for (int c = 0; c < nch; ++c) dc.process (t[c], c, n);
    for (int i = 0; i < n; ++i)
    {
        const float po = post.next(), wg = wet.next(), dg = dry.next();
        for (int c = 0; c < nch; ++c) ch[c][i] = dg * ch[c][i] + wg * t[c][i] * po;
    }
}

// ---------------------------------------------------------------------------------------------- rt-dyn
void Dyn::process (float* L, float* R, int n)
{
    const double s = sr;
    const float aA = (float) std::exp (-1.0 / (jmax (0.02f, p.att) * 0.001 * s)), aR = (float) std::exp (-1.0 / (jmax (1.0f, p.rel) * 0.001 * s));
    const float aR2 = p.rel2 > 0 ? (float) std::exp (-1.0 / (p.rel2 * 0.001 * s)) : aR, aSlow = (float) std::exp (-1.0 / (0.4 * s));
    const float aRms = (float) std::exp (-1.0 / (0.012 * s)), hpA = p.hpf > 0 ? (float) std::exp (-2 * kPi * p.hpf / s) : 0.0f;
    const float slope = 1.0f / jmax (1.0f, p.ratio) - 1.0f, kw = jmax (0.0f, p.knee);
    const float mk = std::pow (10.0f, p.makeup / 20.0f), mix = jlimit (0.0f, 1.0f, p.mix), dryG = 1 - mix, drv = p.drive / 100.0f;
    const int holdLen = (int) std::round (p.hold * 0.001 * s);
    const float ceil = std::pow (10.0f, p.ceiling / 20.0f);
    for (int i = 0; i < n; ++i)
    {
        const float xl = L[i], xr = R[i];
        float kl = xl, kr = xr;
        if (hpA > 0)
        {
            kl = hpA * (hy[0] + xl - hx[0]); hx[0] = xl; hy[0] = kl;
            kr = hpA * (hy[1] + xr - hx[1]); hx[1] = xr; hy[1] = kr;
        }
        float det = jmax (std::abs (kl), std::abs (kr));
        if (p.rms) { ms = aRms * ms + (1 - aRms) * det * det; det = std::sqrt (ms); }
        const float ldb = det > 1e-7f ? 8.685889638f * std::log (det) : -140.0f;
        float target;
        if (p.gate)
        {
            if (ldb > p.thr) { open = true; holdN = holdLen; }
            else if (ldb < p.thr - p.hyst) { if (holdN > 0) --holdN; else open = false; }
            target = open ? 0.0f : p.range;
        }
        else
        {
            const float over = ldb - p.thr;
            target = over <= -kw / 2 ? 0.0f : over < kw / 2 ? slope * (over + kw / 2) * (over + kw / 2) / (2 * kw) : slope * over;
        }
        if (target < gs) gs = aA * gs + (1 - aA) * target;
        else
        {
            const float k = p.rel2 > 0 ? jmin (1.0f, slow / 6.0f) : 0.0f, a = aR + (aR2 - aR) * k;
            gs = a * gs + (1 - a) * target;
        }
        slow = aSlow * slow + (1 - aSlow) * -gs;
        const float g = std::exp (gs * 0.1151292546f) * mk;
        float yl = xl * g, yr = xr * g;
        if (drv > 0)
        {
            const float d = 1 + drv * 2.5f, u1 = yl * d, u2 = yr * d;
            const float sl = (u1 + 0.06f * u1 * u1 - 0.035f * u1 * u1 * u1) / d, sr2 = (u2 + 0.06f * u2 * u2 - 0.035f * u2 * u2 * u2) / d;
            const float bl = sl - dcx[0] + 0.9995f * dcy[0]; dcx[0] = sl; dcy[0] = bl;
            const float br = sr2 - dcx[1] + 0.9995f * dcy[1]; dcx[1] = sr2; dcy[1] = br;
            yl = bl; yr = br;
        }
        if (p.ceiling < 0) { yl = jlimit (-ceil, ceil, yl); yr = jlimit (-ceil, ceil, yr); }
        L[i] = dryG * xl + mix * yl; R[i] = dryG * xr + mix * yr;
        if (gs < mGr) mGr = gs;
    }
    if (open) mOpen = true;
    mN += n;
    if (mN >= 2048) { meterGr = mGr; meterOpen = p.gate ? mOpen : true; mN = 0; mGr = 0; mOpen = false; }
}

// ---------------------------------------------------------------------------------------------- rt-fat
void Fat::process (float* L, float* R, int n)
{
    if (! active()) return;
    const double s = sr;
    auto co = [s] (float ms) { return (float) std::exp (-1.0 / (jmax (0.02f, ms) * 0.001 * s)); };
    const float gA = co (gate.att), gR = co (gate.rel), cA = co (comp.att), cR = co (comp.rel), lA = co (0.15f), lR = co (60);
    const float slope = 1.0f / jmax (1.0f, comp.ratio) - 1.0f, kw = jmax (0.0f, comp.knee);
    const int holdLen = (int) std::round (gate.hold * 0.001 * s);
    const float mkDb = comp.autoMk ? -slope * -comp.thr * 0.5f : comp.makeup;
    const float mk = std::pow (10.0f, mkDb / 20.0f), lthr = lim.thr, lceil = std::pow (10.0f, (lthr + 0.3f) / 20.0f);
    for (int i = 0; i < n; ++i)
    {
        float xl = L[i], xr = R[i];
        const float det = jmax (std::abs (xl), std::abs (xr));
        float ldb = det > 1e-7f ? 8.685889638f * std::log (det) : -140.0f;
        if (gate.on)
        {
            if (ldb > gate.thr) { open = true; holdN = holdLen; }
            else if (ldb < gate.thr - 4) { if (holdN > 0) --holdN; else open = false; }
            const float t = open ? 0.0f : gate.range, a = t < gg ? gR : gA;
            gg = a * gg + (1 - a) * t;
            const float g = std::exp (gg * 0.1151292546f); xl *= g; xr *= g; ldb += gg;
        }
        if (comp.on)
        {
            const float over = ldb - comp.thr;
            const float t = over <= -kw / 2 ? 0.0f : over < kw / 2 ? slope * (over + kw / 2) * (over + kw / 2) / (2 * kw) : slope * over;
            const float a = t < cg ? cA : cR;
            cg = a * cg + (1 - a) * t;
            const float g = std::exp (cg * 0.1151292546f) * mk; xl *= g; xr *= g;
            if (cg < mC) mC = cg;
        }
        if (lim.on)
        {
            const float pk = jmax (std::abs (xl), std::abs (xr)), pdb = pk > 1e-7f ? 8.685889638f * std::log (pk) : -140.0f;
            const float t = jmin (0.0f, lthr - pdb), a = t < lg ? lA : lR;
            lg = a * lg + (1 - a) * t;
            const float g = std::exp (lg * 0.1151292546f);
            xl = jlimit (-lceil, lceil, xl * g); xr = jlimit (-lceil, lceil, xr * g);
            if (lg < mL) mL = lg;
        }
        L[i] = xl; R[i] = xr;
    }
    if (open) mO = true;
    mN += n;
    if (mN >= 2048) { meterOpen = gate.on ? mO : true; meterGr = mC; meterLim = mL; mN = 0; mC = 0; mL = 0; mO = false; }
}

// ---------------------------------------------------------------------------------------------- rt-crusher
void Crusher::process (float* const* ch, int n)
{
    const double step = rate > 0 && rate < sr ? rate / sr : 1.0;
    const float q = bits > 0 ? std::pow (2.0f, bits - 1) : 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        double p = ph[c]; float hh = h[c];
        float* o = ch[c];
        for (int i = 0; i < n; ++i)
        {
            p += step;
            if (p >= 1) { p -= std::floor (p); hh = o[i]; if (q > 0) hh = jlimit (-1.0f, 1.0f, std::round (hh * q) / q); }
            o[i] = hh;
        }
        ph[c] = p; h[c] = hh;
    }
}

// ---------------------------------------------------------------------------------------------- maquinas
namespace
{
    void rbj (double* s, const char* type, double f, double sr, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40), w = 2 * kPi * jmin (f, sr * 0.45) / sr, cs = std::cos (w), sn = std::sin (w), al = sn / (2 * q);
        double b0, b1, b2, a0, a1, a2;
        const String t (type);
        if (t == "lp") { b0 = (1 - cs) / 2; b1 = 1 - cs; b2 = b0; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; }
        else if (t == "hp") { b0 = (1 + cs) / 2; b1 = -(1 + cs); b2 = b0; a0 = 1 + al; a1 = -2 * cs; a2 = 1 - al; }
        else if (t == "peak") { b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A; }
        else
        {
            const double sq = 2 * std::sqrt (A) * al;
            b0 = A * ((A + 1) + (A - 1) * cs + sq); b1 = -2 * A * ((A - 1) + (A + 1) * cs); b2 = A * ((A + 1) + (A - 1) * cs - sq);
            a0 = (A + 1) - (A - 1) * cs + sq; a1 = 2 * ((A - 1) - (A + 1) * cs); a2 = (A + 1) - (A - 1) * cs - sq;
        }
        s[0] = b0 / a0; s[1] = b1 / a0; s[2] = b2 / a0; s[3] = a1 / a0; s[4] = a2 / a0;
        s[5] = s[6] = s[7] = s[8] = 0;
    }
    inline double bqs (double* s, double x)
    {
        const double y = s[0] * x + s[1] * s[5] + s[2] * s[6] - s[3] * s[7] - s[4] * s[8];
        s[6] = s[5]; s[5] = x; s[8] = s[7]; s[7] = y;
        return y;
    }
}

void Machine::prepare (double s)
{
    sr = s;
    for (auto& d : dl) d.assign (8192, 0.0f);
    w = 0; wowPh = rnd.nextDouble(); flPh = rnd.nextDouble(); drift = 0; drop = 1; dropT = 0; last[0] = last[1] = 0; e[0] = e[1] = 0;
    const auto mdl = model, qu = quality; const bool n = nr;
    model = "?"; set (mdl, qu, n);
}

void Machine::set (const String& mdl, const String& qual, bool noiseRed)
{
    if (mdl == model && qual == quality && noiseRed == nr) return;
    model = mdl; quality = qual; nr = noiseRed;
    on = model != "none"; digital = model == "digital20";
    analog = false;
    if (model == "reel15") m = { 1.5f, 3.5f, 75, 1.8f, 19500, 22, 0.0004f, 0.55f, 0.0005f, 7.2f, 0.00045f, 0.003f, 0 };
    else if (model == "reel75") m = { 2.0f, 5.0f, 48, 2.4f, 14500, 25, 0.0006f, 0.45f, 0.0008f, 6.3f, 0.0007f, 0.004f, 0 };
    else if (model == "cassette") m = { 2.7f, 7.0f, 62, 1.5f, 12500, 38, 0.0010f, 0.8f, 0.0016f, 9.5f, 0.0014f, 0.008f, 0.35f };
    else return;
    analog = true;
    if (quality == "pro") q = { 0.6f, 0.6f, 1.08f, false };
    else if (quality == "lofi") q = { 3.2f, 2.6f, 0.72f, true };
    else q = { 1, 1, 1, false };
    for (auto& c : f)
    {
        rbj (c.pre.s, "shelf", 3000, sr, 0.7, m.pre); rbj (c.de.s, "shelf", 3000, sr, 0.7, -m.pre);
        rbj (c.bump.s, "peak", m.bumpF, sr, 1.0, m.bumpG); rbj (c.lp.s, "lp", m.lp * q.hf, sr, 0.8, 0); rbj (c.lp2.s, "lp", m.lp * q.hf * 1.1, sr, 0.6, 0);
        rbj (c.hp.s, "hp", m.hp, sr, 0.7, 0); rbj (c.hiss.s, "shelf", 4000, sr, 0.7, 6);
    }
}

void Machine::process (float* L, float* R, int n)
{
    if (! on) return;
    float* io[2] = { L, R };
    if (analog)
    {
        const double k = m.drive, nz = m.hiss * q.noise * (nr ? 0.18 : 1.0);
        const double wowA = m.wow * q.mod * sr / (2 * kPi * m.wowF), flA = m.flut * q.mod * sr / (2 * kPi * m.flutF);
        for (int i = 0; i < n; ++i)
        {
            wowPh += m.wowF / sr; flPh += m.flutF / sr; drift += (rnd.nextDouble() - 0.5) * 0.002; drift *= 0.9995;
            const double mod = 40 + wowA * (std::sin (2 * kPi * wowPh) + drift) + flA * std::sin (2 * kPi * flPh) + flA * 0.3 * (rnd.nextDouble() - 0.5);
            if (q.drop)
            {
                if (dropT <= 0 && rnd.nextDouble() < 0.6 / sr) dropT = (int) std::floor (sr * (0.02 + rnd.nextDouble() * 0.08));
                const double target = dropT > 0 ? 0.45 : 1.0; drop += (target - drop) * 0.01; if (dropT > 0) --dropT;
            }
            for (int c = 0; c < 2; ++c)
            {
                const double x = io[c][i];
                auto& cf = f[c];
                double v = bqs (cf.pre.s, x); v = std::tanh (k * v + 0.05 * k * v * v) / k; v = bqs (cf.de.s, v);
                v = bqs (cf.bump.s, v); v = bqs (cf.hp.s, v); v = bqs (cf.lp.s, v); v = bqs (cf.lp2.s, v);
                if (m.xt > 0) v += last[(c + 1) % 2] * m.xt;
                last[c] = (float) v;
                auto& d = dl[c];
                d[(size_t) (w & 8191)] = (float) v;
                const double rp = w - mod - (m.azimuth > 0 && (c % 2) ? m.azimuth : 0);
                const int i0 = (int) std::floor (rp);
                const double fr = rp - i0;
                const double a = d[(size_t) ((i0 - 1) & 8191)], b = d[(size_t) (i0 & 8191)], cc = d[(size_t) ((i0 + 1) & 8191)], dd = d[(size_t) ((i0 + 2) & 8191)];
                double y = b + 0.5 * fr * (cc - a + fr * (2 * a - 5 * b + 4 * cc - dd + fr * (3 * (b - cc) + dd - a)));
                y *= drop;
                y += bqs (cf.hiss.s, (rnd.nextDouble() - rnd.nextDouble()) * nz);
                io[c][i] = (float) y;
            }
            ++w;
        }
    }
    if (digital)
    {
        const double qq = 524288.0;
        for (int c = 0; c < 2; ++c)
        {
            float ee = e[c];
            for (int i = 0; i < n; ++i)
            {
                const double wv = io[c][i] - ee * 0.5 + (rnd.nextDouble() - rnd.nextDouble()) / qq;
                const double y = std::round (wv * qq) / qq;
                ee = (float) (y - wv);
                io[c][i] = (float) jlimit (-1.0, 1.0, y);
            }
            e[c] = ee;
        }
    }
}
}
