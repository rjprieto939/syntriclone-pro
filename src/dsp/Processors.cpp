#include "dsp/Processors.h"
#include "core/Processing.h"

namespace syntri::dsp
{
using namespace juce;

namespace
{
    constexpr float twoPi = MathConstants<float>::twoPi;

    inline float readFrac (const std::vector<float>& line, int writePos, float delaySamples)
    {
        const int size = (int) line.size();
        float rp = (float) writePos - delaySamples;
        while (rp < 0.0f)
            rp += (float) size;
        const int i0 = (int) rp % size;
        const int i1 = (i0 + 1) % size;
        const float f = rp - std::floor (rp);
        return line[(size_t) i0] + f * (line[(size_t) i1] - line[(size_t) i0]);
    }

    float timeCoef (double sr, float ms)
    {
        return ms <= 0.0f ? 0.0f : (float) std::exp (-1.0 / (sr * ms * 0.001));
    }
}

// ============================================================================
// Dinamica
// ============================================================================
float DynamicsCurve::outputFor (float in) const
{
    float y = in;
    if (in < gateThresh)
        return in - gateRange + makeup;

    if (in < expThresh)
        y = expThresh + (in - expThresh) * expRatio;

    // Compresor con codo suave
    const float d = in - compThresh;
    if (2.0f * d < -knee)
        ;
    else if (2.0f * std::abs (d) <= knee && knee > 0.0f)
        y = in + (1.0f / compRatio - 1.0f) * (d + knee * 0.5f) * (d + knee * 0.5f) / (2.0f * knee);
    else
        y = compThresh + d / compRatio;

    if (in >= expThresh)
        y = jmin (y, in);
    y = jmin (y, limitThresh);
    return y + makeup;
}

void processDynamics (AudioBuffer<float>& b, double sr, const DynamicsSettings& s, const Progress& progress)
{
    const int n = b.getNumSamples();
    const int chans = b.getNumChannels();
    if (n == 0)
        return;

    const float att = timeCoef (sr, s.attackMs);
    const float rel = timeCoef (sr, s.releaseMs);
    const float rmsCoef = timeCoef (sr, 10.0f);
    const float detDecay = timeCoef (sr, jmax (30.0f, s.releaseMs));
    const int look = (int) (s.lookaheadMs * 0.001 * sr);
    const int detectors = s.linkChannels ? 1 : chans;

    for (int det = 0; det < detectors; ++det)
    {
        std::vector<float> gainDb ((size_t) n);
        float env = 0.0f, peakEnv = 0.0f, g = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float level = 0.0f;
            if (s.linkChannels)
                for (int ch = 0; ch < chans; ++ch)
                    level = jmax (level, std::abs (b.getSample (ch, i)));
            else
                level = std::abs (b.getSample (det, i));

            if (s.rmsDetector)
            {
                env = rmsCoef * env + (1.0f - rmsCoef) * level * level;
                level = std::sqrt (env) * MathConstants<float>::sqrt2; // RMS de un seno escalado a su pico
            }
            // Seguidor de envolvente de pico: subida instantanea, caida lenta (evita que la
            // deteccion caiga a -inf en cada cruce por cero)
            peakEnv = level > peakEnv ? level : peakEnv * detDecay;
            level = peakEnv;
            const float inDb = Decibels::gainToDecibels (level, -120.0f);
            const float target = s.curve.outputFor (inDb) - s.curve.makeup - inDb;
            const float coef = target < g ? att : rel;
            g = target + (g - target) * coef;
            gainDb[(size_t) i] = g;

            if ((i & 65535) == 0 && progress && ! progress ((double) (det * n + i) / (detectors * n)))
                return;
        }

        const float makeupGain = Decibels::decibelsToGain (s.curve.makeup);
        for (int ch = 0; ch < chans; ++ch)
        {
            if (! s.linkChannels && ch != det)
                continue;
            float* d = b.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const int gi = jmin (n - 1, i + look);
                d[i] *= Decibels::decibelsToGain (gainDb[(size_t) gi], -200.0f) * makeupGain;
            }
        }
    }
}

// ============================================================================
// Hard Limiting (con anticipacion: nunca supera el techo)
// ============================================================================
void hardLimit (AudioBuffer<float>& b, double sr, float ceilingDb, float boostDb, float lookaheadMs, float releaseMs, bool link)
{
    const int n = b.getNumSamples();
    const int chans = b.getNumChannels();
    if (n == 0)
        return;
    b.applyGain (Decibels::decibelsToGain (boostDb));
    const float ceiling = Decibels::decibelsToGain (ceilingDb);
    const int L = jmax (1, (int) (lookaheadMs * 0.001 * sr));
    const float relStep = 1.0f - timeCoef (sr, releaseMs);

    const int groups = link ? 1 : chans;
    for (int gidx = 0; gidx < groups; ++gidx)
    {
        std::vector<float> req ((size_t) n), mn ((size_t) n), avg ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            float pk = 0.0f;
            if (link)
                for (int ch = 0; ch < chans; ++ch) pk = jmax (pk, std::abs (b.getSample (ch, i)));
            else
                pk = std::abs (b.getSample (gidx, i));
            req[(size_t) i] = pk > ceiling ? ceiling / pk : 1.0f;
        }
        // minimo futuro en ventana [i, i+L] (deque monotona)
        std::deque<int> dq;
        for (int i = n - 1; i >= 0; --i)
        {
            while (! dq.empty() && req[(size_t) dq.back()] >= req[(size_t) i]) dq.pop_back();
            dq.push_back (i);
            while (dq.front() > i + L) dq.pop_front();
            mn[(size_t) i] = req[(size_t) dq.front()];
        }
        // media movil pasada de longitud L+1: garantiza ganancia <= requerida en cada pico
        double acc = 0.0;
        for (int i = 0; i < n; ++i)
        {
            acc += mn[(size_t) i];
            if (i > L) acc -= mn[(size_t) (i - L - 1)];
            avg[(size_t) i] = (float) (acc / (double) jmin (i + 1, L + 1));
            avg[(size_t) i] = jmin (avg[(size_t) i], mn[(size_t) i]);
        }
        // liberacion
        float g = 1.0f;
        for (int i = 0; i < n; ++i)
        {
            g = jmin (avg[(size_t) i], g + (1.0f - g) * relStep);
            for (int ch = 0; ch < chans; ++ch)
                if (link || ch == gidx)
                    b.getWritePointer (ch)[i] *= g;
        }
    }
    // Seguridad final contra errores numericos
    for (int ch = 0; ch < chans; ++ch)
        FloatVectorOperations::clip (b.getWritePointer (ch), b.getReadPointer (ch), -ceiling, ceiling, n);
}

// ============================================================================
// Retardos
// ============================================================================
void simpleDelay (AudioBuffer<float>& b, double sr, float dL, float dR, float mixL, float mixR, float dryPct, bool invL, bool invR)
{
    const int n = b.getNumSamples();
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        const bool left = ch == 0;
        const int d = (int) ((left ? dL : dR) * 0.001 * sr);
        const float wet = (left ? mixL : mixR) * 0.01f * ((left ? invL : invR) ? -1.0f : 1.0f);
        const float dry = dryPct * 0.01f;
        std::vector<float> src (b.getReadPointer (ch), b.getReadPointer (ch) + n);
        float* out = b.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            out[i] = src[(size_t) i] * dry + (i - d >= 0 ? src[(size_t) (i - d)] * wet : 0.0f);
    }
}

void echo (AudioBuffer<float>& b, double sr, float dL, float dR, float decayPct, float initialPct, float dampHz, bool pingPong, float dryPct)
{
    const int n = b.getNumSamples();
    const int chans = b.getNumChannels();
    const int sizeL = jmax (1, (int) (dL * 0.001 * sr));
    const int sizeR = jmax (1, (int) (dR * 0.001 * sr));
    std::vector<std::vector<float>> lines { std::vector<float> ((size_t) sizeL, 0.0f), std::vector<float> ((size_t) sizeR, 0.0f) };
    int pos[2] = { 0, 0 };
    float lp[2] = { 0, 0 };
    const float lpCoef = (float) std::exp (-twoPi * dampHz / sr);
    const float decay = decayPct * 0.01f, initial = initialPct * 0.01f, dry = dryPct * 0.01f;

    for (int i = 0; i < n; ++i)
    {
        float outs[2] {}, x[2] {};
        for (int c = 0; c < jmin (2, chans); ++c)
        {
            x[c] = b.getSample (c, i);
            auto& line = lines[(size_t) c];
            outs[c] = line[(size_t) pos[c]];
            lp[c] = outs[c] * (1.0f - lpCoef) + lp[c] * lpCoef;
        }
        const bool pp = pingPong && chans > 1;
        for (int c = 0; c < jmin (2, chans); ++c)
        {
            // Ping-pong: la senal entra por la izquierda y cada repeticion cruza de canal
            const int src = pp ? 1 - c : c;
            const float in = pp ? (c == 0 ? 0.5f * (x[0] + x[1]) * initial : 0.0f) : x[c] * initial;
            auto& line = lines[(size_t) c];
            line[(size_t) pos[c]] = in + lp[src] * decay;
            pos[c] = (pos[c] + 1) % (int) line.size();
            b.setSample (c, i, x[c] * dry + outs[c]);
        }
    }
}

void reverb (AudioBuffer<float>& b, double sr, float roomSize, float damping, float width, float wetPct, float dryPct,
             float preDelayMs, float lowCutHz, float highCutHz)
{
    const int n = b.getNumSamples();
    const int chans = b.getNumChannels();
    AudioBuffer<float> wet (b);
    juce::Reverb rv;
    juce::Reverb::Parameters p;
    p.roomSize = roomSize * 0.01f;
    p.damping = damping * 0.01f;
    p.width = width * 0.01f;
    p.wetLevel = 1.0f;
    p.dryLevel = 0.0f;
    rv.setParameters (p);
    rv.setSampleRate (sr);
    if (chans >= 2)
        rv.processStereo (wet.getWritePointer (0), wet.getWritePointer (1), n);
    else
        rv.processMono (wet.getWritePointer (0), n);

    const int pd = (int) (preDelayMs * 0.001 * sr);
    for (int ch = 0; ch < chans; ++ch)
    {
        IIRFilter hp, lpf;
        hp.setCoefficients (IIRCoefficients::makeHighPass (sr, jlimit (10.0, sr * 0.45, (double) lowCutHz)));
        lpf.setCoefficients (IIRCoefficients::makeLowPass (sr, jlimit (100.0, sr * 0.45, (double) highCutHz)));
        float* w = wet.getWritePointer (ch);
        hp.processSamples (w, n);
        lpf.processSamples (w, n);
        float* d = b.getWritePointer (ch);
        for (int i = n - 1; i >= 0; --i)
            d[i] = d[i] * dryPct * 0.01f + (i - pd >= 0 ? w[i - pd] : 0.0f) * wetPct * 0.01f * 0.35f;
    }
}

void chorus (AudioBuffer<float>& b, double sr, int voices, float rateHz, float depthMs, float delayMs, float feedbackPct,
             float mixPct, float spread)
{
    const int n = b.getNumSamples();
    const int chans = b.getNumChannels();
    voices = jlimit (1, 8, voices);
    const int size = (int) ((delayMs + depthMs + 5.0f) * 0.001f * sr) + 4;
    const float wet = mixPct * 0.01f, dry = 1.0f - wet * 0.5f, fb = feedbackPct * 0.01f;

    for (int ch = 0; ch < chans; ++ch)
    {
        std::vector<float> line ((size_t) size, 0.0f);
        float* d = b.getWritePointer (ch);
        int wp = 0;
        float last = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            line[(size_t) wp] = d[i] + last * fb;
            float sum = 0.0f;
            for (int v = 0; v < voices; ++v)
            {
                const float phaseOffset = (float) v / voices + (ch == 1 ? spread * 0.25f : 0.0f);
                const float rate = rateHz * (1.0f + 0.07f * v);
                const float lfo = std::sin (twoPi * (rate * (float) i / (float) sr + phaseOffset));
                const float dl = (delayMs + depthMs * 0.5f * (1.0f + lfo)) * 0.001f * (float) sr;
                sum += readFrac (line, wp, dl);
            }
            sum /= std::sqrt ((float) voices);
            last = sum;
            d[i] = d[i] * dry + sum * wet;
            wp = (wp + 1) % size;
        }
    }
}

void flanger (AudioBuffer<float>& b, double sr, float minMs, float maxMs, float rateHz, float feedbackPct, float mixPct,
              float stereoPhaseDeg, bool triangle, bool invertWet)
{
    const int n = b.getNumSamples();
    const int size = (int) (jmax (minMs, maxMs) * 0.001f * sr) + 8;
    const float wet = mixPct * 0.01f * (invertWet ? -1.0f : 1.0f), dry = 1.0f - std::abs (wet) * 0.5f;
    const float fb = jlimit (-0.95f, 0.95f, feedbackPct * 0.01f);
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        std::vector<float> line ((size_t) size, 0.0f);
        float* d = b.getWritePointer (ch);
        int wp = 0;
        float last = 0.0f;
        const float ph0 = ch == 1 ? stereoPhaseDeg / 360.0f : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float ph = rateHz * (float) i / (float) sr + ph0;
            const float p = ph - std::floor (ph);
            const float lfo = triangle ? 1.0f - 2.0f * std::abs (2.0f * p - 1.0f) : std::sin (twoPi * p);
            const float dl = jmax (0.05f, minMs + (maxMs - minMs) * 0.5f * (1.0f + lfo)) * 0.001f * (float) sr;
            line[(size_t) wp] = d[i] + last * fb;
            const float del = readFrac (line, wp, dl);
            last = del;
            d[i] = d[i] * dry + del * wet;
            wp = (wp + 1) % size;
        }
    }
}

// ============================================================================
// Ecualizadores
// ============================================================================
juce::dsp::IIR::Coefficients<float>::Ptr makeBandCoefficients (const EqBand& band, double sr)
{
    using C = juce::dsp::IIR::Coefficients<float>;
    const float f = jlimit (10.0f, (float) sr * 0.49f, band.freq);
    const float q = jlimit (0.05f, 40.0f, band.q);
    const float g = Decibels::decibelsToGain (band.gainDb);
    switch (band.type)
    {
        case 1:  return C::makeLowShelf (sr, f, q, g);
        case 2:  return C::makeHighShelf (sr, f, q, g);
        case 3:  return C::makeHighPass (sr, f, q);
        case 4:  return C::makeLowPass (sr, f, q);
        default: return C::makePeakFilter (sr, f, q, g);
    }
}

void applyEq (AudioBuffer<float>& b, double sr, const std::vector<EqBand>& bands, float masterGainDb)
{
    for (auto& band : bands)
    {
        if (! band.enabled || (band.type <= 2 && std::abs (band.gainDb) < 0.01f))
            continue;
        auto coefs = makeBandCoefficients (band, sr);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            juce::dsp::IIR::Filter<float> f (coefs);
            float* d = b.getWritePointer (ch);
            for (int i = 0; i < b.getNumSamples(); ++i)
                d[i] = f.processSample (d[i]);
        }
    }
    b.applyGain (Decibels::decibelsToGain (masterGainDb));
}

float eqResponseDb (const std::vector<EqBand>& bands, double sr, double freq)
{
    double mag = 1.0;
    for (auto& band : bands)
        if (band.enabled && ! (band.type <= 2 && std::abs (band.gainDb) < 0.01f))
            mag *= makeBandCoefficients (band, sr)->getMagnitudeForFrequency (jmin (freq, sr * 0.499), sr);
    return Decibels::gainToDecibels ((float) mag, -120.0f);
}

std::vector<float> graphicEqFrequencies (int numBands)
{
    if (numBands <= 10)
        return { 31.5f, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000 };
    if (numBands <= 20)
        return { 31.5f, 44, 63, 88, 125, 177, 250, 355, 500, 710, 1000, 1400, 2000, 2800, 4000, 5600, 8000, 11200, 16000, 20000 };
    return { 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000,
             2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
}

float graphicEqQ (int numBands)
{
    const double octaves = numBands <= 10 ? 1.0 : numBands <= 20 ? 0.5 : 1.0 / 3.0;
    const double p = std::pow (2.0, octaves);
    return (float) (std::sqrt (p) / (p - 1.0));
}

// ============================================================================
// Tiempo / tono: vocoder de fase con bloqueo de fase (identity phase locking)
// ============================================================================
AudioBuffer<float> timeStretch (const AudioBuffer<float>& in, double ratio, int fftOrder, const Progress& progress)
{
    const int N = 1 << fftOrder;
    const int Ha = N / 4;
    const double Hs = Ha * ratio;
    const int len = in.getNumSamples();
    const int outLen = (int) std::round (len * ratio);
    const int bins = N / 2 + 1;
    AudioBuffer<float> out (in.getNumChannels(), jmax (1, outLen));
    out.clear();
    if (len == 0)
        return out;

    juce::dsp::FFT fft (fftOrder);
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i)
        win[(size_t) i] = 0.5f - 0.5f * std::cos (twoPi * (float) i / (float) N);

    const int numFrames = len / Ha + 4;
    const int totalWork = numFrames * in.getNumChannels();
    int done = 0;

    for (int ch = 0; ch < in.getNumChannels(); ++ch)
    {
        std::vector<float> src ((size_t) (len + 2 * N), 0.0f);
        std::copy (in.getReadPointer (ch), in.getReadPointer (ch) + len, src.begin() + N);
        const int outPadded = (int) (numFrames * Hs) + 2 * N + 4;
        std::vector<float> acc ((size_t) outPadded, 0.0f), norm ((size_t) outPadded, 0.0f);
        std::vector<float> frame ((size_t) N * 2), mag ((size_t) bins), phase ((size_t) bins),
                           prevPhase ((size_t) bins, 0.0f), synthPhase ((size_t) bins, 0.0f);
        std::vector<int> peakOf ((size_t) bins);
        bool first = true;

        for (int f = 0; f < numFrames; ++f)
        {
            const int aPos = f * Ha;
            if (aPos + N > (int) src.size())
                break;
            for (int i = 0; i < N; ++i)
                frame[(size_t) i] = src[(size_t) (aPos + i)] * win[(size_t) i];
            std::fill (frame.begin() + N, frame.end(), 0.0f);
            fft.performRealOnlyForwardTransform (frame.data(), true);

            for (int k = 0; k < bins; ++k)
            {
                const float re = frame[(size_t) (2 * k)], im = frame[(size_t) (2 * k + 1)];
                mag[(size_t) k] = std::sqrt (re * re + im * im);
                phase[(size_t) k] = std::atan2 (im, re);
            }

            // Picos espectrales y region de influencia de cada pico
            std::vector<int> peaks;
            for (int k = 2; k < bins - 2; ++k)
                if (mag[(size_t) k] > mag[(size_t) (k - 1)] && mag[(size_t) k] >= mag[(size_t) (k + 1)]
                    && mag[(size_t) k] > mag[(size_t) (k - 2)] && mag[(size_t) k] >= mag[(size_t) (k + 2)])
                    peaks.push_back (k);
            if (peaks.empty())
                peaks.push_back (1);
            {
                size_t p = 0;
                for (int k = 0; k < bins; ++k)
                {
                    while (p + 1 < peaks.size() && std::abs (peaks[p + 1] - k) < std::abs (peaks[p] - k))
                        ++p;
                    peakOf[(size_t) k] = peaks[p];
                }
            }

            if (first)
            {
                for (int k = 0; k < bins; ++k)
                    synthPhase[(size_t) k] = phase[(size_t) k];
                first = false;
            }
            else
            {
                for (int pk : peaks)
                {
                    const double omega = MathConstants<double>::twoPi * pk * Ha / N;
                    double delta = phase[(size_t) pk] - prevPhase[(size_t) pk] - omega;
                    delta -= MathConstants<double>::twoPi * std::round (delta / MathConstants<double>::twoPi);
                    synthPhase[(size_t) pk] = (float) (synthPhase[(size_t) pk] + (omega + delta) * Hs / Ha);
                }
                for (int k = 0; k < bins; ++k)
                {
                    const int pk = peakOf[(size_t) k];
                    if (pk != k)
                        synthPhase[(size_t) k] = synthPhase[(size_t) pk] + (phase[(size_t) k] - phase[(size_t) pk]);
                }
            }
            for (int k = 0; k < bins; ++k)
                prevPhase[(size_t) k] = phase[(size_t) k];

            for (int k = 0; k < bins; ++k)
            {
                frame[(size_t) (2 * k)] = mag[(size_t) k] * std::cos (synthPhase[(size_t) k]);
                frame[(size_t) (2 * k + 1)] = mag[(size_t) k] * std::sin (synthPhase[(size_t) k]);
            }
            fft.performRealOnlyInverseTransform (frame.data());

            const int sPos = (int) std::round (f * Hs);
            for (int i = 0; i < N && sPos + i < outPadded; ++i)
            {
                acc[(size_t) (sPos + i)] += frame[(size_t) i] * win[(size_t) i];
                norm[(size_t) (sPos + i)] += win[(size_t) i] * win[(size_t) i];
            }

            if ((++done & 15) == 0 && progress && ! progress ((double) done / totalWork))
                return out;
        }

        // Salida: compensar el relleno inicial de N muestras (escalado por ratio)
        const int offset = (int) std::round (N * ratio);
        float* o = out.getWritePointer (ch);
        for (int i = 0; i < outLen; ++i)
        {
            const int j = i + offset;
            if (j < outPadded)
                o[i] = acc[(size_t) j] / jmax (0.1f, norm[(size_t) j]);
        }
    }
    return out;
}

AudioBuffer<float> pitchShift (const AudioBuffer<float>& in, double semitones, int fftOrder, const Progress& progress)
{
    const double p = std::pow (2.0, semitones / 12.0);
    auto stretched = timeStretch (in, p, fftOrder, progress);
    auto out = resampleBuffer (stretched, p, 1.0);
    out.setSize (out.getNumChannels(), in.getNumSamples(), true, true);
    return out;
}
}
