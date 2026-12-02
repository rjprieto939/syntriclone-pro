#pragma once
#include "core/WaveDocument.h"

namespace syntri
{
    /** Renderiza la vista espectral (FFT/STFT) con la paleta clasica
        negro -> azul -> rojo -> amarillo -> blanco. */
    class SpectralRenderer
    {
    public:
        SpectralRenderer();

        juce::Image render (const WaveDocument& doc, int channel, double viewStart, double samplesPerPixel,
                            int width, int height);

        static juce::Colour paletteAt (float v);
        void setFftOrder (int order);
        void setDynamicRangeDb (float db) { rangeDb = db; invalidate(); }
        void invalidate() { cache.clear(); }

    private:
        int fftOrder = 11;
        std::unique_ptr<juce::dsp::FFT> fft;
        std::vector<float> window, work;
        std::array<juce::Colour, 256> lut;
        float rangeDb = 110.0f;

        struct Entry
        {
            juce::uint32 version = 0;
            int channel = -1, width = 0, height = 0;
            double start = -1.0, spp = 0.0;
            juce::Image image;
        };
        std::vector<Entry> cache;
    };
}
