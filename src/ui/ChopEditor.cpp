#include "ui/ChopEditor.h"
#include "ui/CreateView.h"
#include "seq/Chop.h"

namespace syntri
{
using namespace juce;
using namespace seq;

ChopEditor::ChopEditor (SequencerEngine& e, CreateView& o, AudioFormatManager& fm) : engine (e), owner (o), formats (fm)
{
    for (Component* c : { (Component*) &loadBtn, (Component*) &assignBtn, (Component*) &modeBox, (Component*) &partsBox,
                          (Component*) &barsBox, (Component*) &padBox, (Component*) &sens, (Component*) &makeSeq,
                          (Component*) &setTempo, (Component*) &sensLbl, (Component*) &info })
        addAndMakeVisible (c);
    modeBox.addItemList ({ "Por transitorios (golpes)", "Partes iguales" }, 1);
    modeBox.setSelectedItemIndex (0, dontSendNotification);
    for (int p : { 2, 4, 8, 12, 16, 24, 32, 48, 64 })
        partsBox.addItem (String (p) + " partes", p);
    partsBox.setSelectedId (16, dontSendNotification);
    for (int b : { 1, 2, 4, 8 })
        barsBox.addItem ("Loop de " + String (b) + (b == 1 ? " compas" : " compases"), b);
    barsBox.setSelectedId (1, dontSendNotification);
    for (int p = 0; p < PadSampler::numPads; ++p)
        padBox.addItem ("Desde el pad " + String::charToString ((juce_wchar) ('A' + p / 16)) + String (p % 16 + 1).paddedLeft ('0', 2), p + 1);
    padBox.setSelectedId (engine.padBank.load() * 16 + 1, dontSendNotification);
    sens.setRange (0.0, 100.0, 1.0);
    sens.setValue (50.0, dontSendNotification);
    sens.setTextValueSuffix (" %");
    makeSeq.setToggleState (true, dontSendNotification);
    setTempo.setToggleState (true, dontSendNotification);
    info.setFont (theme::monoFont (12.0f, true));
    info.setColour (Label::textColourId, Colour (0xff7dff9a));

    modeBox.onChange = [this] { partsBox.setEnabled (modeBox.getSelectedItemIndex() == 1); sens.setEnabled (modeBox.getSelectedItemIndex() == 0); recompute(); };
    partsBox.onChange = [this] { recompute(); };
    sens.onValueChange = [this] { recompute(); };
    barsBox.onChange = [this] { updateInfo(); };
    partsBox.setEnabled (false);
    loadBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Loop para cortar", File(), formats.getWildcardForAllFormats());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
            if (fc.getResult().existsAsFile()) loadFile (fc.getResult());
        });
    };
    assignBtn.onClick = [this] { assign(); };
    setSize (980, 460);
    updateInfo();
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
    recompute();
}

Rectangle<int> ChopEditor::waveArea() const { return getLocalBounds().reduced (10).withTrimmedTop (44).withTrimmedBottom (84); }
int ChopEditor::xToSample (float x) const
{
    const auto r = waveArea();
    return jlimit (0, loop.getNumSamples(), (int) ((x - r.getX()) / r.getWidth() * loop.getNumSamples()));
}
float ChopEditor::sampleToX (int s) const
{
    const auto r = waveArea();
    return r.getX() + (float) s / jmax (1, loop.getNumSamples()) * r.getWidth();
}

void ChopEditor::recompute()
{
    if (loop.getNumSamples() == 0) { cuts.clear(); repaint(); updateInfo(); return; }
    if (modeBox.getSelectedItemIndex() == 0)
        cuts = chop::transients (loop, rate, (float) sens.getValue() / 100.0f);
    else
        cuts = chop::equal (loop.getNumSamples(), partsBox.getSelectedId());
    chop::snapToZeroCrossings (loop, cuts);
    if (cuts.size() > (size_t) PadSampler::numPads) cuts.resize ((size_t) PadSampler::numPads);
    updateInfo();
    repaint();
}

void ChopEditor::updateInfo()
{
    if (loop.getNumSamples() == 0)
    {
        info.setText ("Carga un loop (WAV/AIFF/FLAC/MP3). Clic en la onda = nuevo corte, arrastrar = mover, clic derecho = borrar.", dontSendNotification);
        return;
    }
    const double bpm = chop::loopBpm (loop.getNumSamples(), rate, barsBox.getSelectedId());
    info.setText (loopName + "  |  " + String (loop.getNumSamples() / rate, 2) + " s  |  " + String ((int) cuts.size()) + " cortes  |  "
                  + String (bpm, 1) + " BPM", dontSendNotification);
}

void ChopEditor::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = waveArea();
    g.setColour (theme::waveBg);
    g.fillRect (r);
    if (loop.getNumSamples() > 0)
    {
        const float mid = (float) r.getCentreY(), h = r.getHeight() * 0.48f;
        // fondo alterno por corte
        for (size_t i = 0; i < cuts.size(); ++i)
        {
            const float x0 = sampleToX (cuts[i]), x1 = sampleToX (i + 1 < cuts.size() ? cuts[i + 1] : loop.getNumSamples());
            g.setColour ((i % 2 == 0 ? Colour (0xff0d2016) : Colour (0xff081410)));
            g.fillRect (x0, (float) r.getY(), x1 - x0, (float) r.getHeight());
        }
        g.setColour (theme::wave);
        for (int x = 0; x < r.getWidth(); ++x)
        {
            const int s0 = (int) ((int64) x * loop.getNumSamples() / r.getWidth());
            const int s1 = jmax (s0 + 1, (int) ((int64) (x + 1) * loop.getNumSamples() / r.getWidth()));
            float mn = 0, mx = 0;
            for (int ch = 0; ch < loop.getNumChannels(); ++ch)
            {
                auto range = FloatVectorOperations::findMinAndMax (loop.getReadPointer (ch, s0), jmin (s1, loop.getNumSamples()) - s0);
                mn = jmin (mn, range.getStart()); mx = jmax (mx, range.getEnd());
            }
            g.drawVerticalLine (r.getX() + x, mid - mx * h, mid - mn * h);
        }
        const int startPad = padBox.getSelectedId() - 1;
        for (size_t i = 0; i < cuts.size(); ++i)
        {
            const float x = sampleToX (cuts[i]);
            g.setColour (theme::cursor);
            g.drawLine (x, (float) r.getY(), x, (float) r.getBottom(), (int) i == dragCut ? 2.5f : 1.5f);
            const int pad = startPad + (int) i;
            g.setColour (Colours::black.withAlpha (0.7f));
            g.fillRect (x + 1, (float) r.getY() + 1, 30.0f, 14.0f);
            g.setColour (theme::cursor);
            g.setFont (theme::monoFont (10.0f, true));
            g.drawText (pad < PadSampler::numPads ? String::charToString ((juce_wchar) ('A' + pad / 16)) + String (pad % 16 + 1).paddedLeft ('0', 2) : String ("--"),
                        (int) x + 2, r.getY() + 1, 30, 14, Justification::centredLeft);
        }
    }
    theme::drawBevel (g, r.expanded (1), true);
}

void ChopEditor::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (30);
    loadBtn.setBounds (top.removeFromLeft (130));
    top.removeFromLeft (8);
    modeBox.setBounds (top.removeFromLeft (200));
    top.removeFromLeft (8);
    sensLbl.setBounds (top.removeFromLeft (84));
    sens.setBounds (top.removeFromLeft (200));
    top.removeFromLeft (8);
    partsBox.setBounds (top.removeFromLeft (110));
    top.removeFromLeft (8);
    barsBox.setBounds (top.removeFromLeft (150));
    auto bottom = getLocalBounds().reduced (10).removeFromBottom (74);
    info.setBounds (bottom.removeFromTop (26));
    bottom.removeFromTop (8);
    padBox.setBounds (bottom.removeFromLeft (170).withHeight (28));
    bottom.removeFromLeft (12);
    makeSeq.setBounds (bottom.removeFromLeft (230).withHeight (28));
    setTempo.setBounds (bottom.removeFromLeft (180).withHeight (28));
    assignBtn.setBounds (bottom.removeFromRight (200).withHeight (32));
}

void ChopEditor::mouseDown (const MouseEvent& e)
{
    if (! waveArea().contains (e.getPosition()) || loop.getNumSamples() == 0) return;
    dragCut = -1;
    for (size_t i = 0; i < cuts.size(); ++i)
        if (std::abs (sampleToX (cuts[i]) - e.position.x) < 5) dragCut = (int) i;
    if (e.mods.isPopupMenu())
    {
        if (dragCut > 0) cuts.erase (cuts.begin() + dragCut);
        dragCut = -1;
    }
    else if (dragCut < 0 && cuts.size() < (size_t) PadSampler::numPads)
    {
        const int s = xToSample (e.position.x);
        cuts.push_back (s);
        std::sort (cuts.begin(), cuts.end());
        dragCut = (int) (std::find (cuts.begin(), cuts.end(), s) - cuts.begin());
    }
    updateInfo();
    repaint();
}

void ChopEditor::mouseDrag (const MouseEvent& e)
{
    if (dragCut <= 0 || dragCut >= (int) cuts.size()) return;   // el primer corte (0) no se mueve
    const int lo = cuts[(size_t) dragCut - 1] + 64;
    const int hi = dragCut + 1 < (int) cuts.size() ? cuts[(size_t) dragCut + 1] - 64 : loop.getNumSamples() - 64;
    cuts[(size_t) dragCut] = jlimit (lo, jmax (lo, hi), xToSample (e.position.x));
    repaint();
}

void ChopEditor::mouseUp (const MouseEvent&) { dragCut = -1; repaint(); }

void ChopEditor::assign()
{
    if (loop.getNumSamples() == 0 || cuts.empty()) return;
    const int startPad = padBox.getSelectedId() - 1;
    auto& sampler = engine.getDrumSampler();
    const int count = jmin ((int) cuts.size(), PadSampler::numPads - startPad);
    for (int i = 0; i < count; ++i)
    {
        const int end = i + 1 < (int) cuts.size() ? cuts[(size_t) i + 1] : loop.getNumSamples();
        sampler.setPadSample (startPad + i, chop::slice (loop, cuts[(size_t) i], end, rate), rate,
                              loopName.substring (0, 10) + " " + String (i + 1));
    }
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
            const int end = i + 1 < (int) cuts.size() ? cuts[(size_t) i + 1] : loop.getNumSamples();
            Note n;
            n.tick = jlimit ((int64) 0, total - 1, (int64) std::llround ((double) cuts[(size_t) i] / loop.getNumSamples() * (double) total));
            n.length = jmax (1, (int) ((double) (end - cuts[(size_t) i]) / loop.getNumSamples() * (double) total));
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
}
