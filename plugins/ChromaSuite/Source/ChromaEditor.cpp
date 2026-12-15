#include "ChromaEditor.h"

namespace chroma
{
using namespace juce;

namespace
{
    const Colour chassisA (0xfff6f5f1), chassisB (0xffe9e7e0), ink (0xff3a3c40), inkSoft (0xff7c7f86), outline (0xff9a9ca3);
    const Colour capCol[4] = { Colour (0xffef5530), Colour (0xfff4cf2c), Colour (0xff3fbf4f), Colour (0xff5fcaf2) };
    const float kTop = 98.0f, kBot = 262.0f, kR = 41.0f;
    const float colX[4] = { 100.0f, 252.0f, 408.0f, 566.0f };
    Font bold (float h) { return Font (FontOptions (h, Font::bold)); }
    Font plain (float h) { return Font (FontOptions (h)); }
    void spaced (Graphics& g, const String& t, Rectangle<float> r, float h, bool b, float k, Justification j)
    {
        g.setFont ((b ? bold (h) : plain (h)).withExtraKerningFactor (k));
        g.drawText (t, r, j, false);
    }
}

Colour effectColour (int i)
{
    static const Colour c[5] = { Colour (0xffe0443a), Colour (0xffe8b22a), Colour (0xff2f9e45), Colour (0xff2cb4e6), Colour (0xff7b42c4) };
    return c[jlimit (0, 4, i)];
}
Colour moduleColour (int m) { return capCol[jlimit (0, 3, m)]; }

// ============================================================================
Face::Face (Host& h) : host (h)
{
    setSize (baseW, baseH);
    knobs = {
        { "TILT", "SENSITIVITY", { colX[0], kTop }, kR, capCol[0], 0 },
        { "RATE", "DRIFT", { colX[1], kTop }, kR, capCol[1], 1 },
        { "TIME", "DRIFT", { colX[2], kTop }, kR, capCol[2], 2 },
        { "MIX", "OUTPUT LEVEL", { colX[3], kTop }, kR, Colour (0xffeeeeec), -1 },
        { "AMOUNT", "EFFECT VOL", { colX[0], kBot }, kR, capCol[0], 0 },
        { "AMOUNT", "EFFECT VOL", { colX[1], kBot }, kR, capCol[1], 1 },
        { "AMOUNT", "EFFECT VOL", { colX[2], kBot }, kR, capCol[2], 2 },
        { "AMOUNT", "EFFECT VOL", { colX[3], kBot }, kR, capCol[3], 3 },
    };
    setRepaintsOnMouseActivity (false);
    startTimerHz (25);
}

Face::~Face() { stopTimer(); }

int Face::paramForKnob (int k) const
{
    static const char* prim[8] = { "aTilt", "bRate", "cTime", "mix", "aAmount", "bAmount", "cAmount", "dAmount" };
    static const char* sec[8] = { "aSens", "bDrift", "cDrift", "outLevel", "aVol", "bVol", "cVol", "dVol" };
    if (fxSetup && k == 0) return paramIndex ("inGain");
    if (fxSetup && k == 1) return paramIndex ("tempo");
    return paramIndex (secondary ? sec[k] : prim[k]);
}

float Face::norm (int p) const
{
    const auto& s = paramSpecs()[(size_t) p];
    const float v = host.engine().effective[(size_t) p].load();
    return jlimit (0.0f, 1.0f, (v - s.min) / jmax (1.0e-6f, s.max - s.min));
}

void Face::setNorm (int p, float n)
{
    const auto& s = paramSpecs()[(size_t) p];
    float v = s.min + jlimit (0.0f, 1.0f, n) * (s.max - s.min);
    if (s.isChoice()) v = std::round (v);
    host.setReal (p, v);
    host.engine().effective[(size_t) p] = v;
    const int gs = host.engine().gestureState();
    if (gs == Engine::gArmed || gs == Engine::gRecording) host.engine().gestureTouch (p, v);
}

String Face::valueText (int p) const
{
    const auto& s = paramSpecs()[(size_t) p];
    const float v = host.engine().effective[(size_t) p].load();
    if (s.id == "bRate")
        return host.getReal (paramIndex ("bSync")) > 0.5f ? syncDivisionNames (false)[jlimit (0, 10, (int) std::round (v * 10))] : String (0.05 * std::pow (240.0, (double) v), 2) + " Hz";
    if (s.id == "cTime")
    {
        if ((int) std::round (host.getReal (paramIndex ("cFx"))) == 2) return "Tamano " + String (roundToInt (v * 100)) + "%";
        return host.getReal (paramIndex ("cSync")) > 0.5f ? syncDivisionNames (true)[jlimit (0, 13, (int) std::round (v * 13))] : String (roundToInt (20.0 * std::pow (75.0, (double) v))) + " ms";
    }
    if (s.id == "aTilt") return v < 0.48f ? "Oscuro " + String (roundToInt ((0.5f - v) * 200)) + "%" : v > 0.52f ? "Brillante " + String (roundToInt ((v - 0.5f) * 200)) + "%" : String ("Plano");
    if (s.id == "bAmount" && (int) std::round (host.getReal (paramIndex ("bFx"))) == 4)
    {
        double st = (v - 0.5) * 24.0;
        return (st >= 0 ? "+" : "") + String (st, 1) + " semitonos";
    }
    if (s.unit == "dB") return (v > 0 ? "+" : "") + String (v, 1) + " dB";
    if (s.unit == "BPM") return String (v, 1) + " BPM";
    return String (roundToInt (v * 100)) + "%";
}

Rectangle<float> Face::moduleBox (int m) const { return { colX[m] - 72.0f, 392.0f, 144.0f, 132.0f }; }
Point<float> Face::ledPos (int m) const { return { colX[m], 392.0f }; }

Face::HitInfo Face::hitTest (Point<float> p) const
{
    for (int k = 0; k < (int) knobs.size(); ++k)
        if (p.getDistanceFrom (knobs[(size_t) k].c) < knobs[(size_t) k].r + 6) return { knob, k };
    for (int m = 0; m < 4; ++m)
    {
        if (p.getDistanceFrom (ledPos (m)) < 17) return { moduleLed, m };
        const auto b = moduleBox (m);
        for (int i = 0; i < 5; ++i)
            if (Rectangle<float> (b.getX() + 8, 436.0f + i * 17.0f - 7.0f, b.getWidth() - 16, 16).contains (p)) return { effectRow, m, i };
    }
    const char* dummy = nullptr; (void) dummy;
    if (Rectangle<float> (440, 548, 128, 16).contains (p)) return { secBtn };
    if (Rectangle<float> (440, 564, 128, 16).contains (p)) return { gestureBtn };
    if (Rectangle<float> (440, 580, 128, 16).contains (p)) return { setupBtn };
    if (Rectangle<float> (440, 596, 128, 16).contains (p)) return { saveBtn };
    if (Rectangle<float> (236, 546, 196, 60).contains (p)) return { presetName };
    if (p.getDistanceFrom ({ 112, 728 }) < 34) return { footL };
    if (p.getDistanceFrom ({ 572, 696 }) < 34) return { footR };
    if (Rectangle<float> (258, 694, 148, 66).contains (p)) return { display };
    return {};
}

// ---------------------------------------------------------------------------- dibujo
void Face::drawKnob (Graphics& g, const Knob& k, float v, bool hot) const
{
    const auto c = k.c; const float r = k.r;
    const float a0 = -2.35f, a1 = 2.35f, a = a0 + v * (a1 - a0);
    // escala serigrafiada
    g.setColour (inkSoft.withAlpha (0.7f));
    for (int i = 0; i <= 10; ++i)
    {
        const float t = a0 + (a1 - a0) * i / 10.0f;
        const float r1 = r + 5, r2 = r + (i % 5 == 0 ? 10.0f : 8.0f);
        g.drawLine (c.x + std::sin (t) * r1, c.y - std::cos (t) * r1, c.x + std::sin (t) * r2, c.y - std::cos (t) * r2, i % 5 == 0 ? 1.4f : 1.0f);
    }
    // sombra
    g.setColour (Colours::black.withAlpha (0.22f));
    g.fillEllipse (c.x - r + 3, c.y - r + 6, r * 2, r * 2);
    // faldon moleteado
    g.setGradientFill (ColourGradient (Colour (0xff55575c), c.x - r, c.y - r, Colour (0xff1d1e21), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    g.setColour (Colour (0xff121314));
    for (int i = 0; i < 48; ++i)
    {
        const float t = i * MathConstants<float>::twoPi / 48.0f;
        g.drawLine (c.x + std::sin (t) * (r - 5), c.y - std::cos (t) * (r - 5), c.x + std::sin (t) * (r - 0.5f), c.y - std::cos (t) * (r - 0.5f), 1.2f);
    }
    // indicador blanco en el faldon
    g.setColour (Colours::white);
    g.drawLine (c.x + std::sin (a) * (r * 0.74f), c.y - std::cos (a) * (r * 0.74f), c.x + std::sin (a) * (r - 1.5f), c.y - std::cos (a) * (r - 1.5f), 3.0f);
    // tapa de color
    const float cr = r * 0.72f;
    g.setGradientFill (ColourGradient (k.cap.brighter (0.35f), c.x - cr * 0.4f, c.y - cr * 0.6f, k.cap.darker (0.25f), c.x + cr * 0.6f, c.y + cr * 0.8f, true));
    g.fillEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2);
    g.setColour (Colours::white.withAlpha (0.35f));
    g.fillEllipse (c.x - cr * 0.55f, c.y - cr * 0.75f, cr * 0.9f, cr * 0.45f);
    g.setColour (k.cap.darker (0.5f).withAlpha (0.6f));
    g.drawEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2, 1.0f);
    if (hot)
    {
        g.setColour (Colours::white.withAlpha (0.25f));
        g.drawEllipse (c.x - r - 2, c.y - r - 2, r * 2 + 4, r * 2 + 4, 2.0f);
    }
}

void Face::paint (Graphics& g)
{
    auto& eng = host.engine();
    const auto now = Time::getMillisecondCounter();
    // ---- chasis
    auto body = Rectangle<float> (6, 6, baseW - 12.0f, baseH - 12.0f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (body.translated (0, 4), 26.0f);
    g.setGradientFill (ColourGradient::vertical (chassisA, body.getY(), chassisB, body.getBottom()));
    g.fillRoundedRectangle (body, 26.0f);
    g.setColour (Colours::white.withAlpha (0.7f));
    g.drawRoundedRectangle (body.reduced (1.5f), 25.0f, 1.5f);

    // ---- contornos de las secciones
    g.setColour (outline);
    for (int m = 0; m < 3; ++m) g.drawRoundedRectangle (colX[m] - 73.0f, 26.0f, 146.0f, 352.0f, 14.0f, 1.2f);
    g.drawRoundedRectangle (colX[3] - 73.0f, 184.0f, 146.0f, 194.0f, 14.0f, 1.2f);

    // ---- perillas y rotulos
    for (int k = 0; k < (int) knobs.size(); ++k)
    {
        const auto& kn = knobs[(size_t) k];
        const int p = paramForKnob (k);
        drawKnob (g, kn, norm (p), k == dragKnob || k == hoverKnob);
        const bool showSec = secondary && ! fxSetup;
        String prim = kn.primary, sec = kn.secondary;
        if (fxSetup && k == 0) { prim = "INPUT"; sec = "CALIBRATION"; }
        if (fxSetup && k == 1) { prim = "TAP"; sec = "TEMPO"; }
        g.setColour (showSec ? inkSoft : ink);
        spaced (g, prim, { kn.c.x - 70, kn.c.y + kn.r + 10, 140, 18 }, 16.0f, true, 0.04f, Justification::centred);
        g.setColour (showSec ? ink : inkSoft);
        spaced (g, sec, { kn.c.x - 70, kn.c.y + kn.r + 27, 140, 13 }, showSec ? 11.5f : 10.5f, showSec, 0.06f, Justification::centred);
    }
    // TILT: DARK / BRIGHT alrededor
    g.setColour (inkSoft);
    spaced (g, "DARK", { colX[0] - 66, kTop - 40, 30, 12 }, 9.0f, false, 0.08f, Justification::centred);
    spaced (g, "BRIGHT", { colX[0] + 34, kTop - 40, 40, 12 }, 9.0f, false, 0.08f, Justification::centred);

    // ---- modulos: LED, nombre y lista de efectos
    for (int m = 0; m < 4; ++m)
    {
        const auto b = moduleBox (m);
        static const char* onIds[4] = { "aOn", "bOn", "cOn", "dOn" };
        static const char* fxIds[4] = { "aFx", "bFx", "cFx", "dFx" };
        const bool on = host.getReal (paramIndex (onIds[m])) > 0.5f;
        const int fx = jlimit (0, 4, (int) std::round (host.getReal (paramIndex (fxIds[m]))));
        g.setColour (outline);
        g.drawRoundedRectangle (b, 12.0f, 1.2f);
        g.setColour (chassisA.darker (0.03f));
        g.fillRect (b.getX() + 1, b.getY() + 1, b.getWidth() - 2, 30.0f);
        // nombre del modulo
        g.setColour (ink);
        spaced (g, moduleNames()[m], { b.getX(), b.getY() + 16, b.getWidth(), 18 }, 14.0f, true, 0.05f, Justification::centred);
        g.setColour (outline.withAlpha (0.8f));
        g.drawHorizontalLine ((int) b.getY() + 38, b.getX() + 6, b.getRight() - 6);
        // lista de efectos con su cuadro de color
        const auto names = effectNames (m);
        for (int i = 0; i < 5; ++i)
        {
            const float y = 436.0f + i * 17.0f;
            const bool sel = i == fx;
            auto sq = Rectangle<float> (b.getX() + 22, y - 5, 10, 10);
            if (sel && on) { g.setColour (effectColour (i).withAlpha (0.35f)); g.fillRoundedRectangle (sq.expanded (3), 3); }
            g.setColour (effectColour (i).withAlpha (sel || ! on ? 1.0f : 0.85f));
            g.fillRoundedRectangle (sq, 2.0f);
            g.setColour (sel ? ink : inkSoft);
            spaced (g, names[i], { b.getX() + 40, y - 7, b.getWidth() - 44, 14 }, sel ? 11.5f : 11.0f, sel, 0.05f, Justification::centredLeft);
        }
        // LED del modulo (color del efecto activo; apagado = bypass)
        const auto lp = ledPos (m);
        const Colour lc = effectColour (fx);
        g.setColour (chassisA); g.fillEllipse (lp.x - 16, lp.y - 16, 32, 32);
        g.setColour (outline); g.drawEllipse (lp.x - 16, lp.y - 16, 32, 32, 1.0f);
        if (on)
        {
            const float pulse = 0.7f + 0.3f * jmin (1.0f, eng.moduleLevel[(size_t) m].load() * 3.0f);
            g.setGradientFill (ColourGradient (lc.withAlpha (0.55f * pulse), lp.x, lp.y, lc.withAlpha (0.0f), lp.x + 24, lp.y, true));
            g.fillEllipse (lp.x - 24, lp.y - 24, 48, 48);
            g.setGradientFill (ColourGradient (Colours::white, lp.x - 2, lp.y - 3, lc, lp.x + 9, lp.y + 9, true));
        }
        else g.setColour (Colour (0xffc9c8c2));
        g.fillEllipse (lp.x - 10, lp.y - 10, 20, 20);
        g.setColour (Colours::black.withAlpha (0.25f)); g.drawEllipse (lp.x - 10, lp.y - 10, 20, 20, 1.0f);
        // secundario de los modulos: SYNC / estilo de filtro
        g.setColour (inkSoft);
        g.setFont (bold (8.5f));
        if (m == 1 && host.getReal (paramIndex ("bSync")) > 0.5f) g.drawText ("SYNC", (int) lp.x + 18, (int) lp.y - 6, 40, 12, Justification::centredLeft);
        if (m == 2 && host.getReal (paramIndex ("cSync")) > 0.5f) g.drawText ("SYNC", (int) lp.x + 18, (int) lp.y - 6, 40, 12, Justification::centredLeft);
        if (m == 3 && fx == 0)
        {
            static const char* fs[3] = { "TILT", "LP", "HP" };
            g.drawText (fs[jlimit (0, 2, (int) std::round (host.getReal (paramIndex ("dFilter"))))], (int) lp.x + 18, (int) lp.y - 6, 40, 12, Justification::centredLeft);
        }
    }

    // ---- banda negra
    auto band = Rectangle<float> (18, 540, baseW - 36.0f, 76);
    g.setColour (Colour (0xff17181a));
    g.fillRoundedRectangle (band, 6.0f);
    // botones de funcion
    const int gs = eng.gestureState();
    const bool blink = (now / 300) % 2 == 0;
    auto fn = [&] (const String& t, float y, bool active, Colour activeCol) {
        g.setColour (active ? activeCol : Colour (0xffeeeeee));
        spaced (g, t, { 430, y, 132, 14 }, 11.5f, true, 0.05f, Justification::centredRight);
    };
    fn ("SECONDARY", 549, secondary, Colour (0xfff4cf2c));
    fn ("GESTURE", 565, gs != Engine::gIdle && (gs == Engine::gPlaying || blink), gs == Engine::gPlaying ? Colour (0xff3fbf4f) : Colour (0xffff5040));
    fn ("FX SETUP", 581, fxSetup, Colour (0xff5fcaf2));
    fn ("COPY/SAVE", 597, now < saveFlash, Colour (0xffef5530));
    g.setColour (Colour (0xff6b6d72));
    g.drawVerticalLine (572, 548, 610);
    // matriz de puntos 4x4
    const auto order = orderOf ((int) std::round (host.getReal (paramIndex ("order"))));
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row)
        {
            const float x = 590.0f + col * 14.0f, y = 554.0f + row * 15.0f;
            bool lit = false; Colour c = Colours::white;
            const int cs = eng.captureState();
            if (cs == Engine::cRecording) { lit = blink; c = Colour (0xffff5040); }
            else if (gs == Engine::gRecording) { lit = (int) ((now / 90) % 16) == row * 4 + col; c = Colour (0xffff5040); }
            else if (fxSetup)
            {
                // columna = posicion en la cadena, fila = modulo
                lit = order[(size_t) col] == row; c = moduleColour (row);
                if (! orderEntry.empty()) lit = col < (int) orderEntry.size() && orderEntry[(size_t) col] == row;
            }
            else
            {
                static const char* amtIds[4] = { "aAmount", "bAmount", "cAmount", "dAmount" };
                static const char* onIds[4] = { "aOn", "bOn", "cOn", "dOn" };
                const int mi = order[(size_t) col];
                const bool on = host.getReal (paramIndex (onIds[mi])) > 0.5f;
                const int lvl = on ? 1 + (int) (eng.effective[(size_t) paramIndex (amtIds[mi])].load() * 3.0f + 0.5f) : 0;
                lit = (3 - row) < lvl; c = moduleColour (mi);
                if (cs == Engine::cLooping && row == 0) { lit = (int) ((now / 120) % 4) == col; c = Colours::white; }
            }
            if (lit) { g.setColour (c.withAlpha (0.35f)); g.fillEllipse (x - 6, y - 6, 12, 12); g.setColour (c); g.fillEllipse (x - 4.5f, y - 4.5f, 9, 9); }
            else { g.setColour (Colour (0xffe8e8e8)); g.drawEllipse (x - 4.5f, y - 4.5f, 9, 9, 1.4f); }
        }
    // pantalla de preset / estado
    {
        auto r = Rectangle<float> (238, 548, 192, 60);
        g.setColour (Colour (0xff0d0e0f)); g.fillRoundedRectangle (r, 4.0f);
        const String slot = Presets::slotName (host.currentPreset);
        g.setColour (presetMode ? Colour (0xffff5040) : Colour (0xff7fe3c8));
        g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 26.0f, Font::bold)));
        g.drawText (slot, r.withWidth (64).translated (6, 0), Justification::centredLeft);
        g.setColour (Colour (0xffd8dde3));
        g.setFont (bold (11.0f));
        g.drawFittedText (host.currentPresetName, (int) r.getX() + 70, (int) r.getY() + 8, 118, 26, Justification::topLeft, 2);
        String st;
        if (now < toastUntil) st = toast;
        else if (fxSetup) st = orderEntry.empty() ? "ORDEN " + orderLabel (orderIndexOf (order)) : "ORDEN: " + String ((int) orderEntry.size()) + "/4";
        else if (eng.captureState() == Engine::cRecording) st = "CAPTURE: GRABANDO";
        else if (eng.captureState() == Engine::cLooping) st = "CAPTURE " + String (eng.captureSeconds(), 1) + " s";
        else if (gs == Engine::gArmed) st = "GESTURE: mueve una perilla";
        else if (gs == Engine::gRecording) st = "GESTURE: GRABANDO";
        else if (gs == Engine::gPlaying) st = "GESTURE " + String (eng.gestureLength(), 1) + " s";
        else st = String (eng.currentBpm(), 1) + " BPM" + (host.getReal (paramIndex ("bypass")) > 0.5f ? "  BYPASS" : "");
        g.setColour (Colour (0xff8a9099));
        g.setFont (bold (9.5f));
        g.drawFittedText (st, (int) r.getX() + 70, (int) r.getBottom() - 18, 118, 14, Justification::left, 1);
    }

    // ---- logotipo (propio)
    {
        auto lg = Rectangle<float> (24, 594, 204, 80);
        g.setColour (Colour (0xff17181a)); g.fillRoundedRectangle (lg, 8.0f);
        g.setColour (Colour (0xfff0eee8)); g.drawRoundedRectangle (lg.reduced (4), 6.0f, 1.0f);
        // icono: prisma de cuatro franjas
        auto ic = Rectangle<float> (lg.getX() + 12, lg.getY() + 14, 46, 52);
        for (int i = 0; i < 4; ++i)
        {
            Path p;
            const float x0 = ic.getX() + i * 9.0f;
            p.startNewSubPath (x0, ic.getBottom());
            p.lineTo (x0 + 14.0f, ic.getY());
            p.lineTo (x0 + 22.0f, ic.getY());
            p.lineTo (x0 + 8.0f, ic.getBottom());
            p.closeSubPath();
            g.setColour (capCol[i]);
            g.fillPath (p);
        }
        g.setColour (Colour (0xfff4f3ef));
        spaced (g, "CHROMA", { lg.getX() + 70, lg.getY() + 12, 130, 24 }, 22.0f, true, 0.02f, Justification::centredLeft);
        spaced (g, "SUITE", { lg.getX() + 70, lg.getY() + 34, 130, 22 }, 20.0f, true, 0.12f, Justification::centredLeft);
        spaced (g, "MULTI-EFFECTOR", { lg.getX() + 70, lg.getY() + 56, 130, 12 }, 9.5f, false, 0.12f, Justification::centredLeft);
    }

    // ---- pantalla de 4 barras (headroom / tempo / capture)
    {
        const int hr = eng.headroom.load();
        const float beat = (float) eng.beatPhase.load();
        const bool tapPulse = beat < 0.12f;
        for (int i = 0; i < 4; ++i)
        {
            auto r = Rectangle<float> (264.0f + i * 36.0f, 698, 28, 48);
            static const Colour lvl[4] = { Colour (0xff4fb6ff), Colour (0xff5fe0d0), Colour (0xffffd84a), Colour (0xffff5040) };
            Colour c = Colour (0xff8ad8ff).interpolatedWith (Colour (0xff9ff5c8), i / 3.0f);
            float a = 0.55f + (tapPulse ? 0.25f : 0.0f);
            if (fxSetup) { c = lvl[i]; a = i <= hr ? 1.0f : 0.15f; }
            if (eng.captureState() == Engine::cRecording) { c = Colour (0xffff5040); a = blink ? 1.0f : 0.4f; }
            if (host.getReal (paramIndex ("bypass")) > 0.5f) a *= 0.35f;
            g.setColour (c.withAlpha (a * 0.35f)); g.fillRoundedRectangle (r.expanded (3), 6.0f);
            g.setGradientFill (ColourGradient::vertical (c.withAlpha (a), r.getY(), c.withAlpha (a * 0.75f).brighter (0.3f), r.getBottom()));
            g.fillRoundedRectangle (r, 4.0f);
        }
        g.setColour (Colour (0xff8a97a8));
        spaced (g, "XSTUDIO", { 250, 750, 164, 18 }, 15.0f, true, 0.25f, Justification::centred);
    }

    // ---- footswitches
    auto foot = [&] (Point<float> c, bool down) {
        g.setColour (Colours::black.withAlpha (0.3f)); g.fillEllipse (c.x - 30, c.y - 26, 60, 60);
        g.setGradientFill (ColourGradient (Colour (0xffd9dbde), c.x - 20, c.y - 22, Colour (0xff6c7076), c.x + 22, c.y + 24, false));
        g.fillEllipse (c.x - 30, c.y - 30, 60, 60);
        for (int i = 0; i < 6; ++i)   // tuerca hexagonal
        {
            Path h; h.addPolygon (c, 6, 25.0f, 0.0f);
            g.setColour (Colour (0xff9da1a6)); g.strokePath (h, PathStrokeType (1.0f));
        }
        const float r = down ? 15.0f : 17.0f;
        g.setGradientFill (ColourGradient (Colours::white, c.x - 6, c.y - 8, Colour (0xff80858c), c.x + 10, c.y + 12, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
        g.setColour (Colour (0xff50545a)); g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 1.0f);
    };
    foot ({ 112, 728 }, pressed.kind == footL);
    foot ({ 572, 696 }, pressed.kind == footR);
    // rotulos de los footswitches
    const float beat = (float) eng.beatPhase.load();
    g.setColour (beat < 0.15f || now < tapFlash ? Colour (0xffff5040) : ink);
    g.drawEllipse (152, 710, 9, 9, 1.4f);
    g.setColour (ink);
    spaced (g, presetMode ? CharPointer_UTF8 ("\xe2\x97\x80 PRESET") : String ("TAP"), { 166, 706, 120, 16 }, 13.0f, true, 0.05f, Justification::centredLeft);
    const int cs = eng.captureState();
    g.setColour (cs == Engine::cIdle ? ink : Colour (0xffff5040));
    g.drawEllipse (152, 727, 9, 9, 1.4f);
    spaced (g, "CAPTURE", { 166, 723, 120, 16 }, 13.0f, true, 0.05f, Justification::centredLeft);
    g.setColour (ink);
    spaced (g, presetMode ? CharPointer_UTF8 ("PRESET \xe2\x96\xb6") : String ("BYPASS"), { 420, 676, 104, 16 }, 13.0f, true, 0.05f, Justification::centredRight);
    const bool engaged = host.getReal (paramIndex ("bypass")) < 0.5f;
    g.setColour (engaged ? Colour (0xfff4f3ef) : ink); g.fillEllipse (528, 680, 9, 9);
    g.setColour (ink); g.drawEllipse (528, 680, 9, 9, 1.2f);
    g.setColour (Colour (0xffd83a30));
    spaced (g, "PRESETS", { 420, 694, 104, 16 }, 13.0f, true, 0.05f, Justification::centredRight);
    g.setColour (presetMode ? Colour (0xffff3b30) : Colour (0xff8a2a25)); g.fillEllipse (528, 698, 9, 9);
    // flechas rojas de los footswitches
    g.setColour (Colour (0xffd83a30));
    Path down; down.addTriangle (44, 742, 56, 742, 50, 752); g.fillPath (down);
    Path up; up.addTriangle (620, 702, 632, 702, 626, 692); g.fillPath (up);

    // ---- valor de la perilla bajo el raton
    const int showK = dragKnob >= 0 ? dragKnob : hoverKnob;
    if (showK >= 0)
    {
        const auto& kn = knobs[(size_t) showK];
        const int p = paramForKnob (showK);
        const String t = paramSpecs()[(size_t) p].name + ": " + valueText (p);
        g.setFont (bold (11.0f));
        const float w = (float) GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 16;
        auto r = Rectangle<float> (jlimit (10.0f, baseW - w - 10, kn.c.x - w / 2), kn.c.y - kn.r - 28, w, 20);
        g.setColour (Colour (0xee17181a)); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (Colours::white); g.drawText (t, r, Justification::centred);
    }
}

// ---------------------------------------------------------------------------- raton
void Face::mouseMove (const MouseEvent& e)
{
    const auto h = hitTest (e.position);
    const int k = h.kind == knob ? h.index : -1;
    if (k != hoverKnob) { hoverKnob = k; repaint(); }
    setMouseCursor (h.kind == none ? MouseCursor::NormalCursor : MouseCursor::PointingHandCursor);
}
void Face::mouseExit (const MouseEvent&) { if (hoverKnob >= 0) { hoverKnob = -1; repaint(); } }

void Face::mouseDown (const MouseEvent& e)
{
    pressed = hitTest (e.position);
    pressTime = Time::getMillisecondCounter();
    holdFired = false;
    if (pressed.kind == knob)
    {
        if (e.mods.isPopupMenu()) { pressed = {}; return; }
        dragKnob = pressed.index;
        const int p = paramForKnob (dragKnob);
        dragStart = norm (p); dragValue = dragStart;
        host.beginEdit (p);
    }
    if (pressed.kind == setupBtn && e.mods.isPopupMenu()) { showSetupMenu(); pressed = {}; }
    repaint();
}

void Face::mouseDrag (const MouseEvent& e)
{
    if (dragKnob < 0) return;
    const float sens = e.mods.isShiftDown() ? 900.0f : 220.0f;
    const float dy = (float) (e.getDistanceFromDragStartY() - e.getDistanceFromDragStartX() * 0.5f);
    dragValue = jlimit (0.0f, 1.0f, dragStart - dy / sens);
    setNorm (paramForKnob (dragKnob), dragValue);
    repaint();
}

void Face::mouseUp (const MouseEvent& e)
{
    if (dragKnob >= 0) { host.endEdit (paramForKnob (dragKnob)); dragKnob = -1; pressed = {}; repaint(); return; }
    const auto h = hitTest (e.position);
    if (! holdFired && pressed.kind != none && h.kind == pressed.kind && h.index == pressed.index) clickAction (pressed, e);
    pressed = {};
    repaint();
}

void Face::mouseDoubleClick (const MouseEvent& e)
{
    const auto h = hitTest (e.position);
    if (h.kind != knob) return;
    const int p = paramForKnob (h.index);
    const auto& s = paramSpecs()[(size_t) p];
    host.setReal (p, s.def);
    host.engine().effective[(size_t) p] = s.def;
    repaint();
}

void Face::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const auto h = hitTest (e.position);
    if (h.kind != knob) return;
    const int p = paramForKnob (h.index);
    setNorm (p, norm (p) + w.deltaY * 0.08f);
    repaint();
}

void Face::timerCallback()
{
    // pulsacion larga: bypass del modulo, CAPTURE, modo presets, borrar GESTURE
    if (pressed.kind != none && pressed.kind != knob && ! holdFired && Time::getMillisecondCounter() - pressTime > 600)
    {
        holdFired = true;
        holdAction (pressed);
    }
    repaint();
}

void Face::holdAction (const HitInfo& h)
{
    static const char* onIds[4] = { "aOn", "bOn", "cOn", "dOn" };
    switch (h.kind)
    {
        case moduleLed: { const int p = paramIndex (onIds[h.index]); host.setReal (p, host.getReal (p) > 0.5f ? 0.0f : 1.0f); say (moduleNames()[h.index] + (host.getReal (p) > 0.5f ? " ON" : " BYPASS")); break; }
        case footL: host.engine().captureButton(); break;
        case footR: presetMode = ! presetMode; say (presetMode ? "MODO PRESETS" : "MODO BYPASS"); break;
        case gestureBtn: host.engine().gestureClear(); say ("GESTURE borrado"); break;
        default: break;
    }
}

void Face::clickAction (const HitInfo& h, const MouseEvent& e)
{
    static const char* onIds[4] = { "aOn", "bOn", "cOn", "dOn" };
    static const char* fxIds[4] = { "aFx", "bFx", "cFx", "dFx" };
    auto& eng = host.engine();
    switch (h.kind)
    {
        case moduleLed:
        {
            const int m = h.index;
            if (fxSetup)
            {
                if (std::find (orderEntry.begin(), orderEntry.end(), m) == orderEntry.end()) orderEntry.push_back (m);
                if (orderEntry.size() == 4)
                {
                    host.setReal (paramIndex ("order"), (float) orderIndexOf ({ orderEntry[0], orderEntry[1], orderEntry[2], orderEntry[3] }));
                    say ("ORDEN " + orderLabel (orderIndexOf ({ orderEntry[0], orderEntry[1], orderEntry[2], orderEntry[3] })));
                    orderEntry.clear();
                }
                break;
            }
            if (secondary)
            {
                if (m == 1) { const int p = paramIndex ("bSync"); host.setReal (p, host.getReal (p) > 0.5f ? 0.0f : 1.0f); say (host.getReal (p) > 0.5f ? "RATE: SYNC" : "RATE: LIBRE"); }
                else if (m == 2) { const int p = paramIndex ("cSync"); host.setReal (p, host.getReal (p) > 0.5f ? 0.0f : 1.0f); say (host.getReal (p) > 0.5f ? "TIME: SYNC" : "TIME: LIBRE"); }
                else if (m == 3) { const int p = paramIndex ("dFilter"); host.setReal (p, (float) (((int) std::round (host.getReal (p)) + 1) % 3)); say ("FILTER: " + paramSpecs()[(size_t) p].choices[(int) std::round (host.getReal (p))]); }
                else { const int p = paramIndex ("trails"); host.setReal (p, host.getReal (p) > 0.5f ? 0.0f : 1.0f); say (host.getReal (p) > 0.5f ? "COLAS: SI" : "COLAS: NO"); }
                break;
            }
            const int p = paramIndex (fxIds[m]);
            const int next = ((int) std::round (host.getReal (p)) + 1) % 5;
            host.setReal (p, (float) next);
            host.setReal (paramIndex (onIds[m]), 1.0f);
            say (effectNames (m)[next]);
            break;
        }
        case effectRow:
            host.setReal (paramIndex (fxIds[h.index]), (float) h.sub);
            host.setReal (paramIndex (onIds[h.index]), 1.0f);
            say (effectNames (h.index)[h.sub]);
            break;
        case secBtn: secondary = ! secondary; if (secondary) fxSetup = false; break;
        case setupBtn:
            if (e.mods.isPopupMenu()) { showSetupMenu(); break; }
            fxSetup = ! fxSetup; if (fxSetup) secondary = false; orderEntry.clear();
            if (fxSetup) say ("Pulsa los 4 LEDs en orden");
            break;
        case gestureBtn:
            eng.gestureButton();
            say (eng.gestureState() == Engine::gArmed ? "GESTURE: mueve las perillas" : eng.gestureState() == Engine::gPlaying ? "GESTURE en bucle" : "GESTURE");
            break;
        case saveBtn: showSaveMenu(); break;
        case presetName: showPresetMenu(); break;
        case display: showPresetMenu(); break;
        case footL:
            if (presetMode) { for (int k = 1; k <= Presets::total; ++k) if (host.loadSlot ((host.currentPreset - k + Presets::total) % Presets::total)) break; }
            else { eng.tap(); tapFlash = Time::getMillisecondCounter() + 120; }
            break;
        case footR:
            if (presetMode) { for (int k = 1; k <= Presets::total; ++k) if (host.loadSlot ((host.currentPreset + k) % Presets::total)) break; }
            else { const int p = paramIndex ("bypass"); host.setReal (p, host.getReal (p) > 0.5f ? 0.0f : 1.0f); }
            break;
        default: break;
    }
}

void Face::showPresetMenu()
{
    PopupMenu m;
    for (int b = 0; b < Presets::banks; ++b)
    {
        PopupMenu sub;
        for (int s = 0; s < Presets::slots; ++s)
        {
            const int i = b * Presets::slots + s;
            const auto& p = host.presets().get (i);
            sub.addItem (i + 1, Presets::slotName (i) + "  " + (p.has_value() ? p->name : String ("(vacio)")), p.has_value(), i == host.currentPreset);
        }
        m.addSubMenu ("BANCO " + String::charToString ((juce_wchar) ('A' + b)), sub);
    }
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int r) { if (r > 0) { host.loadSlot (r - 1); repaint(); } });
}

void Face::showSaveMenu()
{
    PopupMenu m;
    m.addItem (1, "Guardar en " + Presets::slotName (host.currentPreset) + " (" + host.currentPresetName + ")");
    PopupMenu to;
    for (int b = 0; b < Presets::banks; ++b)
    {
        PopupMenu sub;
        for (int s = 0; s < Presets::slots; ++s)
        {
            const int i = b * Presets::slots + s;
            const auto& p = host.presets().get (i);
            sub.addItem (1000 + i, Presets::slotName (i) + "  " + (p.has_value() ? p->name : String ("(vacio)")));
        }
        to.addSubMenu ("BANCO " + String::charToString ((juce_wchar) ('A' + b)), sub);
    }
    m.addSubMenu ("Guardar como...", to);
    m.addItem (2, "Copiar este preset");
    m.addItem (3, "Pegar");
    m.addSeparator();
    m.addItem (4, "Restaurar los presets de fabrica (banco A)");
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int r) {
        static std::optional<Preset> clip;
        if (r == 1) { host.saveSlot (host.currentPreset, host.currentPresetName); saveFlash = Time::getMillisecondCounter() + 600; say ("GUARDADO " + Presets::slotName (host.currentPreset)); }
        else if (r >= 1000)
        {
            const int slot = r - 1000;
            auto* aw = new AlertWindow ("Guardar preset", "Nombre del preset para " + Presets::slotName (slot), MessageBoxIconType::NoIcon, this);
            aw->addTextEditor ("name", host.currentPresetName);
            aw->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
            aw->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
            aw->enterModalState (true, ModalCallbackFunction::create ([this, aw, slot] (int res) {
                if (res == 1) { host.saveSlot (slot, aw->getTextEditorContents ("name").trim().isNotEmpty() ? aw->getTextEditorContents ("name").trim() : String ("Preset")); saveFlash = Time::getMillisecondCounter() + 600; say ("GUARDADO " + Presets::slotName (slot)); }
            }), true);
        }
        else if (r == 2) { clip = host.snapshot (host.currentPresetName); say ("COPIADO"); }
        else if (r == 3 && clip.has_value()) { host.applyPreset (*clip); say ("PEGADO"); }
        else if (r == 4) { host.presets().restoreFactory(); host.presets().save(); say ("FABRICA RESTAURADA"); }
        repaint();
    });
}

void Face::showSetupMenu()
{
    PopupMenu m;
    const int capP = paramIndex ("captureMode"), trP = paramIndex ("trails"), syP = paramIndex ("syncSource");
    m.addSectionHeader ("FX SETUP");
    PopupMenu ord;
    for (int i = 0; i < 24; ++i) ord.addItem (100 + i, orderLabel (i), true, (int) std::round (host.getReal (paramIndex ("order"))) == i);
    m.addSubMenu ("Orden de los modulos", ord);
    m.addItem (1, "CAPTURE antes de los efectos (Pre-FX)", true, host.getReal (capP) < 0.5f);
    m.addItem (2, "CAPTURE despues de los efectos (Post-FX)", true, host.getReal (capP) > 0.5f);
    m.addSeparator();
    m.addItem (3, "Bypass con colas (trails)", true, host.getReal (trP) > 0.5f);
    m.addItem (4, "Tempo del host (MIDI / DAW)", true, host.getReal (syP) < 0.5f);
    m.addItem (5, "Tempo de TAP", true, host.getReal (syP) > 0.5f);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this, capP, trP, syP] (int r) {
        if (r >= 100) host.setReal (paramIndex ("order"), (float) (r - 100));
        else if (r == 1) host.setReal (capP, 0); else if (r == 2) host.setReal (capP, 1);
        else if (r == 3) host.setReal (trP, host.getReal (trP) > 0.5f ? 0.0f : 1.0f);
        else if (r == 4) host.setReal (syP, 0); else if (r == 5) host.setReal (syP, 1);
        repaint();
    });
}

// ============================================================================ Editor
Editor::Editor (AudioProcessor& p, Host& h) : AudioProcessorEditor (p), face (h)
{
    addAndMakeVisible (face);
    constrainer.setFixedAspectRatio ((double) Face::baseW / Face::baseH);
    constrainer.setSizeLimits (Face::baseW / 2, Face::baseH / 2, Face::baseW * 2, Face::baseH * 2);
    setConstrainer (&constrainer);
    setResizable (true, true);
    setSize ((int) (Face::baseW * 0.9), (int) (Face::baseH * 0.9));
}

void Editor::resized()
{
    const float s = (float) getWidth() / (float) Face::baseW;
    face.setBounds (0, 0, Face::baseW, Face::baseH);
    face.setTransform (AffineTransform::scale (s));
}
}
