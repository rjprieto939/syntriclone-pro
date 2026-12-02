#pragma once
#include <JuceHeader.h>

/** Transformaciones basicas de forma de onda y generadores (Cool Edit: Transform / Generate). */
namespace syntri::ops
{
    inline void silence (juce::AudioBuffer<float>& b) { b.clear(); }

    inline void invert (juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            juce::FloatVectorOperations::negate (b.getWritePointer (ch), b.getReadPointer (ch), b.getNumSamples());
    }

    inline void reverse (juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            auto* d = b.getWritePointer (ch);
            std::reverse (d, d + b.getNumSamples());
        }
    }

    inline void amplify (juce::AudioBuffer<float>& b, float gainDb)
    {
        b.applyGain (juce::Decibels::decibelsToGain (gainDb, -200.0f));
    }

    /** shape: 0 = lineal, 1 = logaritmica (rapida), 2 = exponencial (lenta), 3 = coseno (S) */
    inline float fadeCurve (float t, int shape)
    {
        switch (shape)
        {
            case 1:  return std::sqrt (t);
            case 2:  return t * t;
            case 3:  return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
            default: return t;
        }
    }

    inline void fade (juce::AudioBuffer<float>& b, bool fadeIn, int shape)
    {
        const int n = b.getNumSamples();
        if (n <= 1)
            return;
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            auto* d = b.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float t = (float) i / (float) (n - 1);
                d[i] *= fadeCurve (fadeIn ? t : 1.0f - t, shape);
            }
        }
    }

    /** Normaliza al pico indicado (dB). 'independent' normaliza cada canal por separado. */
    inline void normalize (juce::AudioBuffer<float>& b, float targetDb, bool independent, bool removeDc)
    {
        const int n = b.getNumSamples();
        if (n == 0)
            return;
        if (removeDc)
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                auto* d = b.getWritePointer (ch);
                double sum = 0.0;
                for (int i = 0; i < n; ++i)
                    sum += d[i];
                juce::FloatVectorOperations::add (d, (float) (-sum / n), n);
            }

        const float target = juce::Decibels::decibelsToGain (targetDb);
        if (independent)
        {
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                const float pk = b.getMagnitude (ch, 0, n);
                if (pk > 1.0e-9f)
                    b.applyGain (ch, 0, n, target / pk);
            }
        }
        else
        {
            const float pk = b.getMagnitude (0, n);
            if (pk > 1.0e-9f)
                b.applyGain (target / pk);
        }
    }

    // ------------------------------------------------------------------ Generadores
    /** flavor: 0 seno, 1 triangulo, 2 cuadrada, 3 diente de sierra, 4 seno al cubo (inarmonico CEP) */
    inline void generateTone (juce::AudioBuffer<float>& b, double sr, double freqStart, double freqEnd, int flavor,
                              float amplitudeDb, double phaseDeg, bool logSweep, float stereoPhaseOffsetDeg)
    {
        const int n = b.getNumSamples();
        const float amp = juce::Decibels::decibelsToGain (amplitudeDb);
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            double phase = (phaseDeg + (ch > 0 ? stereoPhaseOffsetDeg : 0.0)) / 360.0;
            auto* d = b.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const double t = n > 1 ? (double) i / (n - 1) : 0.0;
                const double f = logSweep && freqStart > 0 && freqEnd > 0
                                     ? freqStart * std::pow (freqEnd / freqStart, t)
                                     : freqStart + (freqEnd - freqStart) * t;
                const double p = phase - std::floor (phase);
                double v;
                switch (flavor)
                {
                    case 1:  v = 1.0 - 4.0 * std::abs (p - 0.5); break;
                    case 2:  v = p < 0.5 ? 1.0 : -1.0; break;
                    case 3:  v = 2.0 * p - 1.0; break;
                    case 4:  { const double s = std::sin (juce::MathConstants<double>::twoPi * p); v = s * s * s; break; }
                    default: v = std::sin (juce::MathConstants<double>::twoPi * p); break;
                }
                d[i] = (float) v * amp;
                phase += f / sr;
            }
        }
    }

    /** colour: 0 blanco, 1 rosa, 2 marron (browniano) */
    inline void generateNoise (juce::AudioBuffer<float>& b, int colour, float amplitudeDb, bool independentChannels)
    {
        juce::Random rng;
        const float amp = juce::Decibels::decibelsToGain (amplitudeDb);
        const int n = b.getNumSamples();
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            if (! independentChannels && ch > 0)
            {
                b.copyFrom (ch, 0, b, 0, 0, n);
                continue;
            }
            auto* d = b.getWritePointer (ch);
            float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0, brown = 0;
            for (int i = 0; i < n; ++i)
            {
                const float w = rng.nextFloat() * 2.0f - 1.0f;
                float v = w;
                if (colour == 1)
                {
                    // Filtro rosa de Paul Kellet
                    b0 = 0.99886f * b0 + w * 0.0555179f;
                    b1 = 0.99332f * b1 + w * 0.0750759f;
                    b2 = 0.96900f * b2 + w * 0.1538520f;
                    b3 = 0.86650f * b3 + w * 0.3104856f;
                    b4 = 0.55000f * b4 + w * 0.5329522f;
                    b5 = -0.7616f * b5 - w * 0.0168980f;
                    v = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f) * 0.11f;
                    b6 = w * 0.115926f;
                }
                else if (colour == 2)
                {
                    brown = (brown + 0.02f * w) / 1.02f;
                    v = brown * 3.5f;
                }
                d[i] = juce::jlimit (-1.0f, 1.0f, v) * amp;
            }
        }
    }
}
