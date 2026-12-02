#include "seq/MpcEngine.h"
#include "core/Processing.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    // Compansion para el modo 12 bits no lineal: pasos finos cerca de cero y gruesos en picos.
    // La curva exacta del hardware no esta publicada: se aproxima con una ley mu suave (mu = 15),
    // que da un rango dinamico util mayor que 12 bits lineales, como describia Akai.
    constexpr float mu = 15.0f;
    inline float compress (float x)   { return std::copysign (std::log1p (mu * std::abs (x)) / std::log1p (mu), x); }
    inline float expand (float y)     { return std::copysign ((std::pow (1.0f + mu, std::abs (y)) - 1.0f) / mu, y); }
    // Saturacion de "codo suave": ganancia unidad por debajo del umbral, compresion tanh por encima
    inline float softClip (float x, float drive)
    {
        const float t = jlimit (0.3f, 1.0f, 1.0f - drive * 0.6f);
        const float a = std::abs (x);
        if (a <= t)
            return x;
        return std::copysign (t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t)), x);
    }
}

float quantizeSample (float x, const EngineSpec& s)
{
    if (s.bits >= 32)
        return x;
    x = jlimit (-1.0f, 1.0f, x);
    const float levels = (float) (1 << (s.bits - 1)); // 2048 en 12 bits, 32768 en 16 bits
    if (s.nonLinear)
    {
        const float c = std::round (compress (x) * (levels - 1.0f)) / (levels - 1.0f);
        return expand (c);
    }
    return jlimit (-levels, levels - 1.0f, std::round (x * levels)) / levels;
}

AudioBuffer<float> convertForEngine (const AudioBuffer<float>& src, double srcRate, const EngineSpec& s, float inputGainDb)
{
    AudioBuffer<float> b (src);
    const float g = Decibels::decibelsToGain (inputGainDb);
    // Previo de entrada: ganancia + saturacion suave antes del convertidor ("pegada")
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        auto* d = b.getWritePointer (ch);
        for (int i = 0; i < b.getNumSamples(); ++i)
            d[i] = softClip (d[i] * g, s.inputDrive);
    }
    if (s.sampleRate > 0.0)
    {
        // Filtro analogico de entrada antes del convertidor
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            IIRFilter f1, f2;
            const double fc = jmin (s.outputFilterHz, (float) (srcRate * 0.45));
            f1.setCoefficients (IIRCoefficients::makeLowPass (srcRate, fc, 0.54));
            f2.setCoefficients (IIRCoefficients::makeLowPass (srcRate, fc, 1.31));
            f1.processSamples (b.getWritePointer (ch), b.getNumSamples());
            f2.processSamples (b.getWritePointer (ch), b.getNumSamples());
        }
        b = resampleBuffer (b, srcRate, s.sampleRate);
    }
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        auto* d = b.getWritePointer (ch);
        for (int i = 0; i < b.getNumSamples(); ++i)
            d[i] = quantizeSample (d[i], s);
    }
    return b;
}

// ============================================================================
void VoiceFilter::setup (double sr, float cutoff, float resonance)
{
    // Filtro de estado variable (TPT) de 2 polos: 12 dB/oct, resonancia 0..1
    cutoff = jlimit (20.0f, (float) (sr * 0.45), cutoff);
    g = std::tan (MathConstants<float>::pi * cutoff / (float) sr);
    k = 2.0f - 1.95f * jlimit (0.0f, 1.0f, resonance);
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

float VoiceFilter::process (float x)
{
    const float v3 = x - ic2;
    const float v1 = a1 * ic1 + a2 * v3;
    const float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    return v2; // salida paso bajo
}

// ============================================================================
void OutputStage::prepare (double rate, const EngineSpec& s)
{
    active = s.outputFilterHz > 0.0f;
    drive = s.inputDrive * 0.5f;
    if (! active)
        return;
    const double fc = jmin ((double) s.outputFilterHz, rate * 0.45);
    for (int ch = 0; ch < 2; ++ch)
    {
        lp[(size_t) ch * 2].setCoefficients (IIRCoefficients::makeLowPass (rate, fc, 0.54));
        lp[(size_t) ch * 2 + 1].setCoefficients (IIRCoefficients::makeLowPass (rate, fc, 1.31));
        lp[(size_t) ch * 2].reset();
        lp[(size_t) ch * 2 + 1].reset();
    }
}

void OutputStage::process (AudioBuffer<float>& b, int start, int n)
{
    if (! active)
        return;
    for (int ch = 0; ch < jmin (2, b.getNumChannels()); ++ch)
    {
        float* d = b.getWritePointer (ch) + start;
        lp[(size_t) ch * 2].processSamples (d, n);
        lp[(size_t) ch * 2 + 1].processSamples (d, n);
        if (drive > 0.0f)
            for (int i = 0; i < n; ++i)
                d[i] = softClip (d[i], drive);
    }
}
}
