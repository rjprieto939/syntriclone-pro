#include "dsp/NoiseReduction.h"

namespace syntri
{
using namespace juce;

std::function<String (int)> captureNoiseProfileFromSelection;

NoiseProfile& getNoiseProfile()
{
    static NoiseProfile p;
    return p;
}

std::vector<float> NoiseProfile::getChannel (int ch, int wantedOrder) const
{
    const auto& src = magnitude[(size_t) jmin (ch, (int) magnitude.size() - 1)];
    const int wantedBins = (1 << wantedOrder) / 2 + 1;
    if (wantedOrder == fftOrder)
        return src;
    // Re-muestrear el perfil a otra resolucion FFT (interpolacion lineal + escala de energia)
    std::vector<float> out ((size_t) wantedBins);
    const double scale = std::pow (2.0, (wantedOrder - fftOrder) * 0.5);
    for (int b = 0; b < wantedBins; ++b)
    {
        const double pos = (double) b * (double) (src.size() - 1) / (double) (wantedBins - 1);
        const int i = (int) pos;
        const double f = pos - i;
        const float a = src[(size_t) i];
        const float c = src[(size_t) jmin (i + 1, (int) src.size() - 1)];
        out[(size_t) b] = (float) ((a + (c - a) * f) * scale);
    }
    return out;
}

namespace
{
    std::vector<float> hann (int n)
    {
        std::vector<float> w ((size_t) n);
        for (int i = 0; i < n; ++i)
            w[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) n);
        return w;
    }
}

NoiseProfile computeNoiseProfile (const AudioBuffer<float>& noise, double sampleRate, int fftOrder)
{
    NoiseProfile p;
    const int n = 1 << fftOrder;
    const int bins = n / 2 + 1;
    const int hop = n / 4;
    dsp::FFT fft (fftOrder);
    const auto win = hann (n);
    std::vector<float> buf ((size_t) n * 2);

    p.fftOrder = fftOrder;
    p.sampleRate = sampleRate;
    for (int ch = 0; ch < noise.getNumChannels(); ++ch)
    {
        std::vector<double> acc ((size_t) bins, 0.0);
        int frames = 0;
        const float* d = noise.getReadPointer (ch);
        const int len = noise.getNumSamples();
        for (int start = 0; start + n <= jmax (n, len); start += hop)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < n; ++i)
                buf[(size_t) i] = (start + i < len ? d[start + i] : 0.0f) * win[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            for (int b = 0; b < bins; ++b)
                acc[(size_t) b] += buf[(size_t) b];
            ++frames;
            if (start + n >= len)
                break;
        }
        std::vector<float> mag ((size_t) bins);
        for (int b = 0; b < bins; ++b)
            mag[(size_t) b] = (float) (acc[(size_t) b] / jmax (1, frames));
        p.magnitude.push_back (std::move (mag));
    }
    return p;
}

bool applyNoiseReduction (AudioBuffer<float>& audio, double sampleRate, const NoiseProfile& profile,
                          const NoiseReductionSettings& s, const std::function<bool (double)>& progress)
{
    if (! profile.isValid())
        return false;

    const int order = s.fftOrder;
    const int n = 1 << order;
    const int bins = n / 2 + 1;
    const int hop = n / 4;
    const auto win = hann (n);
    const float olaNorm = 1.0f / 1.5f; // suma de Hann^2 con 75 % de solapamiento
    const float floorGain = Decibels::decibelsToGain (-s.reductionDb);
    const double framesPerSec = sampleRate / hop;
    const float attCoef = (float) std::exp (-1.0 / jmax (1.0e-3, s.attackMs * 0.001 * framesPerSec));
    const float relCoef = (float) std::exp (-1.0 / jmax (1.0e-3, s.releaseMs * 0.001 * framesPerSec));
    const int smoothBins = jmax (0, (int) std::round (s.freqSmoothing));

    dsp::FFT fft (order);
    const int len = audio.getNumSamples();
    const int padded = len + 2 * n;
    const int totalFrames = audio.getNumChannels() * (padded / hop);
    int framesDone = 0;

    std::vector<float> frame ((size_t) n * 2), gains ((size_t) bins), smoothed ((size_t) bins), prevGain ((size_t) bins, 1.0f);

    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
    {
        const auto noiseMag = profile.getChannel (ch, order);
        std::vector<float> in ((size_t) padded, 0.0f), out ((size_t) padded, 0.0f);
        std::copy (audio.getReadPointer (ch), audio.getReadPointer (ch) + len, in.begin() + n);
        std::fill (prevGain.begin(), prevGain.end(), 1.0f);

        for (int start = 0; start + n <= padded; start += hop)
        {
            for (int i = 0; i < n; ++i)
                frame[(size_t) i] = in[(size_t) (start + i)] * win[(size_t) i];
            std::fill (frame.begin() + n, frame.end(), 0.0f);
            fft.performRealOnlyForwardTransform (frame.data(), true);

            // Ganancia por banda: sustraccion espectral con suelo
            for (int b = 0; b < bins; ++b)
            {
                const float re = frame[(size_t) (2 * b)], im = frame[(size_t) (2 * b + 1)];
                const float mag = std::sqrt (re * re + im * im) + 1.0e-12f;
                const float thr = noiseMag[(size_t) b] * s.sensitivity;
                float g = (mag - thr) / mag;
                gains[(size_t) b] = jlimit (floorGain, 1.0f, g);
            }
            // Suavizado en frecuencia: reduce el "ruido musical" rellenando bandas aisladas,
            // pero nunca baja la ganancia de una banda con senal (conserva tonos y armonicos)
            for (int b = 0; b < bins; ++b)
            {
                float sum = 0.0f;
                int cnt = 0;
                for (int k = b - smoothBins; k <= b + smoothBins; ++k)
                    if (k >= 0 && k < bins) { sum += gains[(size_t) k]; ++cnt; }
                smoothed[(size_t) b] = jmax (gains[(size_t) b], sum / (float) cnt);
            }
            // Suavizado temporal (ataque/liberacion) para evitar "ruido musical"
            for (int b = 0; b < bins; ++b)
            {
                const float target = smoothed[(size_t) b];
                const float coef = target < prevGain[(size_t) b] ? attCoef : relCoef;
                float g = target + (prevGain[(size_t) b] - target) * coef;
                prevGain[(size_t) b] = g;
                if (s.keepNoiseOnly)
                    g = 1.0f - g;
                frame[(size_t) (2 * b)] *= g;
                frame[(size_t) (2 * b + 1)] *= g;
            }

            fft.performRealOnlyInverseTransform (frame.data());
            for (int i = 0; i < n; ++i)
                out[(size_t) (start + i)] += frame[(size_t) i] * win[(size_t) i] * olaNorm;

            if ((++framesDone & 31) == 0 && progress && ! progress ((double) framesDone / totalFrames))
                return false;
        }
        std::copy (out.begin() + n, out.begin() + n + len, audio.getWritePointer (ch));
    }
    return true;
}
}
