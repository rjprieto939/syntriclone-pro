#include "PMPanel.h"

namespace pm
{
using namespace juce;

namespace
{
    const Colour panelCol (0xff2b2d2c), panelEdge (0xff1a1b1a), silk (0xffe9e6da), silkDim (0xffb9b6aa), alu (0xffc9cac6);
    Font bold (float h) { return Font (FontOptions (h, Font::bold)); }
    void label (Graphics& g, const String& t, Rectangle<float> r, float h, bool b = true, Justification j = Justification::centred)
    {
        g.setFont ((b ? bold (h) : Font (FontOptions (h))).withExtraKerningFactor (0.06f));
        g.drawFittedText (t, r.toNearestInt(), j, 2, 0.8f);
    }
    // modulos del panel (x0, x1)
    const float panelTop = 34, panelBot = 336;
    struct Mod { float x0, x1; const char* title; };
    const Mod mods[] = {
        { 46, 250, "" }, { 254, 420, "SYSTEM CONTROLLER" }, { 424, 500, "PERFORMANCE" }, { 504, 790, "MODULATION" },
        { 794, 1180, "OSCILLATORS" }, { 1184, 1250, "MIXER" }, { 1254, 1580, "VOLTAGE CONTROLLED FILTER" }, { 1584, 1660, "OUTPUTS" },
    };
}

// ============================================================================ construccion
Panel::Panel (Host& h) : host (h)
{
    setSize (baseW, baseH);
    setWantsKeyboardFocus (true);
    build();
    startTimerHz (20);
}

Panel::~Panel() { stopTimer(); }

void Panel::add (Kind k, const char* param, float x, float y, const char* lab, float r, int bitMask)
{
    Ctl c; c.kind = k; c.param = paramIndex (param); c.c = { x, y }; c.r = r; c.label = lab; c.bitMask = bitMask;
    jassert (c.param >= 0);
    ctls.push_back (c);
}

void Panel::addAction (const char* action, float x, float y, const char* lab, float r)
{
    Ctl c; c.kind = action[0] == 'k' ? key : Kind::action; c.action = action; c.c = { x, y }; c.r = r; c.label = lab;
    ctls.push_back (c);
}

void Panel::build()
{
    const float ks = 14;   // perillas pequenas
    // ---- controladores (izquierda)
    addAction ("autotune", 76, 92, "AUTO TUNE");
    add (knob, "glide", 212, 92, "GLIDE", 17);
    add (toggle, "kbMode", 70, 162, "MONO");
    add (cycle, "priority", 112, 162, "PRIORITY");
    add (toggle, "trigger", 154, 162, "MULTI TRIG");
    add (knob, "monoVoices", 212, 162, "MONO\nVOICES", ks);
    add (toggle, "glideOn", 70, 232, "GLIDE ON");
    add (toggle, "hold", 112, 232, "HOLD");
    add (toggle, "arpLatch", 154, 232, "AUTO HOLD");
    add (knob, "unisonDetune", 212, 232, "UNISON\nDETUNE", ks);
    add (cycle, "arpMode", 70, 302, "ARPEG-\nGIATOR");
    add (toggle, "arpSync", 112, 302, "ARP SYNC");
    add (cycle, "arpOctaves", 154, 302, "ARP RANGE");
    add (knob, "arpRate", 212, 302, "ARP\nRATE", ks);
    // ---- System Controller: teclado numerico
    const char* keys[5][4] = { { "1", "2", "3", "A" }, { "4", "5", "6", "B" }, { "7", "8", "9", "C" }, { "0", "STO", "BNK", "D" }, { "ENT", "", "", "" } };
    const char* acts[5][4] = { { "k1", "k2", "k3", "kA" }, { "k4", "k5", "k6", "kB" }, { "k7", "k8", "k9", "kC" }, { "k0", "kSTO", "kBNK", "kD" }, { "kENT", "", "", "" } };
    for (int r = 0; r < 5; ++r)
        for (int c = 0; c < 4; ++c)
            if (String (acts[r][c]).isNotEmpty()) addAction (acts[r][c], 286.0f + c * 34.0f, 184.0f + r * 30.0f, keys[r][c], 12);
    // ---- performance
    add (knob, "drift", 462, 100, "ANALOG\nDRIFT", 16);
    add (knob, "bendRange", 462, 182, "BEND\nRANGE", 16);
    add (knob, "lfoDelay", 462, 264, "LFO\nDELAY", 16);
    // ---- modulation: LFO
    add (knob, "lfoRate", 534, 112, "RATE", 17);
    add (knob, "lfoAmount", 534, 182, "AMOUNT", 15);
    add (bit, "lfoWave", 584, 104, "TRI", 9, 0);
    add (bit, "lfoWave", 616, 104, "SAW", 9, 1);
    add (bit, "lfoWave", 648, 104, "RAMP", 9, 2);
    add (bit, "lfoWave", 680, 104, "SQR", 9, 3);
    add (bit, "lfoWave", 712, 104, "S & H", 9, 4);
    add (toggle, "lfoSync", 746, 104, "SYNC", 9);
    add (toggle, "lfoWheel", 776, 104, "MOD\nWHEEL", 9);
    const char* lfoDest[7] = { "lfoOsc1", "lfoOsc2", "lfoOsc3", "lfoPw1", "lfoPw2", "lfoPw3", "lfoFilter" };
    const char* lfoLab[7] = { "OSC 1", "OSC 2", "OSC 3", "PW 1", "PW 2", "PW 3", "FILTER" };
    for (int i = 0; i < 7; ++i) add (toggle, lfoDest[i], 584.0f + i * 32.0f, 170, lfoLab[i], 9);
    // ---- modulation: Voice Modulation
    add (knob, "vmOsc3", 540, 286, "OSC 3\nAMOUNT", 17);
    add (knob, "vmFenv", 602, 286, "FILTER\nCONTOUR", 17);
    const char* vmDest[6] = { "vmOsc1", "vmOsc2", "vmPw1", "vmPw2", "vmFilter", "vmInvert" };
    const char* vmLab[6] = { "OSC 1", "OSC 2", "PW 1", "PW 2", "FILT", "INV" };
    for (int i = 0; i < 6; ++i) add (toggle, vmDest[i], 648.0f + i * 27.0f, 290, vmLab[i], 9);
    // ---- osciladores
    for (int o = 0; o < 3; ++o)
    {
        const float y = 100.0f + o * 90.0f;
        const String p = "o" + String (o + 1);
        const char* oct[4] = { "16'", "8'", "4'", "2'" };
        for (int i = 0; i < 4; ++i) add (bit, (p + "Oct").toRawUTF8(), 822.0f + i * 27.0f, y, oct[i], 9, i);
        if (o == 1) add (toggle, "o2Sync", 940, y, "SYNC\n2>1", 9);
        if (o == 2) { add (toggle, "o3Low", 930, y, "LOW\nFREQ", 9); add (toggle, "o3KbOff", 958, y, "KB\nOFF", 9); }
        if (o > 0) add (knob, (p + "Freq").toRawUTF8(), 1024, y, "FREQUENCY", 17);
        add (knob, (p + "Pw").toRawUTF8(), 1084, y, "PULSE\nWIDTH", 15);
        add (toggle, (p + "Saw").toRawUTF8(), 1118, y, "SAW", 9);
        add (toggle, (p + "Tri").toRawUTF8(), 1142, y, "TRI", 9);
        add (toggle, (p + "Pulse").toRawUTF8(), 1166, y, "PULSE", 9);
    }
    // ---- mezclador
    add (knob, "mix1", 1217, 88, "OSC 1", 15);
    add (knob, "mix2", 1217, 150, "OSC 2", 15);
    add (knob, "mix3", 1217, 212, "OSC 3", 15);
    add (knob, "mixNoise", 1217, 274, "NOISE", 15);
    add (toggle, "noiseColor", 1217, 318, "", 7);
    // ---- filtro y amplificador
    add (bit, "kbTrack", 1278, 100, "KB\n1/3", 9, 1);
    add (bit, "kbTrack", 1310, 100, "KB\n2/3", 9, 2);
    add (knob, "cutoff", 1376, 100, "CUTOFF", 19);
    add (knob, "emphasis", 1446, 100, "EMPHASIS", 17);
    add (knob, "fContour", 1512, 100, "CONTOUR\nAMOUNT", 17);
    add (toggle, "bassComp", 1562, 100, "BASS\nCOMP", 9);
    const char* adsr[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
    const char* fIds[4] = { "fA", "fD", "fS", "fR" };
    const char* aIds[4] = { "aA", "aD", "aS", "aR" };
    for (int i = 0; i < 4; ++i)
    {
        add (knob, fIds[i], 1300.0f + i * 70.0f, 178, adsr[i], 16);
        add (knob, aIds[i], 1300.0f + i * 70.0f, 290, adsr[i], 16);
    }
    add (toggle, "kbFollow", 1300, 232, "KB\nFOLLOW", 8);
    add (toggle, "returnZero", 1370, 232, "RETURN\nTO ZERO", 8);
    add (toggle, "unconditional", 1440, 232, "UNCOND.", 8);
    add (toggle, "release", 1510, 232, "RELEASE", 8);
    // ---- salidas
    add (knob, "master", 1622, 100, "MASTER\nVOLUME", 17);
    add (knob, "progVolume", 1622, 186, "PROGRAM.\nVOLUME", 17);
    add (toggle, "oversampling", 1622, 276, "4X\nQUALITY", 9);
    // ---- ruedas: botones de octava del teclado
    addAction ("octDown", 116, 438, "-", 9);
    addAction ("octUp", 156, 438, "+", 9);
}

// ============================================================================ estado
float Panel::norm (const Ctl& c) const
{
    const auto& s = paramSpecs()[(size_t) c.param];
    return jlimit (0.0f, 1.0f, (host.getReal (c.param) - s.min) / jmax (1.0e-6f, s.max - s.min));
}

bool Panel::lit (const Ctl& c) const
{
    if (c.kind == action || c.kind == key) return false;
    const float v = host.getReal (c.param);
    if (c.kind == bit)
    {
        if (paramSpecs()[(size_t) c.param].id == "kbTrack") return (((int) std::round (v)) & c.bitMask) != 0;
        return (int) std::round (v) == c.bitMask;
    }
    return v > 0.5f;
}

String Panel::valueText (const Ctl& c) const
{
    if (c.param < 0) return {};
    const auto& s = paramSpecs()[(size_t) c.param];
    const float v = host.getReal (c.param);
    if (s.isChoice()) return s.name + ": " + s.choices[jlimit (0, s.choices.size() - 1, (int) std::round (v))];
    if (s.id == "cutoff") { const float hz = 20.0f * std::pow (1000.0f, v / 10.0f); return "Cutoff: " + (hz < 1000 ? String (roundToInt (hz)) + " Hz" : String (hz / 1000.0f, 2) + " kHz"); }
    static const StringArray times { "fA", "fD", "fR", "aA", "aD", "aR", "glide", "lfoDelay" };
    if (times.contains (s.id))
    {
        const double t = 0.001 * std::pow (10000.0, v / 10.0);
        return s.name + ": " + (t < 1.0 ? String (roundToInt (t * 1000)) + " ms" : String (t, 2) + " s");
    }
    if (s.id == "lfoRate") return host.getReal (paramIndex ("lfoSync")) > 0.5f ? s.name + ": sync" : s.name + ": " + String (0.05 * std::pow (1000.0, v / 10.0), 2) + " Hz";
    if (s.id == "monoVoices") return s.name + ": " + String (roundToInt (v));
    if (s.unit == "st") return s.name + ": " + (v > 0 ? "+" : "") + String (v, 2) + " st";
    return s.name + ": " + String (v, 1);
}

// ============================================================================ dibujo
void Panel::drawWood (Graphics& g, Rectangle<float> r, bool vertical) const
{
    g.setGradientFill (vertical ? ColourGradient::horizontal (Colour (0xff5a3518), r.getX(), Colour (0xff8a5a2e), r.getRight())
                                : ColourGradient::vertical (Colour (0xff8b5b2f), r.getY(), Colour (0xff4f2e14), r.getBottom()));
    g.fillRect (r);
    // vetas del nogal (deterministas)
    Random rnd (vertical ? 11 : 23);
    for (int i = 0; i < (vertical ? 18 : 60); ++i)
    {
        g.setColour (Colour (0xff2d1708).withAlpha (0.10f + rnd.nextFloat() * 0.18f));
        Path p;
        if (vertical)
        {
            const float x = r.getX() + rnd.nextFloat() * r.getWidth();
            p.startNewSubPath (x, r.getY());
            for (float y = r.getY(); y < r.getBottom(); y += 40) p.lineTo (x + std::sin (y * 0.013f + i) * 3.0f, y);
        }
        else
        {
            const float y = r.getY() + rnd.nextFloat() * r.getHeight();
            p.startNewSubPath (r.getX(), y);
            for (float x = r.getX(); x < r.getRight(); x += 60) p.lineTo (x, y + std::sin (x * 0.004f + i * 1.7f) * 2.5f);
        }
        g.strokePath (p, PathStrokeType (0.6f + rnd.nextFloat() * 1.4f));
    }
    g.setColour (Colours::white.withAlpha (0.06f));
    if (! vertical) g.fillRect (r.withHeight (3));
}

void Panel::drawModule (Graphics& g, Rectangle<float> r, const String& title) const
{
    g.setColour (panelEdge);
    g.fillRoundedRectangle (r.expanded (1.5f), 3.0f);
    g.setGradientFill (ColourGradient::vertical (panelCol.brighter (0.06f), r.getY(), panelCol.darker (0.15f), r.getBottom()));
    g.fillRoundedRectangle (r, 3.0f);
    if (title.isNotEmpty())
    {
        g.setColour (silk);
        label (g, title, { r.getX(), r.getY() + 4, r.getWidth(), 13 }, 11.0f);
        g.setColour (silk.withAlpha (0.55f));
        const float w = GlyphArrangement::getStringWidth (bold (11.0f).withExtraKerningFactor (0.06f), title) + 16;
        g.drawHorizontalLine ((int) r.getY() + 10, r.getX() + 8, r.getCentreX() - w / 2);
        g.drawHorizontalLine ((int) r.getY() + 10, r.getCentreX() + w / 2, r.getRight() - 8);
    }
}

void Panel::drawKnob (Graphics& g, const Ctl& k, bool hot) const
{
    const float v = norm (k);
    const auto c = k.c; const float r = k.r;
    const float a0 = -2.4f, a1 = 2.4f, a = a0 + v * (a1 - a0);
    // escala 0-10 serigrafiada
    g.setColour (silkDim.withAlpha (0.85f));
    for (int i = 0; i <= 10; ++i)
    {
        const float t = a0 + (a1 - a0) * i / 10.0f;
        g.fillEllipse (c.x + std::sin (t) * (r + 5.5f) - 0.9f, c.y - std::cos (t) * (r + 5.5f) - 0.9f, 1.8f, 1.8f);
    }
    // sombra y faldon negro moleteado
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - r + 1.5f, c.y - r + 3, r * 2, r * 2);
    g.setGradientFill (ColourGradient (Colour (0xff3b3b3b), c.x - r, c.y - r, Colour (0xff0b0b0b), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (Colour (0xff050505));
    for (int i = 0; i < 36; ++i)
    {
        const float t = i * MathConstants<float>::twoPi / 36.0f;
        g.drawLine (c.x + std::sin (t) * (r * 0.78f), c.y - std::cos (t) * (r * 0.78f), c.x + std::sin (t) * r, c.y - std::cos (t) * r, 0.9f);
    }
    // tapa de aluminio cepillado
    const float cr = r * 0.62f;
    g.setGradientFill (ColourGradient (Colour (0xffe8e8e4), c.x - cr, c.y - cr, Colour (0xff8d8f8c), c.x + cr, c.y + cr, false));
    g.fillEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2);
    g.setColour (Colours::white.withAlpha (0.25f));
    for (int i = 1; i < 5; ++i) g.drawEllipse (c.x - cr * i / 5.0f, c.y - cr * i / 5.0f, cr * 2 * i / 5.0f, cr * 2 * i / 5.0f, 0.4f);
    // indicador blanco
    g.setColour (Colours::white);
    g.drawLine (c.x + std::sin (a) * (cr + 1), c.y - std::cos (a) * (cr + 1), c.x + std::sin (a) * (r - 1.5f), c.y - std::cos (a) * (r - 1.5f), 2.2f);
    g.setColour (Colour (0xff222222));
    g.drawLine (c.x + std::sin (a) * cr * 0.25f, c.y - std::cos (a) * cr * 0.25f, c.x + std::sin (a) * cr * 0.9f, c.y - std::cos (a) * cr * 0.9f, 1.4f);
    if (hot) { g.setColour (Colours::white.withAlpha (0.18f)); g.drawEllipse (c.x - r - 3, c.y - r - 3, r * 2 + 6, r * 2 + 6, 1.5f); }
    // rotulo
    g.setColour (silk);
    label (g, k.label, { c.x - 32, c.y - r - (k.label.containsChar ('\n') ? 28.0f : 19.0f), 64, k.label.containsChar ('\n') ? 22.0f : 12.0f }, 8.5f);
}

void Panel::drawButton (Graphics& g, const Ctl& b, bool on, bool down) const
{
    const bool keyStyle = b.kind == key;
    const float w = keyStyle ? 26.0f : 15.0f, h = keyStyle ? 20.0f : 13.0f;
    auto r = Rectangle<float> (b.c.x - w / 2, b.c.y - h / 2 + (down ? 1.0f : 0.0f), w, h);
    if (b.action == "kENT") r = Rectangle<float> (b.c.x - w / 2, r.getY(), 60, h);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r.translated (0, down ? 0.5f : 2.0f), 2.0f);
    if (keyStyle)
    {
        g.setGradientFill (ColourGradient::vertical (Colour (0xffd9d8d2), r.getY(), Colour (0xffa9a8a2), r.getBottom()));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (Colour (0xff1a1a1a));
        label (g, b.label, r, b.label.length() > 1 ? 8.5f : 11.0f);
        return;
    }
    // pulsador cuadrado oscuro con LED rojo encima
    g.setGradientFill (ColourGradient::vertical (Colour (0xff4a4b4a), r.getY(), Colour (0xff262726), r.getBottom()));
    g.fillRoundedRectangle (r, 1.5f);
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 1, r.getRight() - 1);
    const Point<float> led (b.c.x, r.getY() - 6.0f);
    if (on)
    {
        g.setGradientFill (ColourGradient (b.led.withAlpha (0.55f), led.x, led.y, b.led.withAlpha (0.0f), led.x + 9, led.y, true));
        g.fillEllipse (led.x - 9, led.y - 9, 18, 18);
        g.setColour (b.led.brighter (0.4f));
    }
    else g.setColour (Colour (0xff4a1410));
    g.fillEllipse (led.x - 2.6f, led.y - 2.6f, 5.2f, 5.2f);
    if (b.label.isNotEmpty())
    {
        g.setColour (silk);
        label (g, b.label, { b.c.x - 16, led.y - (b.label.containsChar ('\n') ? 24.0f : 15.0f), 32, b.label.containsChar ('\n') ? 18.0f : 9.0f }, 7.0f);
    }
}

void Panel::drawSevenSeg (Graphics& g, Rectangle<float> r, const String& d) const
{
    g.setColour (Colour (0xff120303));
    g.fillRoundedRectangle (r, 3.0f);
    static const int seg[11] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f, 0x40 };
    const float cw = r.getWidth() / 2.0f;
    for (int ch = 0; ch < 2; ++ch)
    {
        const juce_wchar c = ch < d.length() ? d[ch] : ' ';
        const int bits = c >= '0' && c <= '9' ? seg[c - '0'] : c == '-' ? seg[10] : 0;
        const float x0 = r.getX() + ch * cw + cw * 0.2f, y0 = r.getY() + r.getHeight() * 0.12f, W = cw * 0.6f, H = r.getHeight() * 0.76f, t = W * 0.16f;
        auto drawSeg = [&] (int i, bool on) {
            Rectangle<float> s;
            switch (i)
            {
                case 0: s = { x0 + t, y0, W - 2 * t, t }; break;
                case 1: s = { x0 + W - t, y0 + t, t, H / 2 - 1.5f * t }; break;
                case 2: s = { x0 + W - t, y0 + H / 2 + t / 2, t, H / 2 - 1.5f * t }; break;
                case 3: s = { x0 + t, y0 + H - t, W - 2 * t, t }; break;
                case 4: s = { x0, y0 + H / 2 + t / 2, t, H / 2 - 1.5f * t }; break;
                case 5: s = { x0, y0 + t, t, H / 2 - 1.5f * t }; break;
                default: s = { x0 + t, y0 + H / 2 - t / 2, W - 2 * t, t }; break;
            }
            if (on) { g.setColour (Colour (0xffff2a10).withAlpha (0.35f)); g.fillRoundedRectangle (s.expanded (1.5f), 2.0f); g.setColour (Colour (0xffff3b1f)); }
            else g.setColour (Colour (0xff3a0906));
            g.fillRoundedRectangle (s, t * 0.4f);
        };
        for (int i = 0; i < 7; ++i) drawSeg (i, (bits >> i) & 1);
    }
}

void Panel::drawAlpha (Graphics& g, Rectangle<float> r, const String& text) const
{
    g.setColour (Colour (0xff100202));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (Colour (0xffff3b1f).withAlpha (0.25f));
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 13.0f, Font::bold)));
    g.drawText (text.toUpperCase(), r.reduced (3, 0).translated (0.6f, 0.6f), Justification::centredLeft, true);
    g.setColour (Colour (0xffff4528));
    g.drawText (text.toUpperCase(), r.reduced (3, 0), Justification::centredLeft, true);
    // rejilla de puntos
    g.setColour (Colour (0xff100202).withAlpha (0.3f));
    for (float x = r.getX(); x < r.getRight(); x += 3.0f) g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
    for (float y = r.getY(); y < r.getBottom(); y += 3.0f) g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
}

Rectangle<float> Panel::keyRect (int i, bool& black) const
{
    static const int whiteIdx[12] = { 0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6 };
    const int oct = i / 12, pc = i % 12;
    const float ww = kbW / 36.0f;
    black = whiteIdx[pc] < 0;
    if (! black) return { kbX + (oct * 7 + whiteIdx[pc]) * ww, kbY, ww, kbH };
    const int leftWhite = oct * 7 + whiteIdx[pc - 1];
    const float bw = ww * 0.58f;
    return { kbX + (leftWhite + 1) * ww - bw / 2, kbY, bw, kbH * 0.62f };
}

void Panel::drawKeyboard (Graphics& g) const
{
    g.setColour (Colour (0xff111111));
    g.fillRect (kbX - 2, kbY - 4, kbW + 4, kbH + 6);
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < numKeys; ++i)
        {
            bool black; auto r = keyRect (i, black);
            if (black != (pass == 1)) continue;
            const bool down = i == pressedKey || pcKeys.count (lowNote + octave * 12 + i) > 0;
            if (! black)
            {
                g.setGradientFill (ColourGradient::vertical (down ? Colour (0xffd8d2c0) : Colour (0xfff4f0e4), r.getY(), down ? Colour (0xffc9c2ae) : Colour (0xffe2dccb), r.getBottom()));
                g.fillRect (r.reduced (0.8f, 0));
                g.setColour (Colour (0xff8a857a));
                g.drawRect (r.reduced (0.4f, 0), 0.8f);
                g.setColour (Colours::black.withAlpha (0.18f));
                g.fillRect (r.getX() + 1, r.getBottom() - 8, r.getWidth() - 2, 8.0f);
            }
            else
            {
                g.setColour (Colours::black.withAlpha (0.4f));
                g.fillRect (r.translated (2, 3));
                g.setGradientFill (ColourGradient::vertical (Colour (0xff2a2a2a), r.getY(), Colour (0xff050505), r.getBottom()));
                g.fillRect (r);
                g.setColour (Colours::white.withAlpha (down ? 0.05f : 0.18f));
                g.fillRect (r.getX() + 2, r.getY() + 2, r.getWidth() - 4, r.getHeight() * (down ? 0.75f : 0.82f));
                g.setColour (Colour (0xff1a1a1a));
                g.fillRect (r.getX() + 2, r.getY() + r.getHeight() * 0.84f, r.getWidth() - 4, r.getHeight() * 0.14f);
            }
        }
    // listón de fieltro rojo y sombra del riel
    g.setColour (Colour (0xff6e1010));
    g.fillRect (kbX, kbY - 3, kbW, 3.0f);
    g.setGradientFill (ColourGradient::vertical (Colours::black.withAlpha (0.5f), kbY, Colours::transparentBlack, kbY + 18));
    g.fillRect (kbX, kbY, kbW, 18.0f);
}

void Panel::drawWheels (Graphics& g) const
{
    auto box = Rectangle<float> (46, kbY, 196, kbH);
    g.setGradientFill (ColourGradient::vertical (Colour (0xffd8d9d6), box.getY(), Colour (0xffa8aaa6), box.getBottom()));
    g.fillRect (box);
    auto inset = Rectangle<float> (70, 448, 148, 212);
    g.setColour (Colour (0xff1c1d1c));
    g.fillRoundedRectangle (inset, 4.0f);
    g.setColour (Colour (0xff1c1d1c));
    label (g, "OCTAVE", { 96, 405, 80, 10 }, 8.0f);
    label (g, octave == 0 ? "0" : (octave > 0 ? "+" : "") + String (octave), { 126, 433, 20, 10 }, 8.0f);
    auto wheel = [&] (float x, float val, const String& lab, bool bipolar) {
        auto slot = Rectangle<float> (x - 16, 462, 32, 172);
        g.setColour (Colours::black); g.fillRoundedRectangle (slot, 3.0f);
        auto w = slot.reduced (3, 4);
        g.setGradientFill (ColourGradient::horizontal (Colour (0xff262626), w.getX(), Colour (0xff4a4a4a), w.getCentreX()));
        g.fillRoundedRectangle (w, 3.0f);
        // estrias que se mueven con la rueda
        const float off = (bipolar ? val : val * 2 - 1) * 40.0f;
        g.setColour (Colour (0xff111111));
        for (int i = -10; i < 12; ++i)
        {
            const float y = w.getCentreY() + i * 9.0f + std::fmod (off, 9.0f);
            if (y > w.getY() + 2 && y < w.getBottom() - 2) g.drawHorizontalLine ((int) y, w.getX() + 2, w.getRight() - 2);
        }
        const float my = w.getCentreY() - (bipolar ? val : val * 2 - 1) * (w.getHeight() * 0.4f);
        g.setColour (Colours::white.withAlpha (0.85f));
        g.fillRect (w.getX() + 2, my - 2, w.getWidth() - 4, 4.0f);
        g.setColour (silk);
        label (g, lab, { x - 30, 640, 60, 12 }, 8.5f);
    };
    wheel (112, pitchWheel, "PITCH", true);
    wheel (176, modWheel, "MOD", false);
}

void Panel::paint (Graphics& g)
{
    // ---- caja: madera lateral, marco de aluminio, riel de madera
    g.fillAll (Colour (0xff141414));
    drawWood (g, { 0, 0, 40, (float) baseH }, true);
    drawWood (g, { (float) baseW - 40, 0, 40, (float) baseH }, true);
    auto frame = Rectangle<float> (40, 6, baseW - 80.0f, panelBot - 6 + 8);
    g.setGradientFill (ColourGradient::vertical (Colour (0xffe1e2df), frame.getY(), Colour (0xffa9aba7), frame.getBottom()));
    g.fillRect (frame);
    g.setColour (Colours::white.withAlpha (0.6f)); g.drawHorizontalLine ((int) frame.getY() + 1, frame.getX(), frame.getRight());
    for (auto& m : mods)
        drawModule (g, { m.x0, panelTop, m.x1 - m.x0, panelBot - panelTop }, m.title);
    // separadores y sub-rotulos
    g.setColour (silk);
    {
        // MODULATION: dos sub-secciones
        g.setColour (silk.withAlpha (0.6f)); g.drawHorizontalLine (214, 510, 784);
        g.setColour (silk);
        label (g, "LFO MODULATION", { 504, 54, 286, 12 }, 9.5f);
        label (g, "VOICE MODULATION", { 504, 222, 286, 12 }, 9.5f);
        label (g, "WAVEFORM", { 568, 113, 160, 10 }, 7.0f, false);
        label (g, "DESTINATION", { 568, 179, 222, 10 }, 7.0f, false);
        label (g, "DESTINATION", { 634, 299, 160, 10 }, 7.0f, false);
        // OSCILLATORS: numeros grandes y lineas
        for (int o = 0; o < 3; ++o)
        {
            const float y = 100.0f + o * 90.0f;
            g.setColour (silk);
            g.setFont (bold (26.0f));
            g.drawText (String (o + 1), Rectangle<float> (982, y - 15, 26, 30), Justification::centred);
            if (o > 0) { g.setColour (silk.withAlpha (0.4f)); g.drawHorizontalLine ((int) y - 47, 800, 1174); }
            g.setColour (silk.withAlpha (0.8f));
            label (g, "OCTAVE", { 806, y + 10, 112, 10 }, 7.5f, false);
            label (g, "WAVEFORM", { 1104, y + 10, 76, 10 }, 7.5f, false);
        }
        label (g, "PINK", { 1196, 330, 42, 8 }, 6.5f, false);
        // FILTER / AMPLIFIER
        g.setColour (silk.withAlpha (0.6f)); g.drawHorizontalLine (212, 1262, 1574);
        g.setColour (silk);
        label (g, "VOLTAGE CONTROLLED AMPLIFIER", { 1254, 322, 326, 12 }, 10.0f);
        // left module: sub-rotulos
        label (g, "MONOPHONIC CONTROLS", { 50, 184, 130, 9 }, 6.5f, false);
        label (g, "KEYBOARD MODES", { 50, 324, 130, 9 }, 6.5f, false);
        label (g, "AMOUNTS", { 424, 316, 76, 12 }, 8.0f);
    }
    // ---- System Controller: displays
    {
        const String num = entry.isNotEmpty() ? (entry + "-").substring (0, 2) : String (host.program).paddedLeft ('0', 2);
        drawSevenSeg (g, { 300, 56, 66, 50 }, num);
        g.setColour (silk);
        label (g, storeMode ? "STORE" : "PROGRAM", { 300, 108, 66, 10 }, 8.0f);
        String alpha = host.programName + (host.edited ? " *" : "");
        if (Time::getMillisecondCounter() < messageUntil) alpha = message;
        drawAlpha (g, { 266, 124, 144, 26 }, alpha);
        // LEDs de las 6 voces
        for (int i = 0; i < 6; ++i)
        {
            const float lv = host.voiceLevel (i);
            const float x = 382.0f + (i % 3) * 12.0f, y = 66.0f + (i / 3) * 14.0f;
            g.setColour (lv > 0.001f ? Colour (0xffff3b1f).withAlpha (0.4f + 0.6f * jmin (1.0f, lv)) : Colour (0xff4a1410));
            g.fillEllipse (x - 3, y - 3, 6, 6);
        }
        g.setColour (silk);
        label (g, "VOICES", { 372, 90, 42, 10 }, 7.0f, false);
    }
    // ---- controles
    for (int i = 0; i < (int) ctls.size(); ++i)
    {
        const auto& c = ctls[(size_t) i];
        if (c.kind == knob) drawKnob (g, c, i == drag || i == hover);
        else
        {
            bool on = lit (c);
            if (c.action == "autotune") on = Time::getMillisecondCounter() < tuneFlash;
            if (c.action == "kSTO") on = storeMode;
            drawButton (g, c, on, i == drag);
            if (c.kind == cycle)
            {
                const auto& s = paramSpecs()[(size_t) c.param];
                g.setColour (silkDim);
                label (g, s.choices[jlimit (0, s.choices.size() - 1, (int) std::round (host.getReal (c.param)))], { c.c.x - 24, c.c.y + 8, 48, 10 }, 7.0f, false);
            }
        }
    }
    // ---- riel de madera con la placa del nombre (nombre propio)
    drawWood (g, { 40, panelBot + 8, baseW - 80.0f, kbY - panelBot - 12 }, false);
    {
        auto plate = Rectangle<float> (1300, panelBot + 18, 300, 40);
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillRect (plate.translated (2, 2));
        g.setGradientFill (ColourGradient::vertical (Colour (0xfff3f1ea), plate.getY(), Colour (0xffd6d3c8), plate.getBottom()));
        g.fillRect (plate);
        g.setColour (Colour (0xff111111));
        g.drawRect (plate.reduced (2.5f), 1.0f);
        g.setFont (Font (FontOptions ("Arial Black", 25.0f, Font::bold)).withExtraKerningFactor (0.03f));
        g.drawText ("polymemory", plate.withTrimmedBottom (13).translated (0, 2), Justification::centred);
        g.setFont (Font (FontOptions ("Georgia", 11.0f, Font::bold)));
        g.drawText ("Synthesizer", plate.withTrimmedTop (25), Justification::centred);
    }
    // ---- teclado y ruedas
    drawWheels (g);
    drawKeyboard (g);
    // repintar los botones de octava encima de la caja de las ruedas
    for (auto& c : ctls) if (c.action == "octDown" || c.action == "octUp") drawButton (g, c, false, false);
    // franja inferior de aluminio
    g.setGradientFill (ColourGradient::vertical (Colour (0xffc9cac6), (float) baseH - 26, Colour (0xff8f918d), (float) baseH));
    g.fillRect (40.0f, (float) baseH - 26, baseW - 80.0f, 26.0f);

    // ---- valor bajo el raton
    const int show = drag >= 0 ? drag : hover;
    if (show >= 0 && ctls[(size_t) show].param >= 0)
    {
        const auto& c = ctls[(size_t) show];
        const String t = valueText (c);
        g.setFont (bold (12.0f));
        const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 16;
        auto r = Rectangle<float> (jlimit (44.0f, baseW - w - 44, c.c.x - w / 2), jmax (4.0f, c.c.y - c.r - 44), w, 20);
        g.setColour (Colour (0xf0101010)); g.fillRoundedRectangle (r, 4);
        g.setColour (Colour (0xffff5a3a)); g.drawText (t, r, Justification::centred);
    }
}

// ============================================================================ interaccion
int Panel::hitCtl (Point<float> p) const
{
    for (int i = 0; i < (int) ctls.size(); ++i)
    {
        const auto& c = ctls[(size_t) i];
        if (c.kind == knob ? p.getDistanceFrom (c.c) < c.r + 5 : (c.action == "kENT" ? Rectangle<float> (c.c.x - 13, c.c.y - 10, 60, 20).contains (p)
                                                                   : Rectangle<float> (c.c.x - 13, c.c.y - 14, 26, 24).contains (p)))
            return i;
    }
    return -1;
}

int Panel::keyAt (Point<float> p) const
{
    for (int pass = 1; pass >= 0; --pass)
        for (int i = 0; i < numKeys; ++i)
        {
            bool black; auto r = keyRect (i, black);
            if (black == (pass == 1) && r.contains (p)) return i;
        }
    return -1;
}

void Panel::mouseMove (const MouseEvent& e)
{
    const int h = hitCtl (e.position);
    if (h != hover) { hover = h; repaint(); }
}
void Panel::mouseExit (const MouseEvent&) { if (hover >= 0) { hover = -1; repaint(); } }

void Panel::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    const int k = keyAt (e.position);
    if (k >= 0) { pressedKey = k; keyHeld = lowNote + octave * 12 + k; host.keyboardNote (keyHeld, true); repaint(); return; }
    if (Rectangle<float> (96, 458, 32, 180).contains (e.position)) { wheelDrag = 1; wheelStart = pitchWheel; return; }
    if (Rectangle<float> (160, 458, 32, 180).contains (e.position)) { wheelDrag = 2; wheelStart = modWheel; return; }
    drag = hitCtl (e.position);
    if (drag < 0) return;
    auto& c = ctls[(size_t) drag];
    if (c.kind == knob) { dragStart = norm (c); host.beginEdit (c.param); }
    repaint();
}

void Panel::mouseDrag (const MouseEvent& e)
{
    if (keyHeld >= 0)
    {
        const int k = keyAt (e.position);
        if (k >= 0 && lowNote + octave * 12 + k != keyHeld)
        {
            host.keyboardNote (keyHeld, false);
            pressedKey = k; keyHeld = lowNote + octave * 12 + k;
            host.keyboardNote (keyHeld, true);
            repaint();
        }
        return;
    }
    if (wheelDrag)
    {
        const float d = -(float) e.getDistanceFromDragStartY() / 80.0f;
        if (wheelDrag == 1) pitchWheel = jlimit (-1.0f, 1.0f, wheelStart + d);
        else modWheel = jlimit (0.0f, 1.0f, wheelStart + d * 0.5f);
        host.wheels (pitchWheel, modWheel);
        repaint();
        return;
    }
    if (drag < 0 || ctls[(size_t) drag].kind != knob) return;
    auto& c = ctls[(size_t) drag];
    const float sens = e.mods.isShiftDown() ? 800.0f : 200.0f;
    const float n = jlimit (0.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() / sens);
    const auto& s = paramSpecs()[(size_t) c.param];
    float val = s.min + n * (s.max - s.min);
    if (s.id == "monoVoices") val = std::round (val);
    host.setReal (c.param, val);
    host.edited = true;
    repaint();
}

void Panel::mouseUp (const MouseEvent& e)
{
    if (keyHeld >= 0) { host.keyboardNote (keyHeld, false); keyHeld = -1; pressedKey = -1; repaint(); return; }
    if (wheelDrag) { if (wheelDrag == 1) { pitchWheel = 0; host.wheels (pitchWheel, modWheel); } wheelDrag = 0; repaint(); return; }
    if (drag >= 0)
    {
        auto& c = ctls[(size_t) drag];
        if (c.kind == knob) host.endEdit (c.param);
        else if (hitCtl (e.position) == drag) press (drag);
    }
    drag = -1;
    repaint();
}

void Panel::mouseDoubleClick (const MouseEvent& e)
{
    const int h = hitCtl (e.position);
    if (h < 0 || ctls[(size_t) h].kind != knob) return;
    const auto& s = paramSpecs()[(size_t) ctls[(size_t) h].param];
    host.setReal (ctls[(size_t) h].param, s.def);
    repaint();
}

void Panel::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int h = hitCtl (e.position);
    if (h < 0 || ctls[(size_t) h].kind != knob) return;
    auto& c = ctls[(size_t) h];
    const auto& s = paramSpecs()[(size_t) c.param];
    host.setReal (c.param, jlimit (s.min, s.max, host.getReal (c.param) + w.deltaY * (s.max - s.min) * 0.05f));
    host.edited = true;
    repaint();
}

void Panel::press (int i)
{
    auto& c = ctls[(size_t) i];
    if (c.kind == key) { keypad (c.action.substring (1)); return; }
    if (c.kind == action)
    {
        if (c.action == "autotune") { tuneFlash = Time::getMillisecondCounter() + 900; say ("AUTO TUNE OK"); }
        else if (c.action == "octDown") octave = jmax (-2, octave - 1);
        else if (c.action == "octUp") octave = jmin (2, octave + 1);
        return;
    }
    const auto& s = paramSpecs()[(size_t) c.param];
    const float v = host.getReal (c.param);
    if (c.kind == toggle) host.setReal (c.param, v > 0.5f ? 0.0f : 1.0f);
    else if (c.kind == cycle) host.setReal (c.param, (float) (((int) std::round (v) + 1) % s.choices.size()));
    else if (c.kind == bit)
    {
        if (s.id == "kbTrack") host.setReal (c.param, (float) (((int) std::round (v)) ^ c.bitMask));
        else host.setReal (c.param, (float) c.bitMask);
    }
    if (s.id == "hold") say (v > 0.5f ? "HOLD OFF" : "HOLD: ACORDE GUARDADO");
    host.edited = true;
}

void Panel::keypad (const String& k)
{
    if (k.containsOnly ("0123456789"))
    {
        entry << k;
        if (entry.length() == 2)
        {
            const int n = entry.getIntValue();
            entry.clear();
            if (storeMode)
            {
                storeMode = false;
                host.storeProgram (n, host.programName);
                say ("STORED " + String (n).paddedLeft ('0', 2));
            }
            else host.loadProgram (n);
        }
        return;
    }
    entry.clear();
    if (k == "A") host.loadProgram ((host.program + 99) % 100);
    else if (k == "B") host.loadProgram ((host.program + 1) % 100);
    else if (k == "C") { host.loadProgram (host.program); say ("RECALL"); }
    else if (k == "STO") { storeMode = ! storeMode; say (storeMode ? "STORE: 2 DIGITOS" : "READY"); }
    else if (k == "ENT") { if (storeMode) { storeMode = false; host.storeProgram (host.program, host.programName); say ("STORED " + String (host.program).paddedLeft ('0', 2)); } else say ("READY"); }
    else if (k == "D")
    {
        auto* aw = new AlertWindow ("Nombre del programa", "Programa " + String (host.program).paddedLeft ('0', 2), MessageBoxIconType::NoIcon, this);
        aw->addTextEditor ("name", host.programName);
        aw->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        aw->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int r) {
            if (r == 1) { host.storeProgram (host.program, aw->getTextEditorContents ("name").trim().substring (0, 24)); say ("STORED"); repaint(); }
        }), true);
    }
    else if (k == "BNK") showBankMenu();
}

void Panel::showBankMenu()
{
    PopupMenu m;
    PopupMenu list;
    for (int i = 0; i < ProgramBank::size; ++i)
        list.addItem (100 + i, String (i).paddedLeft ('0', 2) + "  " + host.bank().get (i).name, true, i == host.program);
    m.addSubMenu ("Programas 00-99", list);
    m.addSeparator();
    m.addItem (1, "Exportar banco (100 programas, JSON)...");
    m.addItem (2, "Importar banco...");
    m.addItem (3, "Restaurar los 100 programas de fabrica");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int r) {
        if (r >= 100) { host.loadProgram (r - 100); repaint(); return; }
        if (r == 1 || r == 2)
        {
            auto fc = std::make_shared<FileChooser> (r == 1 ? "Exportar banco" : "Importar banco", File::getSpecialLocation (File::userDocumentsDirectory), "*.json");
            const int flags = (r == 1 ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting : FileBrowserComponent::openMode) | FileBrowserComponent::canSelectFiles;
            fc->launchAsync (flags, [this, fc, r] (const FileChooser& f) {
                const auto file = f.getResult();
                if (file == File()) return;
                if (r == 1) say (host.bank().exportBank (file.withFileExtension ("json")) ? "BANCO EXPORTADO" : "ERROR");
                else if (host.bank().importBank (file)) { host.bank().save(); host.loadProgram (host.program); say ("BANCO IMPORTADO"); }
                else say ("ARCHIVO NO VALIDO");
                repaint();
            });
        }
        if (r == 3) { host.bank().restoreFactory(); host.bank().save(); host.loadProgram (host.program); say ("FABRICA OK"); }
        repaint();
    });
}

bool Panel::keyPressed (const KeyPress& k)
{
    // teclado del ordenador: A W S E D F T G Y H U J K = una octava (como en los DAW)
    static const String row = "awsedftgyhujk";
    const int i = row.indexOfChar ((juce_wchar) CharacterFunctions::toLowerCase (k.getTextCharacter()));
    if (i >= 0)
    {
        const int note = 60 + octave * 12 + i;
        if (! pcKeys.count (note)) { pcKeys.insert (note); host.keyboardNote (note, true); repaint(); }
        return true;
    }
    if (k.getTextCharacter() == 'z') { octave = jmax (-2, octave - 1); repaint(); return true; }
    if (k.getTextCharacter() == 'x') { octave = jmin (2, octave + 1); repaint(); return true; }
    return false;
}

bool Panel::keyStateChanged (bool)
{
    static const String row = "awsedftgyhujk";
    bool any = false;
    for (auto it = pcKeys.begin(); it != pcKeys.end();)
    {
        const int idx = *it - 60 - octave * 12;
        const bool down = idx >= 0 && idx < row.length() && KeyPress::isKeyCurrentlyDown ((int) row[idx]) ;
        const bool downUpper = idx >= 0 && idx < row.length() && KeyPress::isKeyCurrentlyDown ((int) CharacterFunctions::toUpperCase (row[idx]));
        if (! down && ! downUpper) { host.keyboardNote (*it, false); it = pcKeys.erase (it); any = true; }
        else ++it;
    }
    if (any) repaint();
    return any;
}

void Panel::timerCallback() { repaint(); }

// ============================================================================ editor del plugin
Editor::Editor (AudioProcessor& p, Host& h) : AudioProcessorEditor (p), panel (h)
{
    addAndMakeVisible (panel);
    constrainer.setFixedAspectRatio ((double) Panel::baseW / Panel::baseH);
    constrainer.setSizeLimits (Panel::baseW / 3, Panel::baseH / 3, Panel::baseW * 2, Panel::baseH * 2);
    setConstrainer (&constrainer);
    setResizable (true, true);
    setSize ((int) (Panel::baseW * 0.72), (int) (Panel::baseH * 0.72));
}

void Editor::resized()
{
    const float s = (float) getWidth() / (float) Panel::baseW;
    panel.setBounds (0, 0, Panel::baseW, Panel::baseH);
    panel.setTransform (AffineTransform::scale (s));
}
}
