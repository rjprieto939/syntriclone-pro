#include "core/Processing.h"

namespace syntri
{
using namespace juce;

AudioBuffer<float> resampleBuffer (const AudioBuffer<float>& in, double fromRate, double toRate)
{
    if (std::abs (fromRate - toRate) < 0.01 || in.getNumSamples() == 0)
        return in;

    const double ratio = fromRate / toRate; // muestras de entrada por muestra de salida
    const int outLen = (int) std::ceil (in.getNumSamples() / ratio);
    AudioBuffer<float> src (in);

    if (toRate < fromRate)
    {
        // Filtro anti-alias: Butterworth de 8.o orden (4 secciones biquad)
        const double cutoff = toRate * 0.45;
        const double qs[] = { 0.5098, 0.6013, 0.9000, 2.5629 };
        for (int ch = 0; ch < src.getNumChannels(); ++ch)
            for (double q : qs)
            {
                IIRFilter f;
                f.setCoefficients (IIRCoefficients::makeLowPass (fromRate, cutoff, q));
                f.processSamples (src.getWritePointer (ch), src.getNumSamples());
            }
    }

    AudioBuffer<float> out (in.getNumChannels(), outLen);
    for (int ch = 0; ch < in.getNumChannels(); ++ch)
    {
        LagrangeInterpolator interp;
        // Rellenar con ceros al final para que el interpolador no lea fuera
        AudioBuffer<float> padded (1, src.getNumSamples() + 8);
        padded.clear();
        padded.copyFrom (0, 0, src, ch, 0, src.getNumSamples());
        interp.process (ratio, padded.getReadPointer (0), out.getWritePointer (ch), outLen);
    }
    return out;
}
}
