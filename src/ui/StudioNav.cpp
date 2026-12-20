#include "ui/StudioNav.h"

namespace syntri
{
using namespace juce;

namespace
{
    const Colour sectionCol[StudioNav::numSections] = { Colour (0xffff9a2e), Colour (0xffff4a3a), Colour (0xff3ec8ff), Colour (0xff3ddc8a), Colour (0xffcfa968), Colour (0xff27b7e8) };
    const char* titles[StudioNav::numSections] = { "CREAR", "MULTIPISTA", "ONDA", "XTRAKER", "XS-10", "XS-12" };
    const char* subs[StudioNav::numSections] = { "PRODUCCION", "GRABACION", "EDICION", "STEMS CON IA", "SAMPLER ASR", "TURBO SP" };
    const char* keys[StudioNav::numSections] = { "Ctrl+1", "Ctrl+2", "Ctrl+3", "Ctrl+4", "Ctrl+5", "Ctrl+6" };
}

String StudioNav::sectionName (int s) { return s >= 0 && s < numSections ? String (titles[s]) : String(); }

StudioNav::StudioNav()
{
    setOpaque (true);
    startTimerHz (30);
    for (int i = 0; i < numSections; ++i) {}
}

StudioNav::~StudioNav() { stopTimer(); }

void StudioNav::resized()
{
    auto r = getLocalBounds().reduced (6, 4);
    backBtn = r.removeFromLeft (r.getHeight()).reduced (2);
    r.removeFromLeft (8);
    for (int i = 0; i < numSections; ++i)
    {
        btn[(size_t) i] = r.removeFromLeft (116);
        r.removeFromLeft (4);
    }
    lampArea = r.removeFromRight (r.getHeight() + 30);
    r.removeFromLeft (10);
    freeArea = r;
}

int StudioNav::hit (Point<int> p) const
{
    for (int i = 0; i < numSections; ++i) if (btn[(size_t) i].contains (p)) return i;
    if (backBtn.contains (p)) return 100;
    return -1;
}

void StudioNav::mouseMove (const MouseEvent& e) { const int h = hit (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
void StudioNav::mouseExit (const MouseEvent&) { if (hover != -1) { hover = -1; repaint(); } }
void StudioNav::mouseDown (const MouseEvent& e) { pressed = hit (e.getPosition()); repaint(); }
void StudioNav::mouseUp (const MouseEvent& e)
{
    const int h = hit (e.getPosition());
    if (h == pressed)
    {
        if (h == 100) { if (canBack && onBack) onBack(); }
        else if (h >= 0 && onSection) onSection (h);
    }
    pressed = -1;
    repaint();
}

void StudioNav::timerCallback()
{
    const int s = lampState ? lampState() : 0;
    const float target = s == 0 ? 0.0f : 1.0f;
    // el filamento tarda un poco en encender y apagar (como una bombilla real)
    glow += (target - glow) * (target > glow ? 0.35f : 0.18f);
    pulse += 0.12f;
    if (s != 0) lamp = s;
    else if (glow < 0.02f) lamp = 0;
    repaint (lampArea);
}

void StudioNav::drawLamp (Graphics& g, Rectangle<float> r, int state, float glow)
{
    const auto c = r.getCentre();
    const float rad = jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const Colour lit = state == 2 ? Colour (0xffff2a18) : Colour (0xff2cff5a);
    // sombra y bisel cromado con rosca
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillEllipse (c.x - rad + 1, c.y - rad + 2, rad * 2, rad * 2);
    g.setGradientFill (ColourGradient (Colour (0xfff2f2f2), c.x - rad, c.y - rad, Colour (0xff4a4a4a), c.x + rad, c.y + rad, false));
    g.fillEllipse (c.x - rad, c.y - rad, rad * 2, rad * 2);
    for (int i = 0; i < 24; ++i)
    {
        const float t = i * MathConstants<float>::twoPi / 24;
        g.setColour (Colours::black.withAlpha (0.25f));
        g.drawLine (c.x + std::sin (t) * rad * 0.86f, c.y - std::cos (t) * rad * 0.86f, c.x + std::sin (t) * rad * 0.98f, c.y - std::cos (t) * rad * 0.98f, 0.8f);
    }
    const float lr = rad * 0.74f;
    g.setColour (Colour (0xff101010)); g.fillEllipse (c.x - lr - 1.2f, c.y - lr - 1.2f, (lr + 1.2f) * 2, (lr + 1.2f) * 2);
    // cupula de cristal: apagada se ve el color tenue del vidrio y el filamento
    const Colour off = (state == 2 || (state == 0 && false)) ? Colour (0xff3a0e0a) : Colour (0xff1a2a1c);
    const Colour body = off.interpolatedWith (lit, glow);
    g.setGradientFill (ColourGradient (body.brighter (0.4f + glow * 0.6f), c.x - lr * 0.3f, c.y - lr * 0.35f, body.darker (0.6f), c.x + lr, c.y + lr, true));
    g.fillEllipse (c.x - lr, c.y - lr, lr * 2, lr * 2);
    // facetas de la lente (anillos)
    for (int i = 1; i <= 3; ++i)
    {
        const float rr = lr * i / 3.6f;
        g.setColour (Colours::white.withAlpha (0.06f + 0.04f * glow));
        g.drawEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2, 0.8f);
    }
    // filamento
    Path fil; fil.startNewSubPath (c.x - lr * 0.35f, c.y + lr * 0.15f);
    for (int i = 0; i <= 6; ++i) fil.lineTo (c.x - lr * 0.35f + i * lr * 0.117f, c.y + lr * 0.15f + (i & 1 ? -lr * 0.12f : 0.0f));
    g.setColour (glow > 0.05f ? Colours::white.withAlpha (0.4f + 0.6f * glow) : Colour (0xff6a5a4a).withAlpha (0.8f));
    g.strokePath (fil, PathStrokeType (glow > 0.05f ? 1.4f : 0.9f));
    // halo de luz alrededor
    if (glow > 0.01f)
    {
        g.setGradientFill (ColourGradient (lit.withAlpha (0.55f * glow), c.x, c.y, lit.withAlpha (0.0f), c.x + rad * 2.2f, c.y, true));
        g.fillEllipse (c.x - rad * 2.2f, c.y - rad * 2.2f, rad * 4.4f, rad * 4.4f);
    }
    // reflejo del cristal
    g.setColour (Colours::white.withAlpha (0.55f));
    g.fillEllipse (c.x - lr * 0.62f, c.y - lr * 0.7f, lr * 0.62f, lr * 0.42f);
    g.setColour (Colours::white.withAlpha (0.18f));
    g.fillEllipse (c.x + lr * 0.25f, c.y + lr * 0.3f, lr * 0.3f, lr * 0.2f);
}

void StudioNav::paint (Graphics& g)
{
    // panel de aluminio oscuro cepillado
    auto b = getLocalBounds().toFloat();
    g.setGradientFill (ColourGradient::vertical (Colour (0xff2c2f34), 0, Colour (0xff181a1d), b.getHeight()));
    g.fillRect (b);
    Random rnd (7);
    for (int i = 0; i < 60; ++i) { g.setColour (Colours::white.withAlpha (0.012f + rnd.nextFloat() * 0.015f)); g.drawHorizontalLine ((int) (rnd.nextFloat() * b.getHeight()), 0, b.getWidth()); }
    g.setColour (Colours::white.withAlpha (0.12f)); g.drawHorizontalLine (0, 0, b.getWidth());
    g.setColour (Colours::black.withAlpha (0.6f)); g.drawHorizontalLine (getHeight() - 1, 0, b.getWidth());

    // boton volver
    {
        auto r = backBtn.toFloat();
        g.setColour (Colours::black.withAlpha (0.6f)); g.fillEllipse (r.translated (0, 1.5f));
        g.setGradientFill (ColourGradient::vertical (canBack ? Colour (0xff5a5d63) : Colour (0xff35373b), r.getY(), Colour (0xff1e2023), r.getBottom()));
        g.fillEllipse (r);
        g.setColour (Colours::white.withAlpha (0.2f)); g.drawEllipse (r.reduced (0.5f), 0.8f);
        Path a; const auto c = r.getCentre();
        a.addTriangle (c.x - 5, c.y, c.x + 3, c.y - 6, c.x + 3, c.y + 6);
        g.setColour (canBack ? (hover == 100 ? Colours::white : Colour (0xffd8dce2)) : Colour (0xff5a5d63));
        g.fillPath (a);
    }

    // selector de salas
    for (int i = 0; i < numSections; ++i)
    {
        auto r = btn[(size_t) i].toFloat();
        const bool on = i == section, down = pressed == i, hot = hover == i;
        g.setColour (Colours::black.withAlpha (0.7f)); g.fillRoundedRectangle (r.expanded (1.5f), 5);
        auto cap = r.translated (0, down ? 1.0f : 0.0f);
        const Colour sc = sectionCol[i];
        if (on)
        {
            g.setGradientFill (ColourGradient::vertical (sc.withMultipliedBrightness (0.55f).withSaturation (0.7f), cap.getY(), sc.withMultipliedBrightness (0.22f), cap.getBottom()));
            g.fillRoundedRectangle (cap, 4);
            g.setGradientFill (ColourGradient (sc.withAlpha (0.35f), cap.getCentreX(), cap.getBottom(), sc.withAlpha (0.0f), cap.getCentreX(), cap.getY(), false));
            g.fillRoundedRectangle (cap, 4);
        }
        else
        {
            g.setGradientFill (ColourGradient::vertical (hot ? Colour (0xff4a4d53) : Colour (0xff3a3d42), cap.getY(), Colour (0xff1f2124), cap.getBottom()));
            g.fillRoundedRectangle (cap, 4);
        }
        g.setColour (Colours::white.withAlpha (on ? 0.35f : 0.16f));
        g.drawLine (cap.getX() + 4, cap.getY() + 0.8f, cap.getRight() - 4, cap.getY() + 0.8f, 1.0f);
        // LED de la sala
        const Point<float> led (cap.getX() + 12, cap.getCentreY());
        if (on) { g.setColour (sc.withAlpha (0.5f)); g.fillEllipse (led.x - 6, led.y - 6, 12, 12); }
        g.setColour (on ? sc.brighter (0.4f) : sc.darker (1.6f));
        g.fillEllipse (led.x - 3, led.y - 3, 6, 6);
        g.setColour (Colours::white.withAlpha (on ? 0.6f : 0.15f)); g.fillEllipse (led.x - 1.8f, led.y - 2.2f, 1.8f, 1.4f);
        // rotulos
        g.setColour (on ? Colours::white : Colour (0xffc9ced6));
        g.setFont (Font (FontOptions (13.5f, Font::bold)).withExtraKerningFactor (0.08f));
        g.drawText (titles[i], cap.withTrimmedLeft (22).withTrimmedBottom (cap.getHeight() * 0.42f).translated (0, 2), Justification::centredLeft);
        g.setColour (on ? sc.brighter (0.5f) : Colour (0xff7d838c));
        g.setFont (Font (FontOptions (8.5f, Font::bold)).withExtraKerningFactor (0.14f));
        g.drawText (subs[i], cap.withTrimmedLeft (22).withTrimmedTop (cap.getHeight() * 0.55f).translated (0, -2), Justification::centredLeft);
        g.setColour (Colour (0xff6a7078));
        g.setFont (Font (FontOptions (7.5f)));
        g.drawText (keys[i], cap.withTrimmedRight (6).withTrimmedTop (cap.getHeight() * 0.55f).translated (0, -2), Justification::centredRight);
    }

    // bombilla piloto
    {
        auto lr = lampArea.toFloat();
        auto bulb = lr.removeFromLeft (lr.getHeight()).reduced (2);
        drawLamp (g, bulb, lamp, glow * (lamp == 2 ? 0.85f + 0.15f * std::sin (pulse) : 1.0f));
        g.setFont (Font (FontOptions (8.0f, Font::bold)).withExtraKerningFactor (0.12f));
        g.setColour (lamp == 2 && glow > 0.3f ? Colour (0xffff6a5a) : lamp == 1 && glow > 0.3f ? Colour (0xff7dff9a) : Colour (0xff7d838c));
        g.drawText (lamp == 2 && glow > 0.3f ? "REC" : lamp == 1 && glow > 0.3f ? "PLAY" : "LISTO", lr.reduced (2, 0), Justification::centredLeft);
    }
}

// ============================================================================ sonido de bienvenida
AudioBuffer<float> WelcomeChime::render (double sr)
{
    // Firma sonora propia: un "golpe" grave de arranque, un acorde analogico que se abre (Fa con 9na)
    // y tres campanas FM ascendentes repartidas en estereo, con una cola de sala corta. ~2.2 s.
    const int n = (int) (2.2 * sr);
    AudioBuffer<float> out (2, n);
    out.clear();
    auto* L = out.getWritePointer (0); auto* R = out.getWritePointer (1);
    const double twoPi = MathConstants<double>::twoPi;
    // 1) golpe de arranque (caida de tono)
    {
        double ph = 0;
        for (int i = 0; i < (int) (0.35 * sr); ++i)
        {
            const double t = i / sr;
            const double f = 48.0 + 70.0 * std::exp (-t * 22.0);
            ph += twoPi * f / sr;
            const float v = (float) (std::sin (ph) * std::exp (-t * 9.0) * 0.55);
            L[i] += v; R[i] += v;
        }
    }
    // 2) acorde de sierras con filtro que se abre
    {
        const double notes[5] = { 174.61, 261.63, 329.63, 392.00, 440.00 };   // F3 C4 E4 G4 A4
        double ph[5][2] {}; double lp[2] {}, lp2[2] {};
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            const double env = std::min (1.0, t / 0.18) * std::exp (-std::max (0.0, t - 0.25) * 2.1);
            const double cutoff = 260.0 + 3400.0 * (1.0 - std::exp (-t * 3.5)) * std::exp (-std::max (0.0, t - 0.9) * 1.5);
            const double a = 1.0 - std::exp (-twoPi * cutoff / sr);
            for (int c = 0; c < 2; ++c)
            {
                double s = 0;
                for (int k = 0; k < 5; ++k)
                {
                    const double det = 1.0 + (c == 0 ? -0.0025 : 0.0025) * (k % 2 == 0 ? 1 : -1);
                    ph[k][c] += notes[k] * det / sr;
                    if (ph[k][c] >= 1.0) ph[k][c] -= 1.0;
                    s += 2.0 * ph[k][c] - 1.0;
                }
                lp[c] += a * (s - lp[c]); lp2[c] += a * (lp[c] - lp2[c]);
                const float v = (float) (std::tanh (lp2[c] * 0.35) * env * 0.32);
                (c == 0 ? L : R)[i] += v;
            }
        }
    }
    // 3) tres campanas FM (A5, E6, A6) a izquierda, centro y derecha
    {
        const double bf[3] = { 880.0, 1318.51, 1760.0 };
        const double at[3] = { 0.10, 0.24, 0.38 };
        const float pan[3] = { 0.25f, 0.5f, 0.75f };
        for (int b = 0; b < 3; ++b)
        {
            const int s0 = (int) (at[b] * sr);
            double pc = 0, pm = 0;
            for (int i = s0; i < n; ++i)
            {
                const double t = (i - s0) / sr;
                const double env = std::exp (-t * (2.6 + b * 0.6)) * std::min (1.0, t / 0.003);
                const double idx = 2.2 * std::exp (-t * 5.0);
                pm += twoPi * bf[b] * 3.5 / sr;
                pc += twoPi * bf[b] / sr;
                const float v = (float) (std::sin (pc + idx * std::sin (pm)) * env * 0.22);
                L[i] += v * std::sqrt (1.0f - pan[b]); R[i] += v * std::sqrt (pan[b]);
            }
        }
    }
    // 4) cola de sala corta (peines en paralelo + paso todo)
    {
        const int combs[4] = { (int) (0.0297 * sr), (int) (0.0371 * sr), (int) (0.0411 * sr), (int) (0.0437 * sr) };
        AudioBuffer<float> wet (2, n); wet.clear();
        for (int c = 0; c < 2; ++c)
        {
            const float* x = out.getReadPointer (c);
            float* y = wet.getWritePointer (c);
            for (int k = 0; k < 4; ++k)
            {
                const int d = combs[k] + c * 23;
                std::vector<float> buf ((size_t) d, 0.0f); int w = 0; float lpS = 0;
                for (int i = 0; i < n; ++i)
                {
                    const float o = buf[(size_t) w];
                    lpS += 0.45f * (o - lpS);
                    buf[(size_t) w] = x[i] + lpS * 0.78f;
                    w = (w + 1) % d;
                    y[i] += o * 0.12f;
                }
            }
        }
        for (int c = 0; c < 2; ++c) out.addFrom (c, 0, wet, c, 0, n);
    }
    // nivel final (pico a -6 dBFS) y final suave
    const float peak = out.getMagnitude (0, n);
    if (peak > 0) out.applyGain (0.5f / peak);
    out.applyGainRamp (n - (int) (0.25 * sr), (int) (0.25 * sr), 1.0f, 0.0f);
    return out;
}
}
