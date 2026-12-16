#include "ui/MidiClipEditor.h"

namespace syntri
{
using namespace juce;

namespace
{
    const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    bool isBlack (int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; }

    /** Ordena las notas manteniendo cuales estaban seleccionadas. */
    void sortKeeping (MidiClipData& d, std::vector<int>& sel)
    {
        std::vector<int> order (d.notes.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = (int) i;
        std::stable_sort (order.begin(), order.end(), [&d] (int a, int b) {
            const auto& x = d.notes[(size_t) a]; const auto& y = d.notes[(size_t) b];
            return x.start < y.start || (x.start == y.start && x.note < y.note);
        });
        std::vector<MidiNote> sorted;
        std::vector<int> newSel;
        sorted.reserve (order.size());
        for (size_t i = 0; i < order.size(); ++i)
        {
            sorted.push_back (d.notes[(size_t) order[i]]);
            if (std::find (sel.begin(), sel.end(), order[i]) != sel.end()) newSel.push_back ((int) i);
        }
        d.notes = std::move (sorted);
        sel = std::move (newSel);
    }
}

MidiClipEditor::MidiClipEditor (Session& s, int id) : session (s), clipId (id)
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (gridBox);
    const StringArray grids { "1/4", "1/8", "1/8 tresillo", "1/16", "1/16 tresillo", "1/32", "Libre" };
    for (int i = 0; i < grids.size(); ++i) gridBox.addItem ("Rejilla " + grids[i], i + 1);
    gridBox.setSelectedId (4, dontSendNotification);
    gridBox.onChange = [this] { repaint(); };
    gridBox.setTooltip ("Rejilla para dibujar y mover notas");

    for (auto* b : { &quantBtn, &zoomInBtn, &zoomOutBtn, &exportBtn, &selAllBtn, &delBtn, &legatoBtn })
        addAndMakeVisible (b);
    quantBtn.setTooltip ("Cuantiza las notas seleccionadas (o todas) con el Timing Correct del motor elegido en Crear (division, swing y fuerza, como la MPC)");
    quantBtn.onClick = [this] { quantizeSelection(); };
    zoomInBtn.onClick = [this] { pxPerBeat = jmin (800.0, pxPerBeat * 1.5); updateScroll(); repaint(); };
    zoomOutBtn.onClick = [this] { pxPerBeat = jmax (8.0, pxPerBeat / 1.5); updateScroll(); repaint(); };
    exportBtn.onClick = [this] { exportMidi(); };
    selAllBtn.onClick = [this] {
        selected.clear();
        if (auto* c = clip()) for (size_t i = 0; i < c->midi->notes.size(); ++i) selected.push_back ((int) i);
        repaint();
    };
    delBtn.onClick = [this] { deleteSelection(); };
    legatoBtn.setTooltip ("Alarga cada nota seleccionada hasta la siguiente");
    legatoBtn.onClick = [this] { legato(); };

    addAndMakeVisible (bpmLabel);
    addAndMakeVisible (bpm);
    addAndMakeVisible (info);
    bpmLabel.setFont (theme::uiFont (12.0f));
    info.setFont (theme::uiFont (11.0f));
    info.setColour (Label::textColourId, theme::textDim);
    bpm.setRange (40.0, 300.0, 0.5);
    bpm.setValue (session.getState().bpm, dontSendNotification);
    bpm.setTextBoxStyle (Slider::TextBoxLeft, false, 52, 20);
    bpm.setTooltip ("Tempo de la sesion (rejilla de las pistas MIDI)");
    bpm.onValueChange = [this] {
        const double v = bpm.getValue();
        session.modify ("Tempo de la sesion", [v] (SessionState& st) { st.bpm = v; });
    };

    addAndMakeVisible (hScroll);
    addAndMakeVisible (vScroll);
    hScroll.setAutoHide (false);
    vScroll.setAutoHide (false);
    hScroll.addListener (this);
    vScroll.addListener (this);

    if (auto* c = clip())
    {
        viewBeat = jmax (0.0, std::floor (c->start / secPerBeat() / 4.0) * 4.0);
        // centra la vista en las notas del clip
        if (! c->midi->notes.empty())
        {
            int lo = 127, hi = 0;
            for (auto& n : c->midi->notes) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
            topNote = jlimit (20, 127, (lo + hi) / 2 + 14);
        }
        else
            topNote = 79;
    }
    session.addChangeListener (this);
    setSize (1120, 620);
    startTimerHz (30);
}

MidiClipEditor::~MidiClipEditor()
{
    session.removeChangeListener (this);
    if (previewNote && auditionNote >= 0) previewNote (auditionNote, 0);
}

const Clip* MidiClipEditor::clip() const
{
    for (auto& t : session.getState().tracks)
        for (auto& c : t.clips)
            if (c.id == clipId && c.midi != nullptr)
                return &c;
    return nullptr;
}

double MidiClipEditor::gridBeats() const
{
    switch (gridBox.getSelectedId())
    {
        case 1: return 1.0;
        case 2: return 0.5;
        case 3: return 1.0 / 3.0;
        case 4: return 0.25;
        case 5: return 1.0 / 6.0;
        case 6: return 0.125;
        default: return 0.0;
    }
}

double MidiClipEditor::snapBeat (double b) const
{
    const double g = gridBeats();
    return g > 0.0 ? std::round (b / g) * g : b;
}

Rectangle<int> MidiClipEditor::rulerArea() const { return { keysW, toolbarH, getWidth() - keysW - scrollSize, rulerH }; }
Rectangle<int> MidiClipEditor::gridArea() const { return { keysW, toolbarH + rulerH, getWidth() - keysW - scrollSize, getHeight() - toolbarH - rulerH - velH - scrollSize }; }
Rectangle<int> MidiClipEditor::velArea() const { return { keysW, getHeight() - velH - scrollSize, getWidth() - keysW - scrollSize, velH }; }
float MidiClipEditor::beatToX (double b) const { return (float) gridArea().getX() + (float) ((b - viewBeat) * pxPerBeat); }
double MidiClipEditor::xToBeat (float x) const { return viewBeat + (x - (float) gridArea().getX()) / pxPerBeat; }
int MidiClipEditor::noteToY (int note) const { return gridArea().getY() + (topNote - note) * noteH; }
int MidiClipEditor::yToNote (int y) const { return jlimit (0, 127, topNote - (int) std::floor ((double) (y - gridArea().getY()) / noteH)); }
double MidiClipEditor::noteBeat (const Clip& c, const MidiNote& n) const { return (c.start + n.start - c.offset) / secPerBeat(); }

Rectangle<float> MidiClipEditor::noteRect (const Clip& c, const MidiNote& n) const
{
    const float x0 = beatToX (noteBeat (c, n));
    const float w = jmax (3.0f, (float) (n.length / secPerBeat() * pxPerBeat));
    return { x0, (float) noteToY (n.note) + 1.0f, w, (float) noteH - 2.0f };
}

int MidiClipEditor::noteAt (Point<int> p, bool* nearRight) const
{
    auto* c = clip();
    if (c == nullptr) return -1;
    const auto& ns = c->midi->notes;
    for (int i = (int) ns.size() - 1; i >= 0; --i)
    {
        auto r = noteRect (*c, ns[(size_t) i]);
        if (r.expanded (0.0f, 1.0f).contains (p.toFloat()))
        {
            if (nearRight) *nearRight = p.x > r.getRight() - jmin (7.0f, r.getWidth() * 0.4f);
            return i;
        }
    }
    return -1;
}

void MidiClipEditor::apply (const String& action, const std::function<void (Clip&, MidiClipData&)>& fn, bool live)
{
    if (clip() == nullptr) return;
    auto sel = selected;
    const int id = clipId;
    auto body = [id, fn, live, &sel] (SessionState& st) {
        for (auto& t : st.tracks)
            for (auto& c : t.clips)
                if (c.id == id && c.midi != nullptr)
                {
                    auto d = std::make_shared<MidiClipData> (*c.midi);
                    fn (c, *d);
                    for (auto& n : d->notes)
                    {
                        n.start = jmax (c.offset, n.start);
                        n.length = jmax (0.005, n.length);
                        n.note = jlimit (0, 127, n.note);
                        n.velocity = jlimit (1, 127, n.velocity);
                    }
                    if (! live) sortKeeping (*d, sel);
                    // el clip crece si las notas pasan del final
                    double end = 0.0;
                    for (auto& n : d->notes) end = jmax (end, n.start + n.length - c.offset);
                    if (end > c.length) c.length = end;
                    c.midi = d;
                }
    };
    if (live) session.modifyLive (body);
    else session.modify (action, body);
    selected = sel;
}

void MidiClipEditor::addNoteAt (double sec, int note, double len, int vel)
{
    apply ("Agregar nota", [sec, note, len, vel] (Clip& c, MidiClipData& d) {
        MidiNote n;
        n.start = sec - c.start + c.offset;
        n.length = len;
        n.note = note;
        n.velocity = vel;
        d.notes.push_back (n);
    });
}

// ============================================================================
void MidiClipEditor::resized()
{
    auto tb = getLocalBounds().removeFromTop (toolbarH).reduced (4, 4);
    gridBox.setBounds (tb.removeFromLeft (170)); tb.removeFromLeft (6);
    quantBtn.setBounds (tb.removeFromLeft (90)); tb.removeFromLeft (4);
    legatoBtn.setBounds (tb.removeFromLeft (64)); tb.removeFromLeft (4);
    selAllBtn.setBounds (tb.removeFromLeft (50)); tb.removeFromLeft (4);
    delBtn.setBounds (tb.removeFromLeft (60)); tb.removeFromLeft (10);
    zoomOutBtn.setBounds (tb.removeFromLeft (26)); tb.removeFromLeft (2);
    zoomInBtn.setBounds (tb.removeFromLeft (26)); tb.removeFromLeft (10);
    bpmLabel.setBounds (tb.removeFromLeft (46));
    bpm.setBounds (tb.removeFromLeft (110)); tb.removeFromLeft (10);
    exportBtn.setBounds (tb.removeFromRight (120));
    info.setBounds (tb);
    hScroll.setBounds (keysW, getHeight() - scrollSize, getWidth() - keysW - scrollSize, scrollSize);
    vScroll.setBounds (getWidth() - scrollSize, toolbarH + rulerH, scrollSize, gridArea().getHeight());
    updateScroll();
}

void MidiClipEditor::updateScroll()
{
    double endBeat = 64.0;
    if (auto* c = clip()) endBeat = jmax (endBeat, (c->start + c->length) / secPerBeat() + 32.0);
    const double vis = gridArea().getWidth() / pxPerBeat;
    hScroll.setRangeLimits (0.0, jmax (endBeat, viewBeat + vis));
    hScroll.setCurrentRange (viewBeat, vis, dontSendNotification);
    const int visNotes = jmax (1, gridArea().getHeight() / noteH);
    vScroll.setRangeLimits (0.0, 128.0);
    vScroll.setCurrentRange (127 - topNote, visNotes, dontSendNotification);
}

void MidiClipEditor::paint (Graphics& g)
{
    g.fillAll (theme::panel);
    auto* c = clip();
    const auto ga = gridArea(), va = velArea(), ra = rulerArea();
    const double spb = secPerBeat();

    // teclado
    g.setFont (theme::uiFont (10.0f));
    for (int n = topNote; n >= 0 && noteToY (n) < ga.getBottom(); --n)
    {
        const int y = noteToY (n);
        Rectangle<int> key (0, y, keysW, noteH);
        const bool black = isBlack (n);
        g.setColour (n == auditionNote ? theme::wave : black ? Colour (0xff1c1c20) : Colour (0xffe9e6de));
        g.fillRect (key.reduced (0, 0).withTrimmedRight (black ? 18 : 0));
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawHorizontalLine (y + noteH - 1, 0.0f, (float) keysW);
        if (n % 12 == 0)
        {
            g.setColour (Colours::black);
            g.drawText (String (noteNames[n % 12]) + String (n / 12 - 1), key.reduced (3, 0), Justification::centredRight);
        }
        // fondo de la fila
        g.setColour (black ? Colour (0xff15171b) : Colour (0xff1d2026));
        g.fillRect (ga.getX(), y, ga.getWidth(), noteH);
        if (n % 12 == 0)
        {
            g.setColour (Colours::white.withAlpha (0.10f));
            g.drawHorizontalLine (y + noteH - 1, (float) ga.getX(), (float) ga.getRight());
        }
    }

    g.saveState();
    g.reduceClipRegion (ga.getUnion (va).getUnion (ra));
    // region del clip
    if (c != nullptr)
    {
        const float x0 = beatToX (c->start / spb), x1 = beatToX ((c->start + c->length) / spb);
        g.setColour (theme::wave.withAlpha (0.05f));
        g.fillRect (x0, (float) ga.getY(), x1 - x0, (float) ga.getHeight());
        g.setColour (theme::wave.withAlpha (0.55f));
        g.drawVerticalLine ((int) x0, (float) ra.getY(), (float) ga.getBottom());
        g.drawVerticalLine ((int) x1, (float) ra.getY(), (float) ga.getBottom());
    }
    // rejilla y regla
    g.setColour (Colour (0xff111316));
    g.fillRect (ra);
    const double b0 = std::floor (viewBeat), b1 = xToBeat ((float) ga.getRight());
    const double gb = gridBeats();
    if (gb > 0.0 && gb * pxPerBeat >= 6.0)
        for (double b = std::floor (viewBeat / gb) * gb; b < b1; b += gb)
        {
            g.setColour (Colours::white.withAlpha (0.035f));
            g.drawVerticalLine ((int) beatToX (b), (float) ga.getY(), (float) ga.getBottom());
        }
    for (double b = b0; b < b1; b += 1.0)
    {
        const bool bar = std::fmod (b, 4.0) < 0.001;
        const int x = (int) beatToX (b);
        g.setColour (Colours::white.withAlpha (bar ? 0.22f : 0.09f));
        g.drawVerticalLine (x, (float) ga.getY(), (float) va.getBottom());
        if (bar)
        {
            g.setColour (theme::text);
            g.drawText (String ((int) (b / 4.0) + 1), x + 3, ra.getY(), 40, ra.getHeight(), Justification::centredLeft);
        }
    }

    // notas
    if (c != nullptr)
    {
        const auto& ns = c->midi->notes;
        g.setColour (Colour (0xff101215));
        g.fillRect (va);
        for (size_t i = 0; i < ns.size(); ++i)
        {
            const auto& n = ns[i];
            const bool sel = std::find (selected.begin(), selected.end(), (int) i) != selected.end();
            const bool inside = n.start >= c->offset && n.start < c->offset + c->length;
            auto r = noteRect (*c, n);
            const float vel = (float) n.velocity / 127.0f;
            const Colour base = sel ? Colour (0xffffd25a) : Colour::fromHSV (0.38f - 0.38f * vel, 0.75f, 0.95f, 1.0f);
            g.setColour (base.withAlpha (inside ? 1.0f : 0.35f));
            g.fillRoundedRectangle (r, 2.0f);
            g.setColour (Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (r, 2.0f, 1.0f);
            if (r.getWidth() > 26 && noteH >= 11)
            {
                g.setColour (Colours::black.withAlpha (0.75f));
                g.setFont (theme::uiFont (9.0f));
                g.drawText (String (noteNames[n.note % 12]) + String (n.note / 12 - 1), r.reduced (3, 0).toNearestInt(), Justification::centredLeft);
            }
            // barra de velocidad
            const float h = vel * (float) (va.getHeight() - 8);
            g.setColour (base.withAlpha (inside ? 0.9f : 0.3f));
            g.fillRect (r.getX(), (float) va.getBottom() - 4.0f - h, 4.0f, h);
            g.fillEllipse (r.getX() - 2.0f, (float) va.getBottom() - 7.0f - h, 8.0f, 6.0f);
        }
    }
    // cursor de reproduccion
    if (getPlayPosition)
    {
        const double sec = (double) getPlayPosition() / session.getSampleRate();
        const float x = beatToX (sec / spb);
        g.setColour (Colours::white.withAlpha (0.85f));
        g.drawVerticalLine ((int) x, (float) ra.getY(), (float) va.getBottom());
    }
    if (drag == Drag::box)
    {
        g.setColour (theme::wave.withAlpha (0.15f));
        auto br = Rectangle<int> (boxStart, boxEnd);
        g.fillRect (br);
        g.setColour (theme::wave);
        g.drawRect (br);
    }
    g.restoreState();

    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (10.0f));
    g.drawText ("VEL", 0, va.getY(), keysW - 4, va.getHeight(), Justification::centredRight);
    g.setColour (Colours::black);
    g.drawHorizontalLine (va.getY(), 0.0f, (float) getWidth());
    if (c == nullptr)
    {
        g.setColour (theme::text);
        g.drawText ("El clip ya no existe.", ga, Justification::centred);
    }
}

// ============================================================================
void MidiClipEditor::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    auto* c = clip();
    if (c == nullptr) return;
    const auto p = e.getPosition();
    drag = Drag::none;
    if (p.x < keysW && gridArea().getVerticalRange().contains (p.y))
    {
        auditionNote = yToNote (p.y);
        if (previewNote) previewNote (auditionNote, lastVelocity);
        repaint();
        return;
    }
    if (velArea().contains (p))
    {
        drag = Drag::velocity;
        session.beginGesture();
        mouseDrag (e);
        return;
    }
    if (! gridArea().contains (p)) return;

    bool nearRight = false;
    const int hit = noteAt (p, &nearRight);
    if (e.mods.isPopupMenu())
    {
        if (hit >= 0)
        {
            selected = { hit };
            deleteSelection();
        }
        return;
    }
    if (hit < 0)
    {
        if (e.mods.isShiftDown() || e.mods.isCtrlDown())
        {
            drag = Drag::box;
            boxStart = boxEnd = p;
            return;
        }
        // nota nueva en la rejilla (arrastrar = alargarla)
        const double b = gridBeats() > 0.0 ? std::floor (xToBeat ((float) p.x) / gridBeats()) * gridBeats() : xToBeat ((float) p.x);
        const int note = yToNote (p.y);
        const double len = (gridBeats() > 0.0 ? jmax (gridBeats(), lastLengthBeats) : lastLengthBeats) * secPerBeat();
        session.beginGesture();
        const double sec = b * secPerBeat();
        const int vel = lastVelocity;
        apply ({}, [sec, note, len, vel] (Clip& cc, MidiClipData& d) {
            MidiNote n;
            n.start = sec - cc.start + cc.offset;
            n.length = len;
            n.note = note;
            n.velocity = vel;
            d.notes.push_back (n);
        }, true);
        if (auto* c2 = clip()) selected = { (int) c2->midi->notes.size() - 1 };
        if (previewNote) { previewNote (note, lastVelocity); auditionNote = note; }
        drag = Drag::resize;
    }
    else
    {
        if (std::find (selected.begin(), selected.end(), hit) == selected.end())
        {
            if (! e.mods.isShiftDown()) selected.clear();
            selected.push_back (hit);
        }
        const auto& n = c->midi->notes[(size_t) hit];
        lastVelocity = n.velocity;
        lastLengthBeats = n.length / secPerBeat();
        if (previewNote) { previewNote (n.note, n.velocity); auditionNote = n.note; }
        session.beginGesture();
        drag = nearRight ? Drag::resize : Drag::move;
    }
    if (auto* c2 = clip()) dragStartNotes = c2->midi->notes;
    dragBeat0 = xToBeat ((float) p.x);
    dragNote0 = yToNote (p.y);
    repaint();
}

void MidiClipEditor::mouseDrag (const MouseEvent& e)
{
    const auto p = e.getPosition();
    switch (drag)
    {
        case Drag::box:
        {
            boxEnd = p;
            selected.clear();
            if (auto* c = clip())
            {
                const auto br = Rectangle<int> (boxStart, boxEnd).toFloat();
                for (size_t i = 0; i < c->midi->notes.size(); ++i)
                    if (br.intersects (noteRect (*c, c->midi->notes[i]))) selected.push_back ((int) i);
            }
            repaint();
            break;
        }
        case Drag::move:
        {
            const double dBeat = gridBeats() > 0.0 ? snapBeat (xToBeat ((float) p.x) - dragBeat0) : xToBeat ((float) p.x) - dragBeat0;
            const int dNote = yToNote (p.y) - dragNote0;
            const double dSec = dBeat * secPerBeat();
            const auto start = dragStartNotes;
            const auto sel = selected;
            apply ({}, [start, sel, dSec, dNote] (Clip&, MidiClipData& d) {
                if (start.size() != d.notes.size()) return;
                for (int i : sel)
                {
                    d.notes[(size_t) i].start = start[(size_t) i].start + dSec;
                    d.notes[(size_t) i].note = start[(size_t) i].note + dNote;
                }
            }, true);
            if (dNote != 0 && previewNote && ! sel.empty() && auditionNote >= 0)
            {
                const int nn = jlimit (0, 127, start[(size_t) sel.front()].note + dNote);
                if (nn != auditionNote) { previewNote (auditionNote, 0); auditionNote = nn; previewNote (nn, lastVelocity); }
            }
            break;
        }
        case Drag::resize:
        {
            const double dBeat = xToBeat ((float) p.x) - dragBeat0;
            const double dSec = (gridBeats() > 0.0 ? snapBeat (dBeat) : dBeat) * secPerBeat();
            const auto start = dragStartNotes;
            const auto sel = selected;
            const double minLen = (gridBeats() > 0.0 ? gridBeats() : 0.05) * secPerBeat();
            double newLenBeats = lastLengthBeats;
            apply ({}, [start, sel, dSec, minLen, &newLenBeats, this] (Clip&, MidiClipData& d) {
                for (int i : sel)
                {
                    const double base = i < (int) start.size() ? start[(size_t) i].length : d.notes[(size_t) i].length;
                    d.notes[(size_t) i].length = jmax (minLen, base + dSec);
                    newLenBeats = d.notes[(size_t) i].length / secPerBeat();
                }
            }, true);
            lastLengthBeats = newLenBeats;
            break;
        }
        case Drag::velocity:
        {
            auto* c = clip();
            if (c == nullptr) break;
            const auto va = velArea();
            const int v = jlimit (1, 127, roundToInt ((float) (va.getBottom() - 4 - p.y) / (float) (va.getHeight() - 8) * 127.0f));
            // la nota bajo el raton (o las seleccionadas que esten bajo el raton)
            std::vector<int> targets;
            for (size_t i = 0; i < c->midi->notes.size(); ++i)
            {
                auto r = noteRect (*c, c->midi->notes[i]);
                if (p.x >= r.getX() - 3 && p.x <= r.getX() + jmax (6.0f, jmin (r.getWidth(), 14.0f))) targets.push_back ((int) i);
            }
            if (targets.empty()) break;
            lastVelocity = v;
            apply ({}, [targets, v] (Clip&, MidiClipData& d) { for (int i : targets) d.notes[(size_t) i].velocity = v; }, true);
            break;
        }
        case Drag::none: break;
    }
}

void MidiClipEditor::mouseUp (const MouseEvent&)
{
    if (previewNote && auditionNote >= 0) previewNote (auditionNote, 0);
    auditionNote = -1;
    switch (drag)
    {
        case Drag::move: case Drag::resize: case Drag::velocity:
        {
            // ordena y deja un solo paso de deshacer
            auto sel = selected;
            session.modifyLive ([id = clipId, &sel] (SessionState& st) {
                for (auto& t : st.tracks) for (auto& c : t.clips)
                    if (c.id == id && c.midi != nullptr) { auto d = std::make_shared<MidiClipData> (*c.midi); sortKeeping (*d, sel); c.midi = d; }
            });
            selected = sel;
            session.commitGesture (drag == Drag::velocity ? "Velocidad de notas" : drag == Drag::move ? "Mover notas" : "Duracion de notas");
            break;
        }
        default: break;
    }
    drag = Drag::none;
    repaint();
}

void MidiClipEditor::mouseMove (const MouseEvent& e)
{
    bool nearRight = false;
    const int hit = gridArea().contains (e.getPosition()) ? noteAt (e.getPosition(), &nearRight) : -1;
    setMouseCursor (hit >= 0 ? (nearRight ? MouseCursor::LeftRightResizeCursor : MouseCursor::DraggingHandCursor)
                             : gridArea().contains (e.getPosition()) ? MouseCursor::CrosshairCursor : MouseCursor::NormalCursor);
    if (auto* c = clip(); c != nullptr && gridArea().contains (e.getPosition()))
    {
        const int n = yToNote (e.y);
        const double b = xToBeat ((float) e.x);
        info.setText (String (noteNames[n % 12]) + String (n / 12 - 1) + "   compas " + String ((int) (b / 4.0) + 1) + "." + String ((int) std::fmod (b, 4.0) + 1)
                          + "   " + String ((int) c->midi->notes.size()) + " notas",
                      dontSendNotification);
    }
}

void MidiClipEditor::mouseDoubleClick (const MouseEvent& e)
{
    const int hit = noteAt (e.getPosition());
    if (hit >= 0)
    {
        selected = { hit };
        deleteSelection();
    }
}

void MidiClipEditor::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown())
    {
        const double anchor = xToBeat ((float) e.x);
        pxPerBeat = jlimit (8.0, 800.0, pxPerBeat * std::pow (2.0, w.deltaY * 2.0));
        viewBeat = jmax (0.0, anchor - (e.x - gridArea().getX()) / pxPerBeat);
    }
    else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        viewBeat = jmax (0.0, viewBeat - d * gridArea().getWidth() / pxPerBeat * 0.5);
    }
    else
        topNote = jlimit (12, 127, topNote + (w.deltaY > 0 ? 3 : -3));
    updateScroll();
    repaint();
}

bool MidiClipEditor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { deleteSelection(); return true; }
    if (k == KeyPress ('a', ModifierKeys::ctrlModifier, 0)) { selAllBtn.triggerClick(); return true; }
    if (k == KeyPress ('q', 0, 0)) { quantizeSelection(); return true; }
    if (k == KeyPress ('z', ModifierKeys::ctrlModifier, 0)) { session.getUndoManager().undo(); return true; }
    if (k == KeyPress::upKey || k == KeyPress::downKey)
    {
        const int d = (k == KeyPress::upKey ? 1 : -1) * (k.getModifiers().isShiftDown() ? 12 : 1);
        const auto sel = selected;
        apply ("Transponer notas", [sel, d] (Clip&, MidiClipData& dd) { for (int i : sel) dd.notes[(size_t) i].note += d; });
        return true;
    }
    return false;
}

void MidiClipEditor::quantizeSelection()
{
    auto* c = clip();
    if (c == nullptr) return;
    seq::TimingCorrect tc;
    if (getTimingCorrect) tc = getTimingCorrect();
    if (tc.division == seq::Division::off) tc.division = seq::Division::q16;
    const double bpmV = session.getState().bpm;
    const auto sel = selected;
    apply ("Cuantizar notas", [tc, bpmV, sel] (Clip& cc, MidiClipData& d) {
        const double spt = midiclip::secondsPerTick (bpmV);
        const double clipZero = cc.start - cc.offset;   // tiempo de sesion del inicio del material
        for (size_t i = 0; i < d.notes.size(); ++i)
        {
            if (! sel.empty() && std::find (sel.begin(), sel.end(), (int) i) == sel.end()) continue;
            auto& n = d.notes[i];
            const auto tick = (int64) std::llround ((clipZero + n.start) / spt);
            n.start = (double) tc.apply (tick) * spt - clipZero;
        }
    });
    info.setText ("Cuantizado a " + seq::divisionName (tc.division) + (tc.swing > 50 ? "  swing " + String (tc.swing) + "%" : String())
                      + (tc.strength < 100 ? "  fuerza " + String (tc.strength) + "%" : String()), dontSendNotification);
}

void MidiClipEditor::deleteSelection()
{
    if (selected.empty()) return;
    auto sel = selected;
    std::sort (sel.rbegin(), sel.rend());
    selected.clear();
    apply ("Borrar notas", [sel] (Clip&, MidiClipData& d) {
        for (int i : sel) if (isPositiveAndBelow (i, (int) d.notes.size())) d.notes.erase (d.notes.begin() + i);
    });
    selected.clear();
    repaint();
}

void MidiClipEditor::legato()
{
    const auto sel = selected;
    apply ("Legato", [sel] (Clip&, MidiClipData& d) {
        for (size_t i = 0; i < d.notes.size(); ++i)
        {
            if (! sel.empty() && std::find (sel.begin(), sel.end(), (int) i) == sel.end()) continue;
            for (size_t j = i + 1; j < d.notes.size(); ++j)
                if (d.notes[j].start > d.notes[i].start + 1.0e-6) { d.notes[i].length = d.notes[j].start - d.notes[i].start; break; }
        }
    });
}

void MidiClipEditor::exportMidi()
{
    auto* c = clip();
    if (c == nullptr) return;
    chooser = std::make_unique<FileChooser> ("Exportar clip MIDI", File::getSpecialLocation (File::userDocumentsDirectory)
                                                                       .getChildFile ((c->midi->name.isNotEmpty() ? c->midi->name : String ("clip")) + ".mid"), "*.mid");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc) {
        auto f = fc.getResult();
        auto* cc = clip();
        if (f == File() || cc == nullptr) return;
        MidiClipData part;
        for (auto n : cc->midi->notes)
            if (n.start >= cc->offset && n.start < cc->offset + cc->length) { n.start -= cc->offset; part.notes.push_back (n); }
        const bool ok = midiclip::toMidiFile (part, session.getState().bpm, f.withFileExtension ("mid"));
        info.setText (ok ? "Exportado: " + f.getFileName() : "No se pudo escribir " + f.getFileName(), dontSendNotification);
    });
}

void MidiClipEditor::changeListenerCallback (ChangeBroadcaster*)
{
    if (std::abs (bpm.getValue() - session.getState().bpm) > 0.01) bpm.setValue (session.getState().bpm, dontSendNotification);
    if (auto* c = clip())
        selected.erase (std::remove_if (selected.begin(), selected.end(), [c] (int i) { return i >= (int) c->midi->notes.size(); }), selected.end());
    updateScroll();
    repaint();
}

void MidiClipEditor::scrollBarMoved (ScrollBar* sb, double v)
{
    if (sb == &hScroll) viewBeat = v;
    else topNote = 127 - (int) v;
    repaint();
}

void MidiClipEditor::timerCallback()
{
    if (! getPlayPosition) return;
    const auto p = getPlayPosition();
    if (p == lastPlay) return;
    lastPlay = p;
    // sigue la reproduccion si sale de la vista
    if (isPlaying && isPlaying())
    {
        const double b = (double) p / session.getSampleRate() / secPerBeat();
        const double vis = gridArea().getWidth() / pxPerBeat;
        if (b > viewBeat + vis * 0.95 || b < viewBeat) { viewBeat = jmax (0.0, b - vis * 0.1); updateScroll(); }
    }
    repaint (keysW, toolbarH, getWidth() - keysW, getHeight() - toolbarH);
}
}
