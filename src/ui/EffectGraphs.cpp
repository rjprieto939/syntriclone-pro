#include "ui/EffectGraphs.h"
#include "dsp/NoiseReduction.h"

namespace syntri
{
using namespace juce;

namespace
{
    double val (const ParamValues& v, const String& id, double def = 0.0)
    {
        auto it = v.find (id);
        return it != v.end() ? it->second : def;
    }
}

void DialogGraph::drawFreqGrid (Graphics& g, Rectangle<float> r, float dbRange)
{
    g.setColour (theme::waveBg);
    g.fillRect (r);
    g.setFont (theme::monoFont (10.0f));
    for (float f : { 20.f, 30.f, 40.f, 50.f, 60.f, 70.f, 80.f, 90.f, 100.f, 200.f, 300.f, 400.f, 500.f, 600.f, 700.f,
                     800.f, 900.f, 1000.f, 2000.f, 3000.f, 4000.f, 5000.f, 6000.f, 7000.f, 8000.f, 9000.f, 10000.f, 20000.f })
    {
        const float x = freqToX (f, r);
        const bool major = f == 20.f || f == 100.f || f == 1000.f || f == 10000.f || f == 20000.f;
        g.setColour (major ? theme::gridStrong : theme::grid);
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        if (major || f == 50.f || f == 200.f || f == 500.f || f == 2000.f || f == 5000.f)
        {
            g.setColour (theme::textDim);
            g.drawText (f >= 1000.f ? String (f / 1000.f, 0) + "k" : String ((int) f), (int) x - 15, (int) r.getBottom() + 1, 30, 12, Justification::centred);
        }
    }
    const float step = dbRange > 30 ? 12.0f : 6.0f;
    for (float db = -dbRange; db <= dbRange + 0.01f; db += step)
    {
        const float y = r.getCentreY() - db / dbRange * r.getHeight() * 0.5f;
        g.setColour (db == 0.0f ? theme::centerLine : theme::grid);
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        g.setColour (theme::textDim);
        g.drawText (String ((int) db), (int) r.getX() - 32, (int) y - 6, 28, 12, Justification::centredRight);
    }
    theme::drawBevel (g, r.toNearestInt().expanded (1), true);
}

// ============================================================================
// Ecualizador parametrico
// ============================================================================
String ParametricEqGraph::freqId (int node) { return node < 5 ? "f" + String (node + 1) : node == 5 ? "lsf" : "hsf"; }
String ParametricEqGraph::gainId (int node) { return node < 5 ? "g" + String (node + 1) : node == 5 ? "lsg" : "hsg"; }

std::vector<dsp::EqBand> ParametricEqGraph::bandsFromValues (const ParamValues& v)
{
    std::vector<dsp::EqBand> bands;
    if (val (v, "hp") > 0.5)
        bands.push_back ({ 3, (float) val (v, "hpf", 40), 0.0f, 0.707f, true });
    bands.push_back ({ 1, (float) val (v, "lsf", 80), (float) val (v, "lsg"), 0.707f, true });
    for (int i = 1; i <= 5; ++i)
        bands.push_back ({ 0, (float) val (v, "f" + String (i), 1000), (float) val (v, "g" + String (i)), (float) val (v, "q" + String (i), 1.0), true });
    bands.push_back ({ 2, (float) val (v, "hsf", 10000), (float) val (v, "hsg"), 0.707f, true });
    if (val (v, "lp") > 0.5)
        bands.push_back ({ 4, (float) val (v, "lpf", 18000), 0.0f, 0.707f, true });
    return bands;
}

Point<float> ParametricEqGraph::nodePos (int node) const
{
    auto r = plot();
    const float f = (float) val (last, freqId (node), 1000);
    const float gdb = (float) val (last, gainId (node));
    return { freqToX (f, r), r.getCentreY() - gdb / range * r.getHeight() * 0.5f };
}

int ParametricEqGraph::nodeAt (Point<float> p) const
{
    for (int i = 0; i < 7; ++i)
        if (nodePos (i).getDistanceFrom (p) < 9.0f)
            return i;
    return -1;
}

void ParametricEqGraph::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = plot();
    drawFreqGrid (g, r, range);

    const auto bands = bandsFromValues (last);
    const float master = (float) val (last, "master");
    Path curve;
    for (float x = r.getX(); x <= r.getRight(); x += 1.0f)
    {
        const float db = dsp::eqResponseDb (bands, sr, xToFreq (x, r)) + master;
        const float y = jlimit (r.getY(), r.getBottom(), r.getCentreY() - db / range * r.getHeight() * 0.5f);
        if (x == r.getX()) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }
    g.setColour (theme::wave);
    g.strokePath (curve, PathStrokeType (2.0f));

    const Colour cols[] = { Colour (0xffff6060), Colour (0xffffc040), Colour (0xff60ff60), Colour (0xff40c0ff),
                            Colour (0xffc080ff), Colour (0xffffffff), Colour (0xffffffff) };
    g.setFont (theme::uiFont (10.0f, true));
    for (int i = 0; i < 7; ++i)
    {
        auto p = nodePos (i);
        g.setColour (cols[i]);
        g.drawEllipse (p.x - 6, p.y - 6, 12, 12, 2.0f);
        g.drawText (i < 5 ? String (i + 1) : i == 5 ? String ("G") : String ("A"), (int) p.x - 6, (int) p.y - 6, 12, 12, Justification::centred);
    }
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (11.0f));
    g.drawText ("Arrastra los nodos - rueda = ancho de banda (Q) - doble clic = 0 dB", r.reduced (6, 4), Justification::topLeft);
}

void ParametricEqGraph::mouseDown (const MouseEvent& e) { dragNode = nodeAt (e.position); }

void ParametricEqGraph::mouseDrag (const MouseEvent& e)
{
    if (dragNode < 0)
        return;
    auto r = plot();
    const float f = jlimit (20.0f, (float) jmin (22000.0, sr * 0.49), xToFreq (e.position.x, r));
    const float db = jlimit (-range, range, (r.getCentreY() - e.position.y) / (r.getHeight() * 0.5f) * range);
    dialog.setValue (freqId (dragNode), f);
    dialog.setValue (gainId (dragNode), std::round (db * 10.0f) / 10.0f);
}

void ParametricEqGraph::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int node = nodeAt (e.position);
    if (node < 0 || node > 4)
        return;
    const String id = "q" + String (node + 1);
    const double q = val (dialog.getValues(), id, 1.0);
    dialog.setValue (id, jlimit (0.1, 30.0, q * std::pow (1.25, w.deltaY > 0 ? 1.0 : -1.0)));
}

void ParametricEqGraph::mouseDoubleClick (const MouseEvent& e)
{
    if (const int node = nodeAt (e.position); node >= 0)
        dialog.setValue (gainId (node), 0.0);
}

// ============================================================================
// Ecualizador grafico
// ============================================================================
int GraphicEqGraph::numBandsFromValues (const ParamValues& v)
{
    const int c = (int) val (v, "bands");
    return c == 0 ? 10 : c == 1 ? 20 : 30;
}

float GraphicEqGraph::rangeFromValues (const ParamValues& v)
{
    const int c = (int) val (v, "range", 1);
    return c == 0 ? 6.0f : c == 1 ? 12.0f : c == 2 ? 24.0f : 48.0f;
}

void GraphicEqGraph::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = plot();
    const int nb = numBandsFromValues (last);
    const float range = rangeFromValues (last);
    const auto freqs = dsp::graphicEqFrequencies (nb);

    g.setColour (theme::waveBg);
    g.fillRect (r);
    theme::drawBevel (g, r.toNearestInt().expanded (1), true);
    g.setFont (theme::monoFont (10.0f));
    for (float db : { -range, -range / 2, 0.0f, range / 2, range })
    {
        const float y = r.getCentreY() - db / range * r.getHeight() * 0.5f;
        g.setColour (db == 0.0f ? theme::centerLine : theme::grid);
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        g.setColour (theme::textDim);
        g.drawText (String ((int) db), (int) r.getX() - 28, (int) y - 6, 24, 12, Justification::centredRight);
    }

    const float w = r.getWidth() / (float) nb;
    std::vector<dsp::EqBand> bands;
    for (int i = 0; i < nb; ++i)
    {
        const float gdb = (float) val (last, "g" + String (i));
        bands.push_back ({ 0, freqs[(size_t) i], gdb, dsp::graphicEqQ (nb), true });
        const float cx = r.getX() + w * (i + 0.5f);
        const float y = r.getCentreY() - gdb / range * r.getHeight() * 0.5f;
        // carril del fader
        g.setColour (theme::bevelDark);
        g.fillRect (cx - 1.5f, r.getY() + 4, 3.0f, r.getHeight() - 8);
        // boton del fader
        Rectangle<float> knob (jmin (w - 4, 22.0f), 9.0f);
        knob.setCentre (cx, y);
        g.setColour (theme::panelLight);
        g.fillRect (knob);
        theme::drawBevel (g, knob.toNearestInt(), false);
        g.setColour (gdb > 0 ? theme::wave : gdb < 0 ? Colour (0xff4da6ff) : theme::text);
        g.fillRect (knob.reduced (2, 3.5f));
        // etiqueta
        const float f = freqs[(size_t) i];
        if (nb <= 10 || i % (nb / 10) == 0)
        {
            g.setColour (theme::textDim);
            g.drawText (f >= 1000 ? String (f / 1000.0f, f < 10000 ? 1 : 0) + "k" : String ((int) f),
                        (int) (cx - 20), (int) r.getBottom() + 2, 40, 12, Justification::centred);
        }
    }

    // curva resultante
    Path curve;
    for (float x = r.getX(); x <= r.getRight(); x += 1.0f)
    {
        const float t = (x - r.getX()) / r.getWidth();
        const float f = freqs.front() * std::pow (freqs.back() / freqs.front(), (t * nb - 0.5f) / (nb - 1));
        const float db = dsp::eqResponseDb (bands, 44100.0, jlimit (10.0f, 21000.0f, f));
        const float y = jlimit (r.getY(), r.getBottom(), r.getCentreY() - db / range * r.getHeight() * 0.5f);
        if (x == r.getX()) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
    }
    g.setColour (theme::wave.withAlpha (0.6f));
    g.strokePath (curve, PathStrokeType (1.5f));
}

void GraphicEqGraph::drag (const MouseEvent& e)
{
    auto r = plot();
    const int nb = numBandsFromValues (dialog.getValues());
    const float range = rangeFromValues (dialog.getValues());
    const int band = jlimit (0, nb - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * nb));
    float db = jlimit (-range, range, (r.getCentreY() - e.position.y) / (r.getHeight() * 0.5f) * range);
    if (std::abs (db) < range * 0.03f)
        db = 0.0f;
    dialog.setValue ("g" + String (band), std::round (db * 10.0f) / 10.0f);
}

void GraphicEqGraph::mouseDoubleClick (const MouseEvent&)
{
    for (int i = 0; i < 30; ++i)
        dialog.setValue ("g" + String (i), 0.0, i == 29);
}

// ============================================================================
// Dynamics Processing
// ============================================================================
dsp::DynamicsCurve DynamicsGraph::curveFromValues (const ParamValues& v)
{
    dsp::DynamicsCurve c;
    c.gateThresh = (float) val (v, "gateT", -80);
    c.expThresh = (float) val (v, "expT", -60);
    c.expRatio = (float) val (v, "expR", 1);
    c.compThresh = (float) val (v, "compT", -20);
    c.compRatio = (float) val (v, "compR", 4);
    c.limitThresh = (float) val (v, "limT", 0);
    c.knee = (float) val (v, "knee", 6);
    c.makeup = (float) val (v, "makeup", 0);
    return c;
}

Point<float> DynamicsGraph::toScreen (float inDb, float outDb) const
{
    auto r = plot();
    return { r.getX() + (inDb + 100.0f) / 100.0f * r.getWidth(), r.getBottom() - (outDb + 100.0f) / 100.0f * r.getHeight() };
}

Point<float> DynamicsGraph::nodePos (int node) const
{
    auto c = curveFromValues (last);
    c.makeup = 0.0f;
    switch (node)
    {
        case 0:  return toScreen (c.gateThresh, c.gateThresh - c.gateRange * 0.0f);
        case 1:  return toScreen (c.expThresh, c.outputFor (c.expThresh));
        case 2:  return toScreen (c.compThresh, c.outputFor (c.compThresh));
        case 3:  return toScreen (0.0f, c.outputFor (0.0f));
        default: return toScreen (c.limitThresh, c.limitThresh);
    }
}

void DynamicsGraph::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = plot();
    g.setColour (theme::waveBg);
    g.fillRect (r);
    g.setFont (theme::monoFont (10.0f));
    for (int db = -100; db <= 0; db += 10)
    {
        const auto px = toScreen ((float) db, -100.0f).x;
        const auto py = toScreen (-100.0f, (float) db).y;
        g.setColour (db == 0 ? theme::gridStrong : theme::grid);
        g.drawVerticalLine ((int) px, r.getY(), r.getBottom());
        g.drawHorizontalLine ((int) py, r.getX(), r.getRight());
        if (db % 20 == 0)
        {
            g.setColour (theme::textDim);
            g.drawText (String (db), (int) px - 14, (int) r.getBottom() + 1, 28, 12, Justification::centred);
            g.drawText (String (db), (int) r.getX() - 34, (int) py - 6, 30, 12, Justification::centredRight);
        }
    }
    g.setColour (theme::centerLine.withAlpha (0.5f));
    g.drawLine (Line<float> (toScreen (-100, -100), toScreen (0, 0)), 1.0f);

    auto c = curveFromValues (last);
    Path p;
    for (float in = -100.0f; in <= 0.0f; in += 0.25f)
    {
        const auto pt = toScreen (in, jlimit (-100.0f, 12.0f, c.outputFor (in)));
        if (in == -100.0f) p.startNewSubPath (pt.x, jmin (pt.y, r.getBottom())); else p.lineTo (pt.x, jmin (pt.y, r.getBottom()));
    }
    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    g.setColour (theme::wave);
    g.strokePath (p, PathStrokeType (2.0f));
    g.restoreState();

    const char* names[] = { "Puerta", "Expansor", "Compresor", "Ratio", "Limite" };
    g.setFont (theme::uiFont (10.0f, true));
    for (int i = 0; i < 5; ++i)
    {
        auto pt = nodePos (i);
        pt.y = jlimit (r.getY(), r.getBottom(), pt.y);
        g.setColour (i == 4 ? theme::meterRed : i == 2 || i == 3 ? theme::meterYellow : Colour (0xff4da6ff));
        g.fillEllipse (pt.x - 5, pt.y - 5, 10, 10);
        g.drawText (names[i], (int) pt.x + 6, (int) pt.y - 14, 70, 12, Justification::centredLeft);
    }
    theme::drawBevel (g, r.toNearestInt().expanded (1), true);
    g.setColour (theme::text);
    g.setFont (theme::uiFont (11.0f));
    g.drawText ("Entrada (dB)", r.withY (r.getBottom() + 12).withHeight (12).toNearestInt(), Justification::centred);
}

void DynamicsGraph::valuesChanged()
{
    const int preset = (int) val (last, "preset");
    if (preset != lastPreset && preset > 0)
    {
        //                     gateT  expT  expR  compT compR  limT  knee makeup att  rel
        static const float p[][10] = { { -90, -80, 1, -24, 2, 0, 8, 3, 10, 150 },       // compresor suave
                                       { -70, -55, 2, -22, 4, -1, 6, 6, 3, 100 },       // voz / radio
                                       { -100, -100, 1, -6, 20, -1, 2, 0, 1, 80 },      // limitador
                                       { -45, -45, 1, 0, 1, 0, 0, 0, 1, 60 },           // puerta de ruido
                                       { -100, -40, 2, 0, 1, 0, 4, 0, 5, 120 },         // expansor
                                       { -100, -100, 1, -14, 1.6f, -0.3f, 10, 2, 20, 250 } }; // masterizacion
        const char* ids[] = { "gateT", "expT", "expR", "compT", "compR", "limT", "knee", "makeup", "att", "rel" };
        const auto& row = p[jlimit (0, 5, preset - 1)];
        for (int i = 0; i < 10; ++i)
            dialog.setValue (ids[i], row[i], false);
        dialog.notifyChanged();
    }
    lastPreset = preset;
    repaint();
}

void DynamicsGraph::mouseDown (const MouseEvent& e)
{
    dragNode = -1;
    float best = 12.0f;
    for (int i = 0; i < 5; ++i)
    {
        auto pt = nodePos (i);
        pt.y = jlimit (plot().getY(), plot().getBottom(), pt.y);
        if (const float d = pt.getDistanceFrom (e.position); d < best)
        {
            best = d;
            dragNode = i;
        }
    }
}

void DynamicsGraph::mouseDrag (const MouseEvent& e)
{
    if (dragNode < 0)
        return;
    auto r = plot();
    const float inDb = jlimit (-100.0f, 0.0f, (e.position.x - r.getX()) / r.getWidth() * 100.0f - 100.0f);
    const float outDb = jlimit (-100.0f, 0.0f, (r.getBottom() - e.position.y) / r.getHeight() * 100.0f - 100.0f);
    const auto v = dialog.getValues();
    dialog.setValue ("preset", 0.0, false);
    switch (dragNode)
    {
        case 0: dialog.setValue ("gateT", jmin (inDb, (float) val (v, "expT"))); break;
        case 1: dialog.setValue ("expT", jlimit ((float) val (v, "gateT"), (float) val (v, "compT"), inDb)); break;
        case 2: dialog.setValue ("compT", jlimit ((float) val (v, "expT"), 0.0f, inDb)); break;
        case 3:
        {
            // altura del nodo a 0 dB de entrada -> ratio del compresor
            const float t = (float) val (v, "compT");
            const float out0 = jlimit (t + 0.01f, 0.0f, outDb);
            dialog.setValue ("compR", jlimit (1.0, 50.0, (double) (-t / jmax (0.01f, out0 - t))));
            break;
        }
        default: dialog.setValue ("limT", jlimit (-40.0f, 0.0f, inDb)); break;
    }
}

// ============================================================================
// Noise Reduction
// ============================================================================
NoiseProfilePanel::NoiseProfilePanel (ParamDialog& d) : DialogGraph (d)
{
    addAndMakeVisible (captureBtn);
    addAndMakeVisible (status);
    status.setFont (theme::uiFont (12.0f));
    captureBtn.onClick = [this] {
        if (! captureNoiseProfileFromSelection)
            return;
        const int order = 11 + (int) val (dialog.getValues(), "fft", 1);
        const auto err = captureNoiseProfileFromSelection (order);
        if (err.isNotEmpty())
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Noise Reduction", err, {}, this);
        updateStatus();
        repaint();
    };
    updateStatus();
}

void NoiseProfilePanel::updateStatus()
{
    const auto& p = getNoiseProfile();
    status.setText (p.isValid() ? "Perfil capturado: " + String ((1 << p.fftOrder) / 2) + " bandas, "
                                      + String ((int) p.sampleRate) + " Hz, " + String ((int) p.magnitude.size()) + " canal(es)"
                                : "Sin perfil: selecciona una zona con solo ruido y pulsa el boton.",
                    dontSendNotification);
}

void NoiseProfilePanel::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (28);
    captureBtn.setBounds (top.removeFromLeft (240));
    top.removeFromLeft (10);
    status.setBounds (top);
}

void NoiseProfilePanel::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = getLocalBounds().toFloat().withTrimmedTop (36).reduced (34, 4).withTrimmedBottom (12);
    g.setColour (theme::waveBg);
    g.fillRect (r);
    for (float f : { 100.f, 1000.f, 10000.f })
    {
        g.setColour (theme::gridStrong);
        g.drawVerticalLine ((int) freqToX (f, r), r.getY(), r.getBottom());
        g.setColour (theme::textDim);
        g.setFont (theme::monoFont (10.0f));
        g.drawText (f >= 1000 ? String (f / 1000, 0) + "k" : String ((int) f), (int) freqToX (f, r) - 15, (int) r.getBottom() + 1, 30, 12, Justification::centred);
    }
    const auto& p = getNoiseProfile();
    if (p.isValid())
    {
        const auto& m = p.magnitude[0];
        const int bins = (int) m.size();
        const float norm = 4.0f / (float) (1 << p.fftOrder);
        Path curve;
        bool started = false;
        for (int b = 1; b < bins; ++b)
        {
            const float f = (float) (b * p.sampleRate / (1 << p.fftOrder));
            if (f < 20.0f || f > 22000.0f)
                continue;
            const float db = Decibels::gainToDecibels (m[(size_t) b] * norm, -120.0f);
            const float y = jlimit (r.getY(), r.getBottom(), r.getY() + (-db / 120.0f) * r.getHeight());
            const float x = freqToX (f, r);
            if (! started) { curve.startNewSubPath (x, y); started = true; } else curve.lineTo (x, y);
        }
        g.setColour (Colour (0xffffe14d));
        g.strokePath (curve, PathStrokeType (1.2f));
    }
    theme::drawBevel (g, r.toNearestInt().expanded (1), true);
}
}
