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
EngineColour getColour (EngineModel m)
{
    EngineColour c;
    switch (m)
    {
        case EngineModel::sp1200:
            c = { true, 12, 110.0f, 2.5f, 9000.0f, -2.0f, 0.45f, 0.30f, -78.0f,
                  "SP-1200: DAC de 12 bits a 26,04 kHz sin interpolar (crujido y aliasing), graves gruesos, agudos recortados, ruido de fondo" };
            break;
        case EngineModel::model60:
            c = { true, 16, 90.0f, 2.0f, 10000.0f, -1.0f, 0.35f, 0.25f, -84.0f,
                  "MPC60: convertidor de 40 kHz, salida analogica calida con graves redondos y ligera saturacion" };
            break;
        case EngineModel::model3000:
            c = { false, 16, 80.0f, 1.2f, 12000.0f, -0.5f, 0.22f, 0.18f, -92.0f,
                  "MPC3000: 16 bits limpios con etapa de salida calida y pegada en los graves" };
            break;
        case EngineModel::asr10:
            c = { false, 16, 120.0f, 1.0f, 7000.0f, 0.8f, 0.25f, 0.12f, -88.0f,
                  "ASR-10: medios presentes con un brillo algo granulado y leve saturacion" };
            break;
        case EngineModel::m1:
            c = { false, 16, 150.0f, 0.5f, 6000.0f, -1.5f, 0.15f, 0.08f, -86.0f,
                  "M1: PCM de los 80, agudos suaves y algo apagados, sonido compacto" };
            break;
        case EngineModel::triton:
            c = { false, 32, 100.0f, 0.3f, 10000.0f, 0.8f, 0.08f, 0.04f, -98.0f,
                  "Triton: salida limpia y brillante, con un ligero realce de agudos" };
            break;
        default:
            c.description = "Moderno: sin coloracion";
            break;
    }
    return c;
}

void OutputStage::prepare (double r, const EngineSpec& s)
{
    rate = r;
    spec = s;
    colour = getColour (s.model);
    active = s.outputFilterHz > 0.0f;
    drive = s.inputDrive * 0.5f;
    holdStep = (s.sampleRate > 0.0 && s.sampleRate < r) ? s.sampleRate / r : 1.0;
    holdPhase = { 1.0, 1.0 };
    held = {}; dcX = {}; dcY = {}; env = {};
    dcCoef = (float) std::exp (-2.0 * MathConstants<double>::pi * 12.0 / r);
    for (int ch = 0; ch < 2; ++ch)
    {
        shelves[(size_t) ch * 2].setCoefficients (IIRCoefficients::makeLowShelf (r, colour.lowShelfHz, 0.7, Decibels::decibelsToGain (colour.lowShelfDb)));
        shelves[(size_t) ch * 2 + 1].setCoefficients (IIRCoefficients::makeHighShelf (r, jmin ((double) colour.highShelfHz, r * 0.4), 0.7,
                                                                                         Decibels::decibelsToGain (colour.highShelfDb)));
        shelves[(size_t) ch * 2].reset();
        shelves[(size_t) ch * 2 + 1].reset();
    }
    if (! active)
        return;
    const double fc = jmin ((double) s.outputFilterHz, r * 0.45);
    for (int ch = 0; ch < 2; ++ch)
    {
        lp[(size_t) ch * 2].setCoefficients (IIRCoefficients::makeLowPass (r, fc, 0.54));
        lp[(size_t) ch * 2 + 1].setCoefficients (IIRCoefficients::makeLowPass (r, fc, 1.31));
        lp[(size_t) ch * 2].reset();
        lp[(size_t) ch * 2 + 1].reset();
    }
}

void OutputStage::process (AudioBuffer<float>& b, int start, int n)
{
    if (! active)
        return;
    const float a = amount;
    const bool coloured = a > 0.0f && spec.model != EngineModel::modern;
    const float noiseGain = Decibels::decibelsToGain (colour.noiseDb) * a;
    const float sat = colour.saturation * a, asym = colour.asymmetry;
    const float g = 1.0f + sat * 1.2f, norm = 1.0f / g; // ganancia unidad en senales pequenas
    EngineSpec dac = spec;
    dac.bits = colour.dacBits;
    dac.nonLinear = false;
    for (int ch = 0; ch < jmin (2, b.getNumChannels()); ++ch)
    {
        float* d = b.getWritePointer (ch) + start;
        if (coloured)
        {
            // 1) Convertidor de salida: retencion de orden cero a la frecuencia del motor y bits del DAC
            if (colour.zeroOrderHold && holdStep < 1.0)
            {
                auto& ph = holdPhase[(size_t) ch];
                auto& h = held[(size_t) ch];
                for (int i = 0; i < n; ++i)
                {
                    ph += holdStep;
                    if (ph >= 1.0) { ph -= 1.0; h = quantizeSample (d[i], dac); }
                    d[i] += (h - d[i]) * a;
                }
            }
            else if (colour.dacBits < 32)
                for (int i = 0; i < n; ++i)
                    d[i] += (quantizeSample (d[i], dac) - d[i]) * a;
            // 2) Curvas de la etapa analogica
            if (a >= 0.999f)
            {
                shelves[(size_t) ch * 2].processSamples (d, n);
                shelves[(size_t) ch * 2 + 1].processSamples (d, n);
            }
            else
            {
                HeapBlock<float> wet ((size_t) n);
                FloatVectorOperations::copy (wet.get(), d, n);
                shelves[(size_t) ch * 2].processSamples (wet.get(), n);
                shelves[(size_t) ch * 2 + 1].processSamples (wet.get(), n);
                for (int i = 0; i < n; ++i) d[i] += (wet[(size_t) i] - d[i]) * a;
            }
            // 3) Saturacion asimetrica (armonicos pares) + bloqueo de continua + ruido de fondo
            auto& x1 = dcX[(size_t) ch];
            auto& y1 = dcY[(size_t) ch];
            auto& e = env[(size_t) ch];
            for (int i = 0; i < n; ++i)
            {
                float x = d[i];
                if (sat > 0.0f)
                {
                    const float xs = x + asym * sat * x * x;
                    x = std::tanh (g * xs) * norm;
                    const float y = x - x1 + dcCoef * y1; // DC blocker
                    x1 = x;
                    y1 = y;
                    x = y;
                }
                e = jmax (std::abs (x), e * 0.9997f);
                if (noiseGain > 0.0f)
                    x += (noise.nextFloat() * 2.0f - 1.0f) * noiseGain * jmin (1.0f, e * 30.0f);
                d[i] = x;
            }
        }
        lp[(size_t) ch * 2].processSamples (d, n);
        lp[(size_t) ch * 2 + 1].processSamples (d, n);
        if (drive > 0.0f)
            for (int i = 0; i < n; ++i)
                d[i] = softClip (d[i], drive);
    }
}
}
