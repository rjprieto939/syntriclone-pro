#pragma once
#include <JuceHeader.h>

namespace syntri::theme
{
    // Colores de toda la aplicacion. No son constantes: los pone el tema elegido (boton COLORES) con setSkin().
    inline juce::Colour background   { 0xff0e121b };
    inline juce::Colour panel        { 0xff1b212e };
    inline juce::Colour panelLight   { 0xff2b3345 };
    inline juce::Colour bevelLight   { 0xff3d4860 };  // borde de los controles
    inline juce::Colour bevelDark    { 0xff0a0d14 };
    inline juce::Colour text         { 0xffdce6f2 };
    inline juce::Colour textDim      { 0xff93a1b7 };
    inline juce::Colour waveBg       { 0xff0c1018 };  // fondo de ondas, notas y listas
    inline juce::Colour wave         { 0xff37d3f5 };  // color principal (acento)
    inline juce::Colour waveDim      { 0xff2797b5 };
    inline juce::Colour hot          { 0xffff3d8b };  // segundo color: acentos, picos y seleccion
    inline juce::Colour grid         { 0xff1c2434 };
    inline juce::Colour gridStrong   { 0xff34405a };
    inline juce::Colour centerLine   { 0xff3f5a78 };
    inline juce::Colour selection    { 0x33ff3d8b };
    inline juce::Colour selWave      { 0xff9fd4f2 };  // onda dentro de la seleccion
    inline juce::Colour cursor       { 0xffffb03a };
    inline juce::Colour playhead     { 0xff37d3f5 };
    inline juce::Colour marker       { 0xffffb03a };
    inline juce::Colour lcdBg        { 0xff0d1119 };
    inline juce::Colour lcdText      { 0xff56e0ff };
    inline juce::Colour stepOn       { 0xff37d3f5 };
    inline juce::Colour stepAccent   { 0xffff3d8b };
    inline juce::Colour green        { 0xff3ee07a };
    inline juce::Colour amber        { 0xffffb03a };
    inline juce::Colour red          { 0xffff4d57 };
    inline juce::Colour violet       { 0xffa259ff };
    inline juce::Colour meterGreen   { 0xff37d3f5 };
    inline juce::Colour meterYellow  { 0xffffb03a };
    inline juce::Colour meterRed     { 0xffff3d8b };
    inline bool notesByPitch = false;                 // notas del rack: color del canal o por altura

    struct Skin { const char* name; juce::uint32 bg, panel, light, line, text, dim, field, accent, hot; };
    inline constexpr Skin skins[] = {
        { "Neon",        0xff0e121b, 0xff1b212e, 0xff2b3345, 0xff3d4860, 0xffdce6f2, 0xff93a1b7, 0xff0c1018, 0xff37d3f5, 0xffff3d8b },
        { "FL clasico",  0xff3a4147, 0xff4b535a, 0xff626b73, 0xff7a848d, 0xfff0f3f5, 0xffb4bdc5, 0xff2a3035, 0xffb4ec9c, 0xffff9a86 },
        { "Ambar MPC",   0xff14100b, 0xff241d14, 0xff382d1f, 0xff584830, 0xfff3e8d6, 0xffb09c7e, 0xff0f0b07, 0xffffb03a, 0xffff4d57 },
        { "Violeta",     0xff100c1a, 0xff1f1830, 0xff312648, 0xff4a3b6c, 0xffe8e0f6, 0xffa294bd, 0xff0c0915, 0xffb27aff, 0xff5b8cff },
        { "Riddim",      0xff0b120d, 0xff17221a, 0xff26362a, 0xff3a523f, 0xffe2f0e4, 0xff92aa97, 0xff08100a, 0xff3ee07a, 0xffffe14d },
        { "Original",    0xff2b333e, 0xff36404d, 0xff4a5563, 0xff6c7888, 0xffd8dde3, 0xff98a2ad, 0xff0a0d10, 0xff00ff66, 0xffff8c1a },
    };
    inline constexpr int numSkins = (int) (sizeof (skins) / sizeof (skins[0]));
    inline int skin = 0;

    inline void setSkin (int index)
    {
        using juce::Colour;
        skin = juce::jlimit (0, numSkins - 1, index);
        const auto& s = skins[skin];
        background = Colour (s.bg); panel = Colour (s.panel); panelLight = Colour (s.light); bevelLight = Colour (s.line); text = Colour (s.text); textDim = Colour (s.dim);
        bevelDark = background.darker (0.45f); waveBg = lcdBg = Colour (s.field); wave = playhead = Colour (s.accent); hot = Colour (s.hot);
        waveDim = wave.withMultipliedBrightness (0.68f); lcdText = wave.brighter (0.25f); grid = waveBg.interpolatedWith (bevelLight, 0.30f); gridStrong = waveBg.interpolatedWith (bevelLight, 0.75f);
        centerLine = waveBg.interpolatedWith (wave, 0.35f); selection = hot.withAlpha (0.22f); selWave = wave.interpolatedWith (juce::Colours::white, 0.55f);
        stepOn = wave; stepAccent = hot; meterGreen = wave; meterRed = hot;
    }

    /** Colores para canales, pads, pistas y patrones que no tienen uno propio. */
    inline juce::Colour palette (int i)
    {
        static const juce::uint32 c[] = { 0xffff4d57, 0xff37d3f5, 0xffa259ff, 0xffffb03a, 0xffff3d8b, 0xff5b7cff, 0xff3ee07a, 0xffffe14d,
                                          0xff2fd6b5, 0xffc08bff, 0xffff7ac0, 0xff5b9bff, 0xffa8e05f, 0xffff8a4a, 0xff9aa6b8, 0xffe0b080 };
        return juce::Colour (c[(size_t) ((i % 16 + 16) % 16)]);
    }

    inline juce::Font uiFont (float h = 13.0f, bool bold = false)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }

    inline juce::Font monoFont (float h = 13.0f, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h,
                                              bold ? juce::Font::bold : juce::Font::plain));
    }

    /** Borde fino de los controles (antes, el bisel 3D de Windows). Hundido = encendido o campo de datos. */
    inline void drawBevel (juce::Graphics& g, juce::Rectangle<int> r, bool sunken, int = 1)
    {
        g.setColour (sunken ? bevelLight.withMultipliedAlpha (0.6f) : bevelLight);
        g.drawRect (r);
    }

    /** Boton o casilla redondeada del diseno nuevo. */
    inline void drawPill (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour edge, bool on, bool hover = false, bool down = false)
    {
        const float c = juce::jmin (5.0f, r.getHeight() * 0.25f);
        r = r.reduced (0.5f);
        const auto a = on ? panel.interpolatedWith (edge, 0.32f) : panelLight.brighter (hover ? 0.12f : 0.02f), b = on ? panel.interpolatedWith (edge, 0.20f) : panelLight.interpolatedWith (panel, 0.6f);
        g.setGradientFill (juce::ColourGradient::vertical (down ? b : a, r.getY(), down ? a : b, r.getBottom()));
        g.fillRoundedRectangle (r, c);
        if (on) { g.setColour (edge.withAlpha (0.25f)); g.drawRoundedRectangle (r.reduced (1.0f), c, 2.0f); }
        g.setColour (edge.withMultipliedAlpha (on ? 1.0f : 0.8f));
        g.drawRoundedRectangle (r, c, 1.0f);
    }

    /** Marco de un grupo de controles, con su titulo. */
    inline void drawGroup (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (panel.interpolatedWith (background, 0.25f)); g.fillRoundedRectangle (r.toFloat(), 7.0f);
        g.setColour (bevelLight.withAlpha (0.7f)); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 7.0f, 1.0f);
        g.setColour (wave.interpolatedWith (text, 0.25f)); g.setFont (uiFont (10.0f, true).withExtraKerningFactor (0.1f));
        g.drawText (title, r.reduced (10, 3).withHeight (12), juce::Justification::centredLeft);
    }

    /** Panel grande: cabecera, borde y la linea luminosa de arriba. */
    inline void drawPanelTop (juce::Graphics& g, juce::Rectangle<int> r)
    {
        g.setGradientFill (juce::ColourGradient::vertical (panelLight.interpolatedWith (panel, 0.45f), (float) r.getY(), panel, (float) r.getBottom()));
        g.fillRect (r);
        g.setColour (bevelLight.withAlpha (0.6f)); g.fillRect (r.withTop (r.getBottom() - 1));
        const auto l = r.withHeight (2).withSizeKeepingCentre (r.getWidth() / 4, 2).withY (r.getY());
        g.setColour (wave); g.fillRect (l); g.setColour (wave.withAlpha (0.25f)); g.fillRect (l.translated (0, 2));
    }

    /** Bloque de pista (patron, audio o MIDI): fondo tenue, titulo y borde de su color. */
    inline void drawBlock (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float titleH, bool selected, bool muted)
    {
        const float k = muted ? 0.35f : 1.0f, rad = juce::jmin (5.0f, r.getWidth() * 0.3f);
        g.setColour (waveBg.interpolatedWith (c, 0.18f * k)); g.fillRoundedRectangle (r, rad);
        { juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (r.withHeight (titleH).getSmallestIntegerContainer()); g.setColour (waveBg.interpolatedWith (c, 0.5f * k)); g.fillRoundedRectangle (r, rad); }
        g.setColour (selected ? juce::Colours::white : c.withMultipliedAlpha (k)); g.drawRoundedRectangle (r.reduced (0.5f), rad, selected ? 2.0f : 1.0f);
    }
}
