#include "ui/ClassicPanels.h"
#include "dsp/ClassicDsp.h"

namespace syntri
{
using namespace juce;

// ============================================================================
CurveGraph::CurveGraph (ParamDialog& d, String p, int n, XAxis a, float lo, float hi, String u, bool sp, double rate)
    : DialogGraph (d), prefix (std::move (p)), count (n), axis (a), yMin (lo), yMax (hi), unit (std::move (u)), spline (sp), sr (rate)
{
}

std::vector<float> CurveGraph::pointsFrom (const ParamValues& v, const String& prefix, int count, float def)
{
    std::vector<float> pts ((size_t) count, def);
    for (int i = 0; i < count; ++i)
        if (auto it = v.find (prefix + String (i)); it != v.end())
            pts[(size_t) i] = (float) it->second;
    return pts;
}

void CurveGraph::paint (Graphics& g)
{
    auto r = plot();
    g.setColour (theme::waveBg);
    g.fillRect (r);
    g.setFont (theme::monoFont (10.0f));
    // Rejilla horizontal (valores)
    for (int k = 0; k <= 4; ++k)
    {
        const float y = yMin + (yMax - yMin) * k / 4.0f;
        const float py = yToPix (y, r);
        g.setColour (std::abs (y) < 1.0e-6f ? theme::centerLine : theme::grid);
        g.drawHorizontalLine ((int) py, r.getX(), r.getRight());
        g.setColour (theme::textDim);
        g.drawText (String (y, std::abs (yMax - yMin) < 5 ? 2 : 0), (int) r.getX() - 36, (int) py - 6, 32, 12, Justification::centredRight);
    }
    // Rejilla vertical
    auto xToT = [&] (float x) { return (x - r.getX()) / r.getWidth(); };
    auto tToX = [&] (float t) { return r.getX() + t * r.getWidth(); };
    if (axis == XAxis::logFreq)
    {
        const double nyq = sr * 0.5;
        for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            if (f > nyq) continue;
            const float t = (float) ((std::log10 (f) - std::log10 (20.0)) / (std::log10 (nyq) - std::log10 (20.0)));
            const float x = tToX (t);
            g.setColour (theme::grid);
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (theme::textDim);
            g.drawText (f >= 1000 ? String (f / 1000.0, 0) + "k" : String ((int) f), (int) x - 15, (int) r.getBottom() + 1, 30, 12, Justification::centred);
        }
    }
    else
        for (int k = 0; k <= 4; ++k)
        {
            const float x = tToX (k / 4.0f);
            g.setColour (theme::grid);
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.setColour (theme::textDim);
            g.drawText (axis == XAxis::time ? String (k * 25) + "%" : String (k / 4.0f, 2), (int) x - 18, (int) r.getBottom() + 1, 36, 12, Justification::centred);
        }
    if (showIdentity)
    {
        g.setColour (theme::gridStrong);
        g.drawLine (r.getX(), yToPix (yMin, r), r.getRight(), yToPix (yMax, r), 1.0f);
    }
    // Curva
    const auto pts = pointsFrom (last, prefix, count, 0.0f);
    Path p;
    for (int px = 0; px <= (int) r.getWidth(); ++px)
    {
        const float t = px / r.getWidth();
        float y;
        if (spline)
            y = dsp::classic::curveAt (pts, t);
        else
        {
            const float x = t * (count - 1);
            const int j = jmin (count - 2, (int) x);
            y = pts[(size_t) j] + (pts[(size_t) j + 1] - pts[(size_t) j]) * (x - j);
        }
        const Point<float> q (r.getX() + px, jlimit (r.getY(), r.getBottom(), yToPix (y, r)));
        if (px == 0) p.startNewSubPath (q); else p.lineTo (q);
    }
    g.setColour (theme::wave);
    g.strokePath (p, PathStrokeType (2.0f));
    for (int i = 0; i < count; ++i)
    {
        const float x = tToX ((float) i / (count - 1)), y = yToPix (pts[(size_t) i], r);
        g.setColour (i == dragging ? theme::cursor : Colours::white);
        g.fillEllipse (x - 4, y - 4, 8, 8);
    }
    ignoreUnused (xToT);
    g.setColour (theme::textDim);
    g.drawText (unit, r.reduced (4).toNearestInt(), Justification::topRight);
    theme::drawBevel (g, r.toNearestInt().expanded (1), true);
}

void CurveGraph::drag (const MouseEvent& e)
{
    auto r = plot();
    if (dragging < 0)
        dragging = jlimit (0, count - 1, roundToInt ((e.position.x - r.getX()) / r.getWidth() * (count - 1)));
    const float y = jlimit (yMin, yMax, yMin + (r.getBottom() - e.position.y) / r.getHeight() * (yMax - yMin));
    dialog.setValue (prefix + String (dragging), y);
    // Con Shift se mueven todos los puntos a la vez
    if (e.mods.isShiftDown())
        for (int i = 0; i < count; ++i)
            dialog.setValue (prefix + String (i), y);
    repaint();
}

// ============================================================================
DtmfPanel::DtmfPanel (ParamDialog& d) : dialog (d)
{
    addAndMakeVisible (caption);
    addAndMakeVisible (editor);
    editor.setFont (theme::monoFont (16.0f, true));
    editor.setInputRestrictions (maxDigits, "0123456789*#ABCDabcd, ");
    String txt;
    for (int i = 0; i < maxDigits; ++i)
    {
        const int c = (int) d.get ("d" + String (i));
        if (c < 0) break;
        txt << String::charToString (dsp::classic::dtmfChar (c));
    }
    editor.setText (txt, false);
    editor.onTextChange = [this] {
        const auto t = editor.getText();
        int k = 0;
        for (auto ch : t)
        {
            const int c = dsp::classic::dtmfCode (ch);
            if (c >= 0 && k < maxDigits)
                dialog.setValue ("d" + String (k++), c, false);
        }
        for (; k < maxDigits; ++k)
            dialog.setValue ("d" + String (k), -1, false);
        dialog.notifyChanged();
    };
}

void DtmfPanel::resized()
{
    auto r = getLocalBounds().reduced (6);
    caption.setBounds (r.removeFromTop (20));
    editor.setBounds (r.removeFromTop (30));
}

std::vector<int> DtmfPanel::codesFrom (const ParamValues& v)
{
    std::vector<int> codes;
    for (int i = 0; i < maxDigits; ++i)
    {
        auto it = v.find ("d" + String (i));
        if (it == v.end() || it->second < 0)
            break;
        codes.push_back ((int) it->second);
    }
    return codes;
}

// ============================================================================
AudioBuffer<float>& convolutionImpulse()
{
    static AudioBuffer<float> b;
    return b;
}

String& convolutionImpulseName()
{
    static String s;
    return s;
}

ImpulsePanel::ImpulsePanel (ParamDialog& d) : dialog (d)
{
    addAndMakeVisible (loadBtn);
    addAndMakeVisible (info);
    info.setFont (theme::uiFont (12.0f));
    loadBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Impulso para la convolucion", File(), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
            const auto f = fc.getResult();
            if (! f.existsAsFile())
                return;
            AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (f));
            if (rd == nullptr)
                return;
            const int len = (int) std::min<int64> (rd->lengthInSamples, (int64) (rd->sampleRate * 20.0));
            auto& b = convolutionImpulse();
            b.setSize ((int) jmin (2u, rd->numChannels), len);
            rd->read (&b, 0, len, 0, true, b.getNumChannels() > 1);
            convolutionImpulseName() = f.getFileName() + " (" + String (len / rd->sampleRate, 2) + " s)";
            dialog.setValue ("src", 0);
            dialog.notifyChanged();
            timerCallback();
        });
    };
    startTimerHz (4);
}

void ImpulsePanel::timerCallback()
{
    const int src = (int) dialog.get ("src");
    if (src == lastSrc && lastName == convolutionImpulseName())
        return;
    lastSrc = src;
    lastName = convolutionImpulseName();
    if (src <= 0)
        shown.makeCopyOf (convolutionImpulse());
    else
        shown = dsp::classic::syntheticImpulse (src - 1, 22050.0);
    repaint();
}

void ImpulsePanel::resized()
{
    auto r = getLocalBounds().reduced (6);
    loadBtn.setBounds (r.removeFromTop (26).removeFromLeft (260));
}

void ImpulsePanel::paint (Graphics& g)
{
    g.setColour (theme::text);
    g.setFont (theme::uiFont (12.0f));
    const auto nm = convolutionImpulseName();
    g.drawText ("Impulso cargado: " + (nm.isEmpty() ? String ("(ninguno)") : nm), 8, 36, getWidth() - 16, 18, Justification::centredLeft);
    // Dibujo del impulso
    auto r = Rectangle<int> (8, 58, getWidth() - 16, getHeight() - 64);
    g.setColour (theme::waveBg);
    g.fillRect (r);
    if (shown.getNumSamples() > 0)
    {
        g.setColour (theme::wave);
        const float pk = jmax (1.0e-6f, shown.getMagnitude (0, 0, shown.getNumSamples()));
        for (int x = 0; x < r.getWidth(); ++x)
        {
            const int s0 = (int) ((int64) x * shown.getNumSamples() / r.getWidth());
            const int s1 = jmax (s0 + 1, (int) ((int64) (x + 1) * shown.getNumSamples() / r.getWidth()));
            const float m = shown.getMagnitude (0, s0, jmin (s1, shown.getNumSamples()) - s0) / pk;
            g.drawVerticalLine (r.getX() + x, r.getCentreY() - m * r.getHeight() * 0.48f, r.getCentreY() + m * r.getHeight() * 0.48f);
        }
    }
    theme::drawBevel (g, r.expanded (1), true);
}
}
