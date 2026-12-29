#include "ui/ChopEditor.h"
#include "ui/CreateView.h"
#include "seq/Chop.h"
#include "seq/SampleChannel.h"

namespace syntri
{
using namespace juce;
using namespace seq;

ChopEditor::ChopEditor (SequencerEngine& e, CreateView& o, AudioFormatManager& fm) : engine (e), owner (o), formats (fm)
{
    for (Component* c : { (Component*) &loadBtn, (Component*) &assignBtn, (Component*) &explodeBtn, (Component*) &modeBox, (Component*) &partsBox,
                          (Component*) &barsBox, (Component*) &padBox, (Component*) &sens, (Component*) &makeSeq, (Component*) &gridBox,
                          (Component*) &quantBtn, (Component*) &zoomInBtn, (Component*) &zoomOutBtn, (Component*) &zoomAllBtn,
                          (Component*) &playBtn, (Component*) &splitBtn, (Component*) &delBtn, (Component*) &zeroSnap, (Component*) &revBtn,
                          (Component*) &gainS, (Component*) &fadeInS, (Component*) &fadeOutS, (Component*) &sliceLbl,
                          (Component*) &setTempo, (Component*) &sensLbl, (Component*) &info, (Component*) &scroll })
        addAndMakeVisible (c);
    modeBox.addItemList ({ "Por transitorios (golpes)", "Partes iguales", "Por rejilla (tiempos del compas)", "Golpes ajustados a la rejilla",
                           "Solo graves (bombos / bajos)", "Solo agudos (cajas / charles)", "Por silencios (frases, one-shots)" }, 1);
    modeBox.setSelectedItemIndex (0, dontSendNotification);
    for (int p : { 2, 4, 8, 12, 16, 24, 32, 48, 64 })
        partsBox.addItem (String (p) + " partes", p);
    partsBox.setSelectedId (16, dontSendNotification);
    for (int b : { 1, 2, 3, 4, 6, 8, 12, 16 })
        barsBox.addItem ("Loop de " + String (b) + (b == 1 ? " compas" : " compases"), b);
    barsBox.setSelectedId (1, dontSendNotification);
    gridBox.addItemList ({ "Rejilla: libre", "Rejilla: 1/4", "Rejilla: 1/8", "Rejilla: 1/16", "Rejilla: 1/32" }, 1);
    gridBox.setSelectedItemIndex (0, dontSendNotification);
    for (int p = 0; p < PadSampler::numPads; ++p)
        padBox.addItem ("Desde el pad " + String::charToString ((juce_wchar) ('A' + p / 16)) + String (p % 16 + 1).paddedLeft ('0', 2), p + 1);
    padBox.setSelectedId (engine.padBank.load() * 16 + 1, dontSendNotification);
    sens.setRange (0.0, 100.0, 1.0);
    sens.setValue (50.0, dontSendNotification);
    sens.setTextValueSuffix (" %");
    makeSeq.setToggleState (true, dontSendNotification);
    setTempo.setToggleState (true, dontSendNotification);
    zeroSnap.setToggleState (true, dontSendNotification);
    info.setFont (theme::monoFont (12.0f, true));
    info.setColour (Label::textColourId, theme::lcdText);
    sliceLbl.setFont (theme::monoFont (12.0f, true));
    sliceLbl.setColour (Label::textColourId, theme::cursor);

    gainS.setRange (-24.0, 12.0, 0.1);
    gainS.setTextValueSuffix (" dB ganancia");
    fadeInS.setRange (0.0, 500.0, 1.0);
    fadeInS.setTextValueSuffix (" ms fundido entrada");
    fadeOutS.setRange (0.0, 2000.0, 1.0);
    fadeOutS.setTextValueSuffix (" ms fundido salida");
    for (auto* s : { &gainS, &fadeInS, &fadeOutS })
    {
        s->setSliderStyle (Slider::LinearBar);
        s->setTextBoxStyle (Slider::TextBoxLeft, false, 0, 0);
    }
    auto optChanged = [this] {
        if (! isPositiveAndBelow (selected, (int) opts.size())) return;
        auto& op = opts[(size_t) selected];
        op.gainDb = (float) gainS.getValue();
        op.fadeInMs = (float) fadeInS.getValue();
        op.fadeOutMs = (float) fadeOutS.getValue();
        op.reverse = revBtn.getToggleState();
        repaint();
    };
    gainS.onValueChange = optChanged;
    fadeInS.onValueChange = optChanged;
    fadeOutS.onValueChange = optChanged;
    revBtn.onClick = [this, optChanged] { optChanged(); audition (selected); };
    gainS.onDragEnd = [this] { audition (selected); };
    fadeInS.onDragEnd = [this] { audition (selected); };
    fadeOutS.onDragEnd = [this] { audition (selected); };

    scroll.addListener (this);
    scroll.setAutoHide (false);

    modeBox.onChange = [this] {
        const int m = modeBox.getSelectedItemIndex();
        partsBox.setEnabled (m == 1);
        sens.setEnabled (m == 0 || m == 3 || m == 4 || m == 5 || m == 6);
        if ((m == 2 || m == 3) && gridBox.getSelectedItemIndex() == 0) gridBox.setSelectedItemIndex (3, dontSendNotification);
        recompute();
    };
    partsBox.onChange = [this] { recompute(); };
    sens.onValueChange = [this] { recompute(); };
    barsBox.onChange = [this] { if (modeBox.getSelectedItemIndex() == 2 || modeBox.getSelectedItemIndex() == 3) recompute(); updateInfo(); repaint(); };
    gridBox.onChange = [this] { if (modeBox.getSelectedItemIndex() == 2 || modeBox.getSelectedItemIndex() == 3) recompute(); repaint(); };
    partsBox.setEnabled (false);
    loadBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Loop para cortar", File(), formats.getWildcardForAllFormats());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
            if (fc.getResult().existsAsFile()) loadFile (fc.getResult());
        });
    };
    quantBtn.onClick = [this] {
        // mueve cada corte (salvo el primero) a la linea de rejilla mas cercana
        if (gridBox.getSelectedItemIndex() == 0) gridBox.setSelectedItemIndex (3, dontSendNotification);
        for (size_t i = 1; i < cuts.size(); ++i) cuts[i] = snap (cuts[i]);
        // quita cortes duplicados conservando sus opciones
        for (size_t i = cuts.size(); i-- > 1;)
            if (cuts[i] <= cuts[i - 1] + 64) { cuts.erase (cuts.begin() + (long) i); opts.erase (opts.begin() + (long) i); }
        selected = jmin (selected, (int) cuts.size() - 1);
        syncSliceControls();
        updateInfo();
        repaint();
    };
    zoomInBtn.onClick = [this] { setView (viewStart + viewLen / 4, viewLen / 2); };
    zoomOutBtn.onClick = [this] { setView (viewStart - viewLen / 2, viewLen * 2); };
    zoomAllBtn.onClick = [this] { setView (0, loop.getNumSamples()); };
    playBtn.onClick = [this] { audition (selected); };
    splitBtn.onClick = [this] {
        if (! isPositiveAndBelow (selected, (int) cuts.size())) return;
        addCut ((cuts[(size_t) selected] + sliceEnd (selected)) / 2);
    };
    delBtn.onClick = [this] { if (selected > 0) removeCut (selected); };
    assignBtn.onClick = [this] { assign(); };
    explodeBtn.onClick = [this] { explodeToChannels(); };
    makeSeq.setTooltip ("Tambien crea una secuencia que toca los cortes en su sitio (en los pads o en los canales nuevos)");
    explodeBtn.setTooltip ("Crea un canal Sampler en el Channel Rack por cada corte (con su piano roll, envolvente, filtro, eco, arpegiador...)");
    setWantsKeyboardFocus (true);
    setSize (1040, 540);
    updateInfo();
    syncSliceControls();
}

ChopEditor::~ChopEditor()
{
    scroll.removeListener (this);
}

bool ChopEditor::loadFile (const File& f)
{
    std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr)
        return false;
    const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 60.0));
    AudioBuffer<float> b ((int) jmin (2u, r->numChannels), len);
    r->read (&b, 0, len, 0, true, b.getNumChannels() > 1);
    setBuffer (b, r->sampleRate, f.getFileNameWithoutExtension());
    return true;
}

void ChopEditor::setBuffer (const AudioBuffer<float>& b, double sr, const String& name)
{
    loop.makeCopyOf (b);
    rate = sr;
    loopName = name;
    viewStart = 0;
    viewLen = jmax (1, loop.getNumSamples());
    recompute();
    setView (0, loop.getNumSamples());
}

Rectangle<int> ChopEditor::waveArea() const { return getLocalBounds().reduced (10).withTrimmedTop (80).withTrimmedBottom (126); }

int ChopEditor::xToSample (float x) const
{
    const auto r = waveArea();
    return (int) jlimit ((int64) 0, (int64) loop.getNumSamples(), viewStart + (int64) ((x - r.getX()) / jmax (1, r.getWidth()) * (double) viewLen));
}

float ChopEditor::sampleToX (int64 s) const
{
    const auto r = waveArea();
    return r.getX() + (float) ((double) (s - viewStart) / (double) jmax ((int64) 1, viewLen) * r.getWidth());
}

int ChopEditor::sliceAt (int s) const
{
    int idx = 0;
    for (size_t i = 0; i < cuts.size(); ++i)
        if (cuts[i] <= s) idx = (int) i;
    return idx;
}

int ChopEditor::snap (int s) const
{
    const int g = gridBox.getSelectedItemIndex();
    if (g > 0 && loop.getNumSamples() > 0)
    {
        const int divsPerBeat[] = { 0, 1, 2, 4, 8 };
        const double steps = barsBox.getSelectedId() * 4.0 * divsPerBeat[g];
        const double stepLen = loop.getNumSamples() / steps;
        s = (int) std::llround (std::round (s / stepLen) * stepLen);
    }
    s = jlimit (0, jmax (0, loop.getNumSamples() - 1), s);
    if (zeroSnap.getToggleState())
    {
        std::vector<int> one { s };
        chop::snapToZeroCrossings (loop, one, 128);
        s = one[0];
    }
    return s;
}

void ChopEditor::recompute()
{
    if (loop.getNumSamples() == 0) { cuts.clear(); opts.clear(); repaint(); updateInfo(); return; }
    const int mode = modeBox.getSelectedItemIndex();
    const float sv = (float) sens.getValue() / 100.0f;
    static const int stepsFor[] = { 16, 4, 8, 16, 32 };
    const int steps = stepsFor[jlimit (0, 4, gridBox.getSelectedItemIndex())];
    const int bars = jmax (1, barsBox.getSelectedId());
    switch (mode)
    {
        case 1:  cuts = chop::equal (loop.getNumSamples(), partsBox.getSelectedId()); break;
        case 2:  cuts = chop::grid (loop.getNumSamples(), bars, steps); break;
        case 3:  cuts = chop::transientsOnGrid (loop, rate, sv, bars, steps); break;
        case 4:  cuts = chop::transients (loop, rate, sv, 80.0f, 1); break;
        case 5:  cuts = chop::transients (loop, rate, sv, 50.0f, 2); break;
        case 6:  cuts = chop::bySilence (loop, rate, jmap (sv, -60.0f, -20.0f), 60.0f); break;
        default: cuts = chop::transients (loop, rate, sv); break;
    }
    // los modos de rejilla cortan exactamente en el tiempo; los demas, en el cruce por cero mas cercano
    if (mode != 2 && mode != 3 && zeroSnap.getToggleState()) chop::snapToZeroCrossings (loop, cuts, 96);
    if (cuts.size() > (size_t) PadSampler::numPads) cuts.resize ((size_t) PadSampler::numPads);
    opts.assign (cuts.size(), SliceOpt());
    selected = 0;
    syncSliceControls();
    updateInfo();
    repaint();
}

void ChopEditor::addCut (int s)
{
    if (loop.getNumSamples() == 0 || cuts.size() >= (size_t) PadSampler::numPads) return;
    s = snap (s);
    for (int c : cuts) if (std::abs (c - s) < 64) return;
    const int at = sliceAt (s) + 1;
    cuts.insert (cuts.begin() + at, s);
    opts.insert (opts.begin() + at, isPositiveAndBelow (at - 1, (int) opts.size()) ? opts[(size_t) at - 1] : SliceOpt());
    select (at, false);
    updateInfo();
    repaint();
}

void ChopEditor::removeCut (int index)
{
    if (index <= 0 || index >= (int) cuts.size()) return; // el primer corte (inicio) no se borra
    cuts.erase (cuts.begin() + index);
    opts.erase (opts.begin() + index);
    select (index - 1, false);
    updateInfo();
    repaint();
}

void ChopEditor::select (int slice, bool listen)
{
    selected = jlimit (0, jmax (0, (int) cuts.size() - 1), slice);
    syncSliceControls();
    if (listen) audition (selected);
    repaint();
}

void ChopEditor::syncSliceControls()
{
    const bool ok = isPositiveAndBelow (selected, (int) opts.size());
    for (Component* c : { (Component*) &gainS, (Component*) &fadeInS, (Component*) &fadeOutS, (Component*) &revBtn, (Component*) &playBtn,
                          (Component*) &splitBtn, (Component*) &delBtn })
        c->setEnabled (ok);
    if (! ok) { sliceLbl.setText ("Sin cortes", dontSendNotification); return; }
    const auto& op = opts[(size_t) selected];
    gainS.setValue (op.gainDb, dontSendNotification);
    fadeInS.setValue (op.fadeInMs, dontSendNotification);
    fadeOutS.setValue (op.fadeOutMs, dontSendNotification);
    revBtn.setToggleState (op.reverse, dontSendNotification);
    delBtn.setEnabled (selected > 0);
    const int len = sliceEnd (selected) - cuts[(size_t) selected];
    sliceLbl.setText ("CORTE " + String (selected + 1) + "/" + String ((int) cuts.size()) + "  " + String (cuts[(size_t) selected] / rate, 3) + " s  ("
                      + String (len / rate * 1000.0, 0) + " ms)", dontSendNotification);
}

AudioBuffer<float> ChopEditor::makeSlice (int i) const
{
    if (! isPositiveAndBelow (i, (int) cuts.size())) return {};
    auto b = chop::slice (loop, cuts[(size_t) i], sliceEnd (i), rate);
    const auto op = isPositiveAndBelow (i, (int) opts.size()) ? opts[(size_t) i] : SliceOpt();
    if (op.reverse) for (int c = 0; c < b.getNumChannels(); ++c) b.reverse (c, 0, b.getNumSamples());
    b.applyGain (Decibels::decibelsToGain (op.gainDb));
    const int fi = jmin (b.getNumSamples() / 2, (int) (op.fadeInMs * 0.001 * rate));
    const int fo = jmin (b.getNumSamples() / 2, (int) (op.fadeOutMs * 0.001 * rate));
    if (fi > 0) b.applyGainRamp (0, fi, 0.0f, 1.0f);
    if (fo > 0) b.applyGainRamp (b.getNumSamples() - fo, fo, 1.0f, 0.0f);
    return b;
}

void ChopEditor::audition (int slice)
{
    if (! isPositiveAndBelow (slice, (int) cuts.size())) return;
    engine.previewAudio (std::make_shared<const AudioBuffer<float>> (makeSlice (slice)), rate);
}

void ChopEditor::setView (int64 start, int64 len)
{
    const int64 total = jmax ((int64) 1, (int64) loop.getNumSamples());
    viewLen = jlimit ((int64) jmin ((int64) 256, total), total, len);
    viewStart = jlimit ((int64) 0, total - viewLen, start);
    scroll.setRangeLimits (0.0, (double) total, dontSendNotification);
    scroll.setCurrentRange ((double) viewStart, (double) viewLen, dontSendNotification);
    repaint();
}

void ChopEditor::scrollBarMoved (ScrollBar*, double newStart)
{
    viewStart = (int64) newStart;
    repaint();
}

void ChopEditor::updateInfo()
{
    if (loop.getNumSamples() == 0)
    {
        info.setText ("Carga un loop (WAV/AIFF/FLAC/MP3).", dontSendNotification);
        return;
    }
    const double bpm = chop::loopBpm (loop.getNumSamples(), rate, barsBox.getSelectedId());
    info.setText (loopName + "  |  " + String (loop.getNumSamples() / rate, 2) + " s  |  " + String ((int) cuts.size()) + " cortes  |  "
                  + String (bpm, 1) + " BPM   --  clic = escuchar, doble clic = nuevo corte, arrastrar linea = mover, clic der. = borrar, "
                  "flechas = mover corte, rueda = zoom", dontSendNotification);
}

void ChopEditor::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = waveArea();
    g.setColour (theme::waveBg);
    g.fillRect (r);
    if (loop.getNumSamples() > 0)
    {
        g.saveState();
        g.reduceClipRegion (r);
        const float mid = (float) r.getCentreY(), h = r.getHeight() * 0.48f;
        for (size_t i = 0; i < cuts.size(); ++i)
        {
            const float x0 = sampleToX (cuts[i]), x1 = sampleToX (sliceEnd ((int) i));
            Colour c = (i % 2 == 0 ? theme::waveBg : theme::waveBg);
            if ((int) i == selected) c = theme::waveBg.interpolatedWith (theme::wave, 0.22f);
            g.setColour (c);
            g.fillRect (x0, (float) r.getY(), x1 - x0, (float) r.getHeight());
        }
        // rejilla
        if (const int gi = gridBox.getSelectedItemIndex(); gi > 0)
        {
            const int divsPerBeat[] = { 0, 1, 2, 4, 8 };
            const int steps = barsBox.getSelectedId() * 4 * divsPerBeat[gi];
            for (int s = 0; s <= steps; ++s)
            {
                const float x = sampleToX ((int64) ((double) s / steps * loop.getNumSamples()));
                g.setColour (Colours::white.withAlpha (s % (divsPerBeat[gi] * 4) == 0 ? 0.25f : s % divsPerBeat[gi] == 0 ? 0.13f : 0.06f));
                g.drawVerticalLine ((int) x, (float) r.getY(), (float) r.getBottom());
            }
        }
        g.setColour (theme::wave);
        for (int x = 0; x < r.getWidth(); ++x)
        {
            const int s0 = (int) jlimit ((int64) 0, (int64) loop.getNumSamples() - 1, viewStart + (int64) ((double) x * viewLen / r.getWidth()));
            const int s1 = (int) jlimit ((int64) s0 + 1, (int64) loop.getNumSamples(), viewStart + (int64) ((double) (x + 1) * viewLen / r.getWidth()));
            float mn = 0, mx = 0;
            for (int ch = 0; ch < loop.getNumChannels(); ++ch)
            {
                auto range = FloatVectorOperations::findMinAndMax (loop.getReadPointer (ch, s0), s1 - s0);
                mn = jmin (mn, range.getStart()); mx = jmax (mx, range.getEnd());
            }
            g.drawVerticalLine (r.getX() + x, mid - mx * h, mid - mn * h + 1.0f);
        }
        const int startPad = padBox.getSelectedId() - 1;
        for (size_t i = 0; i < cuts.size(); ++i)
        {
            const float x = sampleToX (cuts[i]);
            g.setColour (theme::cursor);
            g.drawLine (x, (float) r.getY(), x, (float) r.getBottom(), (int) i == dragCut ? 2.5f : 1.5f);
            const int pad = startPad + (int) i;
            g.setColour (Colours::black.withAlpha (0.7f));
            g.fillRect (x + 1, (float) r.getY() + 1, 44.0f, 14.0f);
            g.setColour (theme::cursor);
            g.setFont (theme::monoFont (10.0f, true));
            g.drawText (String ((int) i + 1) + " " + (pad < PadSampler::numPads ? String::charToString ((juce_wchar) ('A' + pad / 16)) + String (pad % 16 + 1).paddedLeft ('0', 2) : String ("--")),
                        (int) x + 2, r.getY() + 1, 44, 14, Justification::centredLeft);
            if (isPositiveAndBelow ((int) i, (int) opts.size()) && (opts[i].reverse || std::abs (opts[i].gainDb) > 0.05f))
            {
                g.setColour (Colours::orange);
                g.drawText ((opts[i].reverse ? "R " : "") + (std::abs (opts[i].gainDb) > 0.05f ? String (opts[i].gainDb, 1) + "dB" : String()),
                            (int) x + 2, r.getBottom() - 15, 70, 14, Justification::centredLeft);
            }
        }
        g.restoreState();
    }
    theme::drawBevel (g, r.expanded (1), true);
}

void ChopEditor::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (30);
    loadBtn.setBounds (top.removeFromLeft (130));
    top.removeFromLeft (8);
    modeBox.setBounds (top.removeFromLeft (250));
    top.removeFromLeft (8);
    sensLbl.setBounds (top.removeFromLeft (84));
    sens.setBounds (top.removeFromLeft (200));
    top.removeFromLeft (8);
    partsBox.setBounds (top.removeFromLeft (110));
    top.removeFromLeft (8);
    barsBox.setBounds (top.removeFromLeft (150));
    r.removeFromTop (8);
    auto row2 = r.removeFromTop (30);
    gridBox.setBounds (row2.removeFromLeft (140));
    row2.removeFromLeft (6);
    quantBtn.setBounds (row2.removeFromLeft (130));
    row2.removeFromLeft (6);
    zeroSnap.setBounds (row2.removeFromLeft (130));
    row2.removeFromLeft (12);
    zoomOutBtn.setBounds (row2.removeFromLeft (30));
    zoomInBtn.setBounds (row2.removeFromLeft (30));
    zoomAllBtn.setBounds (row2.removeFromLeft (80));
    row2.removeFromLeft (12);
    playBtn.setBounds (row2.removeFromLeft (120));
    row2.removeFromLeft (6);
    splitBtn.setBounds (row2.removeFromLeft (70));
    row2.removeFromLeft (6);
    delBtn.setBounds (row2.removeFromLeft (110));

    const auto wa = waveArea();
    scroll.setBounds (wa.getX(), wa.getBottom() + 2, wa.getWidth(), 14);
    auto bottom = getLocalBounds().reduced (10).removeFromBottom (108);
    auto sl = bottom.removeFromTop (26);
    sliceLbl.setBounds (sl.removeFromLeft (300));
    gainS.setBounds (sl.removeFromLeft (170).reduced (2, 0));
    fadeInS.setBounds (sl.removeFromLeft (200).reduced (2, 0));
    fadeOutS.setBounds (sl.removeFromLeft (200).reduced (2, 0));
    revBtn.setBounds (sl.removeFromLeft (90));
    bottom.removeFromTop (6);
    info.setBounds (bottom.removeFromTop (26));
    bottom.removeFromTop (8);
    padBox.setBounds (bottom.removeFromLeft (170).withHeight (28));
    bottom.removeFromLeft (12);
    makeSeq.setBounds (bottom.removeFromLeft (230).withHeight (28));
    setTempo.setBounds (bottom.removeFromLeft (170).withHeight (28));
    explodeBtn.setBounds (bottom.removeFromRight (220).withHeight (32));
    bottom.removeFromRight (8);
    assignBtn.setBounds (bottom.removeFromRight (170).withHeight (32));
}

void ChopEditor::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    if (! waveArea().contains (e.getPosition()) || loop.getNumSamples() == 0) return;
    dragCut = -1;
    for (size_t i = 0; i < cuts.size(); ++i)
        if (std::abs (sampleToX (cuts[i]) - e.position.x) < 5) dragCut = (int) i;
    if (e.mods.isPopupMenu())
    {
        const int idx = dragCut >= 0 ? dragCut : sliceAt (xToSample (e.position.x));
        dragCut = -1;
        PopupMenu m;
        m.addItem ("Escuchar corte " + String (idx + 1), [this, idx] { select (idx, true); });
        m.addItem ("Nuevo corte aqui", [this, s = xToSample (e.position.x)] { addCut (s); });
        m.addItem ("Dividir este corte en dos", [this, idx] { select (idx, false); splitBtn.triggerClick(); });
        m.addItem ("Borrar este corte (unir con el anterior)", idx > 0, false, [this, idx] { removeCut (idx); });
        m.showMenuAsync (PopupMenu::Options().withMousePosition());
        return;
    }
    if (e.mods.isShiftDown() && dragCut < 0)
    {
        addCut (xToSample (e.position.x));
        return;
    }
    if (dragCut < 0)
        select (sliceAt (xToSample (e.position.x)), true);
    else
        select (dragCut, false);
    updateInfo();
    repaint();
}

void ChopEditor::mouseDoubleClick (const MouseEvent& e)
{
    if (waveArea().contains (e.getPosition()) && loop.getNumSamples() > 0)
        addCut (xToSample (e.position.x));
}

void ChopEditor::mouseDrag (const MouseEvent& e)
{
    if (dragCut <= 0 || dragCut >= (int) cuts.size()) return;   // el primer corte (0) no se mueve
    const int lo = cuts[(size_t) dragCut - 1] + 64;
    const int hi = dragCut + 1 < (int) cuts.size() ? cuts[(size_t) dragCut + 1] - 64 : loop.getNumSamples() - 64;
    int s = xToSample (e.position.x);
    if (! e.mods.isAltDown()) s = snap (s); // Alt = sin rejilla ni cruce por cero
    cuts[(size_t) dragCut] = jlimit (lo, jmax (lo, hi), s);
    syncSliceControls();
    repaint();
}

void ChopEditor::mouseUp (const MouseEvent&)
{
    // escucha en tiempo real: al soltar un corte movido suena el corte que empieza ahi
    if (dragCut > 0) audition (dragCut);
    dragCut = -1;
    repaint();
}

void ChopEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (loop.getNumSamples() == 0) return;
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > 0 ? w.deltaX : w.deltaY;
        setView (viewStart - (int64) (d * viewLen * 0.5), viewLen);
        return;
    }
    const int64 anchor = xToSample (e.position.x);
    const double f = w.deltaY > 0 ? 0.8 : 1.25;
    const int64 nl = (int64) (viewLen * f);
    const double rel = (double) (anchor - viewStart) / (double) jmax ((int64) 1, viewLen);
    setView (anchor - (int64) (rel * nl), nl);
}

void ChopEditor::startTimerAudition()
{
    // al mover con las flechas: escucha cuando se deja de pulsar (100 ms)
    SafePointer<ChopEditor> safe (this);
    const int token = ++auditionToken;
    Timer::callAfterDelay (150, [safe, token] { if (safe != nullptr && safe->auditionToken == token) safe->audition (safe->selected); });
}

bool ChopEditor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { removeCut (selected); return true; }
    if (k == KeyPress::spaceKey) { audition (selected); return true; }
    if (k.getKeyCode() == KeyPress::leftKey || k.getKeyCode() == KeyPress::rightKey)
    {
        if (k.getModifiers().isCtrlDown())
        {
            select (selected + (k.getKeyCode() == KeyPress::leftKey ? -1 : 1), true);
            return true;
        }
        if (selected <= 0 || selected >= (int) cuts.size()) return true;
        const int stepMs = k.getModifiers().isShiftDown() ? 10 : 1;
        startTimerAudition();
        const int d = (int) (stepMs * 0.001 * rate) * (k.getKeyCode() == KeyPress::leftKey ? -1 : 1);
        const int lo = cuts[(size_t) selected - 1] + 64;
        const int hi = selected + 1 < (int) cuts.size() ? cuts[(size_t) selected + 1] - 64 : loop.getNumSamples() - 64;
        cuts[(size_t) selected] = jlimit (lo, jmax (lo, hi), cuts[(size_t) selected] + d);
        syncSliceControls();
        repaint();
        return true;
    }
    return false;
}

void ChopEditor::assign()
{
    if (loop.getNumSamples() == 0 || cuts.empty()) return;
    const int startPad = padBox.getSelectedId() - 1;
    auto& sampler = engine.getDrumSampler();
    const int count = jmin ((int) cuts.size(), PadSampler::numPads - startPad);
    for (int i = 0; i < count; ++i)
        sampler.setPadSample (startPad + i, makeSlice (i), rate, loopName.substring (0, 10) + " " + String (i + 1));
    if (makeSeq.getToggleState())
    {
        // Nueva secuencia que toca los cortes en su sitio (como "Convert to sequence" de la MPC)
        const int bars = barsBox.getSelectedId();
        owner.newSequence (false);
        auto& sq = engine.currentSequence();
        sq.bars = bars;
        sq.beatsPerBar = 4;
        sq.name = "Chop " + loopName.substring (0, 12);
        engine.ensureTracks();
        const int64 total = sq.lengthTicks();
        for (int i = 0; i < count; ++i)
        {
            Note n;
            n.tick = jlimit ((int64) 0, total - 1, (int64) std::llround ((double) cuts[(size_t) i] / loop.getNumSamples() * (double) total));
            n.length = jmax (1, (int) ((double) (sliceEnd (i) - cuts[(size_t) i]) / loop.getNumSamples() * (double) total));
            n.note = PadSampler::baseNote + startPad + i;
            n.velocity = 100;
            n.id = engine.nextNoteId();
            sq.tracks[0].notes.push_back (n);
        }
        sq.tracks[0].sort();
        if (setTempo.getToggleState())
            engine.setTempo (chop::loopBpm (loop.getNumSamples(), rate, bars));
        owner.edited();
    }
    owner.refreshAll();
    info.setText (String (count) + " cortes asignados a los pads" + (makeSeq.getToggleState() ? " y secuencia creada" : String()), dontSendNotification);
}

int ChopEditor::explodeToChannels()
{
    if (loop.getNumSamples() == 0 || cuts.empty()) return 0;
    const int room = SequencerEngine::maxChannels - engine.getNumInstruments();
    const int count = jmin ((int) cuts.size(), room);
    if (count <= 0)
    {
        info.setText ("El Channel Rack esta lleno (" + String (SequencerEngine::maxChannels) + " canales)", dontSendNotification);
        return 0;
    }
    std::vector<int> chans;
    for (int i = 0; i < count; ++i)
    {
        auto sc = std::make_unique<SampleChannel>();
        sc->applyPreset ("Chop mono (corta la anterior)");
        sc->setSample (makeSlice (i), rate, loopName.substring (0, 12) + " " + String (i + 1));
        chans.push_back (engine.addInstrument (std::move (sc)));
    }
    engine.ensureTracks();
    if (makeSeq.getToggleState())
    {
        const int bars = barsBox.getSelectedId();
        owner.newSequence (false);
        auto& sq = engine.currentSequence();
        sq.bars = bars;
        sq.beatsPerBar = 4;
        sq.name = "Chop " + loopName.substring (0, 12) + " (canales)";
        engine.ensureTracks();
        const int64 total = sq.lengthTicks();
        for (int i = 0; i < count; ++i)
        {
            const int ch = chans[(size_t) i];
            if (! isPositiveAndBelow (ch, (int) sq.tracks.size())) continue;
            Note n;
            n.tick = jlimit ((int64) 0, total - 1, (int64) std::llround ((double) cuts[(size_t) i] / loop.getNumSamples() * (double) total));
            n.length = jmax (1, (int) ((double) (sliceEnd (i) - cuts[(size_t) i]) / loop.getNumSamples() * (double) total));
            n.note = 60; // nota raiz del Sampler: suena a su altura original
            n.velocity = 100;
            n.id = engine.nextNoteId();
            sq.tracks[(size_t) ch].notes.push_back (n);
            sq.tracks[(size_t) ch].sort();
        }
        if (setTempo.getToggleState())
            engine.setTempo (chop::loopBpm (loop.getNumSamples(), rate, bars));
        owner.edited();
    }
    engine.commit();
    owner.refreshAll();
    if (! chans.empty()) owner.selectChannel (chans.front());
    info.setText (String (count) + " cortes explotados a los canales " + String (chans.front()) + "-" + String (chans.back()) + " del rack"
                  + (count < (int) cuts.size() ? " (no caben mas)" : String()), dontSendNotification);
    return count;
}
}
