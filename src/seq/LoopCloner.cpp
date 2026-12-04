#include "seq/LoopCloner.h"
#include "seq/Chop.h"

namespace syntri::seq
{
using namespace juce;

StringArray cloneRoleNames()
{
    return { "Bombo", "Caja", "Palmada", "Charles cerrado", "Charles abierto", "Tom", "Plato", "Percusion" };
}

double cloneLoopBpm (int len, double sr, int bars) { return bars * 4 * 60.0 * sr / jmax (1, len); }

int guessLoopBars (int len, double sr)
{
    for (int b : { 1, 2, 4, 8 })
    {
        const double bpm = cloneLoopBpm (len, sr, b);
        if (bpm >= 70.0 && bpm <= 180.0) return b;
    }
    return 1;
}

namespace
{
    /** Energia por bandas de un tramo: graves < 120 Hz, medio-graves 150-400 Hz, medios 400 Hz-3 kHz, agudos > 6 kHz. */
    struct Bands { float low = 0, lowMid = 0, mid = 0, high = 0; };

    Bands measure (const AudioBuffer<float>& b, int start, int len, double sr)
    {
        Bands r;
        start = jmax (0, start);
        const int end = jmin (b.getNumSamples(), start + len);
        if (end <= start) return r;
        IIRFilter lp, lm1, lm2, m1, m2, hp;
        lp.setCoefficients (IIRCoefficients::makeLowPass (sr, 120.0));
        lm1.setCoefficients (IIRCoefficients::makeHighPass (sr, 150.0));
        lm2.setCoefficients (IIRCoefficients::makeLowPass (sr, 400.0));
        m1.setCoefficients (IIRCoefficients::makeHighPass (sr, 400.0));
        m2.setCoefficients (IIRCoefficients::makeLowPass (sr, 3000.0));
        hp.setCoefficients (IIRCoefficients::makeHighPass (sr, 6000.0));
        // arranque de los filtros con unas muestras previas para no medir el transitorio del propio filtro
        const int pre = jmin (start, (int) (sr * 0.01));
        for (int i = start - pre; i < end; ++i)
        {
            float x = 0;
            for (int c = 0; c < b.getNumChannels(); ++c) x += b.getSample (c, i);
            x /= (float) jmax (1, b.getNumChannels());
            const float l = lp.processSingleSampleRaw (x);
            const float lm = lm2.processSingleSampleRaw (lm1.processSingleSampleRaw (x));
            const float m = m2.processSingleSampleRaw (m1.processSingleSampleRaw (x));
            const float h = hp.processSingleSampleRaw (x);
            if (i < start) continue;
            r.low += l * l; r.lowMid += lm * lm; r.mid += m * m; r.high += h * h;
        }
        return r;
    }

    /** Ajusta el golpe al inicio real del ataque (primer punto que supera el 20 % del pico cercano). */
    int refineOnset (const AudioBuffer<float>& b, int a, double sr)
    {
        const int s0 = jmax (0, a - (int) (sr * 0.005)), s1 = jmin (b.getNumSamples(), a + (int) (sr * 0.03));
        float peak = 0;
        for (int i = s0; i < s1; ++i) for (int c = 0; c < b.getNumChannels(); ++c) peak = jmax (peak, std::abs (b.getSample (c, i)));
        // nivel de fondo justo antes (cola del golpe anterior)
        float floor = 0;
        for (int i = jmax (0, s0 - (int) (sr * 0.004)); i < s0; ++i) for (int c = 0; c < b.getNumChannels(); ++c) floor = jmax (floor, std::abs (b.getSample (c, i)));
        const float thr = floor + (peak - floor) * 0.2f;
        for (int i = s0; i < s1; ++i)
            for (int c = 0; c < b.getNumChannels(); ++c)
                if (std::abs (b.getSample (c, i)) > thr) return i;
        return a;
    }

    /** Tiempo hasta que el nivel cae 20 dB desde el pico (ms). */
    float decayTime (const AudioBuffer<float>& b, int start, int maxLen, double sr)
    {
        const int end = jmin (b.getNumSamples(), start + maxLen);
        const int win = jmax (16, (int) (sr * 0.005));
        float peak = 0;
        int peakAt = start;
        for (int i = start; i < jmin (end, start + (int) (sr * 0.03)); ++i)
        {
            float a = 0;
            for (int c = 0; c < b.getNumChannels(); ++c) a = jmax (a, std::abs (b.getSample (c, i)));
            if (a > peak) { peak = a; peakAt = i; }
        }
        if (peak <= 0) return 0;
        for (int i = peakAt; i + win < end; i += win)
        {
            float m = 0;
            for (int c = 0; c < b.getNumChannels(); ++c) m = jmax (m, b.getMagnitude (c, i, win));
            if (m < peak * 0.1f) return (float) ((i - start) * 1000.0 / sr);
        }
        return (float) ((end - start) * 1000.0 / sr);
    }
}

std::vector<ClonedHit> cloneDrumLoop (const AudioBuffer<float>& loop, double sr, const CloneSettings& s)
{
    std::vector<ClonedHit> hits;
    const int len = loop.getNumSamples();
    if (len < 64) return hits;
    auto onsets = chop::transients (loop, sr, jlimit (0.0f, 1.0f, s.sensitivity), 45.0f);
    const int64 totalTicks = (int64) jmax (1, s.bars) * 4 * PPQ;
    float maxPeak = 1.0e-6f;
    std::vector<float> peaks;
    for (auto& o : onsets) o = refineOnset (loop, o, sr);
    for (size_t k = 0; k < onsets.size(); ++k)
    {
        const int a = onsets[k], e = jmin (len, a + (int) (sr * 0.03));
        float p = 0;
        for (int c = 0; c < loop.getNumChannels(); ++c) p = jmax (p, loop.getMagnitude (c, a, jmax (1, e - a)));
        peaks.push_back (p);
        maxPeak = jmax (maxPeak, p);
    }
    for (size_t k = 0; k < onsets.size(); ++k)
    {
        const int a = onsets[k];
        const int next = k + 1 < onsets.size() ? onsets[k + 1] : len;
        if (peaks[k] < maxPeak * 0.04f) continue;   // ruido o cola
        const int win = jmin ((int) (sr * 0.05), jmax (64, next - a));
        // energia NUEVA de este golpe: lo que hay despues menos la cola de lo que ya sonaba
        const auto after = measure (loop, a, win, sr);
        const auto before = measure (loop, a - win - (int) (sr * 0.002), win, sr);
        Bands nb;
        nb.low = jmax (0.0f, after.low - before.low);
        nb.lowMid = jmax (0.0f, after.lowMid - before.lowMid);
        nb.mid = jmax (0.0f, after.mid - before.mid);
        nb.high = jmax (0.0f, after.high - before.high);
        const float tot = jmax (1.0e-9f, nb.low + nb.lowMid + nb.mid + nb.high);
        const float lowR = nb.low / tot, lmR = nb.lowMid / tot, midR = nb.mid / tot, highR = nb.high / tot;
        const float dec = decayTime (loop, a, jmin ((int) (sr * 0.8), next - a + (int) (sr * 0.02)), sr);
        ClonedHit h;
        h.sample = a;
        h.low = lowR; h.mid = midR + lmR; h.high = highR; h.decayMs = dec;
        if (lowR >= 0.45f && lowR > highR * 2.0f) h.role = CloneRole::kick;
        else if (highR >= 0.5f && lowR + lmR < 0.12f)
            h.role = dec < 150.0f ? CloneRole::closedHat : dec < 700.0f ? CloneRole::openHat : CloneRole::cymbal;
        else if (lowR + lmR >= 0.5f && highR < 0.15f) h.role = CloneRole::tom;
        else if (highR + midR >= 0.35f)
            h.role = (lowR + lmR < 0.06f && dec < 220.0f) ? CloneRole::clap : CloneRole::snare;
        else h.role = CloneRole::perc;
        h.velocity = jlimit (20, 127, (int) std::lround (40.0f + 87.0f * std::sqrt (peaks[k] / maxPeak)));
        double t = (double) a / len * (double) totalTicks;
        if (s.quantize > 0)
        {
            const double q = std::round (t / s.quantize) * s.quantize;
            t += (q - t) * jlimit (0.0f, 1.0f, s.quantizeStrength);
        }
        h.tick = jlimit ((int64) 0, totalTicks - 1, (int64) std::llround (t));
        hits.push_back (h);
        // charles encima de un bombo o caja: agudos fuertes sin dominar
        if (s.layeredHats && (h.role == CloneRole::kick || h.role == CloneRole::snare) && highR > 0.18f)
        {
            ClonedHit hat = h;
            hat.role = CloneRole::closedHat;
            hat.velocity = jlimit (20, 127, (int) (h.velocity * 0.8f));
            hits.push_back (hat);
        }
    }
    return hits;
}
}
