#include "dsp/ClassicDsp.h"
#include <complex>

namespace syntri::dsp::classic
{
using namespace juce;
using cd = std::complex<double>;

namespace
{
    constexpr double twoPi = MathConstants<double>::twoPi;
    constexpr double pi = MathConstants<double>::pi;

    inline void panGains (float pan, float& gl, float& gr) // -1..1, potencia constante
    {
        const float a = (jlimit (-1.0f, 1.0f, pan) + 1.0f) * 0.25f * MathConstants<float>::pi;
        gl = std::cos (a) * MathConstants<float>::sqrt2;
        gr = std::sin (a) * MathConstants<float>::sqrt2;
    }

    inline float onePoleCoeff (double sr, double hz) { return (float) std::exp (-twoPi * jlimit (1.0, sr * 0.49, hz) / sr); }

    inline float readFrac (const float* d, int n, double pos)
    {
        if (pos < 0.0 || pos > n - 1)
            return 0.0f;
        const int i = (int) pos;
        const float f = (float) (pos - i);
        const float a = d[i], b = i + 1 < n ? d[i + 1] : 0.0f;
        return a + (b - a) * f;
    }

    inline float readCubic (const float* d, int n, double pos)
    {
        const int i = (int) std::floor (pos);
        const float t = (float) (pos - i);
        auto at = [&] (int k) { return isPositiveAndBelow (k, n) ? d[k] : 0.0f; };
        const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    // Levinson-Durbin: coeficientes a[1..p] tales que x[n] ~ sum a[k] x[n-k]
    std::vector<double> lpc (const float* x, int n, int order)
    {
        std::vector<double> r ((size_t) order + 1, 0.0), a ((size_t) order + 1, 0.0), tmp ((size_t) order + 1, 0.0);
        for (int k = 0; k <= order; ++k)
            for (int i = k; i < n; ++i)
                r[(size_t) k] += (double) x[i] * x[i - k];
        if (r[0] <= 1.0e-12)
            return std::vector<double> ((size_t) order + 1, 0.0);
        r[0] *= 1.0 + 1.0e-6; // condicionamiento
        double err = r[0];
        for (int i = 1; i <= order; ++i)
        {
            double acc = r[(size_t) i];
            for (int j = 1; j < i; ++j)
                acc -= a[(size_t) j] * r[(size_t) (i - j)];
            const double k = acc / err;
            tmp = a;
            a[(size_t) i] = k;
            for (int j = 1; j < i; ++j)
                a[(size_t) j] = tmp[(size_t) j] - k * tmp[(size_t) (i - j)];
            err *= (1.0 - k * k);
            if (err <= 0.0)
                break;
        }
        return a;
    }

    struct Envelope
    {
        float att = 0, rel = 0, v = 0;
        void set (double sr, float aMs, float rMs)
        {
            att = (float) std::exp (-1.0 / (jmax (0.01, (double) aMs) * 0.001 * sr));
            rel = (float) std::exp (-1.0 / (jmax (0.01, (double) rMs) * 0.001 * sr));
        }
        inline float process (float x) noexcept
        {
            const float a = std::abs (x);
            v = a > v ? a + att * (v - a) : a + rel * (v - a);
            return v;
        }
    };
}

// ============================================================================
// Biquad
// ============================================================================
void Biquad::setPeak (double sr, double f, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w = twoPi * jlimit (1.0, sr * 0.49, f) / sr, al = std::sin (w) / (2.0 * jmax (0.01, q)), c = std::cos (w);
    const double a0 = 1.0 + al / A;
    b0 = (1.0 + al * A) / a0; b1 = -2.0 * c / a0; b2 = (1.0 - al * A) / a0;
    a1 = -2.0 * c / a0; a2 = (1.0 - al / A) / a0;
}

void Biquad::setBandPass (double sr, double f, double q)
{
    const double w = twoPi * jlimit (1.0, sr * 0.49, f) / sr, al = std::sin (w) / (2.0 * jmax (0.01, q)), c = std::cos (w);
    const double a0 = 1.0 + al;
    b0 = al / a0; b1 = 0.0; b2 = -al / a0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
}

void Biquad::setLowPass (double sr, double f, double q)
{
    const double w = twoPi * jlimit (1.0, sr * 0.49, f) / sr, al = std::sin (w) / (2.0 * jmax (0.01, q)), c = std::cos (w);
    const double a0 = 1.0 + al;
    b0 = (1.0 - c) * 0.5 / a0; b1 = (1.0 - c) / a0; b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
}

void Biquad::setHighPass (double sr, double f, double q)
{
    const double w = twoPi * jlimit (1.0, sr * 0.49, f) / sr, al = std::sin (w) / (2.0 * jmax (0.01, q)), c = std::cos (w);
    const double a0 = 1.0 + al;
    b0 = (1.0 + c) * 0.5 / a0; b1 = -(1.0 + c) / a0; b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
}

double Biquad::magnitude (double sr, double f) const
{
    const double w = twoPi * f / sr;
    const cd z1v = std::polar (1.0, -w), z2v = std::polar (1.0, -2.0 * w);
    return std::abs ((b0 + b1 * z1v + b2 * z2v) / (1.0 + a1 * z1v + a2 * z2v));
}

// ============================================================================
// Convolucion FFT
// ============================================================================
std::vector<float> fftConvolve (const float* x, int n, const float* h, int m, const Progress& progress)
{
    std::vector<float> out ((size_t) jmax (0, n + m - 1), 0.0f);
    if (n <= 0 || m <= 0)
        return out;
    if ((int64) n * m < 200000) // directo para casos pequenos
    {
        for (int i = 0; i < n; ++i)
            if (x[i] != 0.0f)
                for (int k = 0; k < m; ++k)
                    out[(size_t) (i + k)] += x[i] * h[k];
        return out;
    }
    int order = 10;
    while ((1 << order) < 2 * m)
        ++order;
    order = jmax (order, 12);
    const int N = 1 << order;
    const int L = N - m + 1;
    juce::dsp::FFT fft (order);
    std::vector<float> H ((size_t) N * 2, 0.0f), X ((size_t) N * 2, 0.0f);
    std::copy (h, h + m, H.begin());
    fft.performRealOnlyForwardTransform (H.data());
    const float scale = 1.0f; // JUCE escala la inversa por 1/N
    for (int start = 0; start < n; start += L)
    {
        const int len = jmin (L, n - start);
        std::fill (X.begin(), X.end(), 0.0f);
        std::copy (x + start, x + start + len, X.begin());
        fft.performRealOnlyForwardTransform (X.data());
        for (int k = 0; k < N; ++k)
        {
            const std::complex<float> a (X[(size_t) 2 * k], X[(size_t) 2 * k + 1]), b (H[(size_t) 2 * k], H[(size_t) 2 * k + 1]);
            const auto c = a * b;
            X[(size_t) 2 * k] = c.real();
            X[(size_t) 2 * k + 1] = c.imag();
        }
        fft.performRealOnlyInverseTransform (X.data());
        const int outLen = jmin (N, (int) out.size() - start);
        for (int i = 0; i < outLen; ++i)
            out[(size_t) (start + i)] += X[(size_t) i] * scale;
        if (progress && ! progress ((double) start / n))
            break;
    }
    return out;
}

float curveAt (const std::vector<float>& pts, float t)
{
    const int n = (int) pts.size();
    if (n == 0) return 0.0f;
    if (n == 1) return pts[0];
    const float x = jlimit (0.0f, 1.0f, t) * (n - 1);
    const int i = jmin (n - 2, (int) x);
    const float u = x - i;
    // Pendientes monotonas (Fritsch-Carlson) sobre puntos equiespaciados
    auto delta = [&] (int k) { return pts[(size_t) jlimit (0, n - 1, k + 1)] - pts[(size_t) jlimit (0, n - 1, k)]; };
    auto slope = [&] (int k) {
        if (k <= 0) return delta (0);
        if (k >= n - 1) return delta (n - 2);
        const float d0 = delta (k - 1), d1 = delta (k);
        if (d0 * d1 <= 0.0f) return 0.0f;
        return 2.0f * d0 * d1 / (d0 + d1);
    };
    const float m0 = slope (i), m1 = slope (i + 1);
    const float y0 = pts[(size_t) i], y1 = pts[(size_t) i + 1];
    const float u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * y0 + (u3 - 2 * u2 + u) * m0 + (-2 * u3 + 3 * u2) * y1 + (u3 - u2) * m1;
}

// ============================================================================
// Amplitud
// ============================================================================
void channelMixer (AudioBuffer<float>& b, float ll, float lr, float rl, float rr, bool invL, bool invR)
{
    if (b.getNumChannels() < 2)
    {
        const float g = (ll + lr) * 0.01f * (invL ? -1.0f : 1.0f);
        b.applyGain (g);
        return;
    }
    float* L = b.getWritePointer (0);
    float* R = b.getWritePointer (1);
    const float sl = invL ? -0.01f : 0.01f, sr = invR ? -0.01f : 0.01f;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float l = L[i], r = R[i];
        L[i] = (ll * l + lr * r) * sl;
        R[i] = (rl * l + rr * r) * sr;
    }
}

void envelope (AudioBuffer<float>& b, const std::vector<float>& gains, bool spline)
{
    const int n = b.getNumSamples();
    if (n == 0 || gains.empty())
        return;
    const int k = (int) gains.size();
    for (int i = 0; i < n; ++i)
    {
        const float t = n > 1 ? (float) i / (n - 1) : 0.0f;
        float g;
        if (spline)
            g = jmax (0.0f, curveAt (gains, t));
        else
        {
            const float x = t * (k - 1);
            const int j = jmin (k - 2, (int) x);
            g = k == 1 ? gains[0] : gains[(size_t) j] + (gains[(size_t) j + 1] - gains[(size_t) j]) * (x - j);
        }
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            b.getWritePointer (ch)[i] *= g;
    }
}

void panExpand (AudioBuffer<float>& b, float centerPan, float expandPct)
{
    if (b.getNumChannels() < 2)
        return;
    float* L = b.getWritePointer (0);
    float* R = b.getWritePointer (1);
    const float p = jlimit (-1.0f, 1.0f, centerPan);
    const float gl = jmin (1.0f, 1.0f - p), gr = jmin (1.0f, 1.0f + p);
    const float e = expandPct * 0.01f;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]) * e;
        L[i] = m * gl + s;
        R[i] = m * gr - s;
    }
}

// ============================================================================
// Retardos
// ============================================================================
void multiTapDelay (AudioBuffer<float>& b, double sr, const std::vector<Tap>& taps, float feedbackPct, float lowpassHz,
                    float dryPct, float wetPct)
{
    const int n = b.getNumSamples(), nch = b.getNumChannels();
    int maxD = 1, longest = -1;
    for (int t = 0; t < (int) taps.size(); ++t)
        if (taps[(size_t) t].enabled)
        {
            const int d = (int) (taps[(size_t) t].ms * 0.001 * sr);
            if (d >= maxD) { maxD = d; longest = t; }
        }
    if (longest < 0)
    {
        b.applyGain (dryPct * 0.01f);
        return;
    }
    const int size = maxD + 2;
    const float fb = jlimit (0.0f, 0.98f, feedbackPct * 0.01f);
    const float lpA = onePoleCoeff (sr, lowpassHz);
    for (int ch = 0; ch < nch; ++ch)
    {
        std::vector<float> line ((size_t) size, 0.0f);
        float lpState = 0.0f;
        float* d = b.getWritePointer (ch);
        int w = 0;
        for (int i = 0; i < n; ++i)
        {
            float wet = 0.0f, longestOut = 0.0f;
            for (int t = 0; t < (int) taps.size(); ++t)
            {
                const auto& tp = taps[(size_t) t];
                if (! tp.enabled)
                    continue;
                const int dl = jmax (1, (int) (tp.ms * 0.001 * sr));
                const float s = line[(size_t) ((w - dl + size * 4) % size)];
                if (t == longest) longestOut = s;
                float gl, gr;
                panGains (tp.pan, gl, gr);
                const float pg = nch < 2 ? 1.0f : (ch == 0 ? gl : gr);
                wet += s * Decibels::decibelsToGain (tp.gainDb) * pg;
            }
            lpState = longestOut + lpA * (lpState - longestOut);
            line[(size_t) w] = d[i] + fb * lpState;
            w = (w + 1) % size;
            d[i] = d[i] * dryPct * 0.01f + wet * wetPct * 0.01f;
        }
    }
}

void roomImpulse (const Room& room, double sr, std::vector<float>& left, std::vector<float>& right)
{
    const double W = jmax (1.0f, room.width), Lr = jmax (1.0f, room.length), H = jmax (1.5f, room.height);
    const double sx = jlimit (0.02, 0.98, (double) room.srcX) * W, sy = jlimit (0.02, 0.98, (double) room.srcY) * Lr, sz = jmin (1.5, H * 0.5);
    const double my = jlimit (0.02, 0.98, (double) room.micY) * Lr, mz = jmin (1.5, H * 0.5);
    const double mxC = jlimit (0.02, 0.98, (double) room.micX) * W;
    const double mics[2] = { jlimit (0.0, W, mxC - room.micSpread * 0.5), jlimit (0.0, W, mxC + room.micSpread * 0.5) };
    const int N = jlimit (1, 6, room.order);
    const double c = 343.0;
    const double maxDist = (N + 1) * std::sqrt (W * W + Lr * Lr + H * H);
    const int len = (int) (maxDist / c * sr) + 8;
    left.assign ((size_t) len, 0.0f);
    right.assign ((size_t) len, 0.0f);
    const double refl = 1.0 - jlimit (0.0f, 0.99f, room.absorption);
    double minDist = 1.0e9;
    auto img = [] (int i, double size, double p) { return i * size + ((i & 1) == 0 ? p : size - p); };
    for (int m = 0; m < 2; ++m)
    {
        auto& out = m == 0 ? left : right;
        for (int i = -N; i <= N; ++i)
            for (int j = -N; j <= N; ++j)
                for (int k = -N; k <= N; ++k)
                {
                    const int count = std::abs (i) + std::abs (j) + std::abs (k);
                    if (count > N)
                        continue;
                    const double dx = img (i, W, sx) - mics[m], dy = img (j, Lr, sy) - my, dz = img (k, H, sz) - mz;
                    const double dist = jmax (0.3, std::sqrt (dx * dx + dy * dy + dz * dz));
                    minDist = jmin (minDist, dist);
                    const double amp = std::pow (refl, count) / dist;
                    const double pos = dist / c * sr;
                    const int p = (int) pos;
                    const float fr = (float) (pos - p);
                    if (p + 1 < len)
                    {
                        out[(size_t) p] += (float) amp * (1.0f - fr);
                        out[(size_t) p + 1] += (float) amp * fr;
                    }
                }
    }
    // Normaliza (sonido directo = 1) y adelanta para que no haya hueco inicial
    const int shift = jmax (0, (int) (minDist / c * sr) - 1);
    const float norm = (float) minDist;
    for (auto* v : { &left, &right })
    {
        v->erase (v->begin(), v->begin() + jmin (shift, (int) v->size()));
        for (auto& s : *v) s *= norm;
    }
}

void echoChamber (AudioBuffer<float>& b, double sr, const Room& room, float dryPct, float wetPct, const Progress& progress)
{
    std::vector<float> irL, irR;
    roomImpulse (room, sr, irL, irR);
    const int n = b.getNumSamples(), nch = b.getNumChannels();
    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float s = 0;
        for (int ch = 0; ch < nch; ++ch) s += b.getSample (ch, i);
        mono[(size_t) i] = s / (float) nch;
    }
    for (int ch = 0; ch < nch; ++ch)
    {
        auto& ir = (nch < 2 || ch == 0) ? irL : irR;
        auto wet = fftConvolve (mono.data(), n, ir.data(), (int) ir.size(),
                                [&] (double p) { return ! progress || progress ((ch + p) / nch); });
        float* d = b.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            d[i] = d[i] * dryPct * 0.01f + wet[(size_t) i] * wetPct * 0.01f;
    }
}

void fullReverb (AudioBuffer<float>& b, double sr, const FullReverbSettings& s, const Progress& progress)
{
    const int n = b.getNumSamples(), nch = b.getNumChannels();
    if (n == 0)
        return;
    // Entrada mono con corte de graves y pre-retardo
    std::vector<float> in ((size_t) n, 0.0f);
    {
        Biquad hp;
        hp.setHighPass (sr, s.lowCutHz, 0.707);
        const int pd = (int) (s.preDelayMs * 0.001 * sr);
        for (int i = 0; i < n; ++i)
        {
            float v = 0;
            for (int ch = 0; ch < nch; ++ch) v += b.getSample (ch, i);
            v = hp.process (v / (float) nch);
            if (i + pd < n) in[(size_t) (i + pd)] = v;
        }
    }
    // Primeras reflexiones: sala rectangular escalada con el tamano
    Room room;
    room.width = 4.0f + 26.0f * s.roomSize;
    room.length = 5.0f + 35.0f * s.roomSize;
    room.height = 2.5f + 12.0f * s.roomSize;
    room.absorption = 0.35f;
    room.order = 2;
    room.micSpread = 1.5f;
    std::vector<float> irL, irR;
    roomImpulse (room, sr, irL, irR);
    irL[0] = irR[0] = 0.0f; // sin directo (lo aporta la senal seca)
    if (irL.size() > 1) irL[1] = irR[1] = 0.0f;
    auto eL = fftConvolve (in.data(), n, irL.data(), (int) irL.size());
    if (progress && ! progress (0.25)) return;
    auto eR = fftConvolve (in.data(), n, irR.data(), (int) irR.size());
    if (progress && ! progress (0.4)) return;

    // Cola tardia: FDN de 8 lineas con matriz de Householder y amortiguacion de agudos
    static const int baseLen[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
    const double scale = sr / 44100.0 * (0.6 + 1.4 * s.roomSize);
    int len[8];
    std::vector<float> lines[8];
    float g[8], lp[8] {};
    const float damp = onePoleCoeff (sr, s.hfDampHz);
    for (int k = 0; k < 8; ++k)
    {
        len[k] = jmax (8, (int) (baseLen[k] * scale));
        lines[k].assign ((size_t) len[k], 0.0f);
        g[k] = (float) std::pow (10.0, -3.0 * len[k] / (sr * jmax (0.1f, s.decaySec)));
    }
    // Difusion de entrada: 4 pasa-todo en serie
    static const int apLen[4] = { 142, 107, 379, 277 };
    std::vector<float> ap[4];
    int apPos[4] {};
    for (int k = 0; k < 4; ++k) ap[k].assign ((size_t) jmax (4, (int) (apLen[k] * sr / 44100.0)), 0.0f);
    const float apG = jlimit (0.0f, 0.85f, s.diffusion * 0.75f);
    int pos[8] {};
    std::vector<float> tL ((size_t) n), tR ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float x = in[(size_t) i];
        for (int k = 0; k < 4; ++k)
        {
            auto& d = ap[k];
            const float dl = d[(size_t) apPos[k]];
            const float y = -apG * x + dl;
            d[(size_t) apPos[k]] = x + apG * y;
            apPos[k] = (apPos[k] + 1) % (int) d.size();
            x = y;
        }
        float outs[8], sum = 0.0f;
        for (int k = 0; k < 8; ++k)
        {
            float v = lines[k][(size_t) pos[k]];
            lp[k] = v + damp * (lp[k] - v);
            outs[k] = lp[k] * g[k];
            sum += outs[k];
        }
        sum *= 2.0f / 8.0f;
        float l = 0, r = 0;
        for (int k = 0; k < 8; ++k)
        {
            lines[k][(size_t) pos[k]] = outs[k] - sum + x * 0.35f;
            pos[k] = (pos[k] + 1) % len[k];
            if (k & 1) r += outs[k] * ((k & 2) ? -1.0f : 1.0f);
            else l += outs[k] * ((k & 2) ? -1.0f : 1.0f);
        }
        tL[(size_t) i] = l * 0.5f;
        tR[(size_t) i] = r * 0.5f;
        if (progress && (i & 65535) == 0 && ! progress (0.4 + 0.6 * i / n))
            return;
    }
    const float w = jlimit (0.0f, 1.0f, s.width);
    for (int i = 0; i < n; ++i)
    {
        const float ml = 0.5f * (tL[(size_t) i] + tR[(size_t) i]), sl = 0.5f * (tL[(size_t) i] - tR[(size_t) i]) * w;
        const float el = eL[(size_t) i], er = eR[(size_t) i];
        const float me = 0.5f * (el + er), se = 0.5f * (el - er) * w;
        const float wl = (me + se) * s.earlyPct * 0.01f + (ml + sl) * s.tailPct * 0.01f;
        const float wr = (me - se) * s.earlyPct * 0.01f + (ml - sl) * s.tailPct * 0.01f;
        for (int ch = 0; ch < nch; ++ch)
        {
            float* d = b.getWritePointer (ch);
            d[i] = d[i] * s.dryPct * 0.01f + (nch < 2 ? 0.5f * (wl + wr) : (ch == 0 ? wl : wr));
        }
    }
}

void sweepingPhaser (AudioBuffer<float>& b, double sr, int stages, float rateHz, float minHz, float maxHz,
                     float feedbackPct, float mixPct, float stereoPhaseDeg, bool sineLfo)
{
    stages = jlimit (2, 24, stages);
    const float fb = jlimit (-0.95f, 0.95f, feedbackPct * 0.01f), mix = jlimit (0.0f, 1.0f, mixPct * 0.01f);
    const double lo = jlimit (20.0, sr * 0.45, (double) jmin (minHz, maxHz)), hi = jlimit (20.0, sr * 0.45, (double) jmax (minHz, maxHz));
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        std::vector<float> z ((size_t) stages, 0.0f);
        float last = 0.0f;
        double ph = ch * stereoPhaseDeg / 360.0;
        const double inc = rateHz / sr;
        float* d = b.getWritePointer (ch);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double fr = ph - std::floor (ph);
            const double lfo = sineLfo ? 0.5 - 0.5 * std::cos (twoPi * fr) : (fr < 0.5 ? 2.0 * fr : 2.0 - 2.0 * fr);
            ph += inc;
            const double f = lo * std::pow (hi / lo, lfo);
            const double t = std::tan (pi * f / sr);
            const float a = (float) ((t - 1.0) / (t + 1.0));
            float x = d[i] + fb * last;
            for (int k = 0; k < stages; ++k)
            {
                const float y = a * x + z[(size_t) k];
                z[(size_t) k] = x - a * y;
                x = y;
            }
            last = x;
            d[i] = d[i] * (1.0f - mix) + x * mix;
        }
    }
}

// ============================================================================
// Filtros
// ============================================================================
void dynamicEq (AudioBuffer<float>& b, double sr, const DynEqSettings& s)
{
    const int n = b.getNumSamples(), nch = b.getNumChannels();
    Biquad det;
    det.setBandPass (sr, s.freq, s.q);
    Envelope env;
    env.set (sr, s.attackMs, s.releaseMs);
    std::vector<Biquad> eq ((size_t) nch);
    float curGain = 9999.0f;
    for (int i = 0; i < n; ++i)
    {
        if ((i & 15) == 0)
        {
            // el detector avanza en bloques de 16 muestras (lo procesamos dentro del bucle interno)
        }
        float m = 0;
        for (int ch = 0; ch < nch; ++ch) m += b.getSample (ch, i);
        const float lvl = env.process (det.process (m / (float) nch));
        if ((i & 15) == 0)
        {
            const float db = Decibels::gainToDecibels (lvl, -120.0f);
            const float over = db - s.thresholdDb;
            float gdb = 0.0f;
            if (over > 0.0f)
                gdb = over * (1.0f - 1.0f / jmax (1.0f, s.ratio));
            gdb = jmin (gdb, s.rangeDb);
            if (! s.boost) gdb = -gdb;
            if (std::abs (gdb - curGain) > 0.01f)
            {
                curGain = gdb;
                for (auto& q : eq)
                {
                    const double z1 = q.z1, z2 = q.z2;
                    q.setPeak (sr, s.freq, s.q, gdb);
                    q.z1 = z1; q.z2 = z2;
                }
            }
        }
        for (int ch = 0; ch < nch; ++ch)
            b.getWritePointer (ch)[i] = eq[(size_t) ch].process (b.getSample (ch, i));
    }
}

float fftFilterCurveDb (const std::vector<float>& curveDb, double f, double sr)
{
    const double nyq = sr * 0.5;
    const double t = (std::log10 (jlimit (20.0, nyq, f)) - std::log10 (20.0)) / (std::log10 (nyq) - std::log10 (20.0));
    return curveAt (curveDb, (float) t);
}

void fftFilter (AudioBuffer<float>& b, double sr, const std::vector<float>& curveDb, int fftOrder, const Progress& progress)
{
    fftOrder = jlimit (8, 15, fftOrder);
    const int N = 1 << fftOrder;
    juce::dsp::FFT fft (fftOrder);
    std::vector<float> spec ((size_t) N * 2, 0.0f);
    // Espectro real y simetrico (fase cero) -> respuesta al impulso
    for (int k = 0; k <= N / 2; ++k)
    {
        const double f = jmax (20.0, (double) k * sr / N);
        const float g = Decibels::decibelsToGain (fftFilterCurveDb (curveDb, f, sr), -120.0f);
        spec[(size_t) 2 * k] = g;
        if (k > 0 && k < N / 2)
            spec[(size_t) 2 * (N - k)] = g;
    }
    fft.performRealOnlyInverseTransform (spec.data());
    std::vector<float> h ((size_t) N);
    for (int i = 0; i < N; ++i)
    {
        const int src = (i + N / 2) % N;
        const double w = 0.42 - 0.5 * std::cos (twoPi * i / (N - 1)) + 0.08 * std::cos (2.0 * twoPi * i / (N - 1));
        h[(size_t) i] = spec[(size_t) src] * (float) w;
    }
    const int n = b.getNumSamples();
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        auto y = fftConvolve (b.getReadPointer (ch), n, h.data(), N,
                              [&] (double p) { return ! progress || progress ((ch + p) / b.getNumChannels()); });
        float* d = b.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            d[i] = y[(size_t) (i + N / 2)];
    }
}

void notchFilter (AudioBuffer<float>& b, double sr, const std::vector<Notch>& notches, float attenuationDb, float q, bool doubleStage)
{
    for (auto& nt : notches)
    {
        if (! nt.enabled || nt.freq <= 0.0f || nt.freq >= sr * 0.49)
            continue;
        for (int stage = 0; stage < (doubleStage ? 2 : 1); ++stage)
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                Biquad f;
                f.setPeak (sr, nt.freq, q, -std::abs (attenuationDb));
                float* d = b.getWritePointer (ch);
                for (int i = 0; i < b.getNumSamples(); ++i)
                    d[i] = f.process (d[i]);
            }
    }
}

namespace
{
    // Raices del polinomio de Bessel inverso (Durand-Kerner)
    std::vector<cd> besselPoles (int n)
    {
        std::vector<double> c ((size_t) n + 1); // coeficientes de s^k
        for (int k = 0; k <= n; ++k)
        {
            double num = 1.0;
            for (int i = n + 1; i <= 2 * n - k; ++i) num *= i;        // (2n-k)! / n!
            double den = std::pow (2.0, n - k);
            for (int i = 2; i <= k; ++i) den *= i;                     // k!
            double nk = 1.0;
            for (int i = 2; i <= n - k; ++i) nk *= i;                  // (n-k)!
            // (2n-k)! / (2^(n-k) k! (n-k)!) = num * n! / (den * nk)
            double nf = 1.0;
            for (int i = 2; i <= n; ++i) nf *= i;
            c[(size_t) k] = num * nf / (den * nk);
        }
        auto poly = [&] (cd s) { cd r = 0; for (int k = n; k >= 0; --k) r = r * s + c[(size_t) k]; return r; };
        std::vector<cd> roots ((size_t) n);
        for (int i = 0; i < n; ++i) roots[(size_t) i] = std::pow (cd (0.4, 0.9), i) * (double) n * 0.5;
        for (int it = 0; it < 500; ++it)
        {
            double change = 0;
            for (int i = 0; i < n; ++i)
            {
                cd den = c[(size_t) n];
                for (int j = 0; j < n; ++j)
                    if (j != i) den *= roots[(size_t) i] - roots[(size_t) j];
                const cd d = poly (roots[(size_t) i]) / den;
                roots[(size_t) i] -= d;
                change += std::abs (d);
            }
            if (change < 1.0e-13)
                break;
        }
        // Normaliza para -3 dB en w = 1
        auto mag = [&] (double w) { return std::abs (c[0] / poly (cd (0.0, w))); };
        double lo = 0.01, hi = 100.0;
        for (int it = 0; it < 200; ++it)
        {
            const double mid = std::sqrt (lo * hi);
            if (mag (mid) > std::sqrt (0.5)) lo = mid; else hi = mid;
        }
        for (auto& r : roots) r /= lo;
        return roots;
    }

    std::vector<Biquad> pairSections (const std::vector<cd>& poles, const std::vector<cd>& zeros)
    {
        auto groups = [] (const std::vector<cd>& v) {
            std::vector<std::pair<double, double>> secs; // (c1, c2): 1 + c1 z^-1 + c2 z^-2
            std::vector<double> reals;
            for (auto& p : v)
            {
                if (p.imag() > 1.0e-9) secs.push_back ({ -2.0 * p.real(), std::norm (p) });
                else if (std::abs (p.imag()) <= 1.0e-9) reals.push_back (p.real());
            }
            std::sort (reals.begin(), reals.end());
            for (size_t i = 0; i + 1 < reals.size(); i += 2)
                secs.push_back ({ -(reals[i] + reals[i + 1]), reals[i] * reals[i + 1] });
            if (reals.size() % 2 == 1)
                secs.push_back ({ -reals.back(), 0.0 });
            return secs;
        };
        auto ps = groups (poles), zs = groups (zeros);
        std::vector<Biquad> out;
        for (size_t i = 0; i < ps.size(); ++i)
        {
            Biquad q;
            q.a1 = ps[i].first; q.a2 = ps[i].second;
            if (i < zs.size()) { q.b0 = 1.0; q.b1 = zs[i].first; q.b2 = zs[i].second; }
            out.push_back (q);
        }
        return out;
    }
}

std::vector<Biquad> designScientific (Family fam, Response resp, int order, double sr, double f1, double f2, double rippleDb)
{
    order = jlimit (1, 16, order);
    std::vector<cd> proto;
    double rippleFactor = 1.0;
    if (fam == Family::butterworth)
        for (int k = 1; k <= order; ++k)
            proto.push_back (std::polar (1.0, pi * (2.0 * k + order - 1) / (2.0 * order)));
    else if (fam == Family::chebyshev)
    {
        const double eps = std::sqrt (std::pow (10.0, jmax (0.01, rippleDb) / 10.0) - 1.0);
        const double mu = std::asinh (1.0 / eps) / order;
        for (int k = 1; k <= order; ++k)
        {
            const double th = pi * (2.0 * k - 1) / (2.0 * order);
            proto.push_back (cd (-std::sinh (mu) * std::sin (th), std::cosh (mu) * std::cos (th)));
        }
        if (order % 2 == 0)
            rippleFactor = 1.0 / std::sqrt (1.0 + eps * eps);
    }
    else
        proto = besselPoles (order);

    const double fs2 = 2.0 * sr;
    auto warp = [&] (double f) { return fs2 * std::tan (pi * jlimit (1.0, sr * 0.499, f) / sr); };
    const double lo = jmin (f1, f2), hi = jmax (f1, f2);
    std::vector<cd> sp, sz; // polos/ceros analogicos (ceros en infinito no se listan)
    int zerosAtInf = 0;
    if (resp == Response::lowPass || resp == Response::highPass)
    {
        const double w = warp (f1);
        for (auto& p : proto)
            sp.push_back (resp == Response::lowPass ? p * w : w / p);
        if (resp == Response::lowPass) zerosAtInf = order;
        else for (int i = 0; i < order; ++i) sz.push_back (0.0);
    }
    else
    {
        const double w1 = warp (lo), w2 = warp (hi);
        const double w0 = std::sqrt (w1 * w2), bw = jmax (1.0, w2 - w1);
        for (auto& p : proto)
        {
            if (resp == Response::bandPass)
            {
                const cd a = p * bw * 0.5, r = std::sqrt (a * a - w0 * w0);
                sp.push_back (a + r); sp.push_back (a - r);
            }
            else
            {
                const cd a = bw / (2.0 * p), r = std::sqrt (a * a - w0 * w0);
                sp.push_back (a + r); sp.push_back (a - r);
            }
        }
        if (resp == Response::bandPass)
        {
            for (int i = 0; i < order; ++i) sz.push_back (0.0);
            zerosAtInf = order;
        }
        else
            for (int i = 0; i < order; ++i) { sz.push_back (cd (0.0, w0)); sz.push_back (cd (0.0, -w0)); }
    }
    auto bil = [&] (cd s) { return (fs2 + s) / (fs2 - s); };
    std::vector<cd> zp, zz;
    for (auto& p : sp) zp.push_back (bil (p));
    for (auto& z : sz) zz.push_back (bil (z));
    for (int i = 0; i < zerosAtInf; ++i) zz.push_back (-1.0);

    auto secs = pairSections (zp, zz);
    // Ganancia: unidad en la frecuencia de referencia de cada respuesta
    double fref = 0.0;
    if (resp == Response::highPass) fref = sr * 0.5 * 0.999;
    else if (resp == Response::bandPass) fref = std::sqrt (jmax (1.0, lo) * hi);
    for (auto& q : secs)
    {
        const double m = q.magnitude (sr, fref);
        if (m > 1.0e-12) { q.b0 /= m; q.b1 /= m; q.b2 /= m; }
    }
    if (! secs.empty() && rippleFactor != 1.0)
    {
        secs[0].b0 *= rippleFactor; secs[0].b1 *= rippleFactor; secs[0].b2 *= rippleFactor;
    }
    if (resp == Response::bandPass && fam == Family::chebyshev && ! secs.empty())
    {
        // en paso banda el centro puede caer en un valle del rizado: normaliza al maximo de la banda
        double peak = 0;
        for (double f = lo; f <= hi; f *= 1.01)
        {
            double m = 1; for (auto& q : secs) m *= q.magnitude (sr, f);
            peak = jmax (peak, m);
        }
        if (peak > 1.0e-9) { secs[0].b0 /= peak; secs[0].b1 /= peak; secs[0].b2 /= peak; }
    }
    return secs;
}

void scientificFilter (AudioBuffer<float>& b, double sr, Family fam, Response resp, int order, double f1, double f2,
                       double rippleDb, float gainDb)
{
    const auto proto = designScientific (fam, resp, order, sr, f1, f2, rippleDb);
    const float g = Decibels::decibelsToGain (gainDb);
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        auto secs = proto;
        float* d = b.getWritePointer (ch);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float x = d[i];
            for (auto& q : secs) x = q.process (x);
            d[i] = x * g;
        }
    }
}

// ============================================================================
// Restauracion
// ============================================================================
int clickPopEliminator (AudioBuffer<float>& b, double sr, float sensitivity, float maxClickMs, const Progress& progress)
{
    const int order = 24, block = 4096;
    const int maxLen = jmax (2, (int) (maxClickMs * 0.001 * sr));
    const float factor = jmap (jlimit (0.0f, 100.0f, sensitivity), 0.0f, 100.0f, 22.0f, 4.0f);
    int fixedCount = 0;
    const int n = b.getNumSamples();
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        float* x = b.getWritePointer (ch);
        std::vector<float> res ((size_t) n, 0.0f);
        std::vector<uint8> bad ((size_t) n, 0);
        // 1) Deteccion: error de prediccion frente a su mediana local
        for (int start = 0; start < n; start += block)
        {
            const int len = jmin (block, n - start);
            const int ctxStart = jmax (0, start - order);
            auto a = lpc (x + ctxStart, start + len - ctxStart, order);
            for (int i = start; i < start + len; ++i)
            {
                double pred = 0;
                for (int k = 1; k <= order && i - k >= 0; ++k) pred += a[(size_t) k] * x[i - k];
                res[(size_t) i] = (float) (x[i] - pred);
            }
            std::vector<float> absr ((size_t) len);
            for (int i = 0; i < len; ++i) absr[(size_t) i] = std::abs (res[(size_t) (start + i)]);
            std::nth_element (absr.begin(), absr.begin() + len / 2, absr.end());
            const float mad = jmax (1.0e-6f, absr[(size_t) len / 2]);
            for (int i = start; i < start + len; ++i)
                if (std::abs (res[(size_t) i]) > factor * mad * 1.4826f && std::abs (x[i]) > 1.0e-4f)
                    bad[(size_t) i] = 1;
            if (progress && ! progress ((ch + 0.5 * (start + len) / n) / b.getNumChannels()))
                return fixedCount;
        }
        // 2) Agrupa regiones y repara con prediccion AR hacia delante y hacia atras
        for (int i = order * 2; i < n - order * 2; ++i)
        {
            if (! bad[(size_t) i])
                continue;
            int s = i, e = i;
            int gap = 0;
            for (int j = i + 1; j < n - order * 2 && gap < 8; ++j)
            {
                if (bad[(size_t) j]) { e = j; gap = 0; }
                else ++gap;
            }
            s = jmax (order * 2, s - 2);
            e = jmin (n - order * 2 - 1, e + 3);
            i = e + 1;
            const int len = e - s + 1;
            if (len > maxLen)
                continue;
            const int ctx = jmin (1024, s);
            auto aF = lpc (x + s - ctx, ctx, order);
            const int ctxB = jmin (1024, n - 1 - e);
            std::vector<float> rev ((size_t) ctxB);
            for (int k = 0; k < ctxB; ++k) rev[(size_t) k] = x[e + ctxB - k];
            auto aB = lpc (rev.data(), ctxB, order);
            std::vector<float> fwd ((size_t) len), bwd ((size_t) len);
            std::vector<float> hist (x + s - order, x + s);
            for (int k = 0; k < len; ++k)
            {
                double p = 0;
                for (int j = 1; j <= order; ++j) p += aF[(size_t) j] * hist[hist.size() - (size_t) j];
                fwd[(size_t) k] = (float) p;
                hist.push_back ((float) p);
            }
            std::vector<float> histB;
            for (int k = order; k >= 1; --k) histB.push_back (x[e + k]);
            for (int k = 0; k < len; ++k)
            {
                double p = 0;
                for (int j = 1; j <= order; ++j) p += aB[(size_t) j] * histB[histB.size() - (size_t) j];
                bwd[(size_t) (len - 1 - k)] = (float) p;
                histB.push_back ((float) p);
            }
            for (int k = 0; k < len; ++k)
            {
                const float w = (float) (k + 1) / (len + 1);
                x[s + k] = fwd[(size_t) k] * (1.0f - w) + bwd[(size_t) k] * w;
            }
            ++fixedCount;
        }
    }
    return fixedCount;
}

int clipRestoration (AudioBuffer<float>& b, float thresholdPct, int minRun, float attenuateDb)
{
    int fixedCount = 0;
    const int n = b.getNumSamples();
    b.applyGain (Decibels::decibelsToGain (-std::abs (attenuateDb)));
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        float* x = b.getWritePointer (ch);
        const float peak = FloatVectorOperations::findMaximum (x, n) > -FloatVectorOperations::findMinimum (x, n)
                               ? FloatVectorOperations::findMaximum (x, n) : -FloatVectorOperations::findMinimum (x, n);
        if (peak <= 0.0f)
            continue;
        const float thr = peak * jlimit (0.5f, 1.0f, thresholdPct * 0.01f) * 0.999f;
        for (int i = 2; i < n - 3; ++i)
        {
            if (std::abs (x[i]) < thr)
                continue;
            const float sign = x[i] > 0 ? 1.0f : -1.0f;
            int e = i;
            while (e + 1 < n - 2 && std::abs (x[e + 1]) >= thr && x[e + 1] * sign > 0) ++e;
            const int len = e - i + 1;
            if (len >= minRun)
            {
                // Spline cubica (Lagrange) por 2 puntos antes y 2 despues del tramo
                const double xs[4] = { -2.0, -1.0, (double) len, (double) len + 1.0 };
                const double ys[4] = { x[i - 2], x[i - 1], x[e + 1], x[e + 2] };
                for (int k = 0; k < len; ++k)
                {
                    double v = 0.0;
                    for (int a = 0; a < 4; ++a)
                    {
                        double l = ys[a];
                        for (int c = 0; c < 4; ++c)
                            if (c != a) l *= ((double) k - xs[c]) / (xs[a] - xs[c]);
                        v += l;
                    }
                    if (v * sign < std::abs (x[i + k])) v = x[i + k]; // nunca por debajo del recorte
                    x[i + k] = (float) jlimit (-4.0, 4.0, v);
                }
                ++fixedCount;
            }
            i = e;
        }
    }
    return fixedCount;
}

void hissReduction (AudioBuffer<float>& b, double sr, float reductionDb, float floorOffsetDb, float cutoffHz, int fftOrder,
                    const Progress& progress)
{
    fftOrder = jlimit (9, 14, fftOrder);
    const int N = 1 << fftOrder, hop = N / 4, bins = N / 2 + 1;
    const int n = b.getNumSamples();
    if (n < N)
        return;
    juce::dsp::FFT fft (fftOrder);
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (twoPi * i / N));
    const float minGain = Decibels::decibelsToGain (-std::abs (reductionDb));
    const float offs = Decibels::decibelsToGain (floorOffsetDb);
    const int frames = (n - N) / hop + 1;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        const float* x = b.getReadPointer (ch);
        // 1) Piso de ruido por banda: percentil 10 de las magnitudes (muestreando hasta 600 tramas)
        const int step = jmax (1, frames / 600);
        std::vector<std::vector<float>> mags ((size_t) bins);
        std::vector<float> buf ((size_t) N * 2);
        for (int f = 0; f < frames; f += step)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i) buf[(size_t) i] = x[f * hop + i] * win[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (buf.data());
            for (int k = 0; k < bins; ++k) mags[(size_t) k].push_back (buf[(size_t) k]);
        }
        std::vector<float> floorMag ((size_t) bins);
        for (int k = 0; k < bins; ++k)
        {
            auto& v = mags[(size_t) k];
            std::nth_element (v.begin(), v.begin() + (long) (v.size() / 10), v.end());
            floorMag[(size_t) k] = v[v.size() / 10] * offs * 2.0f;
        }
        // 2) Puerta espectral con suavizado temporal, solo por encima del corte (transicion de 1 octava)
        std::vector<float> out ((size_t) n + N, 0.0f), gainSm ((size_t) bins, 1.0f);
        for (int f = 0; f < frames; ++f)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i) buf[(size_t) i] = x[f * hop + i] * win[(size_t) i];
            fft.performRealOnlyForwardTransform (buf.data());
            for (int k = 0; k < bins; ++k)
            {
                const float re = buf[(size_t) 2 * k], im = buf[(size_t) 2 * k + 1];
                const float mag = std::sqrt (re * re + im * im);
                const float fr = (float) (k * sr / N);
                const float w = fr <= cutoffHz * 0.5f ? 0.0f : fr >= cutoffHz ? 1.0f : (fr - cutoffHz * 0.5f) / (cutoffHz * 0.5f);
                float g = 1.0f;
                if (w > 0.0f)
                {
                    const float t = floorMag[(size_t) k];
                    float gg = mag > 1.0e-12f ? jlimit (0.0f, 1.0f, (mag - t) / mag) : 0.0f;
                    gg = jmax (minGain, gg);
                    g = 1.0f - w * (1.0f - gg);
                }
                // ataque rapido, liberacion suave
                gainSm[(size_t) k] = g > gainSm[(size_t) k] ? g : gainSm[(size_t) k] * 0.6f + g * 0.4f;
                const float gs = gainSm[(size_t) k];
                buf[(size_t) 2 * k] = re * gs;
                buf[(size_t) 2 * k + 1] = im * gs;
            }
            for (int k = bins; k < N; ++k) { buf[(size_t) 2 * k] = buf[(size_t) 2 * (N - k)]; buf[(size_t) 2 * k + 1] = -buf[(size_t) 2 * (N - k) + 1]; }
            fft.performRealOnlyInverseTransform (buf.data());
            for (int i = 0; i < N; ++i)
                out[(size_t) (f * hop + i)] += buf[(size_t) i] * win[(size_t) i] / 1.5f;
            if (progress && (f & 63) == 0 && ! progress ((ch + (double) f / frames) / b.getNumChannels()))
                return;
        }
        // Bordes sin solape completo: conserva el original
        float* d = b.getWritePointer (ch);
        const int lastFull = (frames - 1) * hop + N - N / 4;
        for (int i = N / 4; i < jmin (n, lastFull); ++i)
            d[i] = out[(size_t) i];
    }
}

// ============================================================================
// Tiempo / tono
// ============================================================================
AudioBuffer<float> pitchBend (const AudioBuffer<float>& in, const std::vector<float>& curve)
{
    const int n = in.getNumSamples();
    std::vector<double> positions;
    positions.reserve ((size_t) n);
    double pos = 0.0;
    while (pos < n - 1 && positions.size() < (size_t) n * 5)
    {
        positions.push_back (pos);
        const float semis = curveAt (curve, (float) (pos / jmax (1, n - 1)));
        pos += std::pow (2.0, semis / 12.0);
    }
    AudioBuffer<float> out (in.getNumChannels(), jmax (1, (int) positions.size()));
    out.clear();
    for (int ch = 0; ch < in.getNumChannels(); ++ch)
    {
        const float* s = in.getReadPointer (ch);
        float* d = out.getWritePointer (ch);
        for (size_t i = 0; i < positions.size(); ++i)
            d[i] = readCubic (s, n, positions[i]);
    }
    return out;
}

void doppler (AudioBuffer<float>& b, double sr, const DopplerSettings& s)
{
    const int n = b.getNumSamples(), nch = b.getNumChannels();
    if (n == 0)
        return;
    const double c = 343.0, dur = n / sr;
    const double ang = degreesToRadians ((double) s.angle);
    const double dist = jmax (0.5f, s.distance), speed = jmax (0.0f, s.speed);
    auto position = [&] (double t, double& px, double& py) {
        if (s.path == 0)
        {
            const double along = speed * (t - s.passPoint * dur);
            px = dist * std::cos (ang) - along * std::sin (ang);
            py = dist * std::sin (ang) + along * std::cos (ang);
        }
        else
        {
            // circulo de radio 'dist' cuyo centro esta a 1.2 radios del oyente
            const double th = ang + speed / dist * t;
            px = dist * std::cos (th);
            py = dist * 1.2 + dist * std::sin (th);
        }
    };
    double rmin = 1.0e9;
    for (int i = 0; i < n; i += 64)
    {
        double px, py;
        position (i / sr, px, py);
        rmin = jmin (rmin, std::sqrt (px * px + py * py));
    }
    rmin = jmax (0.5, rmin);
    AudioBuffer<float> src (b);
    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float v = 0;
        for (int ch = 0; ch < nch; ++ch) v += src.getSample (ch, i);
        mono[(size_t) i] = v / (float) nch;
    }
    for (int i = 0; i < n; ++i)
    {
        double px, py;
        position (i / sr, px, py);
        const double r = jmax (0.5, std::sqrt (px * px + py * py));
        const double readPos = i - (r - rmin) / c * sr;
        const float gain = s.adjustVolume ? (float) (rmin / r) : 1.0f;
        float gl = 1.0f, gr = 1.0f;
        if (s.adjustPan && nch > 1)
            panGains ((float) (px / r), gl, gr);
        for (int ch = 0; ch < nch; ++ch)
        {
            const float v = nch > 1 && s.adjustPan ? readFrac (mono.data(), n, readPos) : readFrac (src.getReadPointer (ch), n, readPos);
            b.setSample (ch, i, v * gain * (nch > 1 ? (ch == 0 ? gl : gr) : 1.0f));
        }
    }
}

// ============================================================================
// Especiales
// ============================================================================
void brainwave (AudioBuffer<float>& b, double sr, const BrainwaveSettings& s)
{
    const int n = b.getNumSamples(), nch = b.getNumChannels();
    double ph = 0.0, carL = 0.0, carR = 0.0;
    const float toneG = Decibels::decibelsToGain (s.toneDb);
    for (int i = 0; i < n; ++i)
    {
        const float f = jmax (0.05f, curveAt (s.freqCurve, n > 1 ? (float) i / (n - 1) : 0.0f));
        ph += f / sr;
        const float lfo = (float) std::sin (twoPi * ph);
        const float pan = jlimit (-1.0f, 1.0f, s.centering + s.intensity * lfo);
        if (nch >= 2)
        {
            float gl, gr;
            panGains (pan, gl, gr);
            const float m = 0.5f * (b.getSample (0, i) + b.getSample (1, i));
            float l = m * gl, r = m * gr;
            if (s.binaural)
            {
                carL += (s.carrierHz - f * 0.5) / sr;
                carR += (s.carrierHz + f * 0.5) / sr;
                l += toneG * (float) std::sin (twoPi * carL);
                r += toneG * (float) std::sin (twoPi * carR);
            }
            b.setSample (0, i, l);
            b.setSample (1, i, r);
        }
        else
            b.setSample (0, i, b.getSample (0, i) * (1.0f - 0.5f * s.intensity * (1.0f - lfo)));
    }
}

void convolve (AudioBuffer<float>& b, const AudioBuffer<float>& impulse, float mixPct, float gainDb, bool normalizeImpulse,
               const Progress& progress)
{
    if (impulse.getNumSamples() == 0)
        return;
    AudioBuffer<float> ir (impulse);
    if (normalizeImpulse)
    {
        double e = 0;
        for (int ch = 0; ch < ir.getNumChannels(); ++ch)
            for (int i = 0; i < ir.getNumSamples(); ++i) e += (double) ir.getSample (ch, i) * ir.getSample (ch, i);
        e = std::sqrt (e / ir.getNumChannels());
        if (e > 1.0e-9) ir.applyGain ((float) (1.0 / e));
    }
    const int n = b.getNumSamples();
    const float mix = jlimit (0.0f, 1.0f, mixPct * 0.01f), g = Decibels::decibelsToGain (gainDb);
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        const int ich = jmin (ch, ir.getNumChannels() - 1);
        auto y = fftConvolve (b.getReadPointer (ch), n, ir.getReadPointer (ich), ir.getNumSamples(),
                              [&] (double p) { return ! progress || progress ((ch + p) / b.getNumChannels()); });
        float* d = b.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            d[i] = (d[i] * (1.0f - mix) + y[(size_t) i] * mix) * g;
    }
}

StringArray syntheticImpulseNames()
{
    return { "Sala pequena", "Salon grande", "Placa", "Catedral", "Telefono", "Altavoz de radio", "Eco de canon", "Reverso" };
}

AudioBuffer<float> syntheticImpulse (int type, double sr)
{
    Random rng (1234 + type);
    auto decayNoise = [&] (double seconds, double t60, double lpHz, bool stereo) {
        const int len = (int) (seconds * sr);
        AudioBuffer<float> ir (stereo ? 2 : 1, len);
        for (int ch = 0; ch < ir.getNumChannels(); ++ch)
        {
            Biquad lp;
            lp.setLowPass (sr, lpHz, 0.707);
            for (int i = 0; i < len; ++i)
            {
                const double env = std::pow (10.0, -3.0 * (i / sr) / t60);
                ir.setSample (ch, i, lp.process ((rng.nextFloat() * 2.0f - 1.0f) * (float) env));
            }
        }
        return ir;
    };
    auto withEarly = [&] (AudioBuffer<float> tail, float w, float l, float h, float gain) {
        Room r; r.width = w; r.length = l; r.height = h; r.order = 2; r.absorption = 0.4f;
        std::vector<float> el, er;
        roomImpulse (r, sr, el, er);
        tail.applyGain (gain);
        for (int ch = 0; ch < tail.getNumChannels(); ++ch)
        {
            auto& e = ch == 0 ? el : er;
            for (int i = 0; i < jmin ((int) e.size(), tail.getNumSamples()); ++i)
                tail.addSample (ch, i, e[(size_t) i]);
        }
        return tail;
    };
    switch (type)
    {
        case 0: return withEarly (decayNoise (0.8, 0.5, 7000, true), 5, 6, 3, 0.12f);
        case 1: return withEarly (decayNoise (3.0, 2.2, 6000, true), 20, 30, 10, 0.08f);
        case 2:
        {
            auto ir = decayNoise (2.5, 1.8, 11000, true);
            ir.setSample (0, 0, 1.0f); ir.setSample (1, 0, 1.0f);
            ir.applyGain (1, ir.getNumSamples() - 1, 0.25f);
            return ir;
        }
        case 3: return withEarly (decayNoise (6.0, 5.0, 4500, true), 30, 60, 25, 0.06f);
        case 4:
        case 5:
        {
            // Respuesta de un pequeno altavoz: paso banda + resonancia
            const int len = (int) (0.02 * sr);
            AudioBuffer<float> ir (1, len);
            ir.clear();
            ir.setSample (0, 0, 1.0f);
            Biquad hp, lp, pk;
            hp.setHighPass (sr, type == 4 ? 350.0 : 180.0, 0.8);
            lp.setLowPass (sr, type == 4 ? 3400.0 : 5500.0, 0.8);
            pk.setPeak (sr, type == 4 ? 1500.0 : 1000.0, 1.2, 6.0);
            float* d = ir.getWritePointer (0);
            for (int pass = 0; pass < 2; ++pass)
            {
                hp.reset(); lp.reset();
                for (int i = 0; i < len; ++i) d[i] = lp.process (hp.process (d[i]));
            }
            for (int i = 0; i < len; ++i) d[i] = pk.process (d[i]);
            return ir;
        }
        case 6:
        {
            // Ecos espaciados y oscurecidos (canon)
            const int len = (int) (3.5 * sr);
            AudioBuffer<float> ir (2, len);
            ir.clear();
            ir.setSample (0, 0, 1.0f); ir.setSample (1, 0, 1.0f);
            float amp = 0.6f;
            for (int k = 1; k < 9; ++k, amp *= 0.62f)
            {
                const int p = (int) (k * 0.38 * sr);
                for (int ch = 0; ch < 2; ++ch)
                    for (int j = 0; j < 400 && p + j + ch * 60 < len; ++j)
                        ir.addSample (ch, p + j + ch * 60, amp * (rng.nextFloat() * 2.0f - 1.0f) * std::exp (-j / 80.0f));
            }
            return ir;
        }
        default:
        {
            auto ir = decayNoise (1.5, 1.0, 8000, true);
            ir.reverse (0, ir.getNumSamples());
            return ir;
        }
    }
}

void distortion (AudioBuffer<float>& b, const std::vector<float>& transfer, float driveDb, float bias, float outDb, float mixPct)
{
    const float drive = Decibels::decibelsToGain (driveDb), out = Decibels::decibelsToGain (outDb);
    const float mix = jlimit (0.0f, 1.0f, mixPct * 0.01f);
    const float yBias = bias != 0.0f ? (bias > 0 ? curveAt (transfer, std::abs (bias)) : -curveAt (transfer, std::abs (bias))) : 0.0f;
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        float* d = b.getWritePointer (ch);
        float hpX = 0, hpY = 0;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float x = d[i] * drive + bias;
            const float a = jmin (1.0f, std::abs (x));
            float y = (x >= 0 ? 1.0f : -1.0f) * curveAt (transfer, a) - yBias;
            // quita la componente continua que introduce la asimetria
            const float hp = y - hpX + 0.9995f * hpY;
            hpX = y; hpY = hp;
            y = bias != 0.0f ? hp : y;
            d[i] = (d[i] * (1.0f - mix) + y * mix) * out;
        }
    }
}

void vocoder (AudioBuffer<float>& b, double sr, const VocoderSettings& s, const Progress& progress)
{
    const int n = b.getNumSamples(), nch = b.getNumChannels();
    if (n == 0)
        return;
    std::vector<float> mod ((size_t) n), car ((size_t) n);
    const bool rightIsCarrier = s.carrier == 0 && nch > 1;
    Random rng (7);
    double ph[3] {};
    const double ratios[3] = { 1.0, 1.4983, 2.0 };
    for (int i = 0; i < n; ++i)
    {
        if (rightIsCarrier)
        {
            mod[(size_t) i] = b.getSample (0, i);
            car[(size_t) i] = b.getSample (1, i);
            continue;
        }
        float m = 0;
        for (int ch = 0; ch < nch; ++ch) m += b.getSample (ch, i);
        mod[(size_t) i] = m / (float) nch;
        float c = 0;
        switch (s.carrier)
        {
            case 2: c = rng.nextFloat() * 2.0f - 1.0f; break;
            case 3: ph[0] += s.carrierHz / sr; c = (ph[0] - std::floor (ph[0])) < 0.3 ? 1.0f : -0.43f; break;
            case 4:
                for (int k = 0; k < 3; ++k)
                {
                    ph[k] += s.carrierHz * ratios[k] / sr;
                    c += (float) (2.0 * (ph[k] - std::floor (ph[k])) - 1.0) / 3.0f;
                }
                break;
            default: ph[0] += s.carrierHz / sr; c = (float) (2.0 * (ph[0] - std::floor (ph[0])) - 1.0); break;
        }
        car[(size_t) i] = c;
    }
    const int bands = jlimit (4, 64, s.bands);
    const double fmin = 90.0, fmax = jmin (9000.0, sr * 0.45);
    const double ratio = std::pow (fmax / fmin, 1.0 / (bands - 1));
    const double bw = std::log2 (ratio) * jlimit (0.3f, 4.0f, s.bandwidth);
    const double q = std::sqrt (std::pow (2.0, bw)) / (std::pow (2.0, bw) - 1.0);
    std::vector<float> out ((size_t) n, 0.0f);
    for (int k = 0; k < bands; ++k)
    {
        const double f = fmin * std::pow (ratio, k);
        Biquad m1, m2, c1, c2;
        m1.setBandPass (sr, f, q); m2 = m1;
        c1 = m1; c2 = m1;
        Envelope env;
        env.set (sr, s.attackMs, s.releaseMs);
        for (int i = 0; i < n; ++i)
        {
            const float e = env.process (m2.process (m1.process (mod[(size_t) i])));
            out[(size_t) i] += c2.process (c1.process (car[(size_t) i])) * e;
        }
        if (progress && ! progress ((double) (k + 1) / bands))
            return;
    }
    double eIn = 0, eOut = 0;
    for (int i = 0; i < n; ++i) { eIn += (double) mod[(size_t) i] * mod[(size_t) i]; eOut += (double) out[(size_t) i] * out[(size_t) i]; }
    const float norm = eOut > 1.0e-12 ? (float) std::sqrt (eIn / eOut) : 0.0f;
    const float mix = jlimit (0.0f, 1.0f, s.mixPct * 0.01f), g = Decibels::decibelsToGain (s.outDb);
    for (int ch = 0; ch < nch; ++ch)
    {
        float* d = b.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            const float dry = rightIsCarrier ? mod[(size_t) i] : d[i];
            d[i] = (dry * (1.0f - mix) + out[(size_t) i] * norm * mix) * g;
        }
    }
}

// ============================================================================
// Generadores
// ============================================================================
int dtmfCode (juce_wchar c)
{
    if (c >= '0' && c <= '9') return (int) (c - '0');
    switch (CharacterFunctions::toUpperCase (c))
    {
        case '*': return 10;
        case '#': return 11;
        case 'A': return 12; case 'B': return 13; case 'C': return 14; case 'D': return 15;
        case ',': case ' ': case 'P': return 16;
        default: return -1;
    }
}

juce_wchar dtmfChar (int code)
{
    static const char* chars = "0123456789*#ABCD,";
    return isPositiveAndBelow (code, 17) ? (juce_wchar) chars[code] : 0;
}

AudioBuffer<float> dtmf (double sr, int channels, const std::vector<int>& codes, float toneMs, float gapMs, float ampDb, float twistDb)
{
    static const double rows[4] = { 697, 770, 852, 941 }, cols[4] = { 1209, 1336, 1477, 1633 };
    // fila, columna de cada codigo
    static const int rc[16][2] = { { 3, 1 }, { 0, 0 }, { 0, 1 }, { 0, 2 }, { 1, 0 }, { 1, 1 }, { 1, 2 }, { 2, 0 }, { 2, 1 }, { 2, 2 },
                                   { 3, 0 }, { 3, 2 }, { 0, 3 }, { 1, 3 }, { 2, 3 }, { 3, 3 } };
    const int tone = jmax (1, (int) (toneMs * 0.001 * sr)), gap = jmax (0, (int) (gapMs * 0.001 * sr));
    int total = 0;
    for (int c : codes) if (c >= 0) total += tone + gap;
    AudioBuffer<float> out (jmax (1, channels), jmax (1, total));
    out.clear();
    const float amp = Decibels::decibelsToGain (ampDb);
    const float lowG = 0.5f, highG = 0.5f * Decibels::decibelsToGain (twistDb);
    const int ramp = jmin (tone / 4, (int) (0.005 * sr));
    int pos = 0;
    for (int c : codes)
    {
        if (c < 0) continue;
        if (c < 16)
        {
            const double fl = rows[rc[c][0]], fh = cols[rc[c][1]];
            for (int i = 0; i < tone; ++i)
            {
                float env = 1.0f;
                if (i < ramp) env = (float) i / ramp;
                else if (i > tone - ramp) env = (float) (tone - i) / ramp;
                const float v = amp * env * (lowG * (float) std::sin (twoPi * fl * i / sr) + highG * (float) std::sin (twoPi * fh * i / sr));
                for (int ch = 0; ch < out.getNumChannels(); ++ch)
                    out.setSample (ch, pos + i, v);
            }
        }
        pos += tone + gap;
    }
    return out;
}

StringArray musicScaleNames()
{
    return { "Mayor", "Menor natural", "Pentatonica mayor", "Pentatonica menor", "Blues", "Dorica", "Armonica menor", "Cromatica" };
}

AudioBuffer<float> music (double sr, int channels, const MusicSettings& s)
{
    static const std::vector<std::vector<int>> scales {
        { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 },
        { 0, 3, 5, 6, 7, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } };
    const auto& sc = scales[(size_t) jlimit (0, (int) scales.size() - 1, s.scale)];
    const int deg = (int) sc.size();
    auto noteOf = [&] (int degree) {
        const int oct = (int) std::floor ((double) degree / deg);
        const int idx = ((degree % deg) + deg) % deg;
        return 12 * (s.octave + 1 + oct) + s.root + sc[(size_t) idx];
    };
    // Secuencia de grados (cada paso puede ser un acorde)
    std::vector<std::vector<int>> steps;
    Random rng (s.seed);
    const int count = jlimit (1, 256, s.notes);
    int walk = 0;
    for (int i = 0; i < count; ++i)
    {
        switch (s.pattern)
        {
            case 1: steps.push_back ({ deg - (i % (deg + 1)) }); break;
            case 2: { const int period = 2 * deg; const int k = i % period; steps.push_back ({ k <= deg ? k : period - k }); break; }
            case 3: { static const int arp[] = { 0, 2, 4, 7, 4, 2 }; const int k = arp[i % 6]; steps.push_back ({ deg == 7 ? k : (k * deg) / 7 }); break; }
            case 4: { static const int prog[] = { 0, 3, 4, 0, 5, 3, 4, 4 }; const int r = prog[i % 8]; steps.push_back ({ r, r + 2, r + 4 }); break; }
            case 5: { walk = jlimit (-deg, 2 * deg, walk + rng.nextInt (5) - 2); steps.push_back ({ walk }); break; }
            default: steps.push_back ({ i % (deg + 1) }); break;
        }
    }
    const double noteSec = 60.0 / jmax (20.0f, s.bpm) * jmax (0.0625f, s.noteBeats);
    const int stepLen = (int) (noteSec * sr);
    const int rel = (int) (s.releaseMs * 0.001 * sr);
    const int total = stepLen * count + rel;
    AudioBuffer<float> out (jmax (1, channels), jmax (1, total));
    out.clear();
    const float amp = Decibels::decibelsToGain (s.ampDb);
    const int att = jmax (1, (int) (s.attackMs * 0.001 * sr));
    const int hold = (int) (stepLen * jlimit (0.05f, 1.0f, s.legato));
    for (int st = 0; st < count; ++st)
    {
        const auto& chord = steps[(size_t) st];
        for (int degree : chord)
        {
            const double f = 440.0 * std::pow (2.0, (noteOf (degree) - 69) / 12.0);
            double ph = 0;
            const int start = st * stepLen;
            for (int i = 0; i < hold + rel && start + i < total; ++i)
            {
                ph += f / sr;
                const double p = ph - std::floor (ph);
                float v;
                switch (s.waveform)
                {
                    case 1: v = (float) (p < 0.5 ? 4 * p - 1 : 3 - 4 * p); break;
                    case 2: v = p < 0.5 ? 0.6f : -0.6f; break;
                    case 3: v = (float) (2 * p - 1) * 0.7f; break;
                    case 4: v = (float) (std::sin (twoPi * p) * 0.6 + std::sin (2 * twoPi * p) * 0.25 + std::sin (3 * twoPi * p) * 0.15); break;
                    default: v = (float) std::sin (twoPi * p); break;
                }
                float env = i < att ? (float) i / att : 1.0f;
                if (i >= hold) env *= std::exp (-5.0f * (float) (i - hold) / jmax (1, rel));
                v *= env * amp / std::sqrt ((float) chord.size());
                for (int ch = 0; ch < out.getNumChannels(); ++ch)
                    out.addSample (ch, start + i, v);
            }
        }
    }
    return out;
}
}
