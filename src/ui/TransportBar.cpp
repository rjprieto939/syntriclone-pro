#include "ui/TransportBar.h"
#include "app/CommandIDs.h"

namespace syntri
{
using namespace juce;

// ============================================================================
IconButton::IconButton (const String& name, Icon i, Colour& c) : Button (name), icon (i), themeColour (c)
{
    setTooltip (name);
}

void IconButton::paintButton (Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds();
    const bool on = getToggleState();
    theme::drawPill (g, r.toFloat(), on ? colour() : theme::bevelLight, on, highlighted, down);

    auto a = r.reduced (jmin (r.getWidth(), r.getHeight()) / 4).toFloat();
    if (down)
        a = a.translated (1, 1);
    const float s = jmin (a.getWidth(), a.getHeight());
    a = a.withSizeKeepingCentre (s, s);
    Path p;
    auto tri = [&] (Rectangle<float> b, bool right) {
        if (right) p.addTriangle (b.getX(), b.getY(), b.getRight(), b.getCentreY(), b.getX(), b.getBottom());
        else       p.addTriangle (b.getRight(), b.getY(), b.getX(), b.getCentreY(), b.getRight(), b.getBottom());
    };
    const auto col = isEnabled() ? (on || highlighted ? colour().brighter (0.3f) : colour()) : theme::textDim;
    g.setColour (col);

    switch (icon)
    {
        case Icon::play:      tri (a, true); break;
        case Icon::stop:      p.addRectangle (a.reduced (s * 0.08f)); break;
        case Icon::pause:     p.addRectangle (a.withWidth (s * 0.35f)); p.addRectangle (a.withTrimmedLeft (s * 0.65f)); break;
        case Icon::record:    p.addEllipse (a.reduced (s * 0.05f)); break;
        case Icon::playToEnd: tri (a.withWidth (s * 0.75f), true); p.addRectangle (a.withTrimmedLeft (s * 0.82f)); break;
        case Icon::toStart:   p.addRectangle (a.withWidth (s * 0.18f)); tri (a.withTrimmedLeft (s * 0.25f), false); break;
        case Icon::toEnd:     tri (a.withWidth (s * 0.75f), true); p.addRectangle (a.withTrimmedLeft (s * 0.82f)); break;
        case Icon::rewind:    tri (a.withWidth (s * 0.5f), false); tri (a.withTrimmedLeft (s * 0.5f), false); break;
        case Icon::forward:   tri (a.withWidth (s * 0.5f), true); tri (a.withTrimmedLeft (s * 0.5f), true); break;
        case Icon::loop:
        {
            Path arc;
            arc.addCentredArc (a.getCentreX(), a.getCentreY(), s * 0.42f, s * 0.32f, 0.0f, 0.4f, MathConstants<float>::twoPi - 0.2f, true);
            g.strokePath (arc, PathStrokeType (2.0f));
            p.addTriangle (a.getCentreX() + s * 0.05f, a.getY() + s * 0.05f, a.getCentreX() + s * 0.32f,
                           a.getY() + s * 0.18f, a.getCentreX() + s * 0.05f, a.getY() + s * 0.32f);
            break;
        }
        case Icon::zoomIn: case Icon::zoomOut: case Icon::zoomFull: case Icon::zoomSel:
        case Icon::zoomVIn: case Icon::zoomVOut:
        {
            const auto lens = a.withSize (s * 0.7f, s * 0.7f);
            g.drawEllipse (lens, 1.8f);
            g.drawLine (lens.getRight() - 2, lens.getBottom() - 2, a.getRight(), a.getBottom(), 2.5f);
            const auto c = lens.getCentre();
            const float k = s * 0.18f;
            if (icon == Icon::zoomIn || icon == Icon::zoomOut)
            {
                g.drawLine (c.x - k, c.y, c.x + k, c.y, 1.8f);
                if (icon == Icon::zoomIn) g.drawLine (c.x, c.y - k, c.x, c.y + k, 1.8f);
            }
            else if (icon == Icon::zoomFull)
            {
                g.drawLine (c.x - k, c.y, c.x + k, c.y, 1.2f);
                g.drawLine (c.x - k, c.y - 2, c.x - k, c.y + 2, 1.2f);
                g.drawLine (c.x + k, c.y - 2, c.x + k, c.y + 2, 1.2f);
            }
            else if (icon == Icon::zoomSel)
            {
                g.fillRect (Rectangle<float> (k * 1.4f, k * 1.4f).withCentre (c));
            }
            else
            {
                g.drawLine (c.x, c.y - k, c.x, c.y + k, 1.8f);
                if (icon == Icon::zoomVIn) g.drawLine (c.x - k, c.y, c.x + k, c.y, 1.0f);
            }
            break;
        }
    }
    g.fillPath (p);
}

// ============================================================================
void TimeDisplay::paint (Graphics& g)
{
    auto r = getLocalBounds();
    const auto rf = r.toFloat().reduced (0.5f);
    g.setGradientFill (ColourGradient (theme::lcdBg.interpolatedWith (theme::wave, 0.14f), rf.getCentreX(), rf.getCentreY(), theme::lcdBg, rf.getX(), rf.getY(), true));
    g.fillRoundedRectangle (rf, 7.0f);
    g.setColour (theme::wave.withAlpha (0.5f)); g.drawRoundedRectangle (rf, 7.0f, 1.0f);
    g.setFont (theme::monoFont ((float) r.getHeight() * 0.62f, true));
    g.setColour (theme::wave.withAlpha (0.18f));
    for (int d : { -2, 2 }) { g.drawText (text, r.reduced (10, 0).translated (d, 0), Justification::centredRight); g.drawText (text, r.reduced (10, 0).translated (0, d), Justification::centredRight); }
    g.setColour (theme::lcdText);
    g.drawText (text, r.reduced (10, 0), Justification::centredRight);
    g.setFont (theme::uiFont (10.0f));
    g.setColour (theme::waveDim);
    g.drawText (state, r.reduced (6, 3), Justification::topLeft);
}

// ============================================================================
void RangeDisplay::setValues (String a, String b, String c, String d, String e, String f)
{
    StringArray nv { a, b, c, d, e, f };
    if (nv != v)
    {
        v = nv;
        repaint();
    }
}

void RangeDisplay::paint (Graphics& g)
{
    auto r = getLocalBounds();
    const int labelW = 34;
    const int colW = (r.getWidth() - labelW) / 3;
    const int rowH = r.getHeight() / 3;
    g.setFont (theme::uiFont (11.0f));
    g.setColour (theme::text);
    const char* heads[] = { "Inicio", "Fin", "Duracion" };
    for (int c = 0; c < 3; ++c)
        g.drawText (heads[c], labelW + c * colW, 0, colW, rowH, Justification::centred);
    const char* rows[] = { "Sel", "Vista" };
    for (int row = 0; row < 2; ++row)
    {
        g.setColour (theme::text);
        g.drawText (rows[row], 0, rowH * (row + 1), labelW, rowH, Justification::centredLeft);
        for (int c = 0; c < 3; ++c)
        {
            Rectangle<int> cell (labelW + c * colW + 1, rowH * (row + 1) + 1, colW - 2, rowH - 2);
            g.setColour (theme::lcdBg); g.fillRoundedRectangle (cell.toFloat(), 4.0f);
            g.setColour (theme::bevelLight); g.drawRoundedRectangle (cell.toFloat().reduced (0.5f), 4.0f, 1.0f);
            g.setColour (theme::lcdText);
            g.setFont (theme::monoFont (11.0f));
            g.drawText (v[row * 3 + c], cell.reduced (3, 0), Justification::centredRight);
        }
    }
}

// ============================================================================
LevelMeter::LevelMeter (AudioEngine& e) : engine (e)
{
    setTooltip ("Medidores de nivel (Peak + RMS). Clic para reiniciar los indicadores de saturacion.");
    startTimerHz (30);
}

float LevelMeter::dbToX (float db, float width) const
{
    return jlimit (0.0f, 1.0f, (db - minDb) / -minDb) * width;
}

void LevelMeter::timerCallback()
{
    const auto m = engine.getMeters();
    for (int i = 0; i < 2; ++i)
    {
        const float pk = Decibels::gainToDecibels (m.peak[i], -96.0f);
        const float rm = Decibels::gainToDecibels (m.rms[i], -96.0f);
        peakDb[i] = pk > peakDb[i] ? pk : jmax (-96.0f, peakDb[i] - 1.2f);   // caida ~36 dB/s
        rmsDb[i] = rm > rmsDb[i] ? rm : jmax (-96.0f, rmsDb[i] - 1.0f);
        if (peakDb[i] >= holdDb[i]) { holdDb[i] = peakDb[i]; holdTicks[i] = 45; }
        else if (--holdTicks[i] <= 0) holdDb[i] = jmax (-96.0f, holdDb[i] - 0.8f);
        clip[i] = m.clipped[i];
    }
    repaint();
}

void LevelMeter::mouseDown (const MouseEvent&)
{
    engine.resetClip();
    holdDb[0] = holdDb[1] = -96.0f;
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds();
    g.setColour (theme::lcdBg);
    g.fillRect (r);
    theme::drawBevel (g, r, true);

    auto inner = r.reduced (3);
    auto scaleArea = inner.removeFromBottom (12);
    auto clipArea = inner.removeFromRight (14);
    const int barH = inner.getHeight() / 2;
    const float w = (float) inner.getWidth();

    for (int ch = 0; ch < 2; ++ch)
    {
        Rectangle<int> bar (inner.getX(), inner.getY() + ch * barH + 1, inner.getWidth(), barH - 2);
        // fondo segmentado
        for (int x = 0; x < bar.getWidth(); x += 3)
        {
            const float db = minDb + (float) x / w * -minDb;
            const auto c = db > -3.0f ? theme::hot : db > -12.0f ? theme::amber.interpolatedWith (theme::hot, (db + 12.0f) / 9.0f) : theme::waveDim.interpolatedWith (theme::wave, (db - minDb) / (-12.0f - minDb));
            const bool lit = (float) x <= dbToX (peakDb[ch], w);
            const bool rmsLit = (float) x <= dbToX (rmsDb[ch], w);
            g.setColour (lit ? (rmsLit ? c : c.withAlpha (0.55f)) : c.withAlpha (0.10f));
            g.fillRect (bar.getX() + x, bar.getY(), 2, bar.getHeight());
        }
        // retencion de pico
        const float hx = dbToX (holdDb[ch], w);
        if (holdDb[ch] > minDb)
        {
            g.setColour (Colours::white);
            g.fillRect ((float) bar.getX() + hx - 1.0f, (float) bar.getY(), 2.0f, (float) bar.getHeight());
        }
        // indicador de clip
        Rectangle<int> cl (clipArea.getX() + 2, bar.getY(), clipArea.getWidth() - 2, bar.getHeight());
        g.setColour (clip[ch] ? theme::meterRed : theme::meterRed.withAlpha (0.15f));
        g.fillRect (cl);
    }

    g.setFont (theme::monoFont (9.5f));
    g.setColour (theme::textDim);
    for (int db = (int) minDb; db <= 0; db += 3)
    {
        const float x = (float) scaleArea.getX() + dbToX ((float) db, w);
        if (db % 6 == 0 || db > -12)
            g.drawText (String (db), (int) x - 12, scaleArea.getY(), 24, 12, Justification::centred);
    }
}

// ============================================================================
TransportBar::TransportBar (ApplicationCommandManager& cm, AudioEngine& e)
    : commands (cm), engine (e),
      stopBtn ("Detener (Espacio)", IconButton::Icon::stop, theme::wave),
      playBtn ("Reproducir (Espacio)", IconButton::Icon::play, theme::green),
      pauseBtn ("Pausa", IconButton::Icon::pause, theme::amber),
      playEndBtn ("Reproducir hasta el final", IconButton::Icon::playToEnd, theme::green),
      loopBtn ("Reproducir en bucle (L)", IconButton::Icon::loop, theme::green),
      toStartBtn ("Ir al inicio (Home)", IconButton::Icon::toStart, theme::wave),
      rewBtn ("Retroceder", IconButton::Icon::rewind, theme::wave),
      fwdBtn ("Avanzar", IconButton::Icon::forward, theme::wave),
      toEndBtn ("Ir al final (End)", IconButton::Icon::toEnd, theme::wave),
      recBtn ("Grabar (Ctrl+Espacio)", IconButton::Icon::record, theme::red),
      zInBtn ("Zoom horizontal +", IconButton::Icon::zoomIn, theme::text),
      zOutBtn ("Zoom horizontal -", IconButton::Icon::zoomOut, theme::text),
      zFullBtn ("Ver todo", IconButton::Icon::zoomFull, theme::text),
      zSelBtn ("Zoom a la seleccion", IconButton::Icon::zoomSel, theme::text),
      zVInBtn ("Zoom vertical +", IconButton::Icon::zoomVIn, theme::text),
      zVOutBtn ("Zoom vertical -", IconButton::Icon::zoomVOut, theme::text)
{
    bind (stopBtn, cmd::transportStop);
    bind (playBtn, cmd::transportPlay);
    bind (pauseBtn, cmd::transportPause);
    bind (playEndBtn, cmd::transportPlayToEnd);
    bind (loopBtn, cmd::transportLoop);
    bind (toStartBtn, cmd::transportGotoStart);
    bind (rewBtn, cmd::transportRewind);
    bind (fwdBtn, cmd::transportForward);
    bind (toEndBtn, cmd::transportGotoEnd);
    bind (recBtn, cmd::transportRecord);
    bind (zInBtn, cmd::viewZoomIn);
    bind (zOutBtn, cmd::viewZoomOut);
    bind (zFullBtn, cmd::viewZoomFull);
    bind (zSelBtn, cmd::viewZoomSelection);
    bind (zVInBtn, cmd::viewZoomVIn);
    bind (zVOutBtn, cmd::viewZoomVOut);
    addAndMakeVisible (timeDisplay);
    addAndMakeVisible (rangeDisplay);
    startTimerHz (20);
}

void TransportBar::bind (IconButton& b, int commandID)
{
    addAndMakeVisible (b);
    b.onClick = [this, commandID] { commands.invokeDirectly (commandID, true); };
}

void TransportBar::timerCallback()
{
    playBtn.setToggleState (engine.isPlaying(), dontSendNotification);
    recBtn.setToggleState (engine.isRecording(), dontSendNotification);
    if (onTick)
        onTick();
}

void TransportBar::paint (Graphics& g)
{
    g.fillAll (theme::background);
    theme::drawGroup (g, groupT, "TRANSPORTE");
    theme::drawGroup (g, groupZ, "ZOOM");
    theme::drawGroup (g, groupR, "SELECCION");
}

void TransportBar::resized()
{
    auto r = getLocalBounds().reduced (4, 2);
    const int b = 34, pad = 8;
    auto place = [] (Rectangle<int> row, std::initializer_list<IconButton*> bs) { const int w = row.getWidth() / (int) bs.size(); for (auto* x : bs) x->setBounds (row.removeFromLeft (w).reduced (2)); };
    auto inner = [] (Rectangle<int> g) { return g.withTrimmedTop (15).reduced (pad - 2, 0).withTrimmedBottom (4); };
    groupT = r.removeFromLeft (5 * b + 2 * pad);
    r.removeFromLeft (6);
    groupZ = r.removeFromLeft (3 * b + 2 * pad);
    r.removeFromLeft (6);
    auto t = inner (groupT), z = inner (groupZ);
    place (t.removeFromTop (t.getHeight() / 2), { &stopBtn, &playBtn, &pauseBtn, &playEndBtn, &loopBtn });
    place (t, { &toStartBtn, &rewBtn, &fwdBtn, &toEndBtn, &recBtn });
    place (z.removeFromTop (z.getHeight() / 2), { &zInBtn, &zOutBtn, &zFullBtn });
    place (z, { &zSelBtn, &zVInBtn, &zVOutBtn });
    groupR = r.removeFromRight (jmin (360, r.getWidth() / 2));
    rangeDisplay.setBounds (groupR.withTrimmedTop (13).reduced (8, 3));
    r.removeFromRight (6);
    timeDisplay.setBounds (r);
}
}
