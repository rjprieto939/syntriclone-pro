#include "ui/FillGenerator.h"
#include "ui/InAppWindow.h"
#include "ui/CreateView.h"
#include "seq/NativeSynths2.h"

namespace syntri
{
using namespace juce;
using namespace seq;

namespace
{
    const int resSteps[] = { 2, 4, 6, 8 };
    const char* resNames[] = { "1/8", "1/16", "1/16 tresillo", "1/32" };
    const int beatOptions[] = { 1, 2, 3, 4, 8 };
}

FillGenerator::FillGenerator (SequencerEngine& e, CreateView& o) : engine (e), owner (o)
{
    for (Component* c : { (Component*) &list, (Component*) &resBox, (Component*) &beatsBox, (Component*) &channelBox, (Component*) &posBox,
                          (Component*) &genStyleBox, (Component*) &density, (Component*) &crescendo, (Component*) &humanize, (Component*) &crashBtn,
                          (Component*) &replaceBtn, (Component*) &insertBtn, (Component*) &genBtn, (Component*) &saveBtn, (Component*) &delBtn,
                          (Component*) &captureBtn, (Component*) &clearBtn, (Component*) &title, (Component*) &hint })
        addAndMakeVisible (c);
    list.setRowHeight (22);
    list.setColour (ListBox::backgroundColourId, theme::waveBg);
    for (int i = 0; i < 4; ++i) resBox.addItem (resNames[i], i + 1);
    for (int b : beatOptions) beatsBox.addItem (String (b) + (b == 1 ? " tiempo" : " tiempos") + (b == 4 ? " (1 compas)" : b == 8 ? " (2 compases)" : ""), b);
    channelBox.addItem ("Bateria (pads de la MPC)", 1);
    for (int c = 1; c < engine.getNumInstruments(); ++c)
        channelBox.addItem (owner.channelName (c), c + 1);
    const int sel = engine.selectedChannel.load();
    channelBox.setSelectedId (sel + 1, dontSendNotification);
    if (channelBox.getSelectedId() == 0) channelBox.setSelectedId (1, dontSendNotification);
    posBox.addItem ("Al final del patron", 1);
    for (int b = 1; b <= 16; ++b) posBox.addItem ("Al final del compas " + String (b), b + 1);
    posBox.setSelectedId (1, dontSendNotification);
    genStyleBox.addItemList (generatorStyles(), 1);
    genStyleBox.setSelectedItemIndex (2, dontSendNotification);
    for (auto* s : { &density, &crescendo, &humanize })
    {
        s->setSliderStyle (Slider::LinearBar);
        s->setRange (0.0, 100.0, 1.0);
    }
    density.setValue (60.0, dontSendNotification);
    density.setTextValueSuffix ("% densidad");
    crescendo.setValue (40.0, dontSendNotification);
    crescendo.setTextValueSuffix ("% crescendo");
    humanize.setValue (10.0, dontSendNotification);
    humanize.setTextValueSuffix ("% humanizar");
    crashBtn.setToggleState (true, dontSendNotification);
    replaceBtn.setToggleState (true, dontSendNotification);
    title.setFont (theme::monoFont (14.0f, true));
    title.setColour (Label::textColourId, theme::cursor);
    hint.setText ("Clic = golpe, Mayus+clic = acento, Alt+clic = nota fantasma, clic sobre un golpe = borrar. Arrastra para pintar.", dontSendNotification);
    hint.setFont (theme::uiFont (12.0f));

    resBox.onChange = [this] { setResolution (resSteps[jlimit (0, 3, resBox.getSelectedId() - 1)]); };
    beatsBox.onChange = [this] { setBeats (beatsBox.getSelectedId()); };
    genBtn.onClick = [this] {
        current = generateFill (genStyleBox.getSelectedItemIndex(), current.beats, current.stepsPerBeat, (float) density.getValue() / 100.0f,
                                Random::getSystemRandom().nextInt());
        syncControls();
    };
    clearBtn.onClick = [this] { current.hits.clear(); current.name = "Nuevo fill"; current.factory = false; syncControls(); };
    insertBtn.onClick = [this] {
        const int n = insertIntoPattern();
        owner.notify (n > 0 ? "FILL INSERTADO (" + String (n) + " GOLPES)" : String ("FILL VACIO"));
    };
    captureBtn.onClick = [this] {
        const int ch = channelBox.getSelectedId() - 1;
        engine.ensureTracks();
        auto& sq = engine.currentSequence();
        if (! isPositiveAndBelow (ch, (int) sq.tracks.size())) return;
        auto cap = captureFill (sq.tracks[(size_t) ch].notes, fillStart(), current.beats, current.stepsPerBeat, mapFor (ch), "Capturado");
        current = cap;
        syncControls();
    };
    saveBtn.onClick = [this] {
        auto* w = new InAppAlert ("Guardar fill", "Nombre del preset:", MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", current.factory ? current.name + " (mio)" : current.name);
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r) {
            if (r != 1) return;
            auto p = current;
            p.name = w->getTextEditorContents ("name").trim();
            if (saveUserFill (p)) reloadPresets (p.name);
        }), true);
    };
    delBtn.onClick = [this] {
        const int row = list.getSelectedRow();
        if (! isPositiveAndBelow (row, (int) presets.size()) || presets[(size_t) row].factory) return;
        deleteUserFill (presets[(size_t) row].name);
        reloadPresets();
    };
    reloadPresets();
    setSize (1060, 600);
}

void FillGenerator::reloadPresets (const String& select)
{
    presets = allFills();
    list.updateContent();
    int row = 0;
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].name == select) row = i;
    list.selectRow (row);
    selectedRowsChanged (row);
    list.repaint();
}

void FillGenerator::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, (int) presets.size())) return;
    const auto& p = presets[(size_t) row];
    if (selected) g.fillAll (theme::waveBg.interpolatedWith (theme::wave, 0.22f));
    g.setColour (Colours::grey);
    g.setFont (theme::uiFont (11.0f));
    g.drawText (p.style, 6, 0, 120, h, Justification::centredLeft);
    g.setColour (p.factory ? theme::wave : Colours::orange);
    g.setFont (theme::uiFont (13.0f));
    g.drawText (p.name, 128, 0, w - 132, h, Justification::centredLeft);
}

void FillGenerator::selectedRowsChanged (int row)
{
    if (! isPositiveAndBelow (row, (int) presets.size())) return;
    current = presets[(size_t) row];
    syncControls();
}

void FillGenerator::syncControls()
{
    int ri = 1;
    for (int i = 0; i < 4; ++i) if (resSteps[i] == current.stepsPerBeat) ri = i;
    resBox.setSelectedId (ri + 1, dontSendNotification);
    beatsBox.setSelectedId (current.beats, dontSendNotification);
    const int row = list.getSelectedRow();
    delBtn.setEnabled (isPositiveAndBelow (row, (int) presets.size()) && ! presets[(size_t) row].factory);
    title.setText (current.name + "   [" + current.style + "]   " + String ((int) current.hits.size()) + " golpes", dontSendNotification);
    repaint();
}

void FillGenerator::setResolution (int spb)
{
    if (spb == current.stepsPerBeat) return;
    // re-cuantiza los golpes a la nueva rejilla
    std::vector<FillHit> moved;
    for (auto h : current.hits)
    {
        h.step = (int) std::lround ((double) h.step * spb / current.stepsPerBeat);
        if (h.step >= spb * current.beats) continue;
        bool dup = false;
        for (auto& m : moved) if (m.step == h.step && m.role == h.role) dup = true;
        if (! dup) moved.push_back (h);
    }
    current.stepsPerBeat = spb;
    current.hits = moved;
    current.factory = false;
    syncControls();
}

void FillGenerator::setBeats (int beats)
{
    if (beats <= 0 || beats == current.beats) return;
    current.beats = beats;
    current.hits.erase (std::remove_if (current.hits.begin(), current.hits.end(), [this] (const FillHit& h) { return h.step >= current.numSteps(); }),
                        current.hits.end());
    current.factory = false;
    syncControls();
}

Rectangle<int> FillGenerator::gridArea() const
{
    return getLocalBounds().reduced (10).withTrimmedLeft (330).withTrimmedTop (40).withTrimmedBottom (190).withTrimmedLeft (110);
}

bool FillGenerator::cellAt (Point<int> p, int& step, int& role) const
{
    const auto r = gridArea();
    if (! r.contains (p)) return false;
    const int rows = (int) DrumRole::numRoles;
    step = jlimit (0, current.numSteps() - 1, (p.x - r.getX()) * current.numSteps() / jmax (1, r.getWidth()));
    role = jlimit (0, rows - 1, (p.y - r.getY()) * rows / jmax (1, r.getHeight()));
    return true;
}

void FillGenerator::setCell (int step, int role, int vel)
{
    auto& h = current.hits;
    h.erase (std::remove_if (h.begin(), h.end(), [&] (const FillHit& x) { return x.step == step && (int) x.role == role; }), h.end());
    if (vel > 0) h.push_back ({ step, (DrumRole) role, vel });
    current.factory = false;
    if (! current.name.endsWith ("*")) current.name << " *";
    syncControls();
}

void FillGenerator::mouseDown (const MouseEvent& e)
{
    int s, r;
    if (! cellAt (e.getPosition(), s, r)) return;
    bool has = false;
    for (auto& h : current.hits) if (h.step == s && (int) h.role == r) has = true;
    paintErase = has && ! e.mods.isShiftDown() && ! e.mods.isAltDown();
    paintVel = e.mods.isShiftDown() ? 124 : e.mods.isAltDown() ? 45 : 96;
    setCell (s, r, paintErase ? 0 : paintVel);
}

void FillGenerator::mouseDrag (const MouseEvent& e)
{
    int s, r;
    if (cellAt (e.getPosition(), s, r))
    {
        bool has = false;
        for (auto& h : current.hits) if (h.step == s && (int) h.role == r) has = true;
        if (has == paintErase) setCell (s, r, paintErase ? 0 : paintVel);
    }
}

void FillGenerator::paint (Graphics& g)
{
    g.fillAll (theme::background);
    const auto r = gridArea();
    const int rows = (int) DrumRole::numRoles, cols = current.numSteps();
    const float cw = (float) r.getWidth() / cols, rh = (float) r.getHeight() / rows;
    const auto names = drumRoleNames();
    g.setFont (theme::uiFont (12.0f));
    for (int i = 0; i < rows; ++i)
    {
        g.setColour (i % 2 ? Colour (0xff101a14) : Colour (0xff0b130e));
        g.fillRect ((float) r.getX(), r.getY() + i * rh, (float) r.getWidth(), rh);
        g.setColour (Colours::lightgrey);
        g.drawText (names[i], r.getX() - 108, (int) (r.getY() + i * rh), 104, (int) rh, Justification::centredRight);
    }
    for (int c = 0; c <= cols; ++c)
    {
        const bool beat = c % current.stepsPerBeat == 0;
        g.setColour (Colours::white.withAlpha (beat ? 0.3f : 0.08f));
        g.drawVerticalLine ((int) (r.getX() + c * cw), (float) r.getY(), (float) r.getBottom());
        if (beat && c < cols)
        {
            g.setColour (Colours::grey);
            g.drawText (String (c / current.stepsPerBeat + 1), (int) (r.getX() + c * cw) + 2, r.getY() - 16, 30, 14, Justification::centredLeft);
        }
    }
    for (auto& h : current.hits)
    {
        const auto cell = Rectangle<float> (r.getX() + h.step * cw + 1.5f, r.getY() + (int) h.role * rh + 1.5f, cw - 3.0f, rh - 3.0f);
        const float a = jlimit (0.25f, 1.0f, h.velocity / 127.0f);
        g.setColour ((h.velocity >= 115 ? Colours::orange : theme::wave).withAlpha (a));
        g.fillRoundedRectangle (cell, 3.0f);
    }
    theme::drawBevel (g, r.expanded (1), true);
}

void FillGenerator::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto left = r.removeFromLeft (320);
    auto lb = left.removeFromBottom (32);
    delBtn.setBounds (lb.removeFromRight (150));
    list.setBounds (left.withTrimmedBottom (6));
    r.removeFromLeft (10);
    title.setBounds (r.removeFromTop (24));
    auto bottom = r.removeFromBottom (180);
    hint.setBounds (bottom.removeFromTop (22));
    bottom.removeFromTop (4);
    auto row = [&bottom] { auto x = bottom.removeFromTop (30); bottom.removeFromTop (6); return x; };
    auto r1 = row();
    resBox.setBounds (r1.removeFromLeft (150)); r1.removeFromLeft (6);
    beatsBox.setBounds (r1.removeFromLeft (180)); r1.removeFromLeft (6);
    clearBtn.setBounds (r1.removeFromLeft (80)); r1.removeFromLeft (6);
    captureBtn.setBounds (r1.removeFromLeft (150)); r1.removeFromLeft (6);
    saveBtn.setBounds (r1.removeFromLeft (170));
    auto r2 = row();
    genStyleBox.setBounds (r2.removeFromLeft (230)); r2.removeFromLeft (6);
    density.setBounds (r2.removeFromLeft (170)); r2.removeFromLeft (6);
    genBtn.setBounds (r2.removeFromLeft (100));
    auto r3 = row();
    crescendo.setBounds (r3.removeFromLeft (170)); r3.removeFromLeft (6);
    humanize.setBounds (r3.removeFromLeft (170)); r3.removeFromLeft (6);
    crashBtn.setBounds (r3.removeFromLeft (200)); r3.removeFromLeft (6);
    replaceBtn.setBounds (r3);
    auto r4 = row();
    channelBox.setBounds (r4.removeFromLeft (240)); r4.removeFromLeft (6);
    posBox.setBounds (r4.removeFromLeft (200)); r4.removeFromLeft (6);
    insertBtn.setBounds (r4.removeFromRight (200));
}

DrumMap FillGenerator::mapFor (int channel) const
{
    if (channel == 0) return DrumMap::mpcPads;
    if (dynamic_cast<DrumMachine*> (engine.getInstrument (channel)) != nullptr) return DrumMap::nativeDrumMachine;
    return DrumMap::generalMidi;
}

int64 FillGenerator::fillStart() const
{
    auto& sq = const_cast<SequencerEngine&> (engine).currentSequence();
    const int64 barTicks = (int64) sq.beatsPerBar * PPQ;
    const int64 len = current.beats * (int64) PPQ;
    const int pos = posBox.getSelectedId();
    const int64 end = pos <= 1 ? sq.lengthTicks() : jmin (sq.lengthTicks(), (int64) (pos - 1) * barTicks);
    return jmax ((int64) 0, end - len);
}

int FillGenerator::insertIntoPattern()
{
    const int ch = jmax (0, channelBox.getSelectedId() - 1);
    engine.ensureTracks();
    auto& sq = engine.currentSequence();
    if (! isPositiveAndBelow (ch, (int) sq.tracks.size()) || current.hits.empty()) return 0;
    const int64 start = fillStart(), end = start + current.beats * (int64) PPQ;
    FillOptions o;
    o.crescendo = (float) crescendo.getValue() / 100.0f;
    o.humanize = (float) humanize.getValue() / 100.0f;
    o.crashAfter = crashBtn.getToggleState();
    o.seed = Random::getSystemRandom().nextInt();
    // el plato cae en el compas siguiente; si el fill cierra el patron, en el inicio (al repetirse)
    const int64 crashAt = end < sq.lengthTicks() ? end : 0;
    auto notes = renderFill (current, o, start, mapFor (ch), crashAt);
    auto& tr = sq.tracks[(size_t) ch];
    if (replaceBtn.getToggleState())
        tr.notes.erase (std::remove_if (tr.notes.begin(), tr.notes.end(), [&] (const Note& n) { return n.tick >= start && n.tick < end; }), tr.notes.end());
    for (auto& n : notes)
    {
        n.id = engine.nextNoteId();
        tr.notes.push_back (n);
    }
    tr.sort();
    owner.edited();
    owner.refreshAll();
    return (int) notes.size();
}
}
