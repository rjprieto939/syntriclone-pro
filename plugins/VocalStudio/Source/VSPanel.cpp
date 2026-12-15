#include "VSPanel.h"

namespace vs
{
using namespace juce;

namespace
{
    Font bold (float h) { return Font (FontOptions (h, Font::bold)); }
    Font plain (float h) { return Font (FontOptions (h)); }
    void text (Graphics& g, const String& t, Rectangle<float> r, float h, bool b = true, Justification j = Justification::centred, float kern = 0.05f)
    {
        g.setFont ((b ? bold (h) : plain (h)).withExtraKerningFactor (kern));
        g.drawFittedText (t, r.toNearestInt(), j, 2, 0.8f);
    }

    struct Style { Colour plate, plate2, ink, accent; const char* brand; const char* model; int knob; bool lightText; };
    Style styleOf (int m)
    {
        switch (m)
        {
            case mGate:    return { Colour (0xff3a3d42), Colour (0xff2a2c30), Colour (0xffe8e8e8), Colour (0xff3ddc6a), "VS GT-2", "NOISE GATE / EXPANDER", 0, true };
            case mHpf:     return { Colour (0xff3a3d42), Colour (0xff2a2c30), Colour (0xffe8e8e8), Colour (0xff3ddc6a), "VS HP-1", "HIGH-PASS FILTER", 0, true };
            case mTune:    return { Colour (0xff17191c), Colour (0xff0d0e10), Colour (0xffd9e6f2), Colour (0xff35b8ff), "VS PITCH", "REAL-TIME VOCAL TUNE", 5, true };
            case mPre:     return { Colour (0xff5b6d80), Colour (0xff46566a), Colour (0xfff0f0ea), Colour (0xffe03a2f), "VS 73", "MIC PREAMP / COLOUR", 1, true };
            case mDeEss:   return { Colour (0xffc9c6bd), Colour (0xffb3afa5), Colour (0xff1e1f22), Colour (0xffff8a1f), "VS DS-9", "DE-ESSER", 0, false };
            case mFet:     return { Colour (0xff141414), Colour (0xff080808), Colour (0xffe9e9e9), Colour (0xffe8e8e8), "VS 76", "FET LIMITING AMPLIFIER", 5, true };
            case mOpto:    return { Colour (0xffbfc2c4), Colour (0xffa3a6a9), Colour (0xff1d1e20), Colour (0xff1d1e20), "VS 2A", "OPTICAL LEVELING AMPLIFIER", 2, false };
            case mEq:      return { Colour (0xff2c3a33), Colour (0xff1f2a25), Colour (0xffe6efe9), Colour (0xff7fd2a0), "VS EQ-5", "VOCAL EQUALIZER + AIR", 3, true };
            case mMatch:   return { Colour (0xff23262b), Colour (0xff15171a), Colour (0xffe1e5ea), Colour (0xffffc23a), "VS MATCH", "REFERENCE MATCH EQ", 0, true };
            case mSlotA:
            case mSlotB:   return { Colour (0xff2a2b2e), Colour (0xff1c1d20), Colour (0xffcfd2d6), Colour (0xff6fb3ff), "", "VST3 INSERT", 0, true };
            case mDoubler: return { Colour (0xff3b2f4f), Colour (0xff2a2139), Colour (0xffece6f6), Colour (0xffb58cff), "VS DBL", "VOCAL DOUBLER / WIDENER", 0, true };
            case mDelay:   return { Colour (0xffd8cfb4), Colour (0xffc2b896), Colour (0xff2b2418), Colour (0xff2f6b4f), "VS ECHO-201", "TAPE ECHO / DELAY", 4, false };
            default:       return { Colour (0xff1b1b1d), Colour (0xff0f0f10), Colour (0xffd8c58c), Colour (0xffd8c58c), "VS VERB", "STUDIO REVERB", 0, true };
        }
    }

    // ---------------------------------------------------------------- piezas de hardware realistas
    void softShadow (Graphics& g, Rectangle<float> r, float radius, float strength, bool ellipse)
    {
        for (int i = 4; i >= 1; --i)
        {
            g.setColour (Colours::black.withAlpha (strength / (float) (i + 1)));
            auto rr = r.expanded (i * 1.2f).translated (0, i * 0.9f);
            if (ellipse) g.fillEllipse (rr); else g.fillRoundedRectangle (rr, radius + i);
        }
    }
    /** LED con aro cromado, lente abombada, reflejo y halo cuando esta encendido. */
    void ledLens (Graphics& g, Point<float> c, float r, Colour col, bool on)
    {
        if (on)
        {
            g.setGradientFill (ColourGradient (col.withAlpha (0.55f), c.x, c.y, col.withAlpha (0.0f), c.x + r * 3.2f, c.y, true));
            g.fillEllipse (c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);
        }
        g.setGradientFill (ColourGradient (Colour (0xfff2f2f2), c.x - r, c.y - r, Colour (0xff555555), c.x + r, c.y + r, false));
        g.fillEllipse (c.x - r - 1.6f, c.y - r - 1.6f, (r + 1.6f) * 2, (r + 1.6f) * 2);
        g.setColour (Colour (0xff111111)); g.fillEllipse (c.x - r - 0.4f, c.y - r - 0.4f, (r + 0.4f) * 2, (r + 0.4f) * 2);
        const Colour body = on ? col.brighter (0.25f) : col.darker (1.2f).withSaturation (col.getSaturation() * 0.6f);
        g.setGradientFill (ColourGradient (on ? Colours::white.interpolatedWith (col, 0.35f) : body.brighter (0.25f), c.x - r * 0.35f, c.y - r * 0.4f, body.darker (on ? 0.25f : 0.6f), c.x + r, c.y + r, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
        g.setColour (Colours::white.withAlpha (on ? 0.85f : 0.35f));
        g.fillEllipse (c.x - r * 0.55f, c.y - r * 0.65f, r * 0.55f, r * 0.42f);
    }
    /** Pulsador de equipo: hueco en el panel, tapa en relieve con bisel y brillo; iluminado si 'lit'. */
    void pushButton (Graphics& g, Rectangle<float> b, const String& label, bool lit, Colour litCol, bool down, bool lightCap)
    {
        // hueco del panel
        g.setColour (Colours::black.withAlpha (0.75f)); g.fillRoundedRectangle (b.expanded (2.2f), 4.0f);
        g.setGradientFill (ColourGradient::vertical (Colours::black.withAlpha (0.0f), b.getY() - 2, Colours::white.withAlpha (0.18f), b.getBottom() + 2.2f));
        g.drawRoundedRectangle (b.expanded (2.2f), 4.0f, 0.8f);
        auto cap = b.translated (0, down ? 1.0f : 0.0f);
        if (! down) { g.setColour (Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (cap.translated (0, 1.6f), 3.0f); }
        Colour top, bot;
        if (lit) { top = litCol.brighter (0.6f); bot = litCol.darker (0.25f); }
        else if (lightCap) { top = Colour (0xfff4f4f2); bot = Colour (0xffa9a9a6); }
        else { top = Colour (0xff5a5c61); bot = Colour (0xff1d1e21); }
        g.setGradientFill (ColourGradient::vertical (top, cap.getY(), bot, cap.getBottom()));
        g.fillRoundedRectangle (cap, 3.0f);
        // bisel: luz arriba, sombra abajo
        g.setColour (Colours::white.withAlpha (lit ? 0.55f : 0.28f));
        g.drawLine (cap.getX() + 3, cap.getY() + 0.8f, cap.getRight() - 3, cap.getY() + 0.8f, 1.0f);
        g.setColour (Colours::black.withAlpha (0.45f));
        g.drawLine (cap.getX() + 3, cap.getBottom() - 0.6f, cap.getRight() - 3, cap.getBottom() - 0.6f, 1.0f);
        // brillo especular
        g.setGradientFill (ColourGradient::vertical (Colours::white.withAlpha (lit ? 0.35f : 0.16f), cap.getY(), Colours::white.withAlpha (0.0f), cap.getCentreY()));
        g.fillRoundedRectangle (cap.withHeight (cap.getHeight() * 0.5f).reduced (1.5f, 0.8f), 2.0f);
        if (lit)
        {
            g.setGradientFill (ColourGradient (litCol.withAlpha (0.45f), cap.getCentreX(), cap.getCentreY(), litCol.withAlpha (0.0f), cap.getRight() + 10, cap.getCentreY(), true));
            g.fillRoundedRectangle (cap.expanded (8, 6), 8.0f);
        }
        g.setColour (lit ? Colour (0xff1a1206) : (lightCap ? Colour (0xff1c1c1c) : Colour (0xffe9ecef)));
        text (g, label, cap, label.length() > 6 ? 7.0f : 7.8f);
    }
}
namespace
{
    constexpr float unitH = 118, unitGap = 4, rackTop = 212;
    const float colX[2] = { 20, 690 };
    constexpr float colW = 650, ear = 26;
}

// ============================================================================ construccion y disposicion
Panel::Panel (Host& h) : host (h)
{
    setSize (baseW, baseH);
    layout();
    startTimerHz (30);
}

Panel::~Panel()
{
    stopTimer();
    host.engine().captureInput = false;
}

void Panel::layout()
{
    ctls.clear();
    // unidad maestra (cabecera)
    auto addG = [this] (Kind k, const char* id, float x, float y, const char* lab, float r, int style = 0) {
        Ctl c; c.kind = k; c.param = paramIndex (id); c.c = { x, y }; c.r = r; c.label = lab; c.style = style; ctls.push_back (c); };
    auto addA = [this] (const char* a, float x, float y, const char* lab, float r = 11, int module = -1) {
        Ctl c; c.kind = button; c.action = a; c.c = { x, y }; c.r = r; c.label = lab; c.module = module; ctls.push_back (c); };
    addG (knob, "inGain", 1162, 76, "INPUT", 19);
    addG (knob, "outGain", 1232, 76, "OUTPUT", 19);
    addG (knob, "mix", 1302, 76, "DRY / WET", 19);
    addG (toggle, "oversampling", 1162, 134, "4X", 8);
    addA ("presetPrev", 60, 160, "<");
    addA ("presetNext", 100, 160, ">");
    addA ("presetMenu", 160, 160, "BROWSE");
    addA ("presetSave", 230, 160, "SAVE");
    if (host.studio() != nullptr)
    {
        addA ("beatLoad", 1150, 176, "BEAT", 10);
        addA ("beatPlay", 1190, 176, "PLAY", 10);
        addA ("rec", 1230, 176, "REC", 10);
        addA ("audio", 1272, 176, "I/O", 10);
        addA ("beatVol", 1314, 176, "VOL", 10);
    }
    // racks: unidades en el orden de la cadena
    std::vector<int> disp;
    for (int m : host.engine().getOrder()) disp.push_back (m);
    disp.push_back (mDoubler); disp.push_back (mDelay); disp.push_back (mReverb);
    for (int i = 0; i < (int) disp.size(); ++i)
    {
        const int col = i < 7 ? 0 : 1, row = i % 7;
        auto r = Rectangle<float> (colX[col], rackTop + row * (unitH + unitGap), colW, unitH);
        unitRect[(size_t) disp[(size_t) i]] = r;
        addUnitControls (disp[(size_t) i], r);
    }
}

void Panel::addUnitControls (int m, Rectangle<float> r)
{
    const float x0 = r.getX() + ear, y = r.getY();
    const float cx = x0 + 168;   // zona de controles
    const float my = y + 62;
    auto add = [&] (Kind k, const char* id, float x, float yy, const char* lab, float rad, int style = -1) {
        Ctl c; c.kind = k; c.param = paramIndex (id); c.c = { x, yy }; c.r = rad; c.label = lab; c.module = m; c.style = style < 0 ? styleOf (m).knob : style;
        jassert (c.param >= 0); ctls.push_back (c); };
    auto act = [&] (const char* a, float x, float yy, const char* lab, float rad = 11) {
        Ctl c; c.kind = button; c.action = a; c.c = { x, yy }; c.r = rad; c.label = lab; c.module = m; ctls.push_back (c); };
    // comunes: POWER (bypass), SOLO y flechas de orden
    add (toggle, moduleOnParam (m).toRawUTF8(), x0 + 22, y + 92, "POWER", 8);
    act ("solo", x0 + 62, y + 92, "SOLO", 8);
    if (m < numChain) { act ("up", x0 + 99, y + 92, "<", 8); act ("down", x0 + 127, y + 92, ">", 8); }
    switch (m)
    {
        case mGate:
            add (knob, "gateThresh", cx + 30, my, "THRESHOLD", 17); add (knob, "gateRange", cx + 95, my, "RANGE", 15);
            add (knob, "gateHyst", cx + 155, my, "HYSTERESIS", 15); add (knob, "gateAttack", cx + 215, my, "ATTACK", 15); add (knob, "gateRelease", cx + 275, my, "RELEASE", 15);
            break;
        case mHpf:
            add (knob, "hpfFreq", cx + 40, my, "FREQUENCY", 20); add (choice, "hpfSlope", cx + 120, my, "SLOPE", 10);
            break;
        case mTune:
            add (stepKnob, "tuneKey", cx + 188, my - 6, "KEY", 14); add (stepKnob, "tuneScale", cx + 236, my - 6, "SCALE", 14);
            add (knob, "tuneSpeed", cx + 284, my - 6, "RETUNE", 14); add (knob, "tuneHumanize", cx + 332, my - 6, "HUMANIZE", 14);
            add (knob, "tuneFormant", cx + 380, my - 6, "FORMANT", 14); add (knob, "tuneAmount", cx + 428, my - 6, "AMOUNT", 14);
            add (choice, "tuneRange", cx + 76, y + 104, "", 8);
            break;
        case mPre:
            add (stepKnob, "preType", cx + 40, my, "TYPE", 17, 0); add (knob, "preDrive", cx + 140, my, "DRIVE", 27); add (knob, "preOut", cx + 235, my, "OUTPUT", 17, 0);
            break;
        case mDeEss:
            add (knob, "desFreq", cx + 30, my, "FREQUENCY", 16); add (knob, "desThresh", cx + 95, my, "THRESHOLD", 16); add (knob, "desRange", cx + 160, my, "RANGE", 16);
            add (toggle, "desListen", cx + 220, my + 8, "LISTEN", 8);
            break;
        case mFet:
            add (knob, "fetInput", cx + 28, my, "INPUT", 19); add (knob, "fetOutput", cx + 90, my, "OUTPUT", 19);
            add (knob, "fetAttack", cx + 146, my, "ATTACK", 13); add (knob, "fetRelease", cx + 190, my, "RELEASE", 13);
            for (int i = 0; i < 5; ++i)
            {
                static const char* lab[5] = { "4", "8", "12", "20", "ALL" };
                Ctl c; c.kind = choice; c.param = paramIndex ("fetRatio"); c.c = { cx + 232.0f, y + 22.0f + i * 18.0f }; c.r = (float) i; c.label = lab[i]; c.module = m; c.style = 100 + i;
                ctls.push_back (c);
            }
            break;
        case mOpto:
            add (knob, "optoGain", cx + 36, my, "GAIN", 24); add (knob, "optoPeak", cx + 120, my, "PEAK REDUCTION", 24);
            add (choice, "optoMode", cx + 190, my, "", 10);
            break;
        case mEq:
        {
            const char* g[5] = { "eq1Gain", "eq2Gain", "eq3Gain", "eq4Gain", "eq5Gain" };
            const char* f[5] = { "eq1Freq", "eq2Freq", "eq3Freq", "eq4Freq", "eq5Freq" };
            const char* q[5] = { "eq1Q", "eq2Q", "eq3Q", "eq4Q", "eq5Q" };
            const char* lab[5] = { "LOW", "LO-MID", "MID", "HI-MID", "HIGH" };
            for (int i = 0; i < 5; ++i)
            {
                const float bx = cx + 28 + i * 72;
                add (knob, g[i], bx, y + 40, lab[i], 14, 10 + i);
                add (knob, f[i], bx - 15, y + 90, "FREQ", 10, 10 + i);
                add (knob, q[i], bx + 15, y + 90, "Q", 10, 10 + i);
            }
            add (knob, "airGain", cx + 400, y + 40, "AIR", 14, 15);
            add (knob, "airFreq", cx + 400, y + 90, "AIR FREQ", 10, 15);
            break;
        }
        case mMatch:
            act ("refLoad", cx + 262, y + 30, "LOAD REF", 9);
            act ("learn", cx + 262, y + 60, "LEARN VOICE", 9);
            act ("refApply", cx + 262, y + 90, "APPLY", 9);
            add (knob, "matchAmount", cx + 360, my, "AMOUNT", 20);
            break;
        case mSlotA: case mSlotB:
            act ("slotLoad", cx + 300, y + 34, "LOAD", 9);
            act ("slotEdit", cx + 300, y + 62, "EDIT", 9);
            act ("slotRemove", cx + 300, y + 90, "REMOVE", 9);
            act ("slotScan", cx + 370, y + 34, "SCAN", 9);
            break;
        case mDoubler:
            add (knob, "dblWidth", cx + 40, my, "WIDTH", 19); add (knob, "dblDetune", cx + 110, my, "DETUNE", 19); add (knob, "dblMix", cx + 180, my, "MIX", 19);
            break;
        case mDelay:
            add (toggle, "dlySync", cx + 14, my - 18, "SYNC", 7); add (toggle, "dlyPing", cx + 14, my + 22, "PING", 7);
            add (stepKnob, "dlyDiv", cx + 56, my, "DIVISION", 14); add (knob, "dlyTime", cx + 102, my, "TIME", 14);
            add (knob, "dlyFeedback", cx + 148, my, "REPEATS", 14); add (knob, "dlyLowCut", cx + 194, my, "LOW CUT", 13);
            add (knob, "dlyHighCut", cx + 240, my, "HIGH CUT", 13); add (knob, "dlyTape", cx + 286, my, "TAPE", 13);
            add (knob, "dlyDuck", cx + 332, my, "DUCK", 13); add (knob, "dlyMix", cx + 384, my, "SEND", 17);
            break;
        default:
            add (stepKnob, "revType", cx + 40, my, "TYPE", 16); add (knob, "revPre", cx + 100, my, "PRE-DELAY", 15);
            add (knob, "revDecay", cx + 160, my, "DECAY", 17); add (knob, "revDamp", cx + 220, my, "DAMPING", 15);
            add (knob, "revDuck", cx + 280, my, "DUCKING", 15); add (knob, "revMix", cx + 345, my, "SEND", 19);
            break;
    }
}

// ============================================================================ estado de controles
float Panel::norm (const Ctl& c) const
{
    const auto& s = paramSpecs()[(size_t) c.param];
    const float v = host.getReal (c.param);
    float n = (v - s.min) / jmax (1.0e-6f, s.max - s.min);
    if (s.skewMid > s.min && s.skewMid < s.max && ! s.isChoice())
    {
        // perillas con curva (frecuencias, tiempos): el centro visual es skewMid
        NormalisableRange<float> r (s.min, s.max); r.setSkewForCentre (s.skewMid);
        n = r.convertTo0to1 (jlimit (s.min, s.max, v));
    }
    return jlimit (0.0f, 1.0f, n);
}

void Panel::setNorm (const Ctl& c, float n)
{
    const auto& s = paramSpecs()[(size_t) c.param];
    float v;
    if (s.skewMid > s.min && s.skewMid < s.max && ! s.isChoice()) { NormalisableRange<float> r (s.min, s.max); r.setSkewForCentre (s.skewMid); v = r.convertFrom0to1 (jlimit (0.0f, 1.0f, n)); }
    else v = s.min + jlimit (0.0f, 1.0f, n) * (s.max - s.min);
    if (s.isChoice()) v = std::round (v);
    host.setReal (c.param, v);
}

String Panel::valueText (const Ctl& c) const
{
    if (c.param < 0) return {};
    const auto& s = paramSpecs()[(size_t) c.param];
    const float v = host.getReal (c.param);
    if (s.isChoice()) return s.name + ": " + s.choices[jlimit (0, s.choices.size() - 1, (int) std::round (v))];
    if (s.unit == "Hz") return s.name + ": " + (v >= 1000 ? String (v / 1000.0f, 2) + " kHz" : String (roundToInt (v)) + " Hz");
    if (s.unit == "%") return s.name + ": " + String (roundToInt (v)) + " %";
    return s.name + ": " + String (v, std::abs (v) < 10 ? 2 : 1) + " " + s.unit;
}

// ============================================================================ dibujo: piezas
void Panel::drawKnob (Graphics& g, const Ctl& k, bool hot) const
{
    const float v = norm (k);
    const auto c = k.c; const float r = k.r;
    const float a0 = -2.35f, a1 = 2.35f, a = a0 + v * (a1 - a0);
    const Style st = k.module >= 0 ? styleOf (k.module) : Style { Colour(), Colour(), Colour (0xffe8e8e8), Colour (0xffe8e8e8), "", "", 0, true };
    const Colour ink = st.ink;
    // escala serigrafiada: marcas finas y mayores
    const int ticks = k.kind == stepKnob ? jmax (2, paramSpecs()[(size_t) k.param].choices.size()) - 1 : 20;
    for (int i = 0; i <= ticks; ++i)
    {
        const float t = a0 + (a1 - a0) * i / ticks;
        const bool major = k.kind == stepKnob || i % 5 == 0;
        g.setColour (ink.withAlpha (major ? 0.85f : 0.45f));
        const float r1 = r + 3.5f, r2 = r + (major ? 7.5f : 5.5f);
        g.drawLine (c.x + std::sin (t) * r1, c.y - std::cos (t) * r1, c.x + std::sin (t) * r2, c.y - std::cos (t) * r2, major ? 1.3f : 0.8f);
    }
    softShadow (g, { c.x - r, c.y - r, r * 2, r * 2 }, r, 0.45f, true);
    auto pointer = [&] (float from, float to, float w, Colour col) {
        g.setColour (col);
        g.drawLine (c.x + std::sin (a) * from, c.y - std::cos (a) * from, c.x + std::sin (a) * to, c.y - std::cos (a) * to, w);
    };
    switch (k.style)
    {
        case 1:   // perilla roja grande de previo: plastico brillante con faldon
        {
            g.setGradientFill (ColourGradient (Colour (0xff3a3a3a), c.x, c.y - r, Colour (0xff0a0a0a), c.x, c.y + r, false));
            g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
            const float cr = r * 0.8f;
            g.setGradientFill (ColourGradient (Colour (0xffff7a66), c.x - cr * 0.5f, c.y - cr * 0.7f, Colour (0xff7a120b), c.x + cr * 0.6f, c.y + cr, true));
            g.fillEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2);
            g.setColour (Colour (0xff4a0904)); g.drawEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2, 1.0f);
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.65f), c.x - cr * 0.3f, c.y - cr * 0.8f, Colours::white.withAlpha (0.0f), c.x, c.y, false));
            g.fillEllipse (c.x - cr * 0.7f, c.y - cr * 0.85f, cr * 1.2f, cr * 0.75f);
            pointer (cr * 0.2f, r * 0.97f, 2.6f, Colours::white);
            break;
        }
        case 2:   // cabeza de pollo de baquelita
        {
            g.setGradientFill (ColourGradient (Colour (0xff4a4a4a), c.x - r, c.y - r, Colour (0xff050505), c.x + r, c.y + r, false));
            g.fillEllipse (c.x - r * 0.78f, c.y - r * 0.78f, r * 1.56f, r * 1.56f);
            Path p; p.addRoundedRectangle (-r * 0.24f, -r * 1.08f, r * 0.48f, r * 2.16f, r * 0.22f);
            g.setColour (Colours::black.withAlpha (0.5f)); g.fillPath (p, AffineTransform::rotation (a).translated (c.x + 1.5f, c.y + 2.5f));
            g.setGradientFill (ColourGradient (Colour (0xff3c3c3c), c.x - r, c.y - r, Colour (0xff0b0b0b), c.x + r, c.y + r, false));
            g.fillPath (p, AffineTransform::rotation (a).translated (c));
            g.setColour (Colours::white.withAlpha (0.15f)); g.strokePath (p, PathStrokeType (0.8f), AffineTransform::rotation (a).translated (c));
            pointer (r * 0.35f, r * 1.0f, 2.0f, Colour (0xfff2f2f2));
            break;
        }
        case 4:   // crema vintage con faldon
        {
            g.setGradientFill (ColourGradient (Colour (0xff4a3f2a), c.x, c.y - r, Colour (0xff1e1810), c.x, c.y + r, false));
            g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
            const float cr = r * 0.78f;
            g.setGradientFill (ColourGradient (Colour (0xfffffaea), c.x - cr * 0.5f, c.y - cr * 0.6f, Colour (0xffb0a07a), c.x + cr, c.y + cr, true));
            g.fillEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2);
            g.setColour (Colours::white.withAlpha (0.6f)); g.fillEllipse (c.x - cr * 0.55f, c.y - cr * 0.75f, cr * 0.9f, cr * 0.5f);
            pointer (cr * 0.25f, r * 0.95f, 2.2f, Colour (0xff2b2418));
            break;
        }
        default:
        {
            // aluminio negro anodizado con moleteado y tapa (plateada o de color)
            g.setGradientFill (ColourGradient (Colour (0xff5a5b5e), c.x - r * 0.7f, c.y - r, Colour (0xff070708), c.x + r * 0.7f, c.y + r, false));
            g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
            const int teeth = jmax (24, (int) (r * 2.6f));
            for (int i = 0; i < teeth; ++i)
            {
                const float t = i * MathConstants<float>::twoPi / teeth;
                const float light = 0.5f + 0.5f * std::cos (t + 0.8f);   // luz desde arriba a la izquierda
                g.setColour (Colour::greyLevel (0.05f + light * 0.28f));
                g.drawLine (c.x + std::sin (t) * r * 0.8f, c.y - std::cos (t) * r * 0.8f, c.x + std::sin (t) * (r - 0.6f), c.y - std::cos (t) * (r - 0.6f), 1.1f);
            }
            g.setColour (Colours::white.withAlpha (0.12f)); g.drawEllipse (c.x - r + 0.5f, c.y - r + 0.5f, r * 2 - 1, r * 2 - 1, 0.8f);
            static const Colour eqCaps[6] = { Colour (0xffd9473a), Colour (0xffe39a2a), Colour (0xff3fae5a), Colour (0xff3a8fd9), Colour (0xff8c5ad9), Colour (0xffe8e8e8) };
            const Colour cap = k.style >= 10 && k.style <= 15 ? eqCaps[k.style - 10] : Colour (0xffd2d4d6);
            const float cr = r * 0.62f;
            g.setColour (Colours::black.withAlpha (0.5f)); g.fillEllipse (c.x - cr - 0.5f, c.y - cr + 0.8f, cr * 2 + 1, cr * 2 + 1);
            g.setGradientFill (ColourGradient (cap.brighter (0.5f), c.x - cr, c.y - cr, cap.darker (0.55f), c.x + cr, c.y + cr, false));
            g.fillEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2);
            // cepillado concentrico
            for (int i = 1; i < 6; ++i) { g.setColour (Colours::white.withAlpha (0.05f + 0.02f * (i & 1))); const float rr = cr * i / 6.0f; g.drawEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2, 0.5f); }
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.55f), c.x - cr * 0.4f, c.y - cr * 0.7f, Colours::white.withAlpha (0.0f), c.x, c.y, false));
            g.fillEllipse (c.x - cr * 0.75f, c.y - cr * 0.85f, cr * 1.2f, cr * 0.8f);
            pointer (cr * 0.15f, cr * 0.95f, 1.6f, Colour (0xff1a1a1a));
            pointer (cr * 1.08f, r * 0.96f, 2.2f, Colours::white);
            break;
        }
    }
    if (hot) { g.setColour (st.accent.withAlpha (0.35f)); g.drawEllipse (c.x - r - 3, c.y - r - 3, r * 2 + 6, r * 2 + 6, 1.4f); }
    g.setColour (ink);
    if (k.label.isNotEmpty()) text (g, k.label, { c.x - 36, c.y + r + 6, 72, 11 }, 8.0f);
    if (k.kind == stepKnob)
    {
        const auto& sp = paramSpecs()[(size_t) k.param];
        g.setColour (st.lightText ? st.accent : st.ink.withAlpha (0.8f));
        text (g, sp.choices[jlimit (0, sp.choices.size() - 1, (int) std::round (host.getReal (k.param)))], { c.x - 40, c.y + r + 16, 80, 10 }, 7.5f, false);
    }
}

void Panel::drawToggle (Graphics& g, const Ctl& t, bool on) const
{
    const Style st = t.module >= 0 ? styleOf (t.module) : Style { Colour(), Colour(), Colour (0xffe8e8e8), Colour (0xffff3a2a), "", "", 0, true };
    const auto c = t.c;
    // tuerca hexagonal cromada
    Path hex; hex.addPolygon (c, 6, 7.5f, 0.0f);
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillPath (hex, AffineTransform::translation (0.8f, 1.5f));
    g.setGradientFill (ColourGradient (Colour (0xfff5f5f5), c.x - 6, c.y - 6, Colour (0xff6a6a6a), c.x + 6, c.y + 6, false));
    g.fillPath (hex);
    g.setColour (Colour (0xff3a3a3a)); g.strokePath (hex, PathStrokeType (0.6f));
    g.setColour (Colour (0xff1a1a1a)); g.fillEllipse (c.x - 3.2f, c.y - 3.2f, 6.4f, 6.4f);
    // palanca (cilindro cromado con punta redonda)
    const float dir = on ? -1.0f : 1.0f;
    const Point<float> tip (c.x, c.y + dir * 12.5f);
    g.setColour (Colours::black.withAlpha (0.45f)); g.drawLine (c.x + 1.5f, c.y + 1.5f, tip.x + 2.0f, tip.y + 2.0f, 4.0f);
    Path bat; bat.startNewSubPath (c.x - 1.6f, c.y); bat.lineTo (tip.x - 2.4f, tip.y); bat.lineTo (tip.x + 2.4f, tip.y); bat.lineTo (c.x + 1.6f, c.y); bat.closeSubPath();
    g.setGradientFill (ColourGradient (Colour (0xff8a8a8a), c.x - 2.5f, c.y, Colour (0xfff8f8f8), c.x, c.y, false));
    g.fillPath (bat);
    g.setGradientFill (ColourGradient (Colours::white, tip.x - 1.5f, tip.y - 1.5f, Colour (0xff7a7a7a), tip.x + 3, tip.y + 3, true));
    g.fillEllipse (tip.x - 3.2f, tip.y - 3.2f, 6.4f, 6.4f);
    // LED de estado
    const Colour led = t.label == "POWER" ? Colour (0xffff3a2a) : st.accent;
    ledLens (g, { c.x + 15, c.y - 8 }, 2.8f, led, on);
    g.setColour (st.ink);
    if (t.label.isNotEmpty()) text (g, t.label, { c.x - 24, c.y + 14, 48, 10 }, 7.0f);
}

void Panel::drawVu (Graphics& g, Rectangle<float> r, float value, bool gr, const String& label) const
{
    // instrumento de bobina movil: caja negra, aro cromado, esfera retroiluminada y cristal
    softShadow (g, r, 6, 0.5f, false);
    g.setGradientFill (ColourGradient::vertical (Colour (0xff2a2a2c), r.getY(), Colour (0xff050505), r.getBottom()));
    g.fillRoundedRectangle (r, 6);
    auto ring = r.reduced (3.5f);
    g.setGradientFill (ColourGradient (Colour (0xfff2f2f2), ring.getX(), ring.getY(), Colour (0xff5b5b5b), ring.getRight(), ring.getBottom(), false));
    g.fillRoundedRectangle (ring, 4.5f);
    auto face = ring.reduced (2.2f);
    // esfera con luz calida desde abajo y vineta
    g.setGradientFill (ColourGradient (Colour (0xfffff2c6), face.getCentreX(), face.getBottom(), Colour (0xffd4b46a), face.getCentreX(), face.getY() - face.getHeight() * 0.3f, true));
    g.fillRoundedRectangle (face, 3.5f);
    g.setGradientFill (ColourGradient (Colours::transparentBlack, face.getCentreX(), face.getCentreY() + face.getHeight() * 0.2f, Colours::black.withAlpha (0.28f), face.getX(), face.getY(), true));
    g.fillRoundedRectangle (face, 3.5f);
    g.saveState();
    g.reduceClipRegion (face.toNearestInt());
    const Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.36f);
    const float rad = face.getHeight() * 0.98f;
    const float aMin = -0.72f, aMax = 0.72f;
    auto angleFor = [&] (float t) { return aMin + t * (aMax - aMin); };
    // dB -> posicion (curva de un VU real: -20..+3)
    auto posVu = [] (float db) { const float lin = std::pow (10.0f, db / 20.0f); return jlimit (0.0f, 1.0f, (lin - 0.1f) / (1.4125f - 0.1f)); };
    auto posGr = [] (float red) { return 1.0f - jlimit (0.0f, 1.0f, std::pow (red / 20.0f, 0.55f)); };
    // arco principal y zona roja
    Path arc; arc.addCentredArc (pivot.x, pivot.y, rad * 0.86f, rad * 0.86f, 0, angleFor (0.0f), angleFor (gr ? 1.0f : posVu (0.0f)), true);
    g.setColour (Colour (0xff1c1a16)); g.strokePath (arc, PathStrokeType (1.3f));
    if (! gr)
    {
        Path red; red.addCentredArc (pivot.x, pivot.y, rad * 0.875f, rad * 0.875f, 0, angleFor (posVu (0.0f)), angleFor (1.0f), true);
        g.setColour (Colour (0xffc62a1e)); g.strokePath (red, PathStrokeType (4.0f));
    }
    // marcas: finas cada dB y mayores con numero
    g.setFont (Font (FontOptions ("Arial", 7.5f, Font::bold)));
    if (! gr)
    {
        for (int db = -20; db <= 3; ++db)
        {
            const bool major = db == -20 || db == -10 || db == -7 || db == -5 || db == -3 || db == -2 || db == -1 || db == 0 || db == 1 || db == 2 || db == 3;
            if (db < -10 && db != -20 && db != -15) continue;
            const float a = angleFor (posVu ((float) db));
            g.setColour (db > 0 ? Colour (0xffc62a1e) : Colour (0xff1c1a16));
            g.drawLine (pivot.x + std::sin (a) * rad * 0.86f, pivot.y - std::cos (a) * rad * 0.86f, pivot.x + std::sin (a) * rad * (major ? 0.97f : 0.92f), pivot.y - std::cos (a) * rad * (major ? 0.97f : 0.92f), major ? 1.3f : 0.8f);
            if (major && db != -1 && db != 1 && db != -2)
                g.drawText (db > 0 ? "+" + String (db) : String (std::abs (db)), Rectangle<float> (pivot.x + std::sin (a) * rad * 1.06f - 9, pivot.y - std::cos (a) * rad * 1.06f - 5, 18, 10), Justification::centred);
        }
        // escala de porcentaje bajo el arco
        g.setColour (Colour (0xff4a4436));
        g.setFont (Font (FontOptions ("Arial", 6.0f, Font::plain)));
        for (int pc : { 0, 20, 40, 60, 80, 100 })
        {
            const float a = angleFor (jlimit (0.0f, 1.0f, (pc / 100.0f - 0.1f) / (1.4125f - 0.1f)));
            g.drawText (String (pc), Rectangle<float> (pivot.x + std::sin (a) * rad * 0.76f - 8, pivot.y - std::cos (a) * rad * 0.76f - 4, 16, 8), Justification::centred);
        }
    }
    else
    {
        for (int red : { 20, 15, 10, 7, 5, 3, 2, 1, 0 })
        {
            const float a = angleFor (posGr ((float) red));
            g.setColour (Colour (0xff1c1a16));
            g.drawLine (pivot.x + std::sin (a) * rad * 0.86f, pivot.y - std::cos (a) * rad * 0.86f, pivot.x + std::sin (a) * rad * 0.96f, pivot.y - std::cos (a) * rad * 0.96f, 1.2f);
            g.drawText (String (red), Rectangle<float> (pivot.x + std::sin (a) * rad * 1.05f - 9, pivot.y - std::cos (a) * rad * 1.05f - 5, 18, 10), Justification::centred);
        }
    }
    // rotulos de la esfera
    g.setColour (Colour (0xff2a251c));
    g.setFont (Font (FontOptions ("Georgia", face.getHeight() * 0.2f, Font::bold | Font::italic)));
    g.drawText (gr ? "GR" : "VU", Rectangle<float> (face.getX(), face.getY() + face.getHeight() * 0.42f, face.getWidth(), face.getHeight() * 0.24f), Justification::centred);
    g.setFont (Font (FontOptions ("Arial", 6.5f, Font::bold)).withExtraKerningFactor (0.15f));
    g.drawText (label, Rectangle<float> (face.getX(), face.getBottom() - 12, face.getWidth(), 9), Justification::centred);
    // aguja con sombra y contrapeso
    const float t = gr ? posGr (value) : posVu (jlimit (-25.0f, 6.0f, value));
    const float a = angleFor (t);
    const Point<float> tip (pivot.x + std::sin (a) * rad * 0.99f, pivot.y - std::cos (a) * rad * 0.99f);
    g.setColour (Colours::black.withAlpha (0.18f)); g.drawLine (pivot.x + 3, pivot.y + 2, tip.x + 3, tip.y + 2, 1.6f);
    g.setColour (Colour (0xff141414)); g.drawLine (pivot.x, pivot.y, tip.x, tip.y, 1.2f);
    g.setColour (Colour (0xffb5281c)); g.drawLine (pivot.x + std::sin (a) * rad * 0.8f, pivot.y - std::cos (a) * rad * 0.8f, tip.x, tip.y, 1.3f);
    g.restoreState();
    // tapa del pivote (abajo, fuera de la esfera)
    g.setGradientFill (ColourGradient (Colour (0xff3a3a3a), face.getCentreX(), face.getBottom() - 6, Colour (0xff050505), face.getCentreX(), face.getBottom() + 6, false));
    g.fillRect (face.getX(), face.getBottom() - 3.5f, face.getWidth(), 3.5f);
    // cristal: reflejo diagonal y sombra interior superior
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.32f), face.getX(), face.getY(), Colours::white.withAlpha (0.0f), face.getX() + face.getWidth() * 0.55f, face.getY() + face.getHeight() * 0.7f, false));
    Path glare; glare.startNewSubPath (face.getX(), face.getY()); glare.lineTo (face.getX() + face.getWidth() * 0.62f, face.getY());
    glare.lineTo (face.getX(), face.getY() + face.getHeight() * 0.75f); glare.closeSubPath();
    g.fillPath (glare);
    g.setGradientFill (ColourGradient::vertical (Colours::black.withAlpha (0.35f), face.getY(), Colours::transparentBlack, face.getY() + 7));
    g.fillRect (face.withHeight (7));
}

void Panel::drawLeds (Graphics& g, Rectangle<float> r, float grDb) const
{
    // columna de LEDs rectangulares con marco y difusor
    g.setColour (Colour (0xff050505)); g.fillRoundedRectangle (r.expanded (3, 3), 3);
    g.setColour (Colours::white.withAlpha (0.12f)); g.drawRoundedRectangle (r.expanded (3, 3), 3, 0.8f);
    const int n = 10;
    const float h = r.getHeight() / n;
    for (int i = 0; i < n; ++i)
    {
        const float th = (i + 1) * 2.0f;
        const bool on = grDb >= th - 1.0f;
        const Colour c = i < 5 ? Colour (0xff3ddc6a) : i < 8 ? Colour (0xffffc23a) : Colour (0xffff3a2a);
        auto led = Rectangle<float> (r.getX(), r.getY() + i * h + 1.2f, r.getWidth(), h - 2.4f);
        if (on) { g.setColour (c.withAlpha (0.35f)); g.fillRoundedRectangle (led.expanded (2.5f), 3); }
        g.setGradientFill (ColourGradient::vertical (on ? c.brighter (0.6f) : c.darker (1.7f), led.getY(), on ? c.darker (0.1f) : c.darker (2.2f), led.getBottom()));
        g.fillRoundedRectangle (led, 1.2f);
        g.setColour (Colours::white.withAlpha (on ? 0.5f : 0.12f));
        g.fillRect (led.getX() + 1, led.getY() + 0.6f, led.getWidth() - 2, 1.0f);
    }
}

void Panel::drawTuner (Graphics& g, Rectangle<float> r, bool big) const
{
    auto& t = host.engine().tune;
    g.setColour (Colour (0xff050608)); g.fillRoundedRectangle (r, 4);
    g.setColour (Colour (0xff35b8ff).withAlpha (0.12f)); g.fillRoundedRectangle (r.reduced (2), 3);
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const bool v = t.voiced.load();
    const float midi = t.detectedMidi.load();
    const int nearest = (int) std::round (midi);
    const float cents = (midi - nearest) * 100.0f;
    g.setColour (v ? Colour (0xff7fd4ff) : Colour (0xff35506a));
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), big ? 34.0f : 22.0f, Font::bold)));
    g.drawText (v ? String (names[((nearest % 12) + 12) % 12]) + String (nearest / 12 - 1) : String ("--"), r.withHeight (r.getHeight() * 0.55f), Justification::centred);
    // barra de cents con la correccion
    auto bar = Rectangle<float> (r.getX() + 10, r.getBottom() - (big ? 34 : 24), r.getWidth() - 20, 6);
    g.setColour (Colour (0xff1c2a36)); g.fillRoundedRectangle (bar, 3);
    g.setColour (Colour (0xff7fd4ff).withAlpha (0.5f)); g.fillRect (bar.getCentreX() - 0.5f, bar.getY() - 3, 1.0f, bar.getHeight() + 6);
    if (v)
    {
        const float x = bar.getCentreX() + jlimit (-50.0f, 50.0f, cents) / 50.0f * bar.getWidth() * 0.5f;
        g.setColour (std::abs (cents) < 8 ? Colour (0xff3ddc6a) : Colour (0xffffc23a));
        g.fillEllipse (x - 5, bar.getCentreY() - 5, 10, 10);
        const float corr = t.correctionCents.load();
        const float cx = bar.getCentreX() + jlimit (-50.0f, 50.0f, cents + corr) / 50.0f * bar.getWidth() * 0.5f;
        g.setColour (Colour (0xff35b8ff)); g.drawLine (cx, bar.getY() - 4, cx, bar.getBottom() + 4, 2.0f);
    }
    g.setColour (Colour (0xff7fd4ff).withAlpha (0.8f));
    g.setFont (bold (big ? 9.5f : 8.0f));
    g.drawText (v ? String (cents >= 0 ? "+" : "") + String (roundToInt (cents)) + " ct   corr " + String (roundToInt (t.correctionCents.load())) + " ct   " + String (t.detectedHz.load(), 1) + " Hz" : String ("SIN NOTA"),
                Rectangle<float> (r.getX(), r.getBottom() - (big ? 22 : 15), r.getWidth(), 12), Justification::centred);
}

void Panel::drawSpectrum (Graphics& g, Rectangle<float> r) const
{
    g.setColour (Colour (0xff060708)); g.fillRoundedRectangle (r, 4);
    auto a = r.reduced (6);
    g.setColour (Colour (0xff1d2a24));
    for (double f : { 100.0, 1000.0, 10000.0 })
    {
        const float x = a.getX() + (float) (std::log10 (f / 20.0) / 3.0) * a.getWidth();
        g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
    }
    for (int d = 0; d < 4; ++d) g.drawHorizontalLine ((int) (a.getY() + d * a.getHeight() / 4), a.getX(), a.getRight());
    Path p;
    const double sr = jmax (8000.0, host.engine().sampleRate());
    bool started = false;
    for (int px = 0; px < (int) a.getWidth(); px += 2)
    {
        const double f = 20.0 * std::pow (1000.0, px / a.getWidth());
        const int bin = jlimit (1, 1023, (int) (f / (sr / 2048.0)));
        const float db = specAvg[(size_t) bin];
        const float y = a.getBottom() - jlimit (0.0f, 1.0f, (db + 90.0f) / 84.0f) * a.getHeight();
        if (! started) { p.startNewSubPath (a.getX() + px, y); started = true; } else p.lineTo (a.getX() + px, y);
    }
    Path fill (p); fill.lineTo (a.getRight(), a.getBottom()); fill.lineTo (a.getX(), a.getBottom()); fill.closeSubPath();
    g.setGradientFill (ColourGradient::vertical (Colour (0xff3ddc6a).withAlpha (0.45f), a.getY(), Colour (0xff3ddc6a).withAlpha (0.05f), a.getBottom()));
    g.fillPath (fill);
    g.setColour (Colour (0xff7dffa5)); g.strokePath (p, PathStrokeType (1.2f));
    g.setColour (Colour (0xff4a6a58));
    text (g, "100", { a.getX() + (float) (std::log10 (5.0) / 3.0) * a.getWidth() - 12, a.getBottom() - 10, 24, 9 }, 7.0f, false);
    text (g, "1k", { a.getX() + (float) (std::log10 (50.0) / 3.0) * a.getWidth() - 12, a.getBottom() - 10, 24, 9 }, 7.0f, false);
    text (g, "10k", { a.getX() + (float) (std::log10 (500.0) / 3.0) * a.getWidth() - 12, a.getBottom() - 10, 24, 9 }, 7.0f, false);
}

void Panel::drawMatchCurve (Graphics& g, Rectangle<float> r) const
{
    g.setColour (Colour (0xff050505)); g.fillRoundedRectangle (r, 4);
    auto a = r.reduced (6, 14);
    g.setColour (Colour (0xff2a2416)); g.drawHorizontalLine ((int) a.getCentreY(), a.getX(), a.getRight());
    const auto curve = host.engine().getMatchCurve();
    const float amt = host.getReal (paramIndex ("matchAmount")) / 100.0f;
    Path p;
    for (int i = 0; i < MatchEq::bands; ++i)
    {
        const float x = a.getX() + a.getWidth() * i / (MatchEq::bands - 1);
        const float y = a.getCentreY() - curve[(size_t) i] * amt / 12.0f * a.getHeight() * 0.5f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (Colour (0xffffc23a)); g.strokePath (p, PathStrokeType (1.6f));
    g.setColour (Colour (0xffffc23a).withAlpha (0.8f));
    g.setFont (bold (8.5f));
    String s = host.reference.valid || host.reference.name.isNotEmpty() ? "REF: " + host.reference.name : String ("ARRASTRA UNA CANCION DE REFERENCIA");
    if (learning) s = "APRENDIENDO TU VOZ... " + String (learnPos / jmax (1.0, host.engine().sampleRate()), 1) + " s";
    g.drawText (s, r.reduced (6, 2).withHeight (12), Justification::centredLeft, true);
    if (host.voice.valid) g.drawText ("VOZ APRENDIDA", r.reduced (6, 2).withTrimmedTop (r.getHeight() - 16), Justification::centredRight);
}

void Panel::drawRack (Graphics& g, Rectangle<float> r)
{
    // rieles con agujeros
    for (float x : { r.getX() - 8, r.getRight() - 4 })
    {
        g.setGradientFill (ColourGradient::horizontal (Colour (0xff2a2b2e), x, Colour (0xff4a4c50), x + 12));
        g.fillRect (x, r.getY() - 6, 12.0f, r.getHeight() + 12);
        g.setColour (Colour (0xff0b0b0c));
        for (float y = r.getY(); y < r.getBottom(); y += 15.7f) g.fillRoundedRectangle (x + 3, y, 6, 8, 1.5f);
    }
}

void Panel::drawUnit (Graphics& g, int m)
{
    const auto r = unitRect[(size_t) m];
    const Style st = styleOf (m);
    // sombra y frontal con orejas
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillRect (r.translated (0, 3));
    g.setGradientFill (ColourGradient::vertical (st.plate, r.getY(), st.plate2, r.getBottom()));
    g.fillRect (r);
    // textura: cepillado horizontal
    Random rnd (m * 31 + 7);
    for (int i = 0; i < 40; ++i)
    {
        g.setColour ((st.lightText ? Colours::white : Colours::black).withAlpha (0.015f + rnd.nextFloat() * 0.02f));
        g.drawHorizontalLine ((int) (r.getY() + rnd.nextFloat() * r.getHeight()), r.getX(), r.getRight());
    }
    g.setColour (Colours::white.withAlpha (0.18f)); g.drawHorizontalLine ((int) r.getY(), r.getX(), r.getRight());
    g.setColour (Colours::black.withAlpha (0.5f)); g.drawHorizontalLine ((int) r.getBottom() - 1, r.getX(), r.getRight());
    // orejas y tornillos
    for (float ex : { r.getX(), r.getRight() - ear })
    {
        g.setColour (Colours::black.withAlpha (0.15f)); g.fillRect (ex, r.getY(), ear, r.getHeight());
        g.setColour (Colours::black.withAlpha (0.35f)); g.drawVerticalLine ((int) (ex < r.getCentreX() ? ex + ear : ex), r.getY() + 4, r.getBottom() - 4);
        for (float sy : { r.getY() + 16, r.getBottom() - 16 })
        {
            const float sx = ex + ear / 2;
            g.setGradientFill (ColourGradient (Colour (0xffdedede), sx - 4, sy - 4, Colour (0xff5a5a5a), sx + 4, sy + 4, false));
            g.fillEllipse (sx - 5, sy - 5, 10, 10);
            g.setColour (Colour (0xff2a2a2a)); g.drawLine (sx - 3.5f, sy, sx + 3.5f, sy, 1.4f); g.drawLine (sx, sy - 3.5f, sx, sy + 3.5f, 1.4f);
        }
    }
    const float x0 = r.getX() + ear, y = r.getY();
    // marca y modelo
    g.setColour (st.ink);
    String brand = st.brand;
    if (m == mSlotA || m == mSlotB) brand = m == mSlotA ? "INSERT A" : "INSERT B";
    text (g, brand, { x0 + 8, y + 10, 150, 22 }, 17.0f, true, Justification::centredLeft, 0.08f);
    g.setColour (st.ink.withAlpha (0.75f));
    text (g, st.model, { x0 + 8, y + 32, 155, 20 }, 7.5f, true, Justification::topLeft, 0.12f);
    g.setColour (st.accent.withAlpha (0.8f));
    g.fillRect (x0 + 8, y + 54, 40.0f, 2.0f);
    // posicion en la cadena
    const auto order = host.engine().getOrder();
    const int pos = (int) (std::find (order.begin(), order.end(), m) - order.begin());
    g.setColour (st.ink.withAlpha (0.5f));
    text (g, m < numChain ? String (pos + 1).paddedLeft ('0', 2) : String ("FX"), { r.getRight() - ear - 34, y + 6, 28, 12 }, 9.0f, true, Justification::centredRight);
    const float cx = x0 + 168;
    // widgets propios de cada unidad
    switch (m)
    {
        case mGate: drawLeds (g, { r.getRight() - ear - 40, y + 22, 12, 80 }, grVu[(size_t) m]);
            g.setColour (st.ink); text (g, "GR", { r.getRight() - ear - 52, y + 104, 36, 10 }, 7.0f);
            {
                const bool open = grVu[(size_t) m] < 1.0f;
                const Point<float> lp (cx + 340, y + 40);
                g.setColour (open ? Colour (0xff3ddc6a) : Colour (0xff1c4a2a)); g.fillEllipse (lp.x - 5, lp.y - 5, 10, 10);
                g.setColour (st.ink); text (g, "OPEN", { lp.x - 20, lp.y + 8, 40, 10 }, 7.0f);
            }
            break;
        case mHpf:
        {
            auto d = Rectangle<float> (cx + 170, y + 18, 260, 82);
            g.setColour (Colour (0xff0b0c0d)); g.fillRoundedRectangle (d, 4);
            const float hz = host.getReal (paramIndex ("hpfFreq"));
            const bool steep = host.getReal (paramIndex ("hpfSlope")) > 0.5f;
            Path p;
            for (int px = 0; px <= (int) d.getWidth() - 12; px += 2)
            {
                const double f = 20.0 * std::pow (1000.0, px / (d.getWidth() - 12));
                const double rr = f / hz;
                const double mag = steep ? 1.0 / std::sqrt (1 + std::pow (1 / rr, 8)) : 1.0 / std::sqrt (1 + std::pow (1 / rr, 4));
                const float yy = d.getY() + 14 - (float) (20 * std::log10 (jmax (1e-6, mag))) / 48.0f * (d.getHeight() - 24);
                if (px == 0) p.startNewSubPath (d.getX() + 6 + px, jmin (d.getBottom() - 6, yy)); else p.lineTo (d.getX() + 6 + px, jmin (d.getBottom() - 6, yy));
            }
            g.setColour (st.accent); g.strokePath (p, PathStrokeType (1.6f));
            g.setColour (st.accent.withAlpha (0.7f));
            text (g, String (roundToInt (hz)) + " Hz  " + (steep ? "24" : "12") + " dB/oct", d.reduced (6, 4).withHeight (12), 8.5f, true, Justification::centredRight);
            break;
        }
        case mTune: drawTuner (g, { cx - 2, y + 12, 160, 82 }, false); break;
        case mPre: drawVu (g, { cx + 300, y + 14, 150, 90 }, Decibels::gainToDecibels (host.engine().outRms.load() + 1e-6f) + 18.0f, false, "OUTPUT VU"); break;
        case mDeEss: drawLeds (g, { cx + 270, y + 22, 12, 80 }, grVu[(size_t) m]); g.setColour (st.ink); text (g, "GR", { cx + 258, y + 104, 36, 10 }, 7.0f); break;
        case mFet:
            g.setColour (st.ink); text (g, "RATIO", { cx + 212, y + 6, 40, 10 }, 7.0f);
            drawVu (g, { cx + 268, y + 14, 170, 90 }, grVu[(size_t) m], true, "GAIN REDUCTION");
            break;
        case mOpto: drawVu (g, { cx + 236, y + 10, 210, 98 }, grVu[(size_t) m], true, "GAIN REDUCTION"); break;
        case mMatch: drawMatchCurve (g, { cx - 2, y + 12, 220, 92 }); break;
        case mSlotA: case mSlotB:
        {
            const int slot = m == mSlotA ? 0 : 1;
            auto d = Rectangle<float> (cx - 2, y + 22, 270, 70);
            g.setColour (Colour (0xff070809)); g.fillRoundedRectangle (d, 4);
            const String nm = host.slots().slotName (slot);
            g.setColour (nm.isNotEmpty() ? st.accent : st.ink.withAlpha (0.4f));
            g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 16.0f, Font::bold)));
            g.drawFittedText (nm.isNotEmpty() ? nm.toUpperCase() : String ("VACIO - CARGA UN VST3"), d.reduced (10).toNearestInt(), Justification::centredLeft, 2);
            if (auto* p = host.slots().instance (slot))
            {
                g.setColour (st.ink.withAlpha (0.6f)); g.setFont (bold (8.0f));
                PluginDescription pd; p->fillInPluginDescription (pd);
                g.drawText (pd.manufacturerName + "  VST3", d.reduced (10, 6).withTrimmedTop (d.getHeight() - 22), Justification::centredLeft);
            }
            break;
        }
        case mDoubler:
        {
            auto d = Rectangle<float> (cx + 230, y + 16, 200, 86);
            g.setColour (Colour (0xff0b0910)); g.fillRoundedRectangle (d, 4);
            const float w = host.getReal (paramIndex ("dblWidth")) / 100.0f * host.getReal (paramIndex ("dblMix")) / 100.0f;
            g.setColour (st.accent.withAlpha (0.5f));
            g.fillEllipse (d.getCentreX() - 10 - w * 80, d.getCentreY() - 18, 20 + w * 160, 36);
            g.setColour (st.accent); text (g, "L", d.withWidth (20), 9.0f); text (g, "R", d.withTrimmedLeft (d.getWidth() - 20), 9.0f);
            text (g, "MONO OK", d.withTrimmedTop (d.getHeight() - 16), 7.5f);
            break;
        }
        case mDelay:
        {
            // ventana de la cinta
            auto d = Rectangle<float> (cx + 420, y + 16, 34, 86);
            g.setColour (Colour (0xff2b2418)); g.fillRoundedRectangle (d, 3);
            g.setColour (Colour (0xff6b4a2a)); g.fillRect (d.reduced (6, 10));
            break;
        }
        case mEq: break;
        case mReverb:
        {
            auto d = Rectangle<float> (x0 + 92, y + 80, 56, 24);
            g.setColour (Colour (0xff080808)); g.fillRoundedRectangle (d, 3);
            g.setColour (Colour (0xffff8a3a));
            g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 11.0f, Font::bold)));
            g.drawText (String (host.getReal (paramIndex ("revDecay")), 1) + "s", d, Justification::centred);
            break;
        }
        default: break;
    }
    // bypass: el frontal se oscurece
    const bool on = host.engine().solo.load() >= 0 ? host.engine().solo.load() == m : host.getReal (paramIndex (moduleOnParam (m))) > 0.5f;
    if (! on) { g.setColour (Colours::black.withAlpha (0.35f)); g.fillRect (r.withTrimmedLeft (ear + 150).withTrimmedRight (ear)); }
}

void Panel::drawHeader (Graphics& g)
{
    auto r = Rectangle<float> (20, 10, baseW - 40.0f, 190);
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillRect (r.translated (0, 3));
    g.setGradientFill (ColourGradient::vertical (Colour (0xff2b2d31), r.getY(), Colour (0xff17181b), r.getBottom()));
    g.fillRect (r);
    for (float ex : { r.getX(), r.getRight() - ear })
    {
        g.setColour (Colours::black.withAlpha (0.25f)); g.fillRect (ex, r.getY(), ear, r.getHeight());
        for (float sy : { r.getY() + 18, r.getCentreY(), r.getBottom() - 18 })
        {
            const float sx = ex + ear / 2;
            g.setGradientFill (ColourGradient (Colour (0xffdedede), sx - 4, sy - 4, Colour (0xff5a5a5a), sx + 4, sy + 4, false));
            g.fillEllipse (sx - 5, sy - 5, 10, 10);
            g.setColour (Colour (0xff2a2a2a)); g.drawLine (sx - 3.5f, sy, sx + 3.5f, sy, 1.4f);
        }
    }
    // logo
    g.setColour (Colour (0xffeef1f4));
    text (g, "VOCALSTUDIO", { 54, 20, 250, 30 }, 26.0f, true, Justification::centredLeft, 0.06f);
    g.setColour (Colour (0xffff4a3a));
    text (g, "PRO", { 254, 20, 60, 30 }, 26.0f, true, Justification::centredLeft, 0.06f);
    g.setColour (Colour (0xff9aa2ad));
    text (g, "VOCAL CHAIN PROCESSOR", { 56, 48, 250, 12 }, 8.5f, true, Justification::centredLeft, 0.25f);
    // pantalla de presets
    auto lcd = Rectangle<float> (50, 70, 250, 66);
    g.setColour (Colour (0xff0a0f0c)); g.fillRoundedRectangle (lcd, 4);
    g.setColour (Colour (0xff7dffa5).withAlpha (0.08f)); g.fillRoundedRectangle (lcd.reduced (2), 3);
    g.setColour (Colour (0xff7dffa5));
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 9.5f, Font::bold)));
    String cat;
    for (auto& p : factoryPresets()) if (p.name == host.presetName) cat = p.category;
    g.drawText (cat.isNotEmpty() ? cat.toUpperCase() : String ("PRESET"), lcd.reduced (8, 6).withHeight (12), Justification::centredLeft);
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 15.0f, Font::bold)));
    g.drawFittedText (Time::getMillisecondCounter() < toastUntil ? toast : host.presetName, lcd.reduced (8, 6).withTrimmedTop (16).toNearestInt(), Justification::centredLeft, 2);
    // VU de entrada y salida
    drawVu (g, { 318, 22, 150, 106 }, vuIn, false, "INPUT");
    drawVu (g, { 478, 22, 150, 106 }, vuOut, false, "OUTPUT");
    g.setColour (Colour (0xff9aa2ad));
    text (g, "PEAK IN " + String (Decibels::gainToDecibels (host.engine().inPeak.load() + 1e-9f), 1) + "   OUT " + String (Decibels::gainToDecibels (host.engine().outPeak.load() + 1e-9f), 1) + " dBFS", { 318, 136, 310, 12 }, 8.0f);
    g.setColour (Colour (0xff9aa2ad));
    text (g, "LATENCIA " + String (host.engine().latencySamples() * 1000.0 / jmax (1.0, host.engine().sampleRate()), 1) + " ms", { 318, 152, 310, 12 }, 8.0f, false);
    // afinador y analizador
    drawTuner (g, { 642, 22, 220, 126 }, true);
    g.setColour (Colour (0xff9aa2ad)); text (g, "PITCH", { 642, 152, 220, 12 }, 8.0f);
    drawSpectrum (g, { 876, 22, 240, 126 });
    g.setColour (Colour (0xff9aa2ad)); text (g, "SPECTRUM", { 876, 152, 240, 12 }, 8.0f);
    // standalone
    if (auto* s = host.studio())
    {
        g.setColour (Colour (0xff9aa2ad));
        String st = s->beatName().isNotEmpty() ? s->beatName() : String ("sin beat");
        if (s->isRecording()) st = "GRABANDO " + String (s->recordedSeconds(), 1) + " s";
        text (g, st, { 1134, 152, 200, 10 }, 7.5f, false);
    }
}

void Panel::paint (Graphics& g)
{
    g.fillAll (Colour (0xff111214));
    drawHeader (g);
    for (int c = 0; c < 2; ++c) drawRack (g, { colX[c], rackTop, colW, 7 * (unitH + unitGap) - unitGap });
    for (int m = 0; m < numModules; ++m) drawUnit (g, m);
    for (int i = 0; i < (int) ctls.size(); ++i)
    {
        const auto& c = ctls[(size_t) i];
        if (c.kind == knob || c.kind == stepKnob) drawKnob (g, c, i == hover || i == drag);
        else if (c.kind == toggle) drawToggle (g, c, host.getReal (c.param) > 0.5f);
        else if (c.kind == choice)
        {
            const Style st = c.module >= 0 ? styleOf (c.module) : styleOf (mGate);
            const auto& s = paramSpecs()[(size_t) c.param];
            const int cur = (int) std::round (host.getReal (c.param));
            const bool pushBtn = c.style >= 100;
            auto b = pushBtn ? Rectangle<float> (c.c.x - 14, c.c.y - 7, 28, 14) : Rectangle<float> (c.c.x - 30, c.c.y - 9, 60, 18);
            if (pushBtn) pushButton (g, b, c.label, cur == c.style - 100, Colour (0xfff4f1e6), drag == i, true);
            else
            {
                // selector tipo ventana: pantalla pequena con el valor
                g.setColour (Colours::black.withAlpha (0.8f)); g.fillRoundedRectangle (b.expanded (2), 3);
                g.setGradientFill (ColourGradient::vertical (Colour (0xff0a0b0c), b.getY(), Colour (0xff1a1c1f), b.getBottom()));
                g.fillRoundedRectangle (b, 2);
                g.setColour (st.accent.withAlpha (0.12f)); g.fillRoundedRectangle (b.reduced (1.5f), 2);
                g.setColour (st.lightText ? st.accent : Colour (0xffffb84a));
                text (g, s.choices[jlimit (0, s.choices.size() - 1, cur)], b, 8.0f);
                g.setColour (Colours::white.withAlpha (0.1f)); g.fillRect (b.reduced (2, 0).withHeight (b.getHeight() * 0.4f).translated (0, 1));
            }
            if (! pushBtn && c.label.isNotEmpty()) { g.setColour (st.ink); text (g, c.label, { c.c.x - 30, c.c.y + 11, 60, 10 }, 7.0f); }
        }
        else
        {
            // pulsadores (acciones)
            const Style st = c.module >= 0 ? styleOf (c.module) : styleOf (mTune);
            const float bw = c.label.length() > 4 ? 68.0f : c.label.length() > 1 ? 30.0f : 24.0f;
            auto b = Rectangle<float> (c.c.x - bw / 2, c.c.y - 8, bw, 16);
            bool lit = false;
            if (c.action == "solo") lit = host.engine().solo.load() == c.module;
            if (c.action == "learn") lit = learning;
            if (c.action == "rec") lit = host.studio() != nullptr && host.studio()->isRecording();
            if (c.action == "beatPlay") lit = host.studio() != nullptr && host.studio()->isPlaying();
            const Colour litCol = c.action == "rec" ? Colour (0xffff3a2a) : c.action == "beatPlay" ? Colour (0xff3ddc6a) : Colour (0xffffc23a);
            pushButton (g, b, c.label, lit, litCol, drag == i, false);
        }
    }
    // valor bajo el raton
    const int show = drag >= 0 ? drag : hover;
    if (show >= 0 && ctls[(size_t) show].param >= 0)
    {
        const auto& c = ctls[(size_t) show];
        const String t = valueText (c);
        g.setFont (bold (12.0f));
        const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 16;
        auto rr = Rectangle<float> (jlimit (4.0f, baseW - w - 4, c.c.x - w / 2), jmax (2.0f, c.c.y - c.r - 30), w, 20);
        g.setColour (Colour (0xf0101010)); g.fillRoundedRectangle (rr, 4);
        g.setColour (Colour (0xff7dffa5)); g.drawText (t, rr, Justification::centred);
    }
}

// ============================================================================ interaccion
int Panel::hitCtl (Point<float> p) const
{
    for (int i = (int) ctls.size() - 1; i >= 0; --i)
    {
        const auto& c = ctls[(size_t) i];
        bool hit;
        if (c.kind == knob || c.kind == stepKnob) hit = p.getDistanceFrom (c.c) < c.r + 5;
        else if (c.kind == toggle) hit = Rectangle<float> (c.c.x - 12, c.c.y - 14, 34, 28).contains (p);
        else if (c.kind == choice) hit = (c.style >= 100 ? Rectangle<float> (c.c.x - 14, c.c.y - 7, 28, 14) : Rectangle<float> (c.c.x - 30, c.c.y - 9, 60, 18)).contains (p);
        else { const float bw = c.label.length() > 4 ? 68.0f : c.label.length() > 1 ? 30.0f : 24.0f; hit = Rectangle<float> (c.c.x - bw / 2, c.c.y - 8, bw, 16).contains (p); }
        if (hit) return i;
    }
    return -1;
}

void Panel::mouseMove (const MouseEvent& e)
{
    const int h = hitCtl (e.position);
    if (h != hover) { hover = h; repaint(); }
}

void Panel::mouseDown (const MouseEvent& e)
{
    drag = hitCtl (e.position);
    if (drag < 0) return;
    auto& c = ctls[(size_t) drag];
    if (c.kind == knob || c.kind == stepKnob) { dragStart = norm (c); host.beginEdit (c.param); }
}

void Panel::mouseDrag (const MouseEvent& e)
{
    if (drag < 0) return;
    auto& c = ctls[(size_t) drag];
    if (c.kind != knob && c.kind != stepKnob) return;
    const float sens = c.kind == stepKnob ? 300.0f : (e.mods.isShiftDown() ? 900.0f : 220.0f);
    setNorm (c, dragStart - (float) e.getDistanceFromDragStartY() / sens);
    repaint();
}

void Panel::mouseUp (const MouseEvent& e)
{
    if (drag >= 0)
    {
        auto c = ctls[(size_t) drag];
        if (c.kind == knob || c.kind == stepKnob)
        {
            host.endEdit (c.param);
            if (c.kind == stepKnob && e.getDistanceFromDragStart() < 3)   // clic = siguiente posicion
            {
                const auto& s = paramSpecs()[(size_t) c.param];
                host.setReal (c.param, (float) (((int) std::round (host.getReal (c.param)) + 1) % s.choices.size()));
            }
        }
        else if (hitCtl (e.position) == drag) press (c, e);
    }
    drag = -1;
    repaint();
}

void Panel::mouseDoubleClick (const MouseEvent& e)
{
    const int h = hitCtl (e.position);
    if (h < 0 || ctls[(size_t) h].kind != knob) return;
    host.setReal (ctls[(size_t) h].param, paramSpecs()[(size_t) ctls[(size_t) h].param].def);
    repaint();
}

void Panel::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int h = hitCtl (e.position);
    if (h < 0 || ctls[(size_t) h].kind != knob) return;
    setNorm (ctls[(size_t) h], norm (ctls[(size_t) h]) + w.deltaY * 0.06f);
    repaint();
}

void Panel::press (const Ctl& c, const MouseEvent&)
{
    if (c.kind == toggle) { host.setReal (c.param, host.getReal (c.param) > 0.5f ? 0.0f : 1.0f); return; }
    if (c.kind == choice)
    {
        const auto& s = paramSpecs()[(size_t) c.param];
        if (c.style >= 100) host.setReal (c.param, (float) (c.style - 100));
        else host.setReal (c.param, (float) (((int) std::round (host.getReal (c.param)) + 1) % s.choices.size()));
        return;
    }
    if (c.kind == button) action (c.action, c.module);
}

void Panel::action (const String& a, int m)
{
    auto& eng = host.engine();
    if (a == "solo") { eng.solo = eng.solo.load() == m ? -1 : m; say (eng.solo.load() >= 0 ? "SOLO " + moduleName (m) : "SOLO OFF"); }
    else if (a == "up" || a == "down") { eng.moveModule (m, a == "up" ? -1 : 1); layout(); }
    else if (a == "presetPrev" || a == "presetNext")
    {
        const auto& f = factoryPresets();
        int i = 0;
        for (int k = 0; k < (int) f.size(); ++k) if (f[(size_t) k].name == host.presetName) i = k;
        i = (i + (a == "presetNext" ? 1 : (int) f.size() - 1)) % (int) f.size();
        host.applyPreset (f[(size_t) i]);
    }
    else if (a == "presetMenu") showPresetMenu();
    else if (a == "presetSave") savePreset();
    else if (a == "refLoad")
    {
        auto fc = std::make_shared<FileChooser> ("Cancion o voz de referencia", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
        SafePointer<Panel> safe (this);
        fc->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe, fc] (const FileChooser& f) {
            if (safe != nullptr && f.getResult() != File()) safe->loadReference (f.getResult());
        });
    }
    else if (a == "learn")
    {
        if (! learning)
        {
            learning = true; learnPos = 0;
            learnBuf.setSize (1, (int) (jmax (8000.0, eng.sampleRate()) * 20.0));
            learnBuf.clear();
            eng.inFifo.reset();
            eng.captureInput = true;
            say ("CANTA 10-20 S PARA APRENDER TU VOZ");
        }
        else
        {
            learning = false; eng.captureInput = false;
            AudioBuffer<float> part (learnBuf.getArrayOfWritePointers(), 1, jmax (1, learnPos));
            host.voice = analyseBuffer (part, eng.sampleRate());
            say (host.voice.valid ? "VOZ APRENDIDA" : "FALTA AUDIO DE VOZ");
            if (host.voice.valid && host.reference.valid) applyReference();
        }
    }
    else if (a == "refApply") applyReference();
    else if (a.startsWith ("slot"))
    {
        const int slot = m == mSlotA ? 0 : 1;
        if (a == "slotLoad") showSlotMenu (slot);
        else if (a == "slotEdit") host.slots().showEditor (slot);
        else if (a == "slotRemove") { host.slots().unload (slot); say ("INSERT VACIO"); }
        else if (a == "slotScan")
        {
            say ("ESCANEANDO VST3...");
            repaint();
            const int n = host.slots().scan();
            say (String (n) + " PLUGINS ENCONTRADOS");
        }
    }
    else if (auto* s = host.studio())
    {
        if (a == "beatLoad")
        {
            auto fc = std::make_shared<FileChooser> ("Pista instrumental (beat)", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg");
            SafePointer<Panel> safe (this);
            fc->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe, fc, s] (const FileChooser& f) {
                if (safe == nullptr || f.getResult() == File()) return;
                String err;
                safe->say (s->loadBeat (f.getResult(), err) ? "BEAT CARGADO" : err);
            });
        }
        else if (a == "beatPlay") s->setPlaying (! s->isPlaying());
        else if (a == "rec")
        {
            if (s->isRecording()) { s->stopRecording(); say ("GUARDADO: " + s->lastRecording().getFileName()); }
            else { String err; if (! s->startRecording (err)) say (err); }
        }
        else if (a == "audio") s->showAudioSettings();
        else if (a == "beatVol")
        {
            PopupMenu pm;
            for (int i = 0; i <= 10; ++i) pm.addItem (i + 1, String (i * 10) + " %", true, std::abs (s->getBeatGain() - i / 10.0f) < 0.05f);
            pm.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [s] (int r) { if (r > 0) s->setBeatGain ((r - 1) / 10.0f); });
        }
    }
    repaint();
}

void Panel::loadReference (const File& f)
{
    String err;
    host.reference = analyseReference (f, err);
    if (! host.reference.valid) { say (err); return; }
    say ("REFERENCIA ANALIZADA");
    applyReference();
}

void Panel::applyReference()
{
    if (! host.reference.valid) { say ("CARGA UNA REFERENCIA"); return; }
    host.engine().setMatchCurve (matchCurve (host.reference, host.voice.valid ? &host.voice : nullptr));
    for (auto& [id, v] : matchSettings (host.reference, host.voice.valid ? &host.voice : nullptr))
        if (paramIndex (id) >= 0) host.setReal (paramIndex (id), v);
    say ("MATCH APLICADO: " + host.reference.name);
}

void Panel::filesDropped (const StringArray& files, int, int)
{
    if (! files.isEmpty()) loadReference (File (files[0]));
}

void Panel::showPresetMenu()
{
    PopupMenu m;
    int id = 1;
    std::vector<Preset> all;
    for (auto& cat : presetCategories())
    {
        PopupMenu sub;
        std::vector<Preset> list;
        if (cat == "Mis presets") list = userPresets();
        else for (auto& p : factoryPresets()) if (p.category == cat) list.push_back (p);
        for (auto& p : list) { sub.addItem (id++, p.name, true, p.name == host.presetName); all.push_back (p); }
        if (list.empty()) sub.addItem (-1, "(vacio)", false);
        m.addSubMenu (cat, sub);
    }
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this, all] (int r) {
        if (r > 0 && r <= (int) all.size()) { host.applyPreset (all[(size_t) r - 1]); repaint(); }
    });
}

void Panel::savePreset()
{
    auto* aw = new AlertWindow ("Guardar preset", "Nombre del preset", MessageBoxIconType::NoIcon, this);
    aw->addTextEditor ("name", host.presetName.startsWith ("Init") ? String ("Mi cadena vocal") : host.presetName);
    aw->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
    aw->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
    aw->enterModalState (true, ModalCallbackFunction::create ([this, aw] (int r) {
        if (r != 1) return;
        const String n = aw->getTextEditorContents ("name").trim();
        if (n.isEmpty()) return;
        say (saveUserPreset (host.snapshot (n)) ? "PRESET GUARDADO" : "NO SE PUDO GUARDAR");
        host.presetName = n;
        repaint();
    }), true);
}

void Panel::showSlotMenu (int slot)
{
    auto& list = host.slots().known();
    if (list.getNumTypes() == 0) { say ("PULSA SCAN PARA BUSCAR TUS VST3"); return; }
    PopupMenu m;
    auto types = list.getTypes();
    std::sort (types.begin(), types.end(), [] (const PluginDescription& a, const PluginDescription& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    std::map<String, PopupMenu> byMaker;
    for (int i = 0; i < types.size(); ++i)
        if (! types[i].isInstrument) byMaker[types[i].manufacturerName.isNotEmpty() ? types[i].manufacturerName : String ("(otros)")].addItem (i + 1, types[i].name);
    for (auto& [maker, sub] : byMaker) m.addSubMenu (maker, sub);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this, types, slot] (int r) {
        if (r <= 0) return;
        String err;
        say (host.slots().load (slot, types[r - 1], err) ? "CARGADO: " + types[r - 1].name : "ERROR: " + err);
        repaint();
    });
}

void Panel::timerCallback()
{
    auto& eng = host.engine();
    // VU con balistica de ~300 ms
    auto vu = [] (float& v, float rms) { const float db = Decibels::gainToDecibels (rms + 1e-6f) + 18.0f; v += (db - v) * 0.12f; };
    vu (vuIn, eng.inRms.load());
    vu (vuOut, eng.outRms.load());
    for (int m = 0; m < numModules; ++m) { const float t = eng.gr[(size_t) m].load(); grVu[(size_t) m] += (t - grVu[(size_t) m]) * (t > grVu[(size_t) m] ? 0.5f : 0.15f); }
    eng.inPeak = eng.inPeak.load() * 0.9f;
    eng.outPeak = eng.outPeak.load() * 0.9f;
    // analizador
    {
        int s1, z1, s2, z2;
        const int ready = eng.specFifo.getNumReady();
        eng.specFifo.prepareToRead (ready, s1, z1, s2, z2);
        auto take = [&] (int start, int count) { for (int i = 0; i < count; ++i) { ring[(size_t) ringPos] = eng.specBuf[(size_t) (start + i)]; ringPos = (ringPos + 1) % 2048; } };
        take (s1, z1); take (s2, z2);
        eng.specFifo.finishedRead (z1 + z2);
        std::fill (fftIn.begin(), fftIn.end(), 0.0f);
        for (int i = 0; i < 2048; ++i)
        {
            const float w = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / 2047.0f);
            fftIn[(size_t) i] = ring[(size_t) ((ringPos + i) % 2048)] * w;
        }
        fft.performFrequencyOnlyForwardTransform (fftIn.data());
        for (int k = 0; k < 1024; ++k)
        {
            const float db = Decibels::gainToDecibels (fftIn[(size_t) k] / 512.0f + 1e-9f);
            specAvg[(size_t) k] += (db - specAvg[(size_t) k]) * (db > specAvg[(size_t) k] ? 0.5f : 0.12f);
        }
    }
    // aprendizaje de la voz
    if (learning)
    {
        int s1, z1, s2, z2;
        const int ready = eng.inFifo.getNumReady();
        eng.inFifo.prepareToRead (ready, s1, z1, s2, z2);
        auto take = [&] (int start, int count) { for (int i = 0; i < count && learnPos < learnBuf.getNumSamples(); ++i) learnBuf.setSample (0, learnPos++, eng.inBuf[(size_t) (start + i)]); };
        take (s1, z1); take (s2, z2);
        eng.inFifo.finishedRead (z1 + z2);
        if (learnPos >= learnBuf.getNumSamples()) action ("learn", mMatch);
    }
    repaint();
}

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
