#include "ui/HardwareLook.h"

namespace syntri::hw
{
using namespace juce;

namespace
{
    Font silkFont (float h, bool bold = true) { return Font (FontOptions ("Arial", h, bold ? Font::bold : Font::plain)).withExtraKerningFactor (0.06f); }
    Font monoFont (float h, bool bold = false) { return Font (FontOptions (Font::getDefaultMonospacedFontName(), h, bold ? Font::bold : Font::plain)); }

    // textura determinista (misma veta / cepillado en cada repintado)
    struct Rng { uint32 s; explicit Rng (uint32 seed) : s (seed * 2654435761u + 1u) {} float next() { s = s * 1664525u + 1013904223u; return (float) (s >> 8) / 16777216.0f; } };
}

Colour displayBack (DisplayType t)
{
    switch (t)
    {
        case DisplayType::lcdGreen: return Colour (0xff9fbf3a);
        case DisplayType::lcdAmber: return Colour (0xffd89a2a);
        case DisplayType::vfdBlue:  return Colour (0xff050d10);
        case DisplayType::ledRed:   return Colour (0xff160303);
        case DisplayType::lcdGrey:  return Colour (0xffb8c2b8);
        case DisplayType::lcdBlue:  return Colour (0xff1f5fa8);
    }
    return Colours::black;
}

Colour displayInk (DisplayType t)
{
    switch (t)
    {
        case DisplayType::lcdGreen: return Colour (0xff17230a);
        case DisplayType::lcdAmber: return Colour (0xff2a1300);
        case DisplayType::vfdBlue:  return Colour (0xff6ff3ff);
        case DisplayType::ledRed:   return Colour (0xffff3424);
        case DisplayType::lcdGrey:  return Colour (0xff1b2430);
        case DisplayType::lcdBlue:  return Colour (0xffe8f3ff);
    }
    return Colours::white;
}

Skin skinFor (const String& id)
{
    Skin s;
    s.brand = "XSTUDIO";
    if (id == "bass303")
    {
        s.model = "XB-303"; s.subtitle = "BASS LINE  -  estilo TB";
        s.panel = Colour (0xffc9c9c4); s.panel2 = Colour (0xffa9aaa6); s.silk = Colour (0xff1d1d1d); s.accent = Colour (0xffd8462b);
        s.knob = KnobStyle::blackSkirt; s.display = DisplayType::ledRed; s.finish = PanelFinish::brushedMetal; s.cheeks = Cheeks::none; s.sectionLine = Colour (0xff3a3a3a);
        s.faderCap = Colour (0xff2b2b2b);
    }
    else if (id == "fm4")
    {
        s.model = "FM-4"; s.subtitle = "DIGITAL FM SYNTHESIZER  -  4 OPERADORES";
        s.panel = Colour (0xff2a2622); s.panel2 = Colour (0xff1a1715); s.silk = Colour (0xffe8e0cf); s.accent = Colour (0xff3fb6a6);
        s.knob = KnobStyle::smallBlack; s.display = DisplayType::lcdGreen; s.finish = PanelFinish::plastic; s.cheeks = Cheeks::none; s.stripe = true;
        s.faderCap = Colour (0xff3a3a3a);
    }
    else if (id == "pluck")
    {
        s.model = "PLUCK"; s.subtitle = "MODELADO DE CUERDA";
        s.panel = Colour (0xff1f2326); s.panel2 = Colour (0xff121416); s.silk = Colour (0xffd5dde2); s.accent = Colour (0xff3fa8ff);
        s.knob = KnobStyle::silverCap; s.display = DisplayType::vfdBlue; s.finish = PanelFinish::darkMetal; s.cheeks = Cheeks::metal;
    }
    else if (id == "ws")
    {
        s.model = "WS-1"; s.subtitle = "MUSIC WORKSTATION";
        s.panel = Colour (0xff34383c); s.panel2 = Colour (0xff222528); s.silk = Colour (0xffe6e8ea); s.accent = Colour (0xff4fc3a1);
        s.knob = KnobStyle::silverCap; s.display = DisplayType::lcdGrey; s.finish = PanelFinish::plastic; s.cheeks = Cheeks::none; s.stripe = true;
    }
    else if (id == "la")
    {
        s.model = "LA-50"; s.subtitle = "LINEAR ARITHMETIC SYNTHESIZER  -  estilo D";
        s.panel = Colour (0xff3a3d42); s.panel2 = Colour (0xff26282c); s.silk = Colour (0xffe9ebee); s.accent = Colour (0xffe8443a);
        s.knob = KnobStyle::smallBlack; s.display = DisplayType::lcdGreen; s.finish = PanelFinish::plastic; s.cheeks = Cheeks::none; s.stripe = true;
        s.faderCap = Colour (0xff1b1b1b);
    }
    else if (id == "cs01")
    {
        s.model = "CS-01"; s.subtitle = "MONOPHONIC SYNTHESIZER  -  estilo";
        s.panel = Colour (0xffd9dadd); s.panel2 = Colour (0xffb9bcc2); s.silk = Colour (0xff1d2a52); s.accent = Colour (0xff2f5bd6);
        s.knob = KnobStyle::smallBlack; s.display = DisplayType::lcdAmber; s.finish = PanelFinish::plastic; s.cheeks = Cheeks::none; s.sectionLine = Colour (0xff2f5bd6);
        s.faderCap = Colour (0xff222222);
    }
    else if (id == "dm808")
    {
        s.model = "XR-808"; s.subtitle = "RHYTHM COMPOSER  -  estilo";
        s.panel = Colour (0xff3d3b38); s.panel2 = Colour (0xff2a2826); s.silk = Colour (0xffece4d2); s.accent = Colour (0xffef7d22);
        s.knob = KnobStyle::chickenHead; s.knobCap = Colour (0xfff2efe6); s.display = DisplayType::ledRed; s.finish = PanelFinish::paint; s.cheeks = Cheeks::none; s.stripe = true;
    }
    else if (id == "dm909")
    {
        s.model = "XR-909"; s.subtitle = "RHYTHM COMPOSER  -  estilo";
        s.panel = Colour (0xffbfc1c3); s.panel2 = Colour (0xff9a9c9f); s.silk = Colour (0xff1e1e1e); s.accent = Colour (0xffe8662c);
        s.knob = KnobStyle::blackSkirt; s.display = DisplayType::ledRed; s.finish = PanelFinish::brushedMetal; s.cheeks = Cheeks::none; s.sectionLine = Colour (0xff3d3d3d);
    }
    else if (id == "dm707")
    {
        s.model = "XR-707"; s.subtitle = "RHYTHM COMPOSER  -  estilo";
        s.panel = Colour (0xff2c2e31); s.panel2 = Colour (0xff1c1e20); s.silk = Colour (0xffe1e3e5); s.accent = Colour (0xff5aa0e6);
        s.knob = KnobStyle::smallBlack; s.display = DisplayType::lcdAmber; s.finish = PanelFinish::paint; s.cheeks = Cheeks::none; s.stripe = true;
        s.faderCap = Colour (0xffe6e6e6);
    }
    else if (id == "sfx")
    {
        s.model = "SFX BOX"; s.subtitle = "EFECTOS DE SONIDO SINTETIZADOS";
        s.panel = Colour (0xff23262b); s.panel2 = Colour (0xff121417); s.silk = Colour (0xfff1f1f1); s.accent = Colour (0xffffc21a);
        s.knob = KnobStyle::colouredCap; s.knobCap = Colour (0xffffc21a); s.display = DisplayType::vfdBlue; s.finish = PanelFinish::darkMetal; s.cheeks = Cheeks::metal; s.stripe = true;
    }
    else if (id == "fm6")
    {
        s.model = "FM-6"; s.subtitle = "6-OPERATOR FM";
        s.panel = Colour (0xff2b2d31); s.panel2 = Colour (0xff1c1d20); s.accent = Colour (0xffe0a030);
        s.knob = KnobStyle::silverCap; s.display = DisplayType::lcdGreen; s.finish = PanelFinish::darkMetal; s.cheeks = Cheeks::wood;
    }
    else if (id == "ob8")
    {
        s.model = "OB-8"; s.subtitle = "SINTE POLIFONICO DE 8 VOCES  -  estilo";
        s.panel = Colour (0xff151515); s.panel2 = Colour (0xff0b0b0b); s.silk = Colour (0xffe8e4d8); s.accent = Colour (0xff6fa8dc);
        s.knob = KnobStyle::blackSkirt; s.display = DisplayType::ledRed; s.finish = PanelFinish::paint; s.cheeks = Cheeks::wood;
    }
    else if (id == "polymemory")
    {
        s.model = "POLYMEMORY"; s.subtitle = "6 VOCES  -  18 OSCILADORES";
        s.panel = Colour (0xff2b2d2c); s.panel2 = Colour (0xff1a1b1a); s.silk = Colour (0xffe9e6da); s.accent = Colour (0xffff3b1f);
        s.knob = KnobStyle::silverCap; s.display = DisplayType::ledRed; s.finish = PanelFinish::paint; s.cheeks = Cheeks::wood;
    }
    else if (id == "latinws")
    {
        // workstation de los 2000: plata con pantalla azul retroiluminada grande
        s.model = "LX-8"; s.subtitle = "LATIN MUSIC WORKSTATION  -  WAVETABLE";
        s.panel = Colour (0xffb9bcc0); s.panel2 = Colour (0xff8d9196); s.silk = Colour (0xff15181c); s.accent = Colour (0xff2a6fd6);
        s.knob = KnobStyle::smallBlack; s.display = DisplayType::lcdBlue; s.finish = PanelFinish::brushedMetal; s.cheeks = Cheeks::metal; s.stripe = true;
        s.sectionLine = Colour (0xff30353b); s.faderCap = Colour (0xff1c1c1c); s.led = Colour (0xff2fa8ff);
    }
    else if (id == "channel")
    {
        // ventana de canal: gris metalico azulado, como los ajustes de canal de FL
        s.model = "CANAL"; s.subtitle = "";
        s.panel = Colour (0xff4b5259); s.panel2 = Colour (0xff353a40); s.silk = Colour (0xffe9edf1); s.accent = Colour (0xfff08a24);
        s.knob = KnobStyle::blackSkirt; s.display = DisplayType::vfdBlue; s.finish = PanelFinish::darkMetal; s.cheeks = Cheeks::none;
        s.faderCap = Colour (0xffd6d6d6);
    }
    else if (id == "mixer")
    {
        s.model = "CONSOLA"; s.subtitle = "";
        s.panel = Colour (0xff4a4f55); s.panel2 = Colour (0xff2c3035); s.silk = Colour (0xffeef0f2); s.accent = Colour (0xff4aa3ff);
        s.knob = KnobStyle::colouredCap; s.knobCap = Colour (0xff3a7bd5); s.display = DisplayType::vfdBlue; s.finish = PanelFinish::brushedMetal; s.cheeks = Cheeks::wood;
        s.faderCap = Colour (0xffdedede);
    }
    else
    {
        s.model = "ANALOG"; s.subtitle = "SINTETIZADOR";
        s.panel = Colour (0xff1d1d1f); s.panel2 = Colour (0xff111112); s.accent = Colour (0xffff8a2a);
        s.knob = KnobStyle::colouredCap; s.knobCap = Colour (0xffff8a2a); s.display = DisplayType::lcdGreen; s.finish = PanelFinish::paint; s.cheeks = Cheeks::wood;
    }
    return s;
}

// ============================================================================
void drawPanel (Graphics& g, Rectangle<int> r, const Skin& s)
{
    const auto rf = r.toFloat();
    g.setGradientFill (ColourGradient (s.panel.brighter (0.06f), rf.getX(), rf.getY(), s.panel2, rf.getX(), rf.getBottom(), false));
    g.fillRect (rf);
    Rng rng ((uint32) (r.getWidth() * 31 + r.getHeight()));
    switch (s.finish)
    {
        case PanelFinish::brushedMetal:
        case PanelFinish::darkMetal:
        {
            // cepillado horizontal: lineas finas de brillo variable
            const float strength = s.finish == PanelFinish::brushedMetal ? 0.10f : 0.05f;
            for (int y = r.getY(); y < r.getBottom(); ++y)
            {
                const float v = rng.next();
                g.setColour ((v > 0.5f ? Colours::white : Colours::black).withAlpha (strength * std::abs (v - 0.5f) * 2.0f));
                g.drawHorizontalLine (y, rf.getX(), rf.getRight());
            }
            break;
        }
        case PanelFinish::paint:
        {
            // pintura texturizada: motas finas
            const int n = r.getWidth() * r.getHeight() / 40;
            for (int i = 0; i < n; ++i)
            {
                g.setColour ((rng.next() > 0.5f ? Colours::white : Colours::black).withAlpha (0.05f));
                g.fillRect (rf.getX() + rng.next() * rf.getWidth(), rf.getY() + rng.next() * rf.getHeight(), 1.0f, 1.0f);
            }
            break;
        }
        case PanelFinish::plastic:
        {
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.07f), rf.getX(), rf.getY(), Colours::transparentWhite, rf.getX(), rf.getY() + rf.getHeight() * 0.4f, false));
            g.fillRect (rf);
            break;
        }
    }
    // bisel del borde del panel
    g.setColour (Colours::white.withAlpha (0.18f));
    g.drawHorizontalLine (r.getY(), rf.getX(), rf.getRight());
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawHorizontalLine (r.getBottom() - 1, rf.getX(), rf.getRight());
}

void drawCheek (Graphics& g, Rectangle<int> r, Cheeks c, const Skin&)
{
    const auto rf = r.toFloat();
    if (c == Cheeks::wood)
    {
        // madera (nogal) con veta
        g.setGradientFill (ColourGradient (Colour (0xff7a4a26), rf.getX(), 0, Colour (0xff4a2a14), rf.getRight(), 0, false));
        g.fillRect (rf);
        Rng rng ((uint32) r.getX() + 7u);
        for (int i = 0; i < 14; ++i)
        {
            Path grain;
            const float x0 = rf.getX() + rng.next() * rf.getWidth();
            grain.startNewSubPath (x0, rf.getY());
            for (float y = rf.getY(); y <= rf.getBottom(); y += 12.0f)
                grain.lineTo (x0 + std::sin (y * 0.021f + (float) i) * 2.5f + rng.next() * 0.8f, y);
            g.setColour ((rng.next() > 0.5f ? Colour (0xff2e1708) : Colour (0xffa46a3a)).withAlpha (0.25f + rng.next() * 0.25f));
            g.strokePath (grain, PathStrokeType (0.6f + rng.next()));
        }
        // nudos ocasionales
        g.setColour (Colour (0xff2e1708).withAlpha (0.35f));
        g.drawEllipse (rf.getCentreX() - 2.0f, rf.getY() + rf.getHeight() * 0.63f, 4.0f, 9.0f, 0.8f);
        // laca: brillo vertical
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.16f), rf.getX() + rf.getWidth() * 0.3f, 0, Colours::transparentWhite, rf.getRight(), 0, false));
        g.fillRect (rf);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawRect (rf, 1.0f);
    }
    else if (c == Cheeks::metal)
    {
        g.setGradientFill (ColourGradient (Colour (0xff5a5d62), rf.getX(), 0, Colour (0xff23252a), rf.getRight(), 0, false));
        g.fillRect (rf);
        for (float y : { rf.getY() + 14.0f, rf.getBottom() - 14.0f })
            drawScrew (g, { rf.getCentreX(), y }, 4.0f);
    }
}

void drawScrew (Graphics& g, Point<float> c, float r)
{
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - r + 1.0f, c.y - r + 1.5f, r * 2.0f, r * 2.0f);
    g.setGradientFill (ColourGradient (Colour (0xffe6e6e6), c.x - r, c.y - r, Colour (0xff6b6b6b), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (Colour (0xff3a3a3a));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.6f);
    // ranura en cruz (Phillips) algo girada
    const float a = 0.5f, l = r * 0.7f;
    g.setColour (Colour (0xff2b2b2b));
    g.drawLine (c.x - std::cos (a) * l, c.y - std::sin (a) * l, c.x + std::cos (a) * l, c.y + std::sin (a) * l, 1.2f);
    g.drawLine (c.x + std::sin (a) * l, c.y - std::cos (a) * l, c.x - std::sin (a) * l, c.y + std::cos (a) * l, 1.2f);
}

void drawSection (Graphics& g, Rectangle<int> r, const String& title, const Skin& s)
{
    auto rf = r.toFloat().reduced (2.0f);
    // fondo ligeramente distinto + linea serigrafiada
    g.setColour (Colours::black.withAlpha (0.10f));
    g.fillRoundedRectangle (rf, 3.0f);
    g.setColour (s.sectionLine.withAlpha (0.8f));
    g.drawRoundedRectangle (rf.withTrimmedTop (7.0f), 3.0f, 1.0f);
    auto f = silkFont (11.0f);
    const float tw = (float) GlyphArrangement::getStringWidthInt (f, title.toUpperCase()) + 14.0f;
    auto tr = Rectangle<float> (rf.getX() + 10.0f, rf.getY(), tw, 14.0f);
    // titulo en placa de color (como las serigrafias de los sintes de los 80)
    g.setColour (s.panel);
    g.fillRect (tr);
    g.setColour (s.accent);
    g.fillRoundedRectangle (tr.reduced (0, 1.0f), 2.0f);
    g.setColour (s.accent.getPerceivedBrightness() > 0.55f ? Colours::black : Colours::white);
    g.setFont (f);
    g.drawText (title.toUpperCase(), tr, Justification::centred);
}

void drawDisplay (Graphics& g, Rectangle<int> r, DisplayType t, const String& line1, const String& line2)
{
    auto rf = r.toFloat();
    // marco embutido
    g.setColour (Colours::black);
    g.fillRoundedRectangle (rf, 4.0f);
    g.setGradientFill (ColourGradient (Colour (0xff3c3c3c), rf.getX(), rf.getY(), Colour (0xff0a0a0a), rf.getX(), rf.getBottom(), false));
    g.drawRoundedRectangle (rf.reduced (1.0f), 4.0f, 2.0f);
    const float inset = jlimit (2.0f, 5.0f, rf.getHeight() * 0.14f);
    auto glass = rf.reduced (inset);
    const auto back = displayBack (t), ink = displayInk (t);
    const bool emissive = t == DisplayType::vfdBlue || t == DisplayType::ledRed;
    g.setGradientFill (ColourGradient (back.brighter (emissive ? 0.0f : 0.12f), glass.getX(), glass.getY(), back.darker (0.25f), glass.getX(), glass.getBottom(), false));
    g.fillRoundedRectangle (glass, 2.0f);
    // rejilla de pixeles
    g.setColour ((emissive ? Colours::white : Colours::black).withAlpha (emissive ? 0.025f : 0.05f));
    for (float x = glass.getX(); x < glass.getRight(); x += 3.0f) g.drawVerticalLine ((int) x, glass.getY(), glass.getBottom());
    for (float y = glass.getY(); y < glass.getBottom(); y += 3.0f) g.drawHorizontalLine ((int) y, glass.getX(), glass.getRight());
    // texto con sombra (LCD) o brillo (VFD/LED)
    auto text = glass.reduced (jmin (8.0f, glass.getWidth() * 0.06f), jmin (3.0f, glass.getHeight() * 0.08f));
    const bool two = line2.isNotEmpty();
    auto l1 = two ? text.removeFromTop (text.getHeight() * 0.55f) : text;
    auto draw = [&] (const String& s, Rectangle<float> a, float h, bool bold) {
        g.setFont (monoFont (h, bold));
        if (emissive)
        {
            g.setColour (ink.withAlpha (0.25f));
            for (auto d : { Point<float> (-1, 0), Point<float> (1, 0), Point<float> (0, -1), Point<float> (0, 1) })
                g.drawFittedText (s, a.translated (d.x, d.y).toNearestInt(), Justification::centredLeft, 1);
        }
        else
        {
            g.setColour (ink.withAlpha (0.18f));
            g.drawFittedText (s, a.translated (1.0f, 1.0f).toNearestInt(), Justification::centredLeft, 1);
        }
        g.setColour (ink);
        g.drawFittedText (s, a.toNearestInt(), Justification::centredLeft, 1);
    };
    draw (line1, l1, jmin (20.0f, l1.getHeight() * 0.85f), true);
    if (two) draw (line2, text, jmin (14.0f, text.getHeight() * 0.85f), false);
    // reflejo del cristal
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.16f), glass.getX(), glass.getY(), Colours::transparentWhite, glass.getX(), glass.getCentreY(), false));
    g.fillRoundedRectangle (glass.withHeight (glass.getHeight() * 0.5f), 2.0f);
}

void drawLogo (Graphics& g, Rectangle<int> r, const Skin& s)
{
    auto rf = r.toFloat();
    g.setColour (s.silk);
    g.setFont (silkFont (rf.getHeight() * 0.62f).withExtraKerningFactor (0.12f));
    const int bw = GlyphArrangement::getStringWidthInt (g.getCurrentFont(), s.model) + 18;
    g.drawText (s.model, rf.withWidth ((float) bw), Justification::centredLeft);
    auto rest = rf.withTrimmedLeft ((float) bw);
    if (s.stripe)
    {
        g.setColour (s.accent);
        g.fillRect (rest.getX(), rest.getCentreY() + rf.getHeight() * 0.22f, jmin (rest.getWidth(), 360.0f), 3.0f);
    }
    g.setColour (s.silk.withAlpha (0.85f));
    g.setFont (silkFont (10.5f));
    g.drawText (s.subtitle, rest.withHeight (rf.getHeight() * 0.6f).translated (0, rf.getHeight() * 0.05f), Justification::centredLeft);
    g.setColour (s.silk.withAlpha (0.55f));
    g.setFont (silkFont (8.5f, false));
    g.drawText (s.brand, rest.withTrimmedTop (rf.getHeight() * 0.62f), Justification::centredLeft);
}

void drawLedMeter (Graphics& g, Rectangle<int> r, float level, float hold, bool vertical)
{
    auto rf = r.toFloat();
    g.setColour (Colour (0xff050505));
    g.fillRoundedRectangle (rf, 2.0f);
    const int segs = jmax (6, (int) ((vertical ? rf.getHeight() : rf.getWidth()) / 5.0f));
    auto toDb = [] (float v) { return Decibels::gainToDecibels (v, -60.0f); };
    const float lv = jmap (toDb (level), -60.0f, 6.0f, 0.0f, 1.0f);
    const float hv = jmap (toDb (hold), -60.0f, 6.0f, 0.0f, 1.0f);
    for (int i = 0; i < segs; ++i)
    {
        const float pos = (i + 0.5f) / segs;
        const float db = jmap (pos, -60.0f, 6.0f);
        Colour c = db > 0.0f ? Colour (0xffff2a1a) : db > -9.0f ? Colour (0xffffc21a) : Colour (0xff2fe35a);
        const bool lit = pos <= lv || std::abs (pos - hv) < 0.5f / segs;
        Rectangle<float> seg = vertical ? Rectangle<float> (rf.getX() + 1.5f, rf.getBottom() - (i + 1) * rf.getHeight() / segs + 0.8f, rf.getWidth() - 3.0f, rf.getHeight() / segs - 1.6f)
                                        : Rectangle<float> (rf.getX() + i * rf.getWidth() / segs + 0.8f, rf.getY() + 1.5f, rf.getWidth() / segs - 1.6f, rf.getHeight() - 3.0f);
        g.setColour (lit ? c : c.withMultipliedBrightness (0.18f).withMultipliedSaturation (0.6f));
        g.fillRoundedRectangle (seg, 0.8f);
        if (lit) { g.setColour (c.withAlpha (0.25f)); g.fillRoundedRectangle (seg.expanded (1.0f), 1.0f); }
    }
}

// ============================================================================
Look::Look (Skin s) : skin (std::move (s))
{
    setColour (Label::textColourId, skin.silk);
    setColour (Slider::textBoxTextColourId, displayInk (skin.display));
    setColour (Slider::textBoxBackgroundColourId, displayBack (skin.display));
    setColour (Slider::textBoxOutlineColourId, Colours::black);
    setColour (ComboBox::textColourId, displayInk (skin.display));
    setColour (ComboBox::backgroundColourId, displayBack (skin.display));
    setColour (ComboBox::arrowColourId, displayInk (skin.display));
    setColour (PopupMenu::backgroundColourId, Colour (0xff202225));
    setColour (PopupMenu::textColourId, Colours::white);
    setColour (PopupMenu::highlightedBackgroundColourId, skin.accent);
    setColour (TooltipWindow::backgroundColourId, Colour (0xff202225));
}

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& sl)
{
    const Colour capOverride = sl.getProperties().contains ("capColour") ? Colour::fromString (sl.getProperties()["capColour"].toString()) : Colour();
    auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float d = jmin (area.getWidth(), area.getHeight()) - 10.0f;
    if (d < 8.0f) return;
    const auto c = area.getCentre();
    const float R = d * 0.5f;
    const float ang = a0 + pos * (a1 - a0);
    auto onCircle = [c] (float r, float a) { return Point<float> (c.x + std::sin (a) * r, c.y - std::cos (a) * r); };

    // escala serigrafiada: 11 marcas, las extremas mas largas, y numeros 0 / 10
    g.setColour (skin.silk.withAlpha (0.75f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * i / 10.0f;
        const bool major = i == 0 || i == 5 || i == 10;
        g.drawLine ({ onCircle (R + 2.0f, a), onCircle (R + (major ? 5.5f : 3.8f), a) }, major ? 1.3f : 0.9f);
    }
    // sombra proyectada
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - R + 1.5f, c.y - R + 3.0f, d, d);

    switch (skin.knob)
    {
        case KnobStyle::silverCap:
        {
            // aluminio torneado
            g.setGradientFill (ColourGradient (Colour (0xff2a2a2a), c.x, c.y - R, Colour (0xff0d0d0d), c.x, c.y + R, false));
            g.fillEllipse (c.x - R, c.y - R, d, d);
            const float r2 = R * 0.84f;
            g.setGradientFill (ColourGradient (Colour (0xfff2f2f2), c.x - r2, c.y - r2, Colour (0xff7d7f82), c.x + r2, c.y + r2, false));
            g.fillEllipse (c.x - r2, c.y - r2, r2 * 2.0f, r2 * 2.0f);
            for (float rr = r2 * 0.95f; rr > 2.0f; rr -= 1.6f)   // anillos del torneado
            {
                g.setColour ((((int) (rr * 3.0f)) % 2 ? Colours::white : Colours::black).withAlpha (0.06f));
                g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 0.8f);
            }
            g.setColour (Colour (0xff1a1a1a));
            g.drawLine ({ onCircle (r2 * 0.25f, ang), onCircle (r2 * 0.92f, ang) }, 2.2f);
            break;
        }
        case KnobStyle::chickenHead:
        {
            // "pico de pollo": cuerpo redondo con un puntero alargado que marca el valor
            Path p;
            p.addEllipse (-R * 0.52f, -R * 0.52f, R * 1.04f, R * 1.04f);
            Path bar;
            bar.startNewSubPath (-R * 0.34f, R * 0.30f);
            bar.lineTo (-R * 0.13f, -R * 0.93f);
            bar.quadraticTo (0.0f, -R * 1.04f, R * 0.13f, -R * 0.93f);
            bar.lineTo (R * 0.34f, R * 0.30f);
            bar.closeSubPath();
            p.addPath (bar);
            const auto tr = AffineTransform::rotation (ang).translated (c.x, c.y);
            g.setColour (Colours::black.withAlpha (0.4f));
            g.fillPath (p, tr.translated (1.5f, 3.0f));
            g.setGradientFill (ColourGradient (skin.knobCap.brighter (0.25f), c.x - R, c.y - R, skin.knobCap.darker (0.5f), c.x + R, c.y + R, false));
            g.fillPath (p, tr);
            g.setColour (Colours::black.withAlpha (0.55f));
            g.strokePath (p, PathStrokeType (0.9f), tr);
            g.setColour (Colours::white.withAlpha (0.35f));
            g.fillEllipse (c.x - R * 0.32f, c.y - R * 0.38f, R * 0.4f, R * 0.22f);
            g.setColour (Colour (0xff1a1a1a));
            g.drawLine ({ onCircle (R * 0.12f, ang), onCircle (R * 0.86f, ang) }, 1.8f);
            break;
        }
        default:
        {
            const bool small = skin.knob == KnobStyle::smallBlack;
            // faldon moleteado
            g.setGradientFill (ColourGradient (Colour (0xff4a4a4a), c.x, c.y - R, Colour (0xff050505), c.x, c.y + R, false));
            g.fillEllipse (c.x - R, c.y - R, d, d);
            const int teeth = small ? 24 : 36;
            for (int i = 0; i < teeth; ++i)
            {
                const float a = MathConstants<float>::twoPi * i / teeth;
                g.setColour (Colours::white.withAlpha (0.10f + 0.10f * std::max (0.0f, -std::cos (a + 0.8f))));
                g.drawLine ({ onCircle (R * 0.86f, a), onCircle (R * 0.99f, a) }, 0.8f);
            }
            // cara del faldon con raya indicadora
            const float rs = R * (small ? 0.84f : 0.80f);
            g.setGradientFill (ColourGradient (Colour (0xff353535), c.x - rs, c.y - rs, Colour (0xff0b0b0b), c.x + rs, c.y + rs, false));
            g.fillEllipse (c.x - rs, c.y - rs, rs * 2.0f, rs * 2.0f);
            // tapa
            const float rc = R * (small ? 0.5f : 0.55f);
            const Colour cap = ! capOverride.isTransparent() ? capOverride : skin.knob == KnobStyle::colouredCap ? skin.knobCap : Colour (0xff222222);
            g.setColour (Colours::black.withAlpha (0.6f));
            g.fillEllipse (c.x - rc - 0.5f, c.y - rc + 1.0f, rc * 2.0f + 1.0f, rc * 2.0f + 1.0f);
            g.setGradientFill (ColourGradient (cap.brighter (0.45f), c.x - rc, c.y - rc, cap.darker (0.5f), c.x + rc, c.y + rc, true));
            g.fillEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f);
            g.setColour (Colours::white.withAlpha (0.25f));   // brillo especular
            g.fillEllipse (c.x - rc * 0.6f, c.y - rc * 0.75f, rc * 0.9f, rc * 0.5f);
            // indicador
            g.setColour (Colours::white.withAlpha (0.95f));
            g.drawLine ({ onCircle (rc + 1.0f, ang), onCircle (R * 0.95f, ang) }, small ? 1.6f : 2.2f);
            break;
        }
    }
}

void Look::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle style, Slider& sl)
{
    const bool vertical = style == Slider::LinearVertical || style == Slider::LinearBarVertical;
    if (! vertical)
    {
        // fader horizontal (crossfader / paneo)
        const float cy = y + h * 0.5f;
        g.setColour (Colours::black);
        g.fillRoundedRectangle ((float) x, cy - 2.5f, (float) w, 5.0f, 2.5f);
        auto cap = Rectangle<float> (pos - 9.0f, cy - 11.0f, 18.0f, 22.0f);
        g.setColour (Colours::black.withAlpha (0.4f));
        g.fillRoundedRectangle (cap.translated (1.5f, 2.0f), 2.0f);
        g.setGradientFill (ColourGradient (skin.faderCap.brighter (0.3f), cap.getX(), 0, skin.faderCap.darker (0.4f), cap.getRight(), 0, false));
        g.fillRoundedRectangle (cap, 2.0f);
        g.setColour (Colours::white);
        g.drawVerticalLine ((int) pos, cap.getY() + 3, cap.getBottom() - 3);
        return;
    }
    const float cx = x + w * 0.5f;
    const float top = (float) y, bottom = (float) (y + h);
    // escala a ambos lados con numeros
    g.setColour (skin.silk.withAlpha (0.7f));
    const int marks = sl.getProperties().contains ("noScale") ? -1 : 10;
    for (int i = 0; i <= marks; ++i)
    {
        const float yy = top + (bottom - top) * i / marks;
        const float len = (i % 5 == 0) ? 7.0f : 4.0f;
        g.drawHorizontalLine ((int) yy, cx - 8.0f - len, cx - 8.0f);
        g.drawHorizontalLine ((int) yy, cx + 8.0f, cx + 8.0f + len);
    }
    if (w > 52 && ! sl.getProperties().contains ("noNumbers"))
    {
        g.setFont (silkFont (8.0f, false));
        for (int i = 0; i <= marks; i += 5)
            g.drawText (String (10 - i), (int) (cx - 34.0f), (int) (top + (bottom - top) * i / marks) - 5, 14, 10, Justification::centredRight);
    }
    // ranura embutida
    auto slot = Rectangle<float> (cx - 3.0f, top - 4.0f, 6.0f, bottom - top + 8.0f);
    g.setColour (Colour (0xff050505));
    g.fillRoundedRectangle (slot, 3.0f);
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawLine (slot.getRight(), slot.getY() + 2, slot.getRight(), slot.getBottom() - 2, 1.0f);
    // tapa del fader: base con sombra, cuerpo con estrias y linea central
    const float capW = jlimit (18.0f, 34.0f, w * 0.55f), capH = jlimit (22.0f, 34.0f, capW * 1.05f);
    auto cap = Rectangle<float> (cx - capW * 0.5f, pos - capH * 0.5f, capW, capH);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (cap.translated (2.0f, 4.0f), 3.0f);
    const auto base = sl.getProperties().contains ("capColour") ? Colour::fromString (sl.getProperties()["capColour"].toString()) : skin.faderCap;
    g.setGradientFill (ColourGradient (base.brighter (0.35f), cap.getX(), cap.getY(), base.darker (0.55f), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, 3.0f);
    // estrias de agarre
    for (float yy = cap.getY() + 4.0f; yy < cap.getBottom() - 3.0f; yy += 3.0f)
    {
        if (std::abs (yy - cap.getCentreY()) < 2.5f) continue;
        g.setColour (Colours::black.withAlpha (0.28f));
        g.drawHorizontalLine ((int) yy, cap.getX() + 2.0f, cap.getRight() - 2.0f);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.drawHorizontalLine ((int) yy + 1, cap.getX() + 2.0f, cap.getRight() - 2.0f);
    }
    g.setColour (base.getPerceivedBrightness() > 0.5f ? Colours::black : Colours::white);
    g.fillRect (cap.getX() + 1.5f, cap.getCentreY() - 1.0f, cap.getWidth() - 3.0f, 2.0f);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (cap, 3.0f, 0.8f);
}

void Look::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    const bool led = b.getProperties().contains ("hwLed");
    if (led)
    {
        // LED rojo encima del pulsador
        auto ledR = Rectangle<float> (r.getCentreX() - 4.0f, r.getY() + 1.0f, 8.0f, 8.0f);
        const bool on = b.getToggleState();
        if (on) { g.setColour (skin.led.withAlpha (0.35f)); g.fillEllipse (ledR.expanded (4.0f)); }
        g.setGradientFill (ColourGradient (on ? skin.led.brighter (0.6f) : skin.led.darker (0.85f), ledR.getCentreX() - 1, ledR.getY(),
                                           on ? skin.led : skin.led.darker (0.95f), ledR.getCentreX(), ledR.getBottom(), true));
        g.fillEllipse (ledR);
        g.setColour (Colours::black.withAlpha (0.7f));
        g.drawEllipse (ledR, 0.8f);
        r.removeFromTop (13.0f);
    }
    // pulsador de plastico con bisel
    const bool lit = ! led && b.getToggleState();
    const Colour litCol = b.getProperties().contains ("litColour") ? Colour::fromString (b.getProperties()["litColour"].toString()) : skin.accent;
    Colour face = lit ? litCol : Colour (0xffbfc0c2);
    if (skin.panel.getPerceivedBrightness() > 0.6f && ! lit) face = Colour (0xff3a3b3e);
    if (down) face = face.darker (0.25f);
    else if (over) face = face.brighter (0.08f);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.translated (0, 2.0f), 3.0f);
    g.setGradientFill (ColourGradient (face.brighter (0.25f), r.getX(), r.getY(), face.darker (0.3f), r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (down ? r.translated (0, 1.0f) : r, 3.0f);
    g.setColour (Colours::white.withAlpha (0.3f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 3, r.getRight() - 3);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 3.0f, 0.8f);
    if (lit) { g.setColour (litCol.withAlpha (0.35f)); g.drawRoundedRectangle (r.expanded (1.5f), 4.0f, 2.0f); }
}

void Look::drawButtonText (Graphics& g, TextButton& b, bool, bool down)
{
    auto r = b.getLocalBounds().reduced (3, 2);
    if (b.getProperties().contains ("hwLed")) r.removeFromTop (13);
    if (down) r.translate (0, 1);
    const bool lit = ! b.getProperties().contains ("hwLed") && b.getToggleState();
    const Colour litCol = b.getProperties().contains ("litColour") ? Colour::fromString (b.getProperties()["litColour"].toString()) : skin.accent;
    Colour face = lit ? litCol : Colour (0xffbfc0c2);
    if (skin.panel.getPerceivedBrightness() > 0.6f && ! lit) face = Colour (0xff3a3b3e);
    g.setColour (face.getPerceivedBrightness() > 0.55f ? Colours::black : Colours::white);
    g.setFont (silkFont (jmin (11.0f, r.getHeight() * 0.7f)));
    g.drawFittedText (b.getButtonText(), r, Justification::centred, 2, 0.7f);
}

void Look::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox&)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (Colours::black);
    g.fillRoundedRectangle (r, 3.0f);
    auto glass = r.reduced (2.0f);
    const auto back = displayBack (skin.display);
    g.setGradientFill (ColourGradient (back.brighter (0.08f), 0, glass.getY(), back.darker (0.2f), 0, glass.getBottom(), false));
    g.fillRoundedRectangle (glass, 2.0f);
    g.setColour (displayInk (skin.display));
    Path arrow;
    const float ax = r.getRight() - 12.0f, ay = r.getCentreY();
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.fillPath (arrow);
}

Font Look::getComboBoxFont (ComboBox& cb) { return monoFont (jmin (14.0f, cb.getHeight() * 0.62f), true); }

void Look::positionComboBoxText (ComboBox& cb, Label& l)
{
    l.setBounds (4, 1, cb.getWidth() - 22, cb.getHeight() - 2);
    l.setFont (getComboBoxFont (cb));
}

Label* Look::createSliderTextBox (Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (monoFont (11.0f, true));
    l->setJustificationType (Justification::centred);
    l->setColour (Label::textColourId, displayInk (skin.display));
    l->setColour (Label::backgroundColourId, displayBack (skin.display));
    l->setColour (Label::outlineColourId, Colours::black);
    return l;
}
}
