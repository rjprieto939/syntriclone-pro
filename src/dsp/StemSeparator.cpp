#include "dsp/StemSeparator.h"
#include <complex>

namespace syntri::dsp
{
using namespace juce;
using cf = std::complex<float>;

StringArray stemNames() { return { "Voz", "Bateria", "Bajo", "Resto (instrumentos)" }; }

namespace
{
    float smoothStep (float x, float a, float b)   // 0 en a, 1 en b (escala logaritmica)
    {
        if (x <= a) return 0.0f;
        if (x >= b) return 1.0f;
        const float t = (std::log (x) - std::log (a)) / (std::log (b) - std::log (a));
        return t * t * (3.0f - 2.0f * t);
    }
}

Stems separateStems (const AudioBuffer<float>& mixIn, double sr, const StemSettings& s, const std::function<bool (double)>& progress)
{
    const int order = jlimit (9, 13, s.fftOrder);
    const int N = 1 << order, hop = N / 4, bins = N / 2 + 1;
    const int len = mixIn.getNumSamples();
    const int nch = jmin (2, mixIn.getNumChannels());

    // Entrada estereo con relleno de N muestras a cada lado
    AudioBuffer<float> in (2, len + 2 * N);
    in.clear();
    for (int ch = 0; ch < 2; ++ch)
        in.copyFrom (ch, N, mixIn, jmin (ch, nch - 1), 0, len);
    const int total = in.getNumSamples();
    const int frames = (total - N) / hop + 1;

    Stems out;
    AudioBuffer<float>* stems[4] = { &out.vocals, &out.drums, &out.bass, &out.other };
    std::vector<AudioBuffer<float>> acc (4, AudioBuffer<float> (2, total));
    for (auto& a : acc) a.clear();

    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));

    const int R = 8, ringSize = 2 * R + 1;
    struct Frame { std::vector<cf> L, Rt; std::vector<float> mag; };
    std::vector<Frame> ring ((size_t) ringSize);
    for (auto& fr : ring) { fr.L.resize ((size_t) bins); fr.Rt.resize ((size_t) bins); fr.mag.assign ((size_t) bins, 0.0f); }
    std::vector<float> buf ((size_t) N * 2), H ((size_t) bins), P ((size_t) bins), tmp;
    tmp.reserve (32);

    // Pesos por frecuencia
    std::vector<float> bassW ((size_t) bins), vocW ((size_t) bins);
    for (int k = 0; k < bins; ++k)
    {
        const float f = jmax (1.0f, (float) (k * sr / N));
        bassW[(size_t) k] = 1.0f - smoothStep (f, s.bassCutoffHz, s.bassCutoffHz * 1.6f);
        vocW[(size_t) k] = smoothStep (f, s.vocalLowHz, s.vocalLowHz * 1.5f) * (1.0f - smoothStep (f, s.vocalHighHz / 1.5f, s.vocalHighHz));
    }

    auto analyse = [&] (int f, Frame& fr) {
        for (int ch = 0; ch < 2; ++ch)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            const float* x = in.getReadPointer (ch) + f * hop;
            for (int i = 0; i < N; ++i) buf[(size_t) i] = x[i] * win[(size_t) i];
            fft.performRealOnlyForwardTransform (buf.data(), true);
            auto& dst = ch == 0 ? fr.L : fr.Rt;
            for (int k = 0; k < bins; ++k) dst[(size_t) k] = { buf[(size_t) 2 * k], buf[(size_t) 2 * k + 1] };
        }
        for (int k = 0; k < bins; ++k) fr.mag[(size_t) k] = 0.5f * (std::abs (fr.L[(size_t) k]) + std::abs (fr.Rt[(size_t) k]));
    };

    auto synth = [&] (int f, const std::vector<cf>& spec, AudioBuffer<float>& dst, int ch) {
        for (int k = 0; k < bins; ++k) { buf[(size_t) 2 * k] = spec[(size_t) k].real(); buf[(size_t) 2 * k + 1] = spec[(size_t) k].imag(); }
        for (int k = bins; k < N; ++k) { buf[(size_t) 2 * k] = buf[(size_t) 2 * (N - k)]; buf[(size_t) 2 * k + 1] = -buf[(size_t) 2 * (N - k) + 1]; }
        fft.performRealOnlyInverseTransform (buf.data());
        float* y = dst.getWritePointer (ch) + f * hop;
        for (int i = 0; i < N; ++i) y[i] += buf[(size_t) i] * win[(size_t) i] / 1.5f;
    };

    std::vector<cf> specs[4][2];
    for (auto& st : specs) for (auto& c : st) c.resize ((size_t) bins);

    for (int f = 0; f < frames + R; ++f)
    {
        if (f < frames)
            analyse (f, ring[(size_t) (f % ringSize)]);
        const int c = f - R;
        if (c < 0) continue;
        const auto& cur = ring[(size_t) (c % ringSize)];
        // Mediana en el tiempo (armonico) y en frecuencia (percusivo)
        for (int k = 0; k < bins; ++k)
        {
            tmp.clear();
            for (int d = -R; d <= R; ++d)
            {
                const int ff = c + d;
                if (ff < 0 || ff >= frames) continue;
                tmp.push_back (ring[(size_t) (ff % ringSize)].mag[(size_t) k]);
            }
            std::nth_element (tmp.begin(), tmp.begin() + (long) tmp.size() / 2, tmp.end());
            H[(size_t) k] = tmp[tmp.size() / 2];
            tmp.clear();
            for (int d = -R; d <= R; ++d)
                tmp.push_back (cur.mag[(size_t) jlimit (0, bins - 1, k + d)]);
            std::nth_element (tmp.begin(), tmp.begin() + (long) tmp.size() / 2, tmp.end());
            P[(size_t) k] = tmp[tmp.size() / 2] * s.percussiveBias;
        }
        for (int k = 0; k < bins; ++k)
        {
            const float h2 = H[(size_t) k] * H[(size_t) k], p2 = P[(size_t) k] * P[(size_t) k];
            const float mH = (h2 + 1.0e-12f) / (h2 + p2 + 2.0e-12f);
            const float mP = 1.0f - mH;
            const cf l = cur.L[(size_t) k], r = cur.Rt[(size_t) k];
            const float denom = std::abs (l) + std::abs (r) + 1.0e-9f;
            const float center = std::pow (jlimit (0.0f, 1.0f, 1.0f - std::abs (l - r) / denom), s.centerFocus);
            const float mBass = mH * bassW[(size_t) k];
            const float mVoc = mH * (1.0f - bassW[(size_t) k]) * vocW[(size_t) k] * center;
            const float mOther = jmax (0.0f, 1.0f - mP - mBass - mVoc);
            const float m[4] = { mVoc, mP, mBass, mOther };
            for (int st = 0; st < 4; ++st)
            {
                specs[st][0][(size_t) k] = l * m[st];
                specs[st][1][(size_t) k] = r * m[st];
            }
        }
        for (int st = 0; st < 4; ++st)
            for (int ch = 0; ch < 2; ++ch)
                synth (c, specs[st][ch], acc[(size_t) st], ch);
        if (progress && (c & 31) == 0 && ! progress ((double) c / frames))
            return {};
    }
    for (int st = 0; st < 4; ++st)
    {
        stems[st]->setSize (nch, len);
        for (int ch = 0; ch < nch; ++ch)
            stems[st]->copyFrom (ch, 0, acc[(size_t) st], ch, N, len);
    }
    return out;
}
}
