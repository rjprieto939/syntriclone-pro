#include "seq/LoopResynth.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    constexpr int fftOrder = 12, N = 1 << fftOrder, hop = 512;
    inline double mtof (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

    struct Spectrogram
    {
        int frames = 0, bins = N / 2 + 1;
        std::vector<float> re, im;   // [frame * bins + k]
        std::vector<float> mag;
    };

    std::vector<float> hann()
    {
        std::vector<float> w ((size_t) N);
        for (int i = 0; i < N; ++i) w[(size_t) i] = (float) (0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / N));
        return w;
    }

    Spectrogram stft (const float* x, int len)
    {
        Spectrogram s;
        s.frames = jmax (1, (len + N) / hop);
        s.re.assign ((size_t) s.frames * s.bins, 0.0f);
        s.im.assign ((size_t) s.frames * s.bins, 0.0f);
        s.mag.assign ((size_t) s.frames * s.bins, 0.0f);
        dsp::FFT fft (fftOrder);
        const auto w = hann();
        std::vector<float> buf ((size_t) N * 2);
        for (int f = 0; f < s.frames; ++f)
        {
            const int start = f * hop - N / 2;
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < N; ++i)
            {
                const int p = start + i;
                if (p >= 0 && p < len) buf[(size_t) i] = x[p] * w[(size_t) i];
            }
            fft.performRealOnlyForwardTransform (buf.data(), true);
            for (int k = 0; k < s.bins; ++k)
            {
                const size_t o = (size_t) f * s.bins + (size_t) k;
                s.re[o] = buf[(size_t) k * 2];
                s.im[o] = buf[(size_t) k * 2 + 1];
                s.mag[o] = std::sqrt (s.re[o] * s.re[o] + s.im[o] * s.im[o]);
            }
        }
        return s;
    }

    /** Reconstruye la senal a partir del espectrograma con una mascara (0..1 por celda). */
    void istft (const Spectrogram& s, const std::vector<float>& mask, int len, AudioBuffer<float>& out)
    {
        out.setSize (1, len);
        out.clear();
        dsp::FFT fft (fftOrder);
        const auto w = hann();
        std::vector<float> buf ((size_t) N * 2), norm ((size_t) len, 0.0f);
        // escala del par directa/inversa (se mide una vez)
        static const float scale = [] {
            dsp::FFT f (fftOrder);
            std::vector<float> b ((size_t) N * 2, 0.0f);
            b[100] = 1.0f;
            f.performRealOnlyForwardTransform (b.data(), true);
            f.performRealOnlyInverseTransform (b.data());
            return std::abs (b[100]) > 1.0e-9f ? 1.0f / b[100] : 1.0f;
        }();
        float* y = out.getWritePointer (0);
        for (int f = 0; f < s.frames; ++f)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int k = 0; k < s.bins; ++k)
            {
                const size_t o = (size_t) f * s.bins + (size_t) k;
                buf[(size_t) k * 2] = s.re[o] * mask[o];
                buf[(size_t) k * 2 + 1] = s.im[o] * mask[o];
            }
            fft.performRealOnlyInverseTransform (buf.data());
            const int start = f * hop - N / 2;
            for (int i = 0; i < N; ++i)
            {
                const int p = start + i;
                if (p < 0 || p >= len) continue;
                y[p] += buf[(size_t) i] * scale;
                norm[(size_t) p] += w[(size_t) i];
            }
        }
        for (int i = 0; i < len; ++i) if (norm[(size_t) i] > 1.0e-3f) y[i] /= norm[(size_t) i];
    }

    float medianOf (std::vector<float>& v)
    {
        auto mid = v.begin() + (long) v.size() / 2;
        std::nth_element (v.begin(), mid, v.end());
        return *mid;
    }

    int binOf (double hz, double sr) { return (int) std::round (hz * N / sr); }

    float magAround (const Spectrogram& s, int f, double hz, double sr)
    {
        const int k = binOf (hz, sr);
        if (k < 1 || k >= s.bins - 1) return 0.0f;
        const float* m = &s.mag[(size_t) f * s.bins];
        return jmax (m[k - 1], m[k], m[k + 1]);
    }

    double samplesPerTick (int len, int bars) { return (double) len / (double) (bars * 4 * PPQ); }

    void quantizeNotes (std::vector<Note>& notes, int64 loopTicks)
    {
        for (auto& n : notes)
        {
            n.tick = ((n.tick + 12) / 24) * 24;
            if (n.tick >= loopTicks) n.tick = 0;
            n.length = jmax (12, (int) ((n.length + 6) / 12) * 12);
        }
        // sin duplicados (misma nota en el mismo paso)
        std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.tick != b.tick ? a.tick < b.tick : a.note < b.note; });
        notes.erase (std::unique (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.tick == b.tick && a.note == b.note; }), notes.end());
    }

    ResynthFeatures measure (const AudioBuffer<float>& a, double sr, const std::vector<Note>& notes, double spt)
    {
        ResynthFeatures ft;
        const int len = a.getNumSamples();
        if (len < N) return ft;
        const float* x = a.getReadPointer (0);
        // brillo y ruido: promedio sobre los cuadros con energia
        auto sp = stft (x, len);
        double cw = 0, cs = 0, flatSum = 0;
        int flatN = 0;
        float maxE = 0;
        std::vector<float> e ((size_t) sp.frames, 0.0f);
        for (int f = 0; f < sp.frames; ++f)
        {
            double sum = 0;
            for (int k = 1; k < sp.bins; ++k) sum += sp.mag[(size_t) f * sp.bins + (size_t) k];
            e[(size_t) f] = (float) sum;
            maxE = jmax (maxE, (float) sum);
        }
        for (int f = 0; f < sp.frames; ++f)
        {
            if (e[(size_t) f] < maxE * 0.1f) continue;
            double num = 0, den = 0, logSum = 0, lin = 0;
            int cnt = 0;
            for (int k = 1; k < sp.bins; ++k)
            {
                const double m = sp.mag[(size_t) f * sp.bins + (size_t) k];
                num += m * k * sr / N; den += m;
                if (k < sp.bins / 2) { logSum += std::log (m + 1.0e-9); lin += m; ++cnt; }
            }
            cw += num; cs += den;
            if (cnt > 0 && lin > 0) { flatSum += std::exp (logSum / cnt) / (lin / cnt); ++flatN; }
        }
        ft.brightness = cs > 0 ? (float) (cw / cs) : 0.0f;
        ft.noisiness = flatN > 0 ? (float) jlimit (0.0, 1.0, flatSum / flatN * 3.0) : 0.0f;
        // envolvente (5 ms) alrededor de cada nota
        const int win = jmax (16, (int) (sr * 0.005));
        auto rmsAt = [&] (int p) {
            if (p < 0 || p + win > len) return 0.0f;
            double s = 0;
            for (int i = 0; i < win; ++i) s += (double) x[p + i] * x[p + i];
            return (float) std::sqrt (s / win);
        };
        double att = 0, dec = 0, sus = 0, rev = 0;
        int count = 0;
        for (size_t i = 0; i < notes.size() && count < 24; ++i)
        {
            const int on = (int) (notes[i].tick * spt), off = (int) ((notes[i].tick + notes[i].length) * spt);
            if (off - on < win * 4) continue;
            float peak = 0; int peakAt = on;
            for (int p = on; p < jmin (off, on + (int) (sr * 0.5)); p += win / 2) { const float r = rmsAt (p); if (r > peak) { peak = r; peakAt = p; } }
            if (peak <= 1.0e-5f) continue;
            att += (peakAt - on) * 1000.0 / sr;
            int d = peakAt;
            while (d < len - win && rmsAt (d) > peak * 0.1f && d < peakAt + (int) (sr * 3.0)) d += win;
            dec += (d - peakAt) * 1000.0 / sr;
            sus += rmsAt (on + (int) ((off - on) * 0.7)) / peak;
            const float tail = rmsAt (off + (int) (sr * 0.2));
            rev += tail / peak;
            ++count;
        }
        if (count > 0) { ft.attackMs = (float) (att / count); ft.decayMs = (float) (dec / count); ft.sustain = (float) jlimit (0.0, 1.0, sus / count); ft.reverb = (float) jlimit (0.0, 1.0, rev / count * 2.0); }
        return ft;
    }

    void suggest (ResynthPart& p)
    {
        const auto& f = p.features;
        if (p.kind == ResynthPart::bass)
        {
            p.instrumentFamily = "Bajo";
            if (f.brightness > 700) p.suggestedPreset = "BAJO - Dancehall sierra";
            else if (f.sustain < 0.35f && f.decayMs > 500) p.suggestedPreset = "BAJO - 808 con glide (reggaeton)";
            else if (f.decayMs < 300) p.suggestedPreset = "BAJO - Tumbao tropical";
            else if (f.brightness < 250) p.suggestedPreset = "BAJO - Sub dembow";
            else p.suggestedPreset = "BAJO - Dub reggae redondo";
            return;
        }
        const bool lead = p.kind == ResynthPart::lead;
        if (f.attackMs > 120 && f.sustain > 0.45f)
        {
            p.instrumentFamily = "Pad / cuerdas";
            p.suggestedPreset = f.brightness > 2500 ? "PAD - Cuerdas" : f.noisiness > 0.25f ? "PAD - Coro aah" : "PAD - Pad tropical";
        }
        else if (f.sustain > 0.55f)
        {
            if (lead)
            {
                p.instrumentFamily = "Lead";
                p.suggestedPreset = f.noisiness > 0.25f ? "LEAD - Flauta de pan" : f.brightness < 1300 ? "LEAD - Silbido dancehall"
                                  : f.attackMs > 30 ? "METALES - Trompetas" : "LEAD - Sierra reggaeton";
            }
            else
            {
                p.instrumentFamily = f.attackMs > 30 ? "Metales" : "Organo";
                p.suggestedPreset = f.attackMs > 30 ? "METALES - Brass stab salsa" : f.brightness > 3000 ? "TECLAS - Organo pleno" : "TECLAS - Organo bubble (reggae)";
            }
        }
        else if (f.decayMs < 260)
        {
            p.instrumentFamily = f.brightness > 2200 ? "Stab / skank" : "Marimba";
            p.suggestedPreset = f.brightness > 2200 ? "TECLAS - Skank (stab de reggae)" : "MALLETS - Marimba";
        }
        else if (f.decayMs < 900)
        {
            p.instrumentFamily = f.brightness > 2000 ? "Pluck" : "Guitarra";
            p.suggestedPreset = f.brightness > 2000 ? "PLUCK - Reggaeton pluck" : "GUITARRA - Nylon";
        }
        else
        {
            p.instrumentFamily = f.brightness > 3200 ? "Campanas" : f.brightness > 2200 ? "Steel pan" : "Piano electrico";
            p.suggestedPreset = f.brightness > 3200 ? "MALLETS - Campanas tropicales" : f.brightness > 2200 ? "MALLETS - Steel pan" : "TECLAS - Piano electrico";
        }
    }

    /** El fragmento mas largo y limpio de una nota (para usar el sonido del loop en un Sampler). */
    void pickSample (ResynthPart& p, double spt, int len)
    {
        const Note* best = nullptr;
        for (auto& n : p.notes)
            if (best == nullptr || n.length * (n.velocity + 20) > best->length * (best->velocity + 20)) best = &n;
        if (best == nullptr) return;
        p.sampleRoot = best->note;
        p.sampleStart = jlimit (0, len - 1, (int) (best->tick * spt));
        p.sampleEnd = jlimit (p.sampleStart + 1, len, (int) ((best->tick + best->length) * spt) + (int) (0.15 * spt * PPQ));
    }
}

float yinPitch (const float* x, int n, double sr, float minHz, float maxHz, float thr)
{
    const int maxLag = jmin (n / 2, (int) (sr / minHz)), minLag = jmax (2, (int) (sr / maxHz));
    if (maxLag <= minLag + 2) return 0.0f;
    std::vector<float> d ((size_t) maxLag + 1, 0.0f);
    const int w = n - maxLag;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        double s = 0;
        for (int i = 0; i < w; ++i) { const float q = x[i] - x[i + tau]; s += (double) q * q; }
        d[(size_t) tau] = (float) s;
    }
    // diferencia normalizada acumulada
    double run = 0;
    std::vector<float> cm ((size_t) maxLag + 1, 1.0f);
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        run += d[(size_t) tau];
        cm[(size_t) tau] = run > 0 ? (float) (d[(size_t) tau] * tau / run) : 1.0f;
    }
    for (int tau = minLag; tau < maxLag; ++tau)
        if (cm[(size_t) tau] < thr)
        {
            while (tau + 1 < maxLag && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
            // interpolacion parabolica
            const float a = cm[(size_t) tau - 1], b = cm[(size_t) tau], c = cm[(size_t) tau + 1];
            const float den = a - 2 * b + c;
            const float t = std::abs (den) > 1.0e-9f ? tau + 0.5f * (a - c) / den : (float) tau;
            return (float) (sr / t);
        }
    return 0.0f;
}

void separateHarmonicPercussive (const AudioBuffer<float>& mono, double sr, AudioBuffer<float>& harmonic, AudioBuffer<float>& percussive,
                                 float lowSplitHz, AudioBuffer<float>* harmonicLow)
{
    const int len = mono.getNumSamples();
    auto s = stft (mono.getReadPointer (0), len);
    const int F = s.frames, B = s.bins, L = 17;
    std::vector<float> H ((size_t) F * B), P ((size_t) F * B), tmp;
    tmp.reserve (L);
    for (int k = 0; k < B; ++k)
        for (int f = 0; f < F; ++f)
        {
            tmp.clear();
            for (int j = jmax (0, f - L / 2); j <= jmin (F - 1, f + L / 2); ++j) tmp.push_back (s.mag[(size_t) j * B + (size_t) k]);
            H[(size_t) f * B + (size_t) k] = medianOf (tmp);
        }
    for (int f = 0; f < F; ++f)
        for (int k = 0; k < B; ++k)
        {
            tmp.clear();
            for (int j = jmax (0, k - L / 2); j <= jmin (B - 1, k + L / 2); ++j) tmp.push_back (s.mag[(size_t) f * B + (size_t) j]);
            P[(size_t) f * B + (size_t) k] = medianOf (tmp);
        }
    std::vector<float> mh ((size_t) F * B), mp ((size_t) F * B), ml ((size_t) F * B);
    const int split = binOf (lowSplitHz, sr);
    for (size_t i = 0; i < mh.size(); ++i)
    {
        const float h2 = H[i] * H[i], p2 = P[i] * P[i];
        const float den = h2 + p2 + 1.0e-12f;
        const float hm = h2 / den;
        const int k = (int) (i % (size_t) B);
        mp[i] = p2 / den;
        // la parte armonica grave (bajo) va aparte; la armonica aguda queda en 'harmonic'
        ml[i] = k < split ? hm : (k < split + 4 ? hm * (float) (split + 4 - k) / 4.0f : 0.0f);
        mh[i] = hm - ml[i];
    }
    istft (s, mh, len, harmonic);
    istft (s, mp, len, percussive);
    if (harmonicLow != nullptr) istft (s, ml, len, *harmonicLow);
}

StringArray resynthFamilies()
{
    return { "Bajo", "Pluck", "Pad / cuerdas", "Organo", "Stab / skank", "Marimba", "Guitarra", "Campanas", "Steel pan", "Piano electrico", "Metales", "Lead" };
}

ResynthResult resynthAnalyse (const AudioBuffer<float>& loop, double sr, const ResynthSettings& set)
{
    ResynthResult res;
    if (loop.getNumSamples() < N * 2) return res;
    // tempo real del loop (periodicidad de los golpes + duracion) y arranque en el primer tiempo
    const auto lt = analyseLoopTempo (loop, sr);
    const int off = jlimit (0, loop.getNumSamples() - N * 2, lt.startSample);
    const int len = loop.getNumSamples() - off;
    AudioBuffer<float> mono (1, len);
    mono.copyFrom (0, 0, loop, 0, off, len);
    if (loop.getNumChannels() > 1) { mono.addFrom (0, 0, loop, 1, off, len); mono.applyGain (0.5f); }
    res.startSample = off;
    res.bars = set.bars > 0 ? set.bars : lt.bars;
    res.bpm = set.bars > 0 ? cloneLoopBpm (len, sr, res.bars) : lt.bpm;
    const double spt = sr * 60.0 / (res.bpm * PPQ);
    const int64 loopTicks = (int64) res.bars * 4 * PPQ;

    AudioBuffer<float> harm, perc, low;
    separateHarmonicPercussive (mono, sr, harm, perc, 230.0f, &low);
    auto rms = [] (const AudioBuffer<float>& b) { return b.getNumSamples() > 0 ? b.getRMSLevel (0, 0, b.getNumSamples()) : 0.0f; };
    const float total = jmax (1.0e-6f, rms (mono));

    // ---- bateria
    {
        CloneSettings cs;
        cs.bars = res.bars;
        cs.bpm = res.bpm;
        cs.sensitivity = 0.55f;
        cs.quantize = set.quantize ? PPQ / 4 : 0;
        cs.quantizeStrength = 1.0f;
        res.drumHits = cloneDrumLoop (perc, sr, cs);
        ResynthPart p;
        p.kind = ResynthPart::drums;
        p.name = "Bateria";
        p.audio.makeCopyOf (perc);
        p.level = rms (perc);
        p.instrumentFamily = "Bateria";
        for (auto& h : res.drumHits) { Note n; n.tick = h.tick; n.length = PPQ / 4; n.note = 36 + (int) h.role; n.velocity = h.velocity; p.notes.push_back (n); }
        if (! res.drumHits.empty() && p.level > total * 0.08f) res.parts.push_back (std::move (p));
    }

    // ---- bajo (monofonico, YIN)
    {
        ResynthPart p;
        p.kind = ResynthPart::bass;
        p.name = "Bajo";
        p.audio.makeCopyOf (low);
        p.level = rms (low);
        const float* x = low.getReadPointer (0);
        const int win = 2048, bh = 256;
        float maxR = 0;
        std::vector<float> rr;
        for (int i = 0; i + win < len; i += bh) { const float r = low.getRMSLevel (0, i, win); rr.push_back (r); maxR = jmax (maxR, r); }
        const float gate = maxR * Decibels::decibelsToGain (-24.0f - set.sensitivity * 12.0f);
        int curNote = -1, startS = 0;
        float velAcc = 0, prevR = 0;
        int velN = 0;
        auto close = [&] (int endS) {
            if (curNote >= 0 && endS - startS > (int) (sr * 0.06))
            {
                Note n;
                n.tick = (int64) std::round (startS / spt);
                n.length = jmax (1, (int) std::round ((endS - startS) / spt));
                n.note = curNote;
                n.velocity = jlimit (40, 127, (int) (60 + 67 * (velAcc / jmax (1, velN)) / jmax (1.0e-6f, maxR)));
                p.notes.push_back (n);
            }
            curNote = -1; velAcc = 0; velN = 0;
        };
        for (size_t fi = 0; fi < rr.size(); ++fi)
        {
            const int pos = (int) fi * bh;
            const float r = rr[fi];
            int note = -1;
            if (r > gate)
            {
                const float f0 = yinPitch (x + pos, win, sr, 30.0f, 320.0f, 0.2f);
                if (f0 > 0) note = (int) std::round (69 + 12 * std::log2 (f0 / 440.0));
            }
            const bool reattack = curNote >= 0 && note == curNote && r > prevR * 1.6f && prevR > 0;   // nota repetida
            if (note != curNote || reattack)
            {
                // tolera un cuadro dudoso dentro de una nota
                if (note < 0 && curNote >= 0 && fi + 1 < rr.size() && rr[fi + 1] > gate) { prevR = r; continue; }
                close (pos);
                if (note >= 0) { curNote = note; startS = pos; }
            }
            if (curNote >= 0) { velAcc += r; ++velN; }
            prevR = r;
        }
        close (len);
        if (set.quantize) quantizeNotes (p.notes, loopTicks);
        if (p.notes.size() >= 2 && p.level > total * 0.05f)
        {
            p.features = measure (p.audio, sr, p.notes, spt);
            suggest (p);
            pickSample (p, spt, len);
            res.parts.push_back (std::move (p));
        }
    }

    // ---- armonia y melodia (polifonico por saliencia de armonicos)
    {
        auto s = stft (harm.getReadPointer (0), len);
        const int F = s.frames;
        const int lo = 48, hi = 100, M = hi - lo + 1;
        std::vector<float> act ((size_t) F * M, 0.0f);
        std::vector<float> frameMax ((size_t) F, 0.0f);
        float globalMax = 0;
        std::vector<float> spec;
        for (int f = 0; f < F; ++f)
        {
            spec.assign (s.mag.begin() + (long) f * s.bins, s.mag.begin() + (long) (f + 1) * s.bins);
            float firstSal = 0;
            for (int voice = 0; voice < set.maxPolyphony; ++voice)
            {
                int bestM = -1; float bestS = 0;
                for (int m = lo; m <= hi; ++m)
                {
                    const double f0 = mtof (m);
                    float sal = 0, w = 1.0f;
                    for (int h = 1; h <= 6; ++h)
                    {
                        const int k = binOf (f0 * h, sr);
                        if (k < 1 || k >= s.bins - 1) break;
                        sal += w * jmax (spec[(size_t) k - 1], spec[(size_t) k], spec[(size_t) k + 1]);
                        w *= 0.75f;
                    }
                    // la fundamental tiene que existir (evita errores de octava hacia abajo)
                    const int k0 = binOf (f0, sr);
                    if (k0 >= 1 && k0 < s.bins - 1 && jmax (spec[(size_t) k0 - 1], spec[(size_t) k0], spec[(size_t) k0 + 1]) < sal * 0.08f) sal *= 0.4f;
                    if (sal > bestS) { bestS = sal; bestM = m; }
                }
                if (bestM < 0) break;
                if (voice == 0) firstSal = bestS;
                else if (bestS < firstSal * (0.45f - 0.2f * set.sensitivity)) break;
                act[(size_t) f * M + (size_t) (bestM - lo)] = bestS;
                frameMax[(size_t) f] = jmax (frameMax[(size_t) f], bestS);
                globalMax = jmax (globalMax, bestS);
                // se restan los armonicos de la nota elegida
                const double f0 = mtof (bestM);
                for (int h = 1; h <= 10; ++h)
                {
                    const int k = binOf (f0 * h, sr);
                    for (int j = k - 1; j <= k + 1; ++j) if (j >= 0 && j < s.bins) spec[(size_t) j] *= 0.15f;
                }
            }
        }
        const float absThr = globalMax * (0.22f - 0.14f * set.sensitivity);
        std::vector<Note> notes;
        std::vector<int> onsetFrame;
        for (int m = 0; m < M; ++m)
        {
            int start = -1, gap = 0;
            float acc = 0; int cnt = 0;
            for (int f = 0; f <= F; ++f)
            {
                const bool on = f < F && act[(size_t) f * M + (size_t) m] > absThr;
                if (on)
                {
                    if (start < 0) { start = f; acc = 0; cnt = 0; }
                    acc += act[(size_t) f * M + (size_t) m]; ++cnt; gap = 0;
                }
                else if (start >= 0)
                {
                    if (++gap <= 1 && f < F) continue;   // tolera un cuadro sin detectar
                    const int endF = f - gap + 1;
                    if (endF - start >= 3)
                    {
                        Note n;
                        n.tick = (int64) std::round (start * hop / spt);
                        n.length = jmax (1, (int) std::round ((endF - start) * hop / spt));
                        n.note = lo + m;
                        n.velocity = jlimit (35, 127, (int) (50 + 77 * (acc / cnt) / jmax (1.0e-6f, globalMax)));
                        notes.push_back (n);
                        onsetFrame.push_back (start);
                    }
                    start = -1; gap = 0;
                }
            }
        }
        // melodia: la nota mas aguda en su arranque, separada del resto y en registro de melodia
        ResynthPart ch, ld;
        ch.kind = ResynthPart::chords; ch.name = "Acordes / armonia";
        ld.kind = ResynthPart::lead; ld.name = "Melodia";
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const int f = onsetFrame[i];
            int highest = -1, second = -1;
            for (int m = M - 1; m >= 0; --m)
                if (act[(size_t) f * M + (size_t) m] > absThr) { if (highest < 0) highest = lo + m; else { second = lo + m; break; } }
            const bool isLead = notes[i].note == highest && notes[i].note >= 64 && (second < 0 || highest - second >= 5);
            (isLead ? ld : ch).notes.push_back (notes[i]);
        }
        if (ld.notes.size() < 4) { for (auto& n : ld.notes) ch.notes.push_back (n); ld.notes.clear(); }
        if (ch.notes.size() < 3 && ld.notes.size() >= 4) { for (auto& n : ch.notes) ld.notes.push_back (n); ch.notes.clear(); }
        for (auto* p : { &ch, &ld })
        {
            if (p->notes.empty()) continue;
            if (set.quantize) quantizeNotes (p->notes, loopTicks);
            p->audio.makeCopyOf (harm);
            p->level = rms (harm) * (p == &ld && ! ch.notes.empty() ? 0.5f : 1.0f);
            p->features = measure (harm, sr, p->notes, spt);
            suggest (*p);
            pickSample (*p, spt, len);
            if (p->level > total * 0.04f) res.parts.push_back (std::move (*p));
        }
    }

    // ---- tonalidad (perfiles de Krumhansl sobre la duracion de las notas)
    {
        static const double major[] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double minor[] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        double chroma[12] {};
        for (auto& p : res.parts)
            if (p.kind != ResynthPart::drums)
                for (auto& n : p.notes) chroma[n.note % 12] += n.length;
        double best = -1e9;
        for (int k = 0; k < 12; ++k)
            for (int mode = 0; mode < 2; ++mode)
            {
                double sc = 0;
                for (int i = 0; i < 12; ++i) sc += chroma[(i + k) % 12] * (mode ? minor[i] : major[i]);
                if (sc > best) { best = sc; res.key = k; res.minor = mode == 1; }
            }
        double tot = 0; for (double c : chroma) tot += c;
        if (tot <= 0) res.key = -1;
    }
    return res;
}
}
