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
        double t = s.bpm > 0.0 ? (double) (a - s.startSample) * s.bpm * PPQ / (60.0 * sr)
                               : (double) a / len * (double) totalTicks;
        if (t < -PPQ / 8.0 || t >= (double) totalTicks + PPQ / 8.0) continue;   // antes del primer tiempo o fuera del loop
        if (s.quantize > 0)
        {
            const double q = std::round (t / s.quantize) * s.quantize;
            t += (q - t) * jlimit (0.0f, 1.0f, s.quantizeStrength);
        }
        h.tick = jlimit ((int64) 0, totalTicks - 1, (int64) std::llround (jmax (0.0, t)));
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

namespace syntri::seq
{
LoopTempo analyseLoopTempo (const AudioBuffer<float>& loop, double sr)
{
    LoopTempo r;
    const int len = loop.getNumSamples();
    r.lengthSamples = len;
    if (len < (int) (sr * 0.25)) { r.bpm = cloneLoopBpm (len, sr, 1); return r; }
    // 1) inicio: primer golpe por encima de -40 dB del pico
    float peak = 1.0e-9f;
    for (int c = 0; c < loop.getNumChannels(); ++c) peak = jmax (peak, loop.getMagnitude (c, 0, len));
    const float thr = peak * 0.01f;
    int start = 0;
    while (start < len)
    {
        float m = 0;
        for (int c = 0; c < loop.getNumChannels(); ++c) m = jmax (m, std::abs (loop.getSample (c, start)));
        if (m > thr) break;
        ++start;
    }
    // final util: ultima muestra audible (sin la cola de silencio)
    int end = len;
    const float thrEnd = peak * 0.003f;
    while (end > start + 1)
    {
        float m = 0;
        for (int c = 0; c < loop.getNumChannels(); ++c) m = jmax (m, std::abs (loop.getSample (c, end - 1)));
        if (m > thrEnd) break;
        --end;
    }
    // 2) envolvente de ataques (flujo de energia en tramos de 256 muestras, con enfasis en agudos)
    const int hop = 256;
    const int frames = (len - start) / hop;
    std::vector<float> flux ((size_t) jmax (0, frames), 0.0f);
    float prevLo = 0, prevHi = 0, hpState = 0, hpPrev = 0;
    for (int f = 0; f < frames; ++f)
    {
        double eLo = 0, eHi = 0;
        for (int i = 0; i < hop; ++i)
        {
            const int k = start + f * hop + i;
            float x = 0;
            for (int c = 0; c < loop.getNumChannels(); ++c) x += loop.getSample (c, k);
            hpState = 0.9f * (hpState + x - hpPrev); hpPrev = x;
            eLo += (double) x * x;
            eHi += (double) hpState * hpState;
        }
        const float lo = std::log1p ((float) eLo * 100.0f), hi = std::log1p ((float) eHi * 100.0f);
        flux[(size_t) f] = jmax (0.0f, lo - prevLo) + jmax (0.0f, hi - prevHi);
        prevLo = lo; prevHi = hi;
    }
    // 3) autocorrelacion de la envolvente: el periodo del tiempo (negra) entre 60 y 200 BPM
    const double fps = sr / hop;
    double bestScore = -1.0, detected = 0.0;
    int bestLag = 0;
    std::vector<double> ac;
    const int minLag = (int) std::floor (fps * 60.0 / 200.0), maxLag = (int) std::ceil (fps * 60.0 / 60.0);
    if (frames > maxLag + 4)
    {
        ac.assign ((size_t) maxLag + 2, 0.0);
        double mean = 0;
        for (float v : flux) mean += v;
        mean /= frames;
        for (int lag = minLag; lag <= maxLag + 1; ++lag)
        {
            double sum = 0;
            for (int f = 0; f + lag < frames; ++f) sum += (flux[(size_t) f] - mean) * (flux[(size_t) (f + lag)] - mean);
            ac[(size_t) lag] = sum / (frames - lag);
        }
        for (int lag = minLag + 1; lag <= maxLag; ++lag)
        {
            // incluye los multiplos (2 y 4 tiempos) para premiar el periodo que explica el compas
            double sc = ac[(size_t) lag];
            if (lag * 2 < (int) ac.size()) sc += 0.5 * ac[(size_t) (lag * 2)];
            const double bpm = 60.0 * fps / lag;
            const double w = std::exp (-0.5 * std::pow (std::log2 (bpm / 100.0) / 0.8, 2.0));
            sc *= w;
            if (sc > bestScore && ac[(size_t) lag] >= ac[(size_t) (lag - 1)] && ac[(size_t) lag] >= ac[(size_t) (lag + 1)])
            {
                bestScore = sc;
                bestLag = lag;
                // interpolacion parabolica del pico
                const double y0 = ac[(size_t) (lag - 1)], y1 = ac[(size_t) lag], y2 = ac[(size_t) (lag + 1)];
                const double den = y0 - 2 * y1 + y2;
                const double d = std::abs (den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0;
                detected = 60.0 * fps / (lag + jlimit (-0.5, 0.5, d));
            }
        }
        // si el pulso encontrado no tiene subdivision (no hay nada a doble velocidad), es la corchea:
        // el tiempo real es la mitad (p. ej. charles en corcheas a 76 BPM, no negras a 152)
        if (bestLag >= 4 && detected / 2.0 >= 60.0)
        {
            auto acAt = [&] (int lag) {
                double sum = 0;
                for (int f = 0; f + lag < frames; ++f) sum += (flux[(size_t) f] - mean) * (flux[(size_t) (f + lag)] - mean);
                return sum / jmax (1, frames - lag);
            };
            const double half = jmax (acAt (bestLag / 2), acAt ((bestLag + 1) / 2));
            if (half < 0.3 * ac[(size_t) bestLag]) detected /= 2.0;
        }
        if (ac[0] == 0.0) { double z = 0; for (float v : flux) z += (v - mean) * (v - mean); ac[0] = z / frames; }
        r.confidence = ac[0] > 0 ? (float) jlimit (0.0, 1.0, bestScore / ac[0]) : 0.0f;
    }
    // 4) confirmacion con la duracion: si (inicio..final) encaja con un numero entero de compases
    //    a un tempo cercano al detectado, ese tempo es el exacto (los loops suelen venir recortados)
    const int spanFull = len - start, spanAudible = end - start;
    double best = 1.0e9;
    for (int span : { spanFull, spanAudible })
        for (int bars : { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32 })
        {
            const double bpm = cloneLoopBpm (span, sr, bars);
            if (bpm < 60.0 || bpm > 200.0) continue;
            double err;
            if (detected > 0.0)
            {
                err = 1.0e9;
                for (double mul : { 1.0, 2.0, 0.5, 1.5, 2.0 / 3.0 })
                    err = jmin (err, std::abs (std::log2 (bpm / (detected * mul))) + (mul == 1.0 ? 0.0 : 0.02));
            }
            else err = std::abs (std::log2 (bpm / 100.0)) * 0.1;
            if (span == spanAudible && spanAudible != spanFull) err += 0.004;   // preferimos la duracion completa
            if (err < best && err < 0.035)   // dentro de ~2,5 %
            {
                best = err;
                r.bpm = bpm; r.bars = bars; r.lengthSamples = span; r.fromLength = true;
            }
        }
    if (! r.fromLength)
    {
        // la duracion no encaja: tempo detectado y compases redondeados hacia arriba
        r.bpm = detected > 0.0 ? detected : cloneLoopBpm (spanFull, sr, guessLoopBars (spanFull, sr));
        const double barLen = 4.0 * 60.0 * sr / r.bpm;
        r.bars = jmax (1, (int) std::ceil (spanAudible / barLen - 0.15));
        r.lengthSamples = (int) std::round (r.bars * barLen);
    }
    r.startSample = start;
    return r;
}
}
