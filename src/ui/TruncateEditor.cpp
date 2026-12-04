#include "ui/TruncateEditor.h"
#include "ui/CreateView.h"
#include "seq/Chop.h"

namespace syntri
{
using namespace juce;
using namespace seq;

AudioBuffer<float> TruncateEditor::truncate (const AudioBuffer<float>& src, int s, int e, double sr, float fadeMs) { return chop::truncate (src, s, e, sr, fadeMs); }

TruncateEditor::TruncateEditor (SequencerEngine& e, CreateView& o, int p) : engine (e), owner (o), pad (p)
{
    const auto pd = engine.getDrumSampler().getPad (pad);
    if (pd.original != nullptr) data.makeCopyOf (*pd.original);
    rate = pd.originalRate;
    start = 0;
    end = data.getNumSamples();
    for (Component* c : { (Component*) &playBtn, (Component*) &applyBtn, (Component*) &cancelBtn, (Component*) &zoomStartBtn, (Component*) &zoomEndBtn,
                          (Component*) &fullBtn, (Component*) &silenceBtn, (Component*) &zeroBtn, (Component*) &fade, (Component*) &info })
        addAndMakeVisible (c);
    zeroBtn.setToggleState (true, dontSendNotification);
    fade.setRange (0.0, 50.0, 0.5);
    fade.setValue (2.0, dontSendNotification);
    fade.setTextValueSuffix (" ms de fundido");
    fade.setTextBoxStyle (Slider::TextBoxLeft, false, 0, 0);
    info.setFont (theme::monoFont (12.0f, true));
    info.setColour (Label::textColourId, Colour (0xff7dff9a));
    applyBtn.setColour (TextButton::buttonColourId, Colour (0xff6a1e1e));
    playBtn.onClick = [this] {
        if (end <= start) return;
        engine.previewAudio (std::make_shared<const AudioBuffer<float>> (truncate (data, start, end, rate, (float) fade.getValue())), rate);
    };
    zoomStartBtn.onClick = [this] { const int64 w = jmax ((int64) 512, (int64) (rate * 0.1)); setView (start - w / 2, w); };
    zoomEndBtn.onClick = [this] { const int64 w = jmax ((int64) 512, (int64) (rate * 0.1)); setView (end - w / 2, w); };
    fullBtn.onClick = [this] { setView (0, data.getNumSamples()); };
    silenceBtn.onClick = [this] {
        // como el "auto" de la MPC: quita el silencio inicial y final (umbral -50 dB)
        const float thr = Decibels::decibelsToGain (-50.0f);
        auto peakAt = [this] (int i) { float m = 0; for (int c = 0; c < data.getNumChannels(); ++c) m = jmax (m, std::abs (data.getSample (c, i))); return m; };
        int s = 0, e2 = data.getNumSamples();
        while (s < e2 - 1 && peakAt (s) < thr) ++s;
        while (e2 > s + 1 && peakAt (e2 - 1) < thr) --e2;
        start = snapZero (s);
        end = jmin (data.getNumSamples(), e2 + (int) (rate * 0.005));
        updateInfo();
        repaint();
    };
    applyBtn.onClick = [this] {
        if (end - start < 16) return;
        auto t = truncate (data, start, end, rate, (float) fade.getValue());
        auto& s = engine.getDrumSampler();
        const auto old = s.getPad (pad);
        s.setPadSample (pad, std::move (t), rate, old.name);
        auto np = s.getPad (pad);
        // conserva los ajustes del pad; la muestra recortada se guardara con el proyecto
        auto keep = old;
        keep.original = np.original; keep.engineData = np.engineData; keep.engineRate = np.engineRate; keep.originalRate = np.originalRate;
        keep.sourcePath = {};
        s.setPad (pad, keep);
        owner.notify ("TRUNCATE " + padLabel (pad));
        owner.refreshAll();
        if (auto* w = findParentComponentOfClass<DocumentWindow>()) w->closeButtonPressed();
    };
    cancelBtn.onClick = [this] { if (auto* w = findParentComponentOfClass<DocumentWindow>()) w->closeButtonPressed(); };
    setView (0, data.getNumSamples());
    updateInfo();
    setSize (900, 420);
}

Rectangle<int> TruncateEditor::waveArea() const { return getLocalBounds().reduced (10).withTrimmedTop (40).withTrimmedBottom (76); }

int TruncateEditor::xToSample (float x) const
{
    const auto r = waveArea();
    return (int) jlimit ((int64) 0, (int64) data.getNumSamples(), viewStart + (int64) ((x - r.getX()) / jmax (1, r.getWidth()) * (double) viewLen));
}

float TruncateEditor::sampleToX (int64 s) const
{
    const auto r = waveArea();
    return r.getX() + (float) ((double) (s - viewStart) / (double) jmax ((int64) 1, viewLen) * r.getWidth());
}

int TruncateEditor::snapZero (int s) const
{
    if (! zeroBtn.getToggleState() || data.getNumSamples() == 0) return s;
    const float* d = data.getReadPointer (0);
    for (int k = 0; k < 512; ++k)
        for (int dir : { -1, 1 })
        {
            const int i = s + dir * k;
            if (i > 0 && i < data.getNumSamples() && ((d[i - 1] <= 0.0f && d[i] >= 0.0f) || (d[i - 1] >= 0.0f && d[i] <= 0.0f))) return i;
        }
    return s;
}

void TruncateEditor::setView (int64 s, int64 len)
{
    const int64 total = jmax ((int64) 1, (int64) data.getNumSamples());
    viewLen = jlimit (jmin ((int64) 64, total), total, len);
    viewStart = jlimit ((int64) 0, total - viewLen, s);
    repaint();
}

void TruncateEditor::updateInfo()
{
    info.setText ("PAD " + padLabel (pad) + "   INICIO " + String (start) + "   FINAL " + String (end) + "   DURACION " + String ((end - start) / rate * 1000.0, 1)
                      + " ms  (de " + String (data.getNumSamples() / rate * 1000.0, 1) + " ms)   -   arrastra los marcadores, rueda = zoom",
                  dontSendNotification);
}

void TruncateEditor::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = waveArea();
    g.setColour (theme::waveBg);
    g.fillRect (r);
    if (data.getNumSamples() > 0)
    {
        const float mid = (float) r.getCentreY(), h = r.getHeight() * 0.46f;
        for (int x = 0; x < r.getWidth(); ++x)
        {
            const int s0 = (int) jlimit ((int64) 0, (int64) data.getNumSamples() - 1, viewStart + (int64) ((double) x * viewLen / r.getWidth()));
            const int s1 = (int) jlimit ((int64) s0 + 1, (int64) data.getNumSamples(), viewStart + (int64) ((double) (x + 1) * viewLen / r.getWidth()));
            float mn = 0, mx = 0;
            for (int c = 0; c < data.getNumChannels(); ++c)
            {
                auto rg = FloatVectorOperations::findMinAndMax (data.getReadPointer (c, s0), s1 - s0);
                mn = jmin (mn, rg.getStart()); mx = jmax (mx, rg.getEnd());
            }
            const int sAt = s0;
            g.setColour (sAt >= start && sAt < end ? theme::wave : theme::wave.withAlpha (0.25f));
            g.drawVerticalLine (r.getX() + x, mid - mx * h, mid - mn * h + 1.0f);
        }
        g.setColour (Colours::black.withAlpha (0.45f));
        const float xs = sampleToX (start), xe = sampleToX (end);
        if (xs > r.getX()) g.fillRect ((float) r.getX(), (float) r.getY(), xs - r.getX(), (float) r.getHeight());
        if (xe < r.getRight()) g.fillRect (xe, (float) r.getY(), r.getRight() - xe, (float) r.getHeight());
        g.setColour (theme::cursor);
        g.drawLine (xs, (float) r.getY(), xs, (float) r.getBottom(), 2.0f);
        g.drawLine (xe, (float) r.getY(), xe, (float) r.getBottom(), 2.0f);
        g.setFont (theme::monoFont (10.0f, true));
        g.drawText ("ST", (int) xs + 3, r.getY() + 2, 30, 12, Justification::centredLeft);
        g.drawText ("END", (int) xe - 33, r.getY() + 2, 30, 12, Justification::centredRight);
    }
    else
    {
        g.setColour (theme::textDim);
        g.drawText ("El pad esta vacio", r, Justification::centred);
    }
    theme::drawBevel (g, r.expanded (1), true);
}

void TruncateEditor::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (30);
    zoomStartBtn.setBounds (top.removeFromLeft (100)); top.removeFromLeft (4);
    zoomEndBtn.setBounds (top.removeFromLeft (100)); top.removeFromLeft (4);
    fullBtn.setBounds (top.removeFromLeft (90)); top.removeFromLeft (12);
    zeroBtn.setBounds (top.removeFromLeft (140)); top.removeFromLeft (4);
    silenceBtn.setBounds (top.removeFromLeft (140)); top.removeFromLeft (8);
    fade.setBounds (top.removeFromLeft (180));
    auto bottom = getLocalBounds().reduced (10).removeFromBottom (66);
    info.setBounds (bottom.removeFromTop (26));
    bottom.removeFromTop (6);
    playBtn.setBounds (bottom.removeFromLeft (150));
    cancelBtn.setBounds (bottom.removeFromRight (100));
    bottom.removeFromRight (8);
    applyBtn.setBounds (bottom.removeFromRight (200));
}

void TruncateEditor::mouseDown (const MouseEvent& e)
{
    if (! waveArea().contains (e.getPosition())) return;
    const float x = e.position.x;
    dragEnd = std::abs (x - sampleToX (end)) < std::abs (x - sampleToX (start));
    mouseDrag (e);
}

void TruncateEditor::mouseDrag (const MouseEvent& e)
{
    const int s = snapZero (xToSample (e.position.x));
    if (dragEnd) end = jlimit (start + 16, data.getNumSamples(), s);
    else start = jlimit (0, jmax (0, end - 16), s);
    updateInfo();
    repaint();
}

void TruncateEditor::mouseUp (const MouseEvent&)
{
    playBtn.triggerClick();   // escucha en tiempo real al soltar el marcador
}

void TruncateEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int64 anchor = xToSample (e.position.x);
    const double f = w.deltaY > 0 ? 0.8 : 1.25;
    const int64 nl = (int64) (viewLen * f);
    const double rel = (double) (anchor - viewStart) / (double) jmax ((int64) 1, viewLen);
    setView (anchor - (int64) (rel * nl), nl);
}
}
