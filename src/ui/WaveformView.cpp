#include "ui/WaveformView.h"
#include "ui/SpectralRenderer.h"

namespace syntri
{
using namespace juce;

namespace
{
    constexpr int scrollH = 36;
    constexpr int rulerH = 22;
    constexpr int ampW = 46;
    constexpr int bottomRulerH = 0;
}

WaveformView::WaveformView (WaveDocument& d) : doc (d)
{
    spectral = std::make_unique<SpectralRenderer>();
    addAndMakeVisible (hScroll);
    hScroll.addListener (this);
    hScroll.setAutoHide (false);
    doc.addChangeListener (this);
    setWantsKeyboardFocus (false);
    setOpaque (true);
    startTimerHz (30);
}

WaveformView::~WaveformView()
{
    doc.removeChangeListener (this);
}

// ============================================================================
Rectangle<int> WaveformView::rulerArea() const   { return { ampW, scrollH, getWidth() - ampW, rulerH }; }
Rectangle<int> WaveformView::ampRulerArea() const { return { 0, scrollH + rulerH, ampW, getHeight() - scrollH - rulerH - bottomRulerH }; }
Rectangle<int> WaveformView::waveArea() const    { return { ampW, scrollH + rulerH, getWidth() - ampW, getHeight() - scrollH - rulerH - bottomRulerH }; }

Rectangle<int> WaveformView::laneArea (int ch) const
{
    auto a = waveArea();
    const int n = jmax (1, doc.getNumChannels());
    const int h = a.getHeight() / n;
    return { a.getX(), a.getY() + ch * h, a.getWidth(), ch == n - 1 ? a.getHeight() - ch * h : h };
}

double WaveformView::xToSample (float x) const { return viewStart + (x - (float) waveArea().getX()) * spp; }
float WaveformView::sampleToX (double s) const  { return (float) waveArea().getX() + (float) ((s - viewStart) / spp); }

int64 WaveformView::getViewEnd() const
{
    return jmin (doc.getLength(), (int64) (viewStart + waveArea().getWidth() * spp));
}

void WaveformView::clampView()
{
    const double w = jmax (1, waveArea().getWidth());
    const double len = (double) std::max<int64> (1, doc.getLength());
    const double maxSpp = jmax (len / w, 0.01);
    spp = jlimit (0.01, maxSpp * 1.0001, spp);
    targetSpp = jlimit (0.01, maxSpp * 1.0001, targetSpp);
    viewStart = jlimit (0.0, jmax (0.0, len - w * spp), viewStart);
}

void WaveformView::updateScrollBar()
{
    const double len = (double) std::max<int64> (1, doc.getLength());
    hScroll.setRangeLimits (0.0, len, dontSendNotification);
    hScroll.setCurrentRange (viewStart, waveArea().getWidth() * spp, dontSendNotification);
}

void WaveformView::scrollBarMoved (ScrollBar*, double newStart)
{
    viewStart = newStart;
    clampView();
    repaint();
    if (onViewChanged)
        onViewChanged();
}

void WaveformView::setSpp (double newSpp, float anchorX, bool smooth)
{
    zoomAnchorX = anchorX;
    zoomAnchorSample = xToSample (anchorX);
    targetSpp = newSpp;
    if (! smooth)
    {
        spp = newSpp;
        viewStart = zoomAnchorSample - (anchorX - (float) waveArea().getX()) * spp;
        clampView();
        updateScrollBar();
        repaint();
        if (onViewChanged)
            onViewChanged();
    }
}

void WaveformView::zoomIn()  { setSpp (targetSpp / 2.0, (float) waveArea().getCentreX(), true); }
void WaveformView::zoomOut() { setSpp (targetSpp * 2.0, (float) waveArea().getCentreX(), true); }

void WaveformView::zoomFull()
{
    viewStart = 0.0;
    setSpp ((double) std::max<int64> (1, doc.getLength()) / jmax (1, waveArea().getWidth()), (float) waveArea().getX(), false);
    viewStart = 0.0;
    clampView();
    updateScrollBar();
    repaint();
}

void WaveformView::zoomToSelection()
{
    if (! doc.hasSelection())
        return;
    spp = targetSpp = (double) doc.getSelectionLength() / jmax (1, waveArea().getWidth());
    viewStart = (double) doc.getSelectionStart();
    clampView();
    updateScrollBar();
    repaint();
    if (onViewChanged)
        onViewChanged();
}

void WaveformView::zoomVerticalIn()    { vZoom = jmin (64.0f, vZoom * 2.0f); repaint(); }
void WaveformView::zoomVerticalOut()   { vZoom = jmax (1.0f, vZoom / 2.0f); repaint(); }
void WaveformView::zoomVerticalReset() { vZoom = 1.0f; repaint(); }

void WaveformView::scrollToSample (int64 s)
{
    const double w = waveArea().getWidth() * spp;
    if ((double) s < viewStart || (double) s > viewStart + w)
    {
        viewStart = (double) s - w * 0.1;
        clampView();
        updateScrollBar();
        repaint();
    }
}

void WaveformView::setDisplayMode (DisplayMode m)
{
    mode = m;
    repaint();
}

// ============================================================================
void WaveformView::rebuildPeaks()
{
    peakVersion = doc.getDataVersion();
    const auto& b = doc.getBuffer();
    const int len = b.getNumSamples();
    const int blocks = (len + peakBlock - 1) / peakBlock;
    peaks.assign ((size_t) b.getNumChannels(), {});
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        auto& p = peaks[(size_t) ch];
        p.resize ((size_t) blocks);
        const float* d = b.getReadPointer (ch);
        for (int i = 0; i < blocks; ++i)
        {
            const int s = i * peakBlock;
            const auto r = FloatVectorOperations::findMinAndMax (d + s, jmin (peakBlock, len - s));
            p[(size_t) i] = { r.getStart(), r.getEnd() };
        }
    }
}

void WaveformView::changeListenerCallback (ChangeBroadcaster*)
{
    if (peakVersion != doc.getDataVersion())
    {
        rebuildPeaks();
        clampView();
        updateScrollBar();
    }
    repaint();
}

void WaveformView::timerCallback()
{
    // Zoom suave: interpolacion exponencial hacia el objetivo
    if (std::abs (targetSpp - spp) > spp * 0.002)
    {
        spp += (targetSpp - spp) * 0.35;
        viewStart = zoomAnchorSample - (zoomAnchorX - (float) waveArea().getX()) * spp;
        clampView();
        updateScrollBar();
        repaint();
        if (onViewChanged)
            onViewChanged();
    }
    else if (spp != targetSpp)
    {
        spp = targetSpp;
        viewStart = zoomAnchorSample - (zoomAnchorX - (float) waveArea().getX()) * spp;
        clampView();
        updateScrollBar();
        repaint();
    }

    // Cabezal de reproduccion (seguimiento por paginas como en Cool Edit)
    const bool play = isPlaying && isPlaying();
    const int64 pos = play && getPlayPosition ? getPlayPosition() : -1;
    if (pos != lastPlayPos)
    {
        if (play && ! selecting)
        {
            const double w = waveArea().getWidth() * spp;
            if ((double) pos > viewStart + w || (double) pos < viewStart)
            {
                viewStart = (double) pos;
                clampView();
                updateScrollBar();
                repaint();
            }
        }
        auto wa = waveArea();
        if (lastPlayPos >= 0)
            repaint ((int) sampleToX ((double) lastPlayPos) - 2, wa.getY(), 5, wa.getHeight());
        if (pos >= 0)
            repaint ((int) sampleToX ((double) pos) - 2, wa.getY(), 5, wa.getHeight());
        lastPlayPos = pos;
    }
}

// ============================================================================
void WaveformView::resized()
{
    hScroll.setBounds (0, 0, 0, 0);   // el desplazamiento se ve y se mueve en la vista general de arriba
    if (firstLayout && getWidth() > 0)
    {
        firstLayout = false;
        zoomFull();
    }
    clampView();
    updateScrollBar();
}

String WaveformView::formatTime (double seconds, bool withMillis)
{
    const bool neg = seconds < 0;
    seconds = std::abs (seconds);
    const int h = (int) (seconds / 3600.0);
    const int m = (int) (std::fmod (seconds, 3600.0) / 60.0);
    const double s = std::fmod (seconds, 60.0);
    String out = neg ? "-" : "";
    if (h > 0)
        out << h << ":" << String (m).paddedLeft ('0', 2) << ":";
    else
        out << m << ":";
    if (withMillis)
        out << String (s, 3).paddedLeft ('0', 6);
    else
        out << String ((int) s).paddedLeft ('0', 2);
    return out;
}

void WaveformView::paint (Graphics& g)
{
    g.fillAll (theme::background);

    if (peakVersion != doc.getDataVersion())
        rebuildPeaks();

    drawOverview (g);
    drawRuler (g);
    drawAmplitudeRuler (g);

    auto wa = waveArea();
    g.setColour (theme::waveBg);
    g.fillRect (wa);

    if (mode == DisplayMode::spectral)
        drawSpectral (g);
    else
        for (int ch = 0; ch < doc.getNumChannels(); ++ch)
            drawLane (g, ch);

    drawOverlays (g);
}

Rectangle<int> WaveformView::overviewArea() const { return { 4, 4, getWidth() - 8, scrollH - 8 }; }

void WaveformView::drawOverview (Graphics& g)
{
    const auto r = overviewArea().toFloat();
    g.setColour (theme::waveBg); g.fillRoundedRectangle (r, 5.0f);
    const int len = doc.getBuffer().getNumSamples();
    if (len > 0 && ! peaks.empty())
    {
        const auto& p = peaks[0];
        const int w = (int) r.getWidth();
        g.setColour (theme::wave.withAlpha (0.55f));
        for (int x = 0; x < w; ++x)
        {
            float pk = 0.0f;
            const auto a = (size_t) ((int64) p.size() * x / w), b = (size_t) jmax ((int64) a + 1, (int64) p.size() * (x + 1) / w);
            for (size_t i = a; i < jmin (b, p.size()); ++i) pk = jmax (pk, -p[i].first, p[i].second);
            const float h = jmax (1.0f, jmin (1.0f, pk) * (r.getHeight() - 4.0f));
            g.fillRect (r.getX() + (float) x, r.getCentreY() - h * 0.5f, 1.0f, h);
        }
        const auto xOf = [&] (double s) { return r.getX() + (float) (jlimit (0.0, 1.0, s / len)) * r.getWidth(); };
        if (doc.hasSelection()) { g.setColour (theme::selection); g.fillRect (Rectangle<float>::leftTopRightBottom (xOf ((double) doc.getSelectionStart()), r.getY(), xOf ((double) doc.getSelectionEnd()), r.getBottom())); }
        const auto view = Rectangle<float>::leftTopRightBottom (xOf (viewStart), r.getY(), jmax (xOf (viewStart) + 6.0f, xOf (viewStart + waveArea().getWidth() * spp)), r.getBottom());
        g.setColour (theme::wave.withAlpha (0.12f)); g.fillRoundedRectangle (view, 5.0f);
        g.setColour (theme::wave); g.drawRoundedRectangle (view.reduced (0.5f), 5.0f, 1.4f);
    }
    g.setColour (theme::bevelLight.withAlpha (0.8f)); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
}

void WaveformView::moveOverview (int x)
{
    const auto r = overviewArea();
    const double len = doc.getBuffer().getNumSamples();
    hScroll.setCurrentRangeStart (jmax (0.0, (double) (x - r.getX()) / jmax (1, r.getWidth()) * len - waveArea().getWidth() * spp * 0.5));
}

void WaveformView::drawRuler (Graphics& g)
{
    auto r = rulerArea();
    g.setColour (theme::panel);
    g.fillRect (r);
    theme::drawBevel (g, r, false);

    const double sr = doc.getSampleRate();
    const double secsPerPixel = spp / sr;
    static const double steps[] = { 0.0001, 0.0002, 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5,
                                    1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600 };
    double step = 3600;
    for (double s : steps)
        if (s / secsPerPixel >= 90.0)
        {
            step = s;
            break;
        }

    const double t0 = viewStart / sr;
    const double t1 = (viewStart + r.getWidth() * spp) / sr;
    g.setFont (theme::monoFont (11.0f));
    for (double t = std::floor (t0 / step) * step; t <= t1; t += step)
    {
        const float x = sampleToX (t * sr);
        if (x < (float) r.getX())
            continue;
        g.setColour (theme::text);
        g.drawVerticalLine ((int) x, (float) r.getBottom() - 8, (float) r.getBottom());
        for (int k = 1; k < 5; ++k)
        {
            const float xm = sampleToX ((t + step * k / 5.0) * sr);
            g.drawVerticalLine ((int) xm, (float) r.getBottom() - 4, (float) r.getBottom());
        }
        String label = step < 0.001 ? formatTime (t).dropLastCharacters (0) : formatTime (t, step < 1.0);
        g.drawText (label, (int) x + 3, r.getY() + 1, 90, 12, Justification::centredLeft);
    }

    // Marcadores en la regla
    for (auto& m : doc.getMarkers())
    {
        const float x = sampleToX ((double) m.position);
        if (x < (float) r.getX() || x > (float) r.getRight())
            continue;
        Path tri;
        tri.addTriangle (x - 5, (float) r.getY(), x + 5, (float) r.getY(), x, (float) r.getY() + 8);
        g.setColour (theme::marker);
        g.fillPath (tri);
    }
}

void WaveformView::drawAmplitudeRuler (Graphics& g)
{
    auto r = ampRulerArea();
    g.setColour (theme::panel);
    g.fillRect (r);
    theme::drawBevel (g, r, false);
    g.setFont (theme::monoFont (10.0f));
    for (int ch = 0; ch < doc.getNumChannels(); ++ch)
    {
        auto lane = laneArea (ch);
        const float cy = (float) lane.getCentreY();
        const float half = (float) lane.getHeight() * 0.5f;
        for (float lvl : { 1.0f, 0.5f, 0.25f, 0.0f, -0.25f, -0.5f, -1.0f })
        {
            const float y = cy - lvl * half;
            if (y < lane.getY() + 4 || y > lane.getBottom() - 4)
                continue;
            const float db = Decibels::gainToDecibels (std::abs (lvl) / vZoom, -100.0f);
            g.setColour (theme::textDim);
            g.drawHorizontalLine ((int) y, (float) r.getRight() - 6, (float) r.getRight());
            g.setColour (theme::text);
            g.drawText (lvl == 0.0f ? String ("-inf") : String ((int) std::round (db)),
                        r.getX() + 2, (int) y - 6, r.getWidth() - 10, 12, Justification::centredRight);
        }
        if (ch > 0)
        {
            g.setColour (theme::bevelDark);
            g.drawHorizontalLine (lane.getY(), (float) r.getX(), (float) r.getRight());
        }
    }
}

void WaveformView::drawLane (Graphics& g, int ch)
{
    auto lane = laneArea (ch);
    const float cy = (float) lane.getCentreY();
    const float half = (float) lane.getHeight() * 0.5f - 1.0f;

    // Seleccion (fondo claro, como el resaltado clasico)
    float selX0 = -1, selX1 = -1;
    if (doc.hasSelection())
    {
        selX0 = jmax ((float) lane.getX(), sampleToX ((double) doc.getSelectionStart()));
        selX1 = jmin ((float) lane.getRight(), sampleToX ((double) doc.getSelectionEnd()));
        if (selX1 > selX0)
        {
            g.setColour (theme::selection);
            g.fillRect (selX0, (float) lane.getY(), jmax (1.0f, selX1 - selX0), (float) lane.getHeight());
            g.setColour (theme::hot);
            g.fillRect (selX0, (float) lane.getY(), 1.5f, (float) lane.getHeight());
            g.fillRect (selX1 - 1.5f, (float) lane.getY(), 1.5f, (float) lane.getHeight());
        }
    }

    // Rejilla sutil
    g.setColour (theme::grid);
    for (float lvl : { 0.5f, -0.5f, 0.25f, -0.25f, 0.75f, -0.75f })
        g.drawHorizontalLine ((int) (cy - lvl * half), (float) lane.getX(), (float) lane.getRight());
    g.setColour (theme::centerLine);
    g.drawHorizontalLine ((int) cy, (float) lane.getX(), (float) lane.getRight());
    if (ch > 0)
    {
        g.setColour (theme::gridStrong);
        g.drawHorizontalLine (lane.getY(), (float) lane.getX(), (float) lane.getRight());
    }

    const auto& b = doc.getBuffer();
    const int len = b.getNumSamples();
    if (len == 0 || ch >= b.getNumChannels())
        return;
    const float* data = b.getReadPointer (ch);
    const auto& pk = peaks[(size_t) ch];

    auto colourFor = [&] (float x) { return (x >= selX0 && x < selX1) ? theme::selWave : theme::wave; };
    auto yOf = [&] (float v) { return jlimit ((float) lane.getY(), (float) lane.getBottom() - 1.0f, cy - v * half * vZoom); };

    // la onda va del color principal (centro) al segundo color en los picos altos
    auto fillFor = [&] (Colour base) {
        ColourGradient gr = ColourGradient::vertical (theme::hot, cy - half, theme::hot, cy + half);
        gr.addColour (0.16, base); gr.addColour (0.5, base.brighter (0.45f)); gr.addColour (0.84, base);
        return FillType (gr);
    };
    const FillType waveFill = fillFor (theme::wave), selFill = fillFor (theme::selWave);

    if (spp >= 1.0)
    {
        for (int x = 0; x < lane.getWidth(); ++x)
        {
            const double s0 = viewStart + x * spp;
            const double s1 = s0 + spp;
            if (s0 >= len)
                break;
            const int i0 = (int) s0;
            const int i1 = jmin (len, jmax (i0 + 1, (int) s1));
            float mn = 1.0f, mx = -1.0f;
            if (spp >= peakBlock * 2)
            {
                for (int bk = i0 / peakBlock; bk <= (i1 - 1) / peakBlock && bk < (int) pk.size(); ++bk)
                {
                    mn = jmin (mn, pk[(size_t) bk].first);
                    mx = jmax (mx, pk[(size_t) bk].second);
                }
            }
            else
            {
                auto r = FloatVectorOperations::findMinAndMax (data + i0, i1 - i0);
                mn = r.getStart();
                mx = r.getEnd();
            }
            const float px = (float) (lane.getX() + x);
            g.setFillType (px >= selX0 && px < selX1 ? selFill : waveFill);
            const float y0 = yOf (mx), y1 = yOf (mn);
            g.fillRect (px, y0, 1.0f, jmax (1.0f, y1 + 1.0f - y0));
        }
    }
    else
    {
        // Muy ampliado: lineas entre muestras y puntos
        const int first = jmax (0, (int) viewStart - 1);
        const int last = jmin (len - 1, (int) (viewStart + lane.getWidth() * spp) + 2);
        Path p;
        for (int i = first; i <= last; ++i)
        {
            const float x = sampleToX ((double) i);
            const float y = yOf (data[i]);
            if (i == first)
                p.startNewSubPath (x, y);
            else
                p.lineTo (x, y);
        }
        g.saveState();
        g.reduceClipRegion (lane);
        g.setColour (theme::wave);
        g.strokePath (p, PathStrokeType (1.2f));
        if (spp < 0.15)
            for (int i = first; i <= last; ++i)
            {
                const float x = sampleToX ((double) i);
                g.setColour (colourFor (x));
                g.fillEllipse (x - 2.0f, yOf (data[i]) - 2.0f, 4.0f, 4.0f);
            }
        g.restoreState();
    }
}

void WaveformView::drawSpectral (Graphics& g)
{
    for (int ch = 0; ch < doc.getNumChannels(); ++ch)
    {
        auto lane = laneArea (ch);
        auto img = spectral->render (doc, ch, viewStart, spp, lane.getWidth(), lane.getHeight());
        g.setOpacity (1.0f);
        g.drawImageAt (img, lane.getX(), lane.getY());

        // Escala de frecuencias
        g.setFont (theme::monoFont (10.0f));
        const double nyq = doc.getSampleRate() * 0.5;
        for (double f : { 1000.0, 2000.0, 5000.0, 10000.0, 15000.0, 20000.0, 40000.0 })
        {
            if (f >= nyq)
                break;
            const int y = lane.getBottom() - (int) (f / nyq * lane.getHeight());
            g.setColour (Colours::white.withAlpha (0.25f));
            g.drawHorizontalLine (y, (float) lane.getX(), (float) lane.getX() + 8);
            g.setColour (Colours::white.withAlpha (0.6f));
            g.drawText (String (f / 1000.0, 0) + "k", lane.getX() + 10, y - 6, 40, 12, Justification::centredLeft);
        }

        if (doc.hasSelection())
        {
            const float x0 = jmax ((float) lane.getX(), sampleToX ((double) doc.getSelectionStart()));
            const float x1 = jmin ((float) lane.getRight(), sampleToX ((double) doc.getSelectionEnd()));
            if (x1 > x0)
            {
                g.setColour (Colours::white.withAlpha (0.28f));
                g.fillRect (x0, (float) lane.getY(), x1 - x0, (float) lane.getHeight());
            }
        }
        if (ch > 0)
        {
            g.setColour (theme::gridStrong);
            g.drawHorizontalLine (lane.getY(), (float) lane.getX(), (float) lane.getRight());
        }
    }
}

void WaveformView::drawOverlays (Graphics& g)
{
    auto wa = waveArea();
    g.saveState();
    g.reduceClipRegion (wa);

    // Marcadores
    for (auto& m : doc.getMarkers())
    {
        const float x = sampleToX ((double) m.position);
        if (x < (float) wa.getX() || x > (float) wa.getRight())
            continue;
        g.setColour (theme::marker);
        const float dashes[] = { 4.0f, 3.0f };
        g.drawDashedLine (Line<float> (x, (float) wa.getY(), x, (float) wa.getBottom()), dashes, 2, 1.0f);
        g.setFont (theme::uiFont (11.0f, true));
        const auto tag = Rectangle<int> ((int) x, wa.getY(), jmin (140, GlyphArrangement::getStringWidthInt (g.getCurrentFont(), m.name) + 12), 16);
        g.fillRect (tag);
        g.setColour (theme::background);
        g.drawText (m.name, tag, Justification::centred);
    }

    // Cursor de edicion (amarillo discontinuo)
    if (! doc.hasSelection())
    {
        const float x = sampleToX ((double) doc.getCursor());
        g.setColour (theme::cursor);
        const float dashes[] = { 3.0f, 3.0f };
        g.drawDashedLine (Line<float> (x, (float) wa.getY(), x, (float) wa.getBottom()), dashes, 2, 1.0f);
    }

    // Cabezal de reproduccion
    if (isPlaying && isPlaying() && getPlayPosition)
    {
        const float x = sampleToX ((double) getPlayPosition());
        g.setColour (theme::playhead);
        g.drawVerticalLine ((int) x, (float) wa.getY(), (float) wa.getBottom());
    }

    if (doc.isEmpty())
    {
        g.setColour (theme::waveDim);
        g.setFont (theme::uiFont (15.0f));
        g.drawText ("Archivo vacio  -  Abre un archivo (Ctrl+O), graba (Ctrl+Espacio) o genera audio (menu Generar)",
                    wa, Justification::centred);
    }
    g.restoreState();
    theme::drawBevel (g, wa.expanded (1), true);
}

// ============================================================================
int WaveformView::markerAt (Point<int> p) const
{
    const auto& ms = doc.getMarkers();
    for (int i = 0; i < (int) ms.size(); ++i)
        if (std::abs (sampleToX ((double) ms[(size_t) i].position) - (float) p.x) < 5.0f)
            return i;
    return -1;
}

void WaveformView::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (onContextMenu)
            onContextMenu (e);
        return;
    }

    draggingOverview = e.y < scrollH;
    if (draggingOverview) { moveOverview (e.x); return; }
    if (rulerArea().contains (e.getPosition()))
    {
        draggingMarker = markerAt (e.getPosition());
        if (draggingMarker < 0)
            doc.setCursor ((int64) xToSample ((float) e.x));
        return;
    }
    if (! waveArea().contains (e.getPosition()))
        return;

    const auto s = (int64) std::round (xToSample ((float) e.x));
    if (e.mods.isShiftDown())
    {
        const auto a = doc.hasSelection() ? (std::abs (s - doc.getSelectionStart()) < std::abs (s - doc.getSelectionEnd())
                                                 ? doc.getSelectionEnd() : doc.getSelectionStart())
                                          : doc.getCursor();
        dragAnchor = a;
        doc.setSelection (a, s);
    }
    else
    {
        dragAnchor = s;
        doc.setCursor (s);
    }
    selecting = true;
}

void WaveformView::mouseDrag (const MouseEvent& e)
{
    if (draggingOverview) { moveOverview (e.x); return; }
    if (draggingMarker >= 0)
    {
        auto& ms = const_cast<std::vector<Marker>&> (doc.getMarkers());
        if (isPositiveAndBelow (draggingMarker, (int) ms.size()))
            ms[(size_t) draggingMarker].position = jlimit<int64> (0, doc.getLength(), (int64) xToSample ((float) e.x));
        repaint();
        return;
    }
    if (! selecting)
        return;

    // Auto-desplazamiento en los bordes
    auto wa = waveArea();
    if (e.x > wa.getRight())
        viewStart += (e.x - wa.getRight()) * spp * 0.5;
    else if (e.x < wa.getX())
        viewStart -= (wa.getX() - e.x) * spp * 0.5;
    clampView();
    updateScrollBar();

    const auto s = (int64) std::round (xToSample ((float) jlimit (wa.getX(), wa.getRight(), e.x)));
    doc.setSelection (dragAnchor, s);
}

void WaveformView::mouseUp (const MouseEvent&)
{
    if (draggingMarker >= 0)
    {
        auto& ms = const_cast<std::vector<Marker>&> (doc.getMarkers());
        std::sort (ms.begin(), ms.end(), [] (auto& a, auto& b) { return a.position < b.position; });
    }
    draggingMarker = -1;
    selecting = false;
}

void WaveformView::mouseDoubleClick (const MouseEvent& e)
{
    if (! waveArea().contains (e.getPosition()))
        return;
    // Doble clic: seleccionar la parte visible (como Cool Edit). Triple: todo.
    if (e.getNumberOfClicks() >= 3)
        doc.selectAll();
    else
        doc.setSelection ((int64) viewStart, getViewEnd());
}

void WaveformView::mouseMove (const MouseEvent& e)
{
    setMouseCursor (rulerArea().contains (e.getPosition()) && markerAt (e.getPosition()) >= 0
                        ? MouseCursor::LeftRightResizeCursor
                        : waveArea().contains (e.getPosition()) ? MouseCursor::IBeamCursor : MouseCursor::NormalCursor);
}

void WaveformView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        viewStart -= d * waveArea().getWidth() * spp * 0.5;
        clampView();
        updateScrollBar();
        repaint();
        return;
    }
    if (e.mods.isCtrlDown() || e.mods.isAltDown())
    {
        if (w.deltaY > 0) zoomVerticalIn(); else zoomVerticalOut();
        return;
    }
    const double factor = std::pow (2.0, -w.deltaY * 2.5);
    setSpp (targetSpp * factor, (float) jlimit (waveArea().getX(), waveArea().getRight(), e.x), true);
}

void WaveformView::mouseMagnify (const MouseEvent& e, float scale)
{
    setSpp (targetSpp / jmax (0.1f, scale), (float) e.x, true);
}
}
