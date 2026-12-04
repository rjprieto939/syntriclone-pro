#include "seq/Chop.h"

namespace syntri::seq::chop
{
using namespace juce;

std::vector<int> transients (const AudioBuffer<float>& b, double sr, float sensitivity, float minGapMs)
{
    const int n = b.getNumSamples();
    std::vector<int> out { 0 };
    if (n < 1024)
        return out;
    const int hop = 256, win = 1024;
    const int frames = (n - win) / hop + 1;
    // Energia en bandas (graves y agudos por separado) para que tambien se detecten charles
    std::vector<float> lowE ((size_t) frames), highE ((size_t) frames), w ((size_t) win);
    for (int i = 0; i < win; ++i) w[(size_t) i] = (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / win)); // Hann: sin rizado con graves
    for (int f = 0; f < frames; ++f)
    {
        double lo = 0, hi = 0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            const float* d = b.getReadPointer (ch) + f * hop;
            float prev = 0;
            for (int i = 0; i < win; ++i)
            {
                lo += (double) d[i] * d[i] * w[(size_t) i];
                const float dd = d[i] - prev;
                prev = d[i];
                hi += (double) dd * dd * w[(size_t) i];
            }
        }
        lowE[(size_t) f] = (float) std::log10 (1.0e-9 + lo / win);
        highE[(size_t) f] = (float) std::log10 (1.0e-9 + hi / win);
    }
    std::vector<float> odf ((size_t) frames, 0.0f);
    for (int f = 1; f < frames; ++f)
        odf[(size_t) f] = jmax (0.0f, lowE[(size_t) f] - lowE[(size_t) f - 1]) + jmax (0.0f, highE[(size_t) f] - highE[(size_t) f - 1]);
    // Umbral adaptativo: mediana local + margen (menor margen = mas sensible)
    const float margin = jmap (jlimit (0.0f, 1.0f, sensitivity), 0.0f, 1.0f, 1.2f, 0.12f);
    const int minGap = jmax (1, (int) (minGapMs * 0.001 * sr / hop));
    int last = -minGap;
    for (int f = 2; f < frames - 1; ++f)
    {
        std::vector<float> local;
        for (int k = jmax (0, f - 16); k <= jmin (frames - 1, f + 16); ++k) local.push_back (odf[(size_t) k]);
        std::nth_element (local.begin(), local.begin() + (long) local.size() / 2, local.end());
        const float thr = local[local.size() / 2] + margin;
        const bool peak = odf[(size_t) f] > thr && odf[(size_t) f] >= odf[(size_t) f - 1] && odf[(size_t) f] >= odf[(size_t) f + 1];
        if (peak && f - last >= minGap)
        {
            const int pos = f * hop + win / 2 - hop;   // inicio aproximado del golpe
            if (pos > (int) (0.02 * sr))
                out.push_back (pos);
            last = f;
        }
    }
    return out;
}

std::vector<int> equal (int length, int parts)
{
    std::vector<int> out;
    parts = jmax (1, parts);
    for (int i = 0; i < parts; ++i)
        out.push_back ((int) ((int64) length * i / parts));
    return out;
}

void snapToZeroCrossings (const AudioBuffer<float>& b, std::vector<int>& pos, int search)
{
    const float* d = b.getReadPointer (0);
    for (auto& p : pos)
    {
        if (p <= 0) continue;
        for (int k = 0; k < search && p - k > 1; ++k)
            if ((d[p - k - 1] <= 0.0f) != (d[p - k] <= 0.0f)) { p -= k; break; }
    }
    std::sort (pos.begin(), pos.end());
    pos.erase (std::unique (pos.begin(), pos.end()), pos.end());
}

AudioBuffer<float> slice (const AudioBuffer<float>& b, int start, int end, double sr)
{
    start = jlimit (0, b.getNumSamples(), start);
    end = jlimit (start, b.getNumSamples(), end);
    AudioBuffer<float> out (b.getNumChannels(), jmax (1, end - start));
    out.clear();
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
        out.copyFrom (ch, 0, b, ch, start, end - start);
    const int fade = jmin (out.getNumSamples() / 4, (int) (0.002 * sr));
    if (fade > 1)
    {
        out.applyGainRamp (0, fade, 0.0f, 1.0f);
        out.applyGainRamp (out.getNumSamples() - fade, fade, 1.0f, 0.0f);
    }
    return out;
}
AudioBuffer<float> truncate (const AudioBuffer<float>& src, int s, int e, double sr, float fadeMs)
{
    s = jlimit (0, jmax (0, src.getNumSamples() - 1), s);
    e = jlimit (s + 1, jmax (s + 1, src.getNumSamples()), e);
    AudioBuffer<float> b (src.getNumChannels(), e - s);
    for (int c = 0; c < src.getNumChannels(); ++c) b.copyFrom (c, 0, src, c, s, e - s);
    const int f = jmin (b.getNumSamples() / 2, (int) (fadeMs * 0.001 * sr));
    if (f > 0)
    {
        b.applyGainRamp (0, f, 0.0f, 1.0f);
        b.applyGainRamp (b.getNumSamples() - f, f, 1.0f, 0.0f);
    }
    return b;
}
}
