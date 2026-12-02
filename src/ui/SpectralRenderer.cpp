#include "ui/SpectralRenderer.h"

namespace syntri
{
using namespace juce;

SpectralRenderer::SpectralRenderer()
{
    for (int i = 0; i < 256; ++i)
        lut[(size_t) i] = paletteAt ((float) i / 255.0f);
    setFftOrder (11);
}

void SpectralRenderer::setFftOrder (int order)
{
    fftOrder = jlimit (8, 14, order);
    fft = std::make_unique<dsp::FFT> (fftOrder);
    const int n = 1 << fftOrder;
    window.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) (n - 1));
    work.assign ((size_t) n * 2, 0.0f);
    invalidate();
}

Colour SpectralRenderer::paletteAt (float v)
{
    v = jlimit (0.0f, 1.0f, v);
    struct Stop { float p; uint32 c; };
    static const Stop stops[] = { { 0.00f, 0xff000000 }, { 0.25f, 0xff0018a0 }, { 0.50f, 0xffd01020 },
                                  { 0.75f, 0xffffd820 }, { 1.00f, 0xffffffff } };
    for (int i = 0; i < 4; ++i)
        if (v <= stops[i + 1].p)
        {
            const float t = (v - stops[i].p) / (stops[i + 1].p - stops[i].p);
            return Colour (stops[i].c).interpolatedWith (Colour (stops[i + 1].c), t);
        }
    return Colours::white;
}

Image SpectralRenderer::render (const WaveDocument& doc, int channel, double viewStart, double spp, int width, int height)
{
    if (width <= 0 || height <= 0)
        return {};

    for (auto& e : cache)
        if (e.version == doc.getDataVersion() && e.channel == channel && e.width == width && e.height == height
            && std::abs (e.start - viewStart) < 0.5 && std::abs (e.spp - spp) < 1.0e-9)
            return e.image;

    Image img (Image::RGB, width, height, false);
    Image::BitmapData bd (img, Image::BitmapData::writeOnly);

    const int n = 1 << fftOrder;
    const int bins = n / 2;
    const auto& buf = doc.getBuffer();
    const int len = buf.getNumSamples();
    const float* data = (len > 0 && channel < buf.getNumChannels()) ? buf.getReadPointer (channel) : nullptr;
    const float norm = 2.0f / (float) n * 2.0f; // compensa la ventana de Hann

    for (int x = 0; x < width; ++x)
    {
        const auto centre = (int64) (viewStart + (x + 0.5) * spp);
        std::fill (work.begin(), work.end(), 0.0f);
        bool any = false;
        if (data != nullptr && centre >= 0 && centre < len)
        {
            const auto first = centre - n / 2;
            for (int i = 0; i < n; ++i)
            {
                const auto p = first + i;
                if (p >= 0 && p < len)
                {
                    work[(size_t) i] = data[p] * window[(size_t) i];
                    any = true;
                }
            }
        }

        if (any)
            fft->performFrequencyOnlyForwardTransform (work.data(), true);

        for (int y = 0; y < height; ++y)
        {
            float v = 0.0f;
            if (any)
            {
                const int b0 = (int) ((1.0 - (double) (y + 1) / height) * bins);
                const int b1 = jmax (b0 + 1, (int) ((1.0 - (double) y / height) * bins));
                float mag = 0.0f;
                for (int b = jlimit (0, bins - 1, b0); b < jmin (bins, b1); ++b)
                    mag = jmax (mag, work[(size_t) b]);
                const float db = Decibels::gainToDecibels (mag * norm, -200.0f);
                v = std::pow (jlimit (0.0f, 1.0f, (db + rangeDb) / rangeDb), 1.6f);
            }
            bd.setPixelColour (x, y, lut[(size_t) (v * 255.0f)]);
        }
    }

    if (cache.size() > 4)
        cache.erase (cache.begin());
    cache.push_back ({ doc.getDataVersion(), channel, width, height, viewStart, spp, img });
    return img;
}
}
