#pragma once
#include <JuceHeader.h>

namespace syntri::theme
{
    // Paleta clasica (estilo Cool Edit Pro 2.1)
    inline const juce::Colour background   { 0xff2b333e };  // gris azulado de la ventana
    inline const juce::Colour panel        { 0xff36404d };
    inline const juce::Colour panelLight   { 0xff4a5563 };
    inline const juce::Colour bevelLight   { 0xff6c7888 };
    inline const juce::Colour bevelDark    { 0xff161b21 };
    inline const juce::Colour text         { 0xffd8dde3 };
    inline const juce::Colour textDim      { 0xff98a2ad };
    inline const juce::Colour waveBg       { 0xff000000 };  // fondo negro de la onda
    inline const juce::Colour wave         { 0xff00ff66 };  // verde fosforescente
    inline const juce::Colour waveDim      { 0xff00a844 };
    inline const juce::Colour grid         { 0xff0f3a22 };
    inline const juce::Colour gridStrong   { 0xff1c5c37 };
    inline const juce::Colour centerLine   { 0xff2a7a4a };
    inline const juce::Colour selection    { 0xffe8ecf0 };
    inline const juce::Colour selWave      { 0xff003a8c };  // onda dentro de la seleccion
    inline const juce::Colour cursor       { 0xffffe14d };
    inline const juce::Colour playhead     { 0xffff3b3b };
    inline const juce::Colour marker       { 0xffff9a2e };
    inline const juce::Colour lcdBg        { 0xff000000 };
    inline const juce::Colour lcdText      { 0xff00ff66 };
    inline const juce::Colour meterGreen   { 0xff00e05a };
    inline const juce::Colour meterYellow  { 0xffffe14d };
    inline const juce::Colour meterRed     { 0xffff3030 };

    inline juce::Font uiFont (float h = 13.0f, bool bold = false)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font monoFont (float h = 13.0f, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h,
                                              bold ? juce::Font::bold : juce::Font::plain));
    }

    // Biselado 3D clasico de Windows 9x
    inline void drawBevel (juce::Graphics& g, juce::Rectangle<int> r, bool sunken, int thickness = 1)
    {
        const auto tl = sunken ? bevelDark : bevelLight;
        const auto br = sunken ? bevelLight : bevelDark;
        for (int i = 0; i < thickness; ++i)
        {
            auto rr = r.reduced (i);
            g.setColour (tl);
            g.fillRect (rr.getX(), rr.getY(), rr.getWidth(), 1);
            g.fillRect (rr.getX(), rr.getY(), 1, rr.getHeight());
            g.setColour (br);
            g.fillRect (rr.getX(), rr.getBottom() - 1, rr.getWidth(), 1);
            g.fillRect (rr.getRight() - 1, rr.getY(), 1, rr.getHeight());
        }
    }
}
