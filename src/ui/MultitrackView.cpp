#include "ui/MultitrackView.h"
#include "ui/WaveformView.h"
#include "app/CommandIDs.h"

namespace syntri
{
using namespace juce;

// ============================================================================
// TrackHeader
// ============================================================================
TrackHeader::TrackHeader (MultitrackView& o, int i) : index (i), owner (o)
{
    addAndMakeVisible (name);
    name.setEditable (false, true, false);
    name.setFont (theme::uiFont (13.0f, true));
    name.setColour (Label::textColourId, theme::text);
    name.onTextChange = [this] {
        const auto txt = name.getText();
        owner.trackChanged (index, [txt] (Track& t) { t.name = txt; }, "Renombrar pista", false);
    };

    for (auto* b : { &muteBtn, &soloBtn, &armBtn, &fxBtn })
    {
        addAndMakeVisible (b);
        b->setClickingTogglesState (b != &fxBtn);
    }
    muteBtn.setTooltip ("Silenciar pista");
    soloBtn.setTooltip ("Solo");
    armBtn.setTooltip ("Armar para grabacion");
    fxBtn.setTooltip ("Rack de efectos (VST/VST3) de la pista");
    muteBtn.setColour (TextButton::textColourOnId, theme::meterYellow);
    soloBtn.setColour (TextButton::textColourOnId, theme::wave);
    armBtn.setColour (TextButton::textColourOnId, theme::meterRed);
    muteBtn.onClick = [this] { const bool v = muteBtn.getToggleState(); owner.trackChanged (index, [v] (Track& t) { t.mute = v; }, "Silenciar pista", false); };
    soloBtn.onClick = [this] { const bool v = soloBtn.getToggleState(); owner.trackChanged (index, [v] (Track& t) { t.solo = v; }, "Solo", false); };
    armBtn.onClick = [this] { const bool v = armBtn.getToggleState(); owner.trackChanged (index, [v] (Track& t) { t.armed = v; }, "Armar pista", false); };
    fxBtn.onClick = [this] { if (owner.onOpenRack) owner.onOpenRack (index); };

    for (auto* s : { &vol, &pan })
    {
        addAndMakeVisible (s);
        s->setPopupDisplayEnabled (true, true, nullptr);
    }
    vol.setRange (-60.0, 12.0, 0.1);
    vol.setSkewFactorFromMidPoint (-12.0);
    vol.setTextValueSuffix (" dB");
    vol.setDoubleClickReturnValue (true, 0.0);
    vol.setTooltip ("Volumen de la pista");
    pan.setRange (-100.0, 100.0, 1.0);
    pan.setDoubleClickReturnValue (true, 0.0);
    pan.setTooltip ("Paneo de la pista (I/D)");
    vol.onValueChange = [this] { const float v = (float) vol.getValue(); owner.trackChanged (index, [v] (Track& t) { t.volumeDb = v; }, {}, true); };
    pan.onValueChange = [this] { const float v = (float) pan.getValue() / 100.0f; owner.trackChanged (index, [v] (Track& t) { t.pan = v; }, {}, true); };
    vol.onDragStart = [this] { owner.getSession().beginGesture(); };
    pan.onDragStart = [this] { owner.getSession().beginGesture(); };
    vol.onDragEnd = [this] { owner.endTrackGesture ("Volumen de pista"); };
    pan.onDragEnd = [this] { owner.endTrackGesture ("Paneo de pista"); };

    addAndMakeVisible (output);
    addAndMakeVisible (input);
    output.setTooltip ("Salida: maestro o bus auxiliar");
    input.setTooltip ("Entrada de grabacion");
    output.onChange = [this] { const int o = output.getSelectedItemIndex(); owner.trackChanged (index, [o] (Track& t) { t.output = o; }, "Salida de pista", false); };
    input.onChange = [this] {
        const int sel = input.getSelectedItemIndex();
        const int numIns = jmax (1, lastInputs);
        // 0..numIns-1 = mono n; despues pares estereo
        const int code = sel < numIns ? -(sel + 1) : sel - numIns;
        owner.trackChanged (index, [code] (Track& t) { t.inputPair = code; }, "Entrada de pista", false);
    };
}

void TrackHeader::refresh (const Track& t, int numBuses, int numInputs)
{
    if (! name.isBeingEdited())
        name.setText (t.name, dontSendNotification);
    muteBtn.setToggleState (t.mute, dontSendNotification);
    soloBtn.setToggleState (t.solo, dontSendNotification);
    armBtn.setToggleState (t.armed, dontSendNotification);
    if (! vol.isMouseButtonDown())
        vol.setValue (t.volumeDb, dontSendNotification);
    if (! pan.isMouseButtonDown())
        pan.setValue (t.pan * 100.0, dontSendNotification);
    fxBtn.setColour (TextButton::textColourOffId, t.pluginState.isNotEmpty() ? theme::wave : theme::text);
    if (t.midi != isMidi)
    {
        isMidi = t.midi;
        fxBtn.setButtonText (isMidi ? "INST" : "FX");
        fxBtn.setTooltip (isMidi ? "Instrumento (VSTi o sinte nativo) y efectos VST3 / nativos de la pista MIDI" : "Rack de efectos (VST/VST3) de la pista");
        armBtn.setTooltip (isMidi ? "Armar: lo que toques en el controlador USB se graba como notas" : "Armar para grabacion");
        resized();
    }

    if (numBuses != lastBuses)
    {
        lastBuses = numBuses;
        output.clear (dontSendNotification);
        output.addItem ("Maestro", 1);
        for (int b = 0; b < numBuses; ++b)
            output.addItem ("Bus " + String (b + 1), b + 2);
    }
    output.setSelectedItemIndex (jlimit (0, numBuses, t.output), dontSendNotification);

    numInputs = jmax (1, numInputs);
    const auto names = owner.getInputNames ? owner.getInputNames() : StringArray();
    const auto joined = names.joinIntoString ("|");
    if (numInputs != lastInputs || joined != lastInputNames)
    {
        lastInputs = numInputs;
        lastInputNames = joined;
        input.clear (dontSendNotification);
        auto nm = [&names] (int i) { return i < names.size() ? names[i] : "Ent. " + String (i + 1); };
        int id = 1;
        for (int i = 0; i < numInputs; ++i)
            input.addItem (nm (i) + " (mono)", id++);
        for (int i = 0; i + 1 < numInputs; i += 2)
            input.addItem (nm (i) + " + " + nm (i + 1) + " (estereo)", id++);
    }
    const int sel = t.inputPair < 0 ? jmin (numInputs - 1, -t.inputPair - 1) : numInputs + jmin (t.inputPair, jmax (0, numInputs / 2 - 1));
    input.setSelectedItemIndex (sel, dontSendNotification);
    repaint();
}

void TrackHeader::decayPeak()
{
    const float p = peak;
    peak = 0.0f;
    shownPeak = p > shownPeak ? p : shownPeak * 0.85f;
    repaint (getWidth() - 8, 0, 8, getHeight());
}

void TrackHeader::mouseDown (const MouseEvent&) { owner.selectTrack (index); }

void TrackHeader::paint (Graphics& g)
{
    auto r = getLocalBounds();
    const auto& tracks = owner.getSession().getState().tracks;
    const bool sel = owner.getSession().selectedTrack == index;
    g.setGradientFill (ColourGradient::vertical (sel ? theme::panel.interpolatedWith (theme::wave, 0.22f) : theme::panelLight.interpolatedWith (theme::panel, 0.55f), 0.0f, theme::panel, (float) getHeight()));
    g.fillRect (r);
    g.setColour (sel ? theme::wave : theme::background);
    if (sel) g.drawRect (r); else g.fillRect (r.withTop (r.getBottom() - 1));
    if (isPositiveAndBelow (index, (int) tracks.size()))
    {
        g.setColour (Colour (tracks[(size_t) index].colour));
        g.fillRoundedRectangle (3.0f, 5.0f, 4.0f, (float) getHeight() - 10.0f, 2.0f);
    }
    // medidor de pico
    auto m = r.removeFromRight (8).reduced (1, 3);
    g.setColour (theme::lcdBg);
    g.fillRect (m);
    const float db = Decibels::gainToDecibels (shownPeak, -60.0f);
    const int h = (int) ((db + 60.0f) / 60.0f * m.getHeight());
    ColourGradient mg = ColourGradient::vertical (theme::hot, (float) m.getY(), theme::green, (float) m.getBottom());
    mg.addColour (0.2, theme::amber); mg.addColour (0.45, theme::green);
    g.setGradientFill (mg);
    g.fillRect (m.getX(), m.getBottom() - h, m.getWidth(), h);
    if (isMidi && output.isVisible())
    {
        auto tag = output.getBounds().translated (0, 18);
        g.setColour (Colour (0xff2a1f3a));
        g.fillRoundedRectangle (tag.toFloat(), 3.0f);
        g.setColour (Colour (0xffc9a6ff));
        g.setFont (theme::uiFont (10.5f, true));
        g.drawText (String (CharPointer_UTF8 ("\xe2\x99\xaa MIDI  \xc2\xb7  teclado USB")), tag.reduced (4, 0), Justification::centredLeft);
    }
}

void TrackHeader::resized()
{
    auto r = getLocalBounds().reduced (8, 3).withTrimmedRight (8);
    auto row1 = r.removeFromTop (20);
    fxBtn.setBounds (row1.removeFromRight (isMidi ? 38 : 28));
    row1.removeFromRight (2);
    armBtn.setBounds (row1.removeFromRight (22));
    soloBtn.setBounds (row1.removeFromRight (22));
    muteBtn.setBounds (row1.removeFromRight (22));
    name.setBounds (row1);
    r.removeFromTop (2);
    if (r.getHeight() >= 44)
    {
        auto row2 = r.removeFromTop (34);
        vol.setBounds (row2.removeFromLeft (34));
        pan.setBounds (row2.removeFromLeft (34));
        row2.removeFromLeft (4);
        auto combos = row2;
        output.setBounds (combos.removeFromTop (16));
        combos.removeFromTop (2);
        input.setBounds (combos.removeFromTop (16));
        for (auto* c : { (Component*) &vol, (Component*) &pan, (Component*) &output, (Component*) &input })
            c->setVisible (true);
        input.setVisible (! isMidi);   // las pistas MIDI reciben del controlador
    }
    else
    {
        for (auto* c : { (Component*) &vol, (Component*) &pan, (Component*) &output, (Component*) &input })
            c->setVisible (false);
    }
}

// ============================================================================
// MultitrackView
// ============================================================================
MultitrackView::MultitrackView (Session& s, AudioFormatManager& fm, ApplicationCommandManager& cm)
    : session (s), formats (fm), commands (cm)
{
    addAndMakeVisible (hScroll);
    addAndMakeVisible (vScroll);
    hScroll.addListener (this);
    vScroll.addListener (this);
    hScroll.setAutoHide (false);
    vScroll.setAutoHide (false);

    for (auto* b : { &volEnvBtn, &panEnvBtn, &editEnvBtn, &addTrackBtn, &addMidiBtn, &addBusBtn, &busMixBtn, &insertBtn, &mixdownBtn, &autoBtn })
        addAndMakeVisible (b);
    addMidiBtn.setTooltip ("Nueva pista MIDI con instrumento (VST3 o sinte nativo de XStudio): toca, dibuja y graba notas");
    addMidiBtn.setColour (TextButton::buttonColourId, Colour (0xff6a3aa8));
    mixdownBtn.setColour (TextButton::buttonColourId, Colour (0xff8a5a12));
    addMidiBtn.onClick = [this] { if (onAddMidiTrack) onAddMidiTrack(); };
    autoBtn.setTooltip ("Muestra y edita los carriles de automatizacion de las pistas (clic = punto, arrastrar = mover, clic derecho = borrar)");
    autoBtn.onClick = [this] { showAutoMenu(); };
    for (auto* b : { &volEnvBtn, &panEnvBtn, &editEnvBtn })
        b->setClickingTogglesState (true);
    volEnvBtn.setToggleState (showVolume, dontSendNotification);
    panEnvBtn.setToggleState (showPan, dontSendNotification);
    volEnvBtn.onClick = [this] { showVolume = volEnvBtn.getToggleState(); repaint(); };
    panEnvBtn.onClick = [this] { showPan = panEnvBtn.getToggleState(); repaint(); };
    editEnvBtn.onClick = [this] { editEnvelopes = editEnvBtn.getToggleState(); if (editEnvelopes && ! showVolume && ! showPan) volEnvBtn.triggerClick(); repaint(); };
    editEnvBtn.setTooltip ("Clic en la linea = nuevo nodo, arrastrar = mover, clic derecho = borrar");
    addTrackBtn.onClick = [this] { commands.invokeDirectly (cmd::mtAddTrack, true); };
    addBusBtn.onClick = [this] { commands.invokeDirectly (cmd::mtAddBus, true); };
    busMixBtn.onClick = [this] { commands.invokeDirectly (cmd::mtBusMixer, true); };
    insertBtn.onClick = [this] { commands.invokeDirectly (cmd::mtInsertAudio, true); };
    mixdownBtn.onClick = [this] { commands.invokeDirectly (cmd::mtMixdown, true); };

    addAndMakeVisible (masterLabel);
    addAndMakeVisible (masterVol);
    masterLabel.setFont (theme::uiFont (12.0f));
    masterVol.setRange (-60.0, 12.0, 0.1);
    masterVol.setSkewFactorFromMidPoint (-12.0);
    masterVol.setTextValueSuffix (" dB");
    masterVol.setTextBoxStyle (Slider::TextBoxRight, false, 70, 18);
    masterVol.setDoubleClickReturnValue (true, 0.0);
    masterVol.onDragStart = [this] { session.beginGesture(); };
    masterVol.onValueChange = [this] { const float v = (float) masterVol.getValue(); session.modifyLive ([v] (SessionState& st) { st.masterDb = v; }); };
    masterVol.onDragEnd = [this] { session.commitGesture ("Volumen maestro"); };

    session.addChangeListener (this);
    startTimerHz (30);
    changeListenerCallback (&session);
}

MultitrackView::~MultitrackView()
{
    session.removeChangeListener (this);
}

Rectangle<int> MultitrackView::rulerArea() const { return { headerW, toolbarH, getWidth() - headerW - scrollSize, rulerH }; }
Rectangle<int> MultitrackView::lanesArea() const { return { headerW, toolbarH + rulerH, getWidth() - headerW - scrollSize, getHeight() - toolbarH - rulerH - scrollSize }; }
Rectangle<int> MultitrackView::laneRect (int t) const { auto a = lanesArea(); return { a.getX(), a.getY() + t * trackH - scrollY, a.getWidth(), trackH }; }
double MultitrackView::xToTime (float x) const { return viewStart + (x - (float) lanesArea().getX()) / pps; }
float MultitrackView::timeToX (double t) const { return (float) lanesArea().getX() + (float) ((t - viewStart) * pps); }
double MultitrackView::getViewEnd() const { return viewStart + lanesArea().getWidth() / pps; }

int MultitrackView::trackAtY (int y) const
{
    const int t = (y - lanesArea().getY() + scrollY) / trackH;
    return y < lanesArea().getY() ? -1 : jlimit (-1, (int) session.getState().tracks.size() - 1, t);
}

Rectangle<float> MultitrackView::clipRect (int track, const Clip& c) const
{
    auto lane = laneRect (track).toFloat();
    return { timeToX (c.start), lane.getY() + 1.0f, (float) (c.length * pps), lane.getHeight() - 2.0f };
}

int MultitrackView::clipIndexAt (int track, double t) const
{
    if (! isPositiveAndBelow (track, (int) session.getState().tracks.size()))
        return -1;
    const auto& clips = session.getState().tracks[(size_t) track].clips;
    for (int i = (int) clips.size() - 1; i >= 0; --i)
        if (t >= clips[(size_t) i].start && t < clips[(size_t) i].end())
            return i;
    return -1;
}

Clip* MultitrackView::findClip (int id, int* trackOut)
{
    auto& st = const_cast<SessionState&> (session.getState());
    for (size_t t = 0; t < st.tracks.size(); ++t)
        for (auto& c : st.tracks[t].clips)
            if (c.id == id)
            {
                if (trackOut) *trackOut = (int) t;
                return &c;
            }
    return nullptr;
}

double MultitrackView::snap (double t, int ignoreId) const
{
    const double tol = 8.0 / pps;
    double best = t, bestD = tol;
    auto consider = [&] (double cand) { if (std::abs (cand - t) < bestD) { bestD = std::abs (cand - t); best = cand; } };
    consider (0.0);
    consider (session.cursor);
    for (auto& tr : session.getState().tracks)
        for (auto& c : tr.clips)
            if (c.id != ignoreId)
            {
                consider (c.start);
                consider (c.end());
            }
    return best;
}

// ============================================================================
void MultitrackView::zoomIn()  { const double c = (viewStart + getViewEnd()) * 0.5; pps = jmin (20000.0, pps * 2.0); viewStart = jmax (0.0, c - lanesArea().getWidth() / pps * 0.5); updateScrollBars(); repaint(); }
void MultitrackView::zoomOut() { const double c = (viewStart + getViewEnd()) * 0.5; pps = jmax (0.5, pps / 2.0); viewStart = jmax (0.0, c - lanesArea().getWidth() / pps * 0.5); updateScrollBars(); repaint(); }

void MultitrackView::zoomFull()
{
    const double len = jmax (10.0, session.getLengthSeconds() * 1.05);
    pps = jmax (0.5, lanesArea().getWidth() / len);
    viewStart = 0.0;
    updateScrollBars();
    repaint();
}

void MultitrackView::zoomToSelection()
{
    if (! session.hasTimeSelection())
        return;
    pps = lanesArea().getWidth() / (session.selEnd - session.selStart);
    viewStart = session.selStart;
    updateScrollBars();
    repaint();
}

void MultitrackView::updateScrollBars()
{
    const double total = jmax (getViewEnd(), jmax (60.0, session.getLengthSeconds() + 30.0));
    hScroll.setRangeLimits (0.0, total, dontSendNotification);
    hScroll.setCurrentRange (viewStart, lanesArea().getWidth() / pps, dontSendNotification);
    const int contentH = (int) session.getState().tracks.size() * trackH;
    scrollY = jlimit (0, jmax (0, contentH - lanesArea().getHeight()), scrollY);
    vScroll.setRangeLimits (0.0, jmax (contentH, lanesArea().getHeight()), dontSendNotification);
    vScroll.setCurrentRange (scrollY, lanesArea().getHeight(), dontSendNotification);
}

void MultitrackView::scrollBarMoved (ScrollBar* sb, double v)
{
    if (sb == &hScroll)
        viewStart = jmax (0.0, v);
    else
    {
        scrollY = (int) v;
        layoutHeaders();
    }
    repaint();
}

void MultitrackView::layoutHeaders()
{
    auto lanes = lanesArea();
    for (auto* h : headers)
    {
        const int y = lanes.getY() + h->index * trackH - scrollY;
        const bool visible = y + trackH > lanes.getY() && y < lanes.getBottom();
        h->setVisible (visible);
        if (visible)
            h->setBounds (0, y, headerW, trackH);
    }
}

void MultitrackView::resized()
{
    auto r = getLocalBounds();
    auto tb = r.removeFromTop (toolbarH).reduced (4, 3);
    for (auto* b : { &volEnvBtn, &panEnvBtn, &editEnvBtn })
    {
        b->setBounds (tb.removeFromLeft (b == &editEnvBtn ? 130 : 100));
        tb.removeFromLeft (2);
    }
    tb.removeFromLeft (10);
    for (auto* b : { &addTrackBtn, &addMidiBtn, &addBusBtn, &busMixBtn, &insertBtn, &mixdownBtn })
    {
        b->setBounds (tb.removeFromLeft (b == &insertBtn || b == &mixdownBtn ? 120 : b == &addMidiBtn ? 62 : 70));
        tb.removeFromLeft (2);
    }
    masterVol.setBounds (tb.removeFromRight (200));
    masterLabel.setBounds (tb.removeFromRight (56));
    tb.removeFromRight (6);
    autoBtn.setBounds (tb.removeFromRight (jmin (190, jmax (120, tb.getWidth()))));

    hScroll.setBounds (headerW, getHeight() - scrollSize, getWidth() - headerW - scrollSize, scrollSize);
    vScroll.setBounds (getWidth() - scrollSize, toolbarH + rulerH, scrollSize, getHeight() - toolbarH - rulerH - scrollSize);
    updateScrollBars();
    layoutHeaders();
}

void MultitrackView::changeListenerCallback (ChangeBroadcaster*)
{
    const auto& st = session.getState();
    while (headers.size() < (int) st.tracks.size())
        addAndMakeVisible (headers.add (new TrackHeader (*this, headers.size())));
    while (headers.size() > (int) st.tracks.size())
        headers.removeLast();
    const int numIns = getNumInputs ? getNumInputs() : 2;
    for (int i = 0; i < headers.size(); ++i)
        headers[i]->refresh (st.tracks[(size_t) i], (int) st.buses.size(), numIns);
    if (! masterVol.isMouseButtonDown())
        masterVol.setValue (st.masterDb, dontSendNotification);
    updateScrollBars();
    layoutHeaders();
    repaint();
}

void MultitrackView::timerCallback()
{
    if (liveTake && liveTake (nullptr, 0, {}, 0) > 0) repaint (lanesArea());
    const bool playing = isPlaying && isPlaying();
    for (auto* h : headers)
    {
        if (playing)
            h->setPeak (session.getTrackPeak (h->index));
        if (h->isVisible())
            h->decayPeak();
    }
    const int64 pos = playing && getPlayPosition ? getPlayPosition() : -1;
    if (pos != lastPlayPos)
    {
        if (pos >= 0)
        {
            const double t = (double) pos / session.getSampleRate();
            if (t > getViewEnd() || t < viewStart)
            {
                viewStart = t;
                updateScrollBars();
                repaint();
            }
        }
        auto lanes = lanesArea();
        for (auto p : { lastPlayPos, pos })
            if (p >= 0)
                repaint ((int) timeToX ((double) p / session.getSampleRate()) - 2, rulerArea().getY(), 5, lanes.getBottom());
        lastPlayPos = pos;
    }
}

// ============================================================================
// Dibujo
// ============================================================================
void MultitrackView::paint (Graphics& g)
{
    g.fillAll (theme::background);
    theme::drawPanelTop (g, { 0, 0, getWidth(), toolbarH });
    auto lanes = lanesArea();
    auto ruler = rulerArea();

    // Regla de tiempo
    g.setColour (theme::panel);
    g.fillRect (ruler);
    theme::drawBevel (g, ruler, false);
    static const double steps[] = { 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600 };
    double step = 600;
    for (double s : steps)
        if (s * pps >= 80.0) { step = s; break; }
    g.setFont (theme::monoFont (11.0f));
    for (double t = std::floor (viewStart / step) * step; t <= getViewEnd(); t += step)
    {
        const float x = timeToX (t);
        if (x < (float) ruler.getX()) continue;
        g.setColour (theme::text);
        g.drawVerticalLine ((int) x, (float) ruler.getBottom() - 8, (float) ruler.getBottom());
        g.drawText (WaveformView::formatTime (t, step < 1.0), (int) x + 3, ruler.getY() + 1, 90, 12, Justification::centredLeft);
    }

    // Pistas
    g.saveState();
    g.reduceClipRegion (lanes);
    g.setColour (theme::waveBg);
    g.fillRect (lanes);
    const auto& st = session.getState();
    for (int t = 0; t < (int) st.tracks.size(); ++t)
    {
        auto lane = laneRect (t);
        if (lane.getBottom() < lanes.getY() || lane.getY() > lanes.getBottom())
            continue;
        if (t == session.selectedTrack)
        {
            g.setColour (Colours::white.withAlpha (0.04f));
            g.fillRect (lane);
        }
        g.setColour (theme::grid);
        for (double tt = std::floor (viewStart / step) * step; tt <= getViewEnd(); tt += step)
            g.drawVerticalLine ((int) timeToX (tt), (float) lane.getY(), (float) lane.getBottom());
        g.setColour (theme::gridStrong);
        g.drawHorizontalLine (lane.getBottom() - 1, (float) lane.getX(), (float) lane.getRight());
        for (auto& c : st.tracks[(size_t) t].clips)
        {
            auto cr = clipRect (t, c);
            if (cr.getRight() < (float) lanes.getX() || cr.getX() > (float) lanes.getRight())
                continue;
            drawClip (g, t, c, cr);
        }
        if (autoTarget.isNotEmpty())
            drawAutomation (g, t, lane);
    }

    // lo que se esta grabando de las maquinas, en vivo
    if (liveTake && liveTake (nullptr, 0, {}, 0) > 0)
        for (int t = 0; t < (int) st.tracks.size(); ++t)
        {
            const auto lane = laneRect (t);
            if (lane.getBottom() < lanes.getY() || lane.getY() > lanes.getBottom()) continue;
            liveTake (&g, t, lane.withX ((int) timeToX (0.0)), pps);
        }

    // Seleccion de tiempo
    if (session.hasTimeSelection())
    {
        const float x0 = timeToX (session.selStart), x1 = timeToX (session.selEnd);
        g.setColour (theme::selection);
        g.fillRect (x0, (float) lanes.getY(), x1 - x0, (float) lanes.getHeight());
        g.setColour (theme::hot);
        g.fillRect (x0, (float) lanes.getY(), 1.5f, (float) lanes.getHeight()); g.fillRect (x1 - 1.5f, (float) lanes.getY(), 1.5f, (float) lanes.getHeight());
    }
    // Cursor
    {
        const float x = timeToX (session.cursor);
        g.setColour (theme::cursor);
        const float dashes[] = { 3.0f, 3.0f };
        g.drawDashedLine (Line<float> (x, (float) lanes.getY(), x, (float) lanes.getBottom()), dashes, 2, 1.0f);
    }
    // Cabezal
    if (isPlaying && isPlaying() && getPlayPosition)
    {
        const float x = timeToX ((double) getPlayPosition() / session.getSampleRate());
        g.setColour (theme::playhead.withAlpha (0.25f)); g.fillRect (x - 2.0f, (float) lanes.getY(), 5.0f, (float) lanes.getHeight());
        g.setColour (theme::playhead); g.fillRect (x, (float) lanes.getY(), 1.5f, (float) lanes.getHeight());
    }
    if (st.tracks.empty() || session.getLengthSeconds() <= 0.0)
    {
        g.setColour (theme::waveDim);
        g.setFont (theme::uiFont (14.0f));
        g.drawText ("Arrastra archivos de audio aqui o usa \"Insertar audio...\"  -  F12 vuelve a la vista de onda",
                    lanes.withTrimmedTop (jmin (lanes.getHeight() - 30, (int) st.tracks.size() * trackH + 10)).withHeight (24), Justification::centred);
    }
    g.restoreState();

    // Cabeceras: fondo de la esquina
    g.setColour (theme::panel);
    g.fillRect (0, toolbarH, headerW, rulerH);
    g.setColour (theme::text);
    g.setFont (theme::uiFont (11.0f));
    g.drawText (String ((int) st.tracks.size()) + " pistas  /  " + String ((int) st.buses.size()) + " buses",
                4, toolbarH, headerW - 8, rulerH, Justification::centredLeft);
}

void MultitrackView::drawClip (Graphics& g, int track, const Clip& c, Rectangle<float> r)
{
    const auto& tr = session.getState().tracks[(size_t) track];
    const bool sel = c.id == session.selectedClip;
    const Colour col (tr.colour);

    theme::drawBlock (g, r, col, 14.0f, sel, c.muted);
    auto title = r.removeFromTop (14.0f);
    g.setColour (Colours::white.withAlpha (c.muted ? 0.5f : 0.95f));
    g.setFont (theme::uiFont (11.0f, true));
    const String clipName = c.midi != nullptr ? (c.midi->name.isNotEmpty() ? c.midi->name : String ("MIDI")) + "  (" + String ((int) c.midi->notes.size()) + " notas)"
                                              : (c.audio ? c.audio->name : String ("?"));
    g.drawText ((c.muted ? "[M] " : "") + clipName
                    + (c.midi == nullptr && std::abs (c.gainDb) > 0.05f ? "  (" + String (c.gainDb, 1) + " dB)" : String()),
                title.reduced (4, 0).toNearestInt(), Justification::centredLeft);
    if (c.midi != nullptr)
    {
        drawMidiNotes (g, c, r, col);
        return;
    }

    // Onda (min/max de todos los canales)
    if (c.audio != nullptr && ! c.audio->peaks.empty())
    {
        const double sr = session.getSampleRate();
        const float cy = r.getCentreY(), half = r.getHeight() * 0.48f;
        const float gain = Decibels::decibelsToGain (c.gainDb);
        const auto lanes = lanesArea();
        const int x0 = jmax ((int) r.getX(), lanes.getX()), x1 = jmin ((int) r.getRight(), lanes.getRight());
        g.setColour (c.muted ? theme::waveDim.withAlpha (0.4f) : col);
        const auto& pk = c.audio->peaks;
        const auto& buf = c.audio->buffer;
        for (int x = x0; x < x1; ++x)
        {
            const double t0 = xToTime ((float) x) - c.start + c.offset;
            const double t1 = t0 + 1.0 / pps;
            const auto s0 = (int64) (t0 * sr), s1 = jmax (s0 + 1, (int64) (t1 * sr));
            float mn = 0.0f, mx = 0.0f;
            if (s1 - s0 >= ClipAudio::peakBlock * 2)
            {
                for (auto b = s0 / ClipAudio::peakBlock; b <= (s1 - 1) / ClipAudio::peakBlock && b < (int64) pk.size(); ++b)
                    if (b >= 0) { mn = jmin (mn, pk[(size_t) b].first); mx = jmax (mx, pk[(size_t) b].second); }
            }
            else
            {
                for (auto s = std::max<int64> (0, s0); s < std::min<int64> (buf.getNumSamples(), s1); ++s)
                    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                    {
                        const float v = buf.getSample (ch, (int) s);
                        mn = jmin (mn, v);
                        mx = jmax (mx, v);
                    }
            }
            const float env = c.volume.points.empty() ? c.volume.defaultValue : c.volume.valueAt (xToTime ((float) x) - c.start);
            g.drawVerticalLine (x, cy - mx * half * gain * env, cy - mn * half * gain * env + 1.0f);
        }
    }
    if (showVolume) drawEnvelope (g, c, false, r);
    if (showPan)    drawEnvelope (g, c, true, r);

}

void MultitrackView::drawMidiNotes (Graphics& g, const Clip& c, Rectangle<float> r, Colour col)
{
    const auto& ns = c.midi->notes;
    if (ns.empty())
    {
        g.setColour (col.withAlpha (0.5f));
        g.setFont (theme::uiFont (10.0f));
        g.drawText ("doble clic: piano roll", r.reduced (4, 2).toNearestInt(), Justification::centredLeft);
        return;
    }
    int lo = 127, hi = 0;
    for (auto& n : ns) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
    lo = jmax (0, lo - 2);
    hi = jmin (127, hi + 2);
    const float rowH = jlimit (1.5f, 6.0f, (r.getHeight() - 4.0f) / (float) (hi - lo + 1));
    const float span = rowH * (float) (hi - lo + 1);
    const float y0 = r.getY() + (r.getHeight() - span) * 0.5f;
    const auto lanes = lanesArea().toFloat();
    g.saveState();
    g.reduceClipRegion (r.getIntersection (lanes).toNearestInt());
    for (auto& n : ns)
    {
        if (n.start + n.length <= c.offset || n.start >= c.offset + c.length) continue;
        const float x0 = timeToX (c.start + jmax (n.start, c.offset) - c.offset);
        const float x1 = timeToX (c.start + jmin (n.start + n.length, c.offset + c.length) - c.offset);
        if (x1 < lanes.getX() || x0 > lanes.getRight()) continue;
        const float y = y0 + (float) (hi - n.note) * rowH;
        g.setColour ((c.muted ? theme::waveDim : col.brighter (0.3f)).withAlpha (0.45f + 0.55f * (float) n.velocity / 127.0f));
        g.fillRect (x0, y, jmax (1.5f, x1 - x0 - 0.5f), jmax (1.2f, rowH - 0.6f));
    }
    g.restoreState();
}

float MultitrackView::envValueToY (const Clip&, bool isPan, float v, Rectangle<float> r) const
{
    // Volumen: 0..2 (100 % en el centro). Paneo: izquierda arriba, derecha abajo.
    const float norm = isPan ? (v + 1.0f) * 0.5f : 1.0f - v * 0.5f;
    return r.getY() + 3.0f + norm * (r.getHeight() - 6.0f);
}

float MultitrackView::yToEnvValue (bool isPan, float y, Rectangle<float> r) const
{
    const float norm = jlimit (0.0f, 1.0f, (y - r.getY() - 3.0f) / (r.getHeight() - 6.0f));
    return isPan ? norm * 2.0f - 1.0f : (1.0f - norm) * 2.0f;
}

void MultitrackView::drawEnvelope (Graphics& g, const Clip& c, bool isPan, Rectangle<float> r)
{
    const auto& env = isPan ? c.pan : c.volume;
    const Colour col = isPan ? theme::violet.brighter (0.4f) : Colours::white;
    Path p;
    if (env.points.empty())
    {
        const float y = envValueToY (c, isPan, env.defaultValue, r);
        p.startNewSubPath (r.getX(), y);
        p.lineTo (r.getRight(), y);
    }
    else
    {
        p.startNewSubPath (r.getX(), envValueToY (c, isPan, env.points.front().value, r));
        for (auto& pt : env.points)
            p.lineTo (r.getX() + (float) (pt.time * pps), envValueToY (c, isPan, pt.value, r));
        p.lineTo (r.getRight(), envValueToY (c, isPan, env.points.back().value, r));
    }
    g.setColour (col);
    g.strokePath (p, PathStrokeType (editEnvelopes ? 1.6f : 1.0f));
    if (editEnvelopes)
        for (auto& pt : env.points)
        {
            const float x = r.getX() + (float) (pt.time * pps), y = envValueToY (c, isPan, pt.value, r);
            g.setColour (Colours::black);
            g.fillRect (x - 3.5f, y - 3.5f, 7.0f, 7.0f);
            g.setColour (col);
            g.drawRect (x - 3.5f, y - 3.5f, 7.0f, 7.0f, 1.5f);
        }
}

// ============================================================================
// Interaccion
// ============================================================================
int MultitrackView::envPointAt (int track, int clipIdx, bool isPan, Point<float> p) const
{
    const auto& c = session.getState().tracks[(size_t) track].clips[(size_t) clipIdx];
    auto r = clipRect (track, c).withTrimmedTop (14.0f);
    const auto& env = isPan ? c.pan : c.volume;
    for (int i = 0; i < (int) env.points.size(); ++i)
    {
        const float x = r.getX() + (float) (env.points[(size_t) i].time * pps);
        const float y = envValueToY (c, isPan, env.points[(size_t) i].value, r);
        if (std::abs (x - p.x) < 6 && std::abs (y - p.y) < 6)
            return i;
    }
    return -1;
}

void MultitrackView::selectTrack (int index)
{
    session.selectedTrack = index;
    for (auto* h : headers)
        h->repaint();
    repaint();
}

void MultitrackView::trackChanged (int index, const std::function<void (Track&)>& fn, const String& action, bool live)
{
    if (! isPositiveAndBelow (index, (int) session.getState().tracks.size()))
        return;
    if (live)
        session.modifyLive ([index, fn] (SessionState& s) { fn (s.tracks[(size_t) index]); });
    else
        session.modify (action, [index, fn] (SessionState& s) { fn (s.tracks[(size_t) index]); });
}

void MultitrackView::endTrackGesture (const String& action)
{
    // beginGesture se llamo al empezar el arrastre: registra antes/despues como un unico paso
    session.commitGesture (action);
}

void MultitrackView::mouseDown (const MouseEvent& e)
{
    drag = Drag::none;
    const auto pos = e.getPosition();
    if (rulerArea().contains (pos))
    {
        session.cursor = jmax (0.0, xToTime ((float) e.x));
        session.selStart = session.selEnd = 0.0;
        drag = Drag::select;
        dragAnchorTime = session.cursor;
        session.sendChangeMessage();
        return;
    }
    if (! lanesArea().contains (pos))
        return;

    if (autoTarget.isNotEmpty() && autoMouseDown (e))
        return;
    const int track = trackAtY (e.y);
    if (track < 0)
        return;
    selectTrack (track);
    const double t = xToTime ((float) e.x);
    const int ci = clipIndexAt (track, t);

    // Envolventes
    if (editEnvelopes && ci >= 0 && (showVolume || showPan))
    {
        const auto& c = session.getState().tracks[(size_t) track].clips[(size_t) ci];
        auto r = clipRect (track, c).withTrimmedTop (14.0f);
        for (bool isPan : { false, true })
        {
            if ((isPan && ! showPan) || (! isPan && ! showVolume))
                continue;
            int pt = envPointAt (track, ci, isPan, e.position);
            if (e.mods.isPopupMenu())
            {
                if (pt >= 0)
                    session.modify ("Borrar nodo de envolvente", [track, ci, isPan, pt] (SessionState& s) {
                        auto& env = isPan ? s.tracks[(size_t) track].clips[(size_t) ci].pan : s.tracks[(size_t) track].clips[(size_t) ci].volume;
                        env.points.erase (env.points.begin() + pt);
                    });
                if (pt >= 0) return;
                continue;
            }
            const float lineY = envValueToY (c, isPan, (isPan ? c.pan : c.volume).valueAt (t - c.start), r);
            if (pt < 0 && std::abs (lineY - e.position.y) < 7.0f)
            {
                // Nuevo nodo sobre la linea
                session.beginGesture();
                const double rel = t - c.start;
                session.modifyLive ([track, ci, isPan, rel] (SessionState& s) {
                    auto& cc = s.tracks[(size_t) track].clips[(size_t) ci];
                    auto& env = isPan ? cc.pan : cc.volume;
                    const float v = env.valueAt (rel);
                    if (env.points.empty())
                    {
                        env.points.push_back ({ 0.0, env.defaultValue });
                        env.points.push_back ({ cc.length, env.defaultValue });
                    }
                    env.points.push_back ({ rel, v });
                    std::sort (env.points.begin(), env.points.end(), [] (auto& a, auto& b) { return a.time < b.time; });
                });
                pt = envPointAt (track, ci, isPan, { timeToX (t), lineY });
                session.commitGesture ("Agregar nodo de envolvente");
            }
            if (pt >= 0)
            {
                drag = Drag::envPoint;
                dragTrack = track;
                dragClipIdx = ci;
                dragEnvPoint = pt;
                dragIsPan = isPan;
                session.beginGesture();
                return;
            }
        }
    }

    if (ci >= 0)
    {
        const auto& c = session.getState().tracks[(size_t) track].clips[(size_t) ci];
        session.selectedClip = c.id;
        if (e.mods.isPopupMenu())
        {
            repaint();
            clipMenu (track, ci);
            return;
        }
        auto cr = clipRect (track, c);
        drag = e.x < cr.getX() + 6 ? Drag::trimLeft : e.x > cr.getRight() - 6 ? Drag::trimRight : Drag::moveClip;
        dragTrack = dragTrack0 = track;
        dragClipIdx = ci;
        dragAnchorTime = t;
        dragClipStart0 = c.start;
        dragClipOffset0 = c.offset;
        dragClipLength0 = c.length;
        dragVol0 = c.volume;
        dragPan0 = c.pan;
        session.beginGesture();
        repaint();
        return;
    }

    // Espacio vacio: cursor y seleccion de tiempo
    session.selectedClip = -1;
    if (e.mods.isShiftDown() && ! session.hasTimeSelection())
    {
        session.selStart = jmin (session.cursor, t);
        session.selEnd = jmax (session.cursor, t);
        dragAnchorTime = session.cursor;
    }
    else
    {
        session.cursor = jmax (0.0, t);
        session.selStart = session.selEnd = 0.0;
        dragAnchorTime = session.cursor;
    }
    drag = Drag::select;
    session.sendChangeMessage();
}

void MultitrackView::mouseDrag (const MouseEvent& e)
{
    if (dragAutoTrack >= 0 && dragAutoPoint >= 0)
    {
        const int track = dragAutoTrack, pt = dragAutoPoint;
        const double t = jmax (0.0, xToTime (e.position.x));
        const float v = yToAutoValue (e.position.y, laneRect (track));
        const auto tgt = autoTarget;
        session.modifyLive ([track, pt, t, v, tgt] (SessionState& st) {
            auto* l = automation::findTarget (st.tracks[(size_t) track].automation, tgt);
            if (l == nullptr || ! isPositiveAndBelow (pt, (int) l->points.size())) return;
            // no cruzar a los vecinos
            const double lo = pt > 0 ? l->points[(size_t) pt - 1].time : 0.0;
            const double hi = pt + 1 < (int) l->points.size() ? l->points[(size_t) pt + 1].time : 1.0e9;
            l->points[(size_t) pt] = { jlimit (lo, hi, t), v };
        });
        return;
    }
    const double t = jmax (0.0, xToTime ((float) e.x));
    switch (drag)
    {
        case Drag::select:
            session.selStart = jmin (dragAnchorTime, t);
            session.selEnd = jmax (dragAnchorTime, t);
            session.cursor = session.selStart;
            session.sendChangeMessage();
            break;

        case Drag::moveClip:
        {
            const int newTrack = jlimit (0, (int) session.getState().tracks.size() - 1, trackAtY (e.y) < 0 ? dragTrack : trackAtY (e.y));
            const int id = session.selectedClip;
            double ns = jmax (0.0, dragClipStart0 + (t - dragAnchorTime));
            // ajuste magnetico del inicio o del final
            const double snappedStart = snap (ns, id);
            const double snappedEnd = snap (ns + dragClipLength0, id) - dragClipLength0;
            ns = std::abs (snappedStart - ns) <= std::abs (snappedEnd - ns) ? snappedStart : snappedEnd;
            ns = jmax (0.0, ns);
            const int from = dragTrack;
            session.modifyLive ([id, from, newTrack, ns] (SessionState& s) {
                auto& src = s.tracks[(size_t) from].clips;
                auto it = std::find_if (src.begin(), src.end(), [id] (const Clip& c) { return c.id == id; });
                if (it == src.end()) return;
                Clip c = *it;
                c.start = ns;
                if (from != newTrack)
                {
                    src.erase (it);
                    s.tracks[(size_t) newTrack].clips.push_back (c);
                }
                else
                    *it = c;
            });
            dragTrack = newTrack;
            break;
        }

        case Drag::trimLeft:
        case Drag::trimRight:
        {
            const int id = session.selectedClip;
            const bool left = drag == Drag::trimLeft;
            const double d = snap (left ? dragClipStart0 + (t - dragAnchorTime) : dragClipStart0 + dragClipLength0 + (t - dragAnchorTime), id)
                             - (left ? dragClipStart0 : dragClipStart0 + dragClipLength0);
            const double s0 = dragClipStart0, o0 = dragClipOffset0, l0 = dragClipLength0;
            const double sr = session.getSampleRate();
            const Envelope vol0 = dragVol0, pan0 = dragPan0;
            session.modifyLive ([id, left, d, s0, o0, l0, sr, vol0, pan0] (SessionState& s) {
                for (auto& tr : s.tracks)
                    for (auto& c : tr.clips)
                        if (c.id == id && (c.audio != nullptr || c.midi != nullptr))
                        {
                            const double srcLen = c.audio != nullptr ? c.audio->buffer.getNumSamples() / sr : 1.0e7;
                            if (left)
                            {
                                const double dd = jlimit (-o0, l0 - 0.01, d);
                                c.start = s0 + dd;
                                c.offset = o0 + dd;
                                c.length = l0 - dd;
                                // las envolventes se mantienen fijas respecto al audio
                                c.volume = vol0;
                                c.pan = pan0;
                                for (auto* env : { &c.volume, &c.pan })
                                    for (auto& p : env->points) p.time -= dd;
                            }
                            else
                                c.length = jlimit (0.01, srcLen - o0, l0 + d);
                        }
            });
            break;
        }

        case Drag::envPoint:
        {
            const int track = dragTrack, ci = dragClipIdx, pt = dragEnvPoint;
            const bool isPan = dragIsPan;
            if (! isPositiveAndBelow (ci, (int) session.getState().tracks[(size_t) track].clips.size()))
                break;
            const auto& c = session.getState().tracks[(size_t) track].clips[(size_t) ci];
            auto r = clipRect (track, c).withTrimmedTop (14.0f);
            float v = yToEnvValue (isPan, (float) e.y, r);
            if (! isPan && std::abs (v - 1.0f) < 0.04f) v = 1.0f;
            if (isPan && std::abs (v) < 0.04f) v = 0.0f;
            const double rel = jlimit (0.0, c.length, t - c.start);
            session.modifyLive ([track, ci, pt, isPan, v, rel] (SessionState& s) {
                auto& env = isPan ? s.tracks[(size_t) track].clips[(size_t) ci].pan : s.tracks[(size_t) track].clips[(size_t) ci].volume;
                if (! isPositiveAndBelow (pt, (int) env.points.size())) return;
                const double lo = pt > 0 ? env.points[(size_t) pt - 1].time : 0.0;
                const double hi = pt + 1 < (int) env.points.size() ? env.points[(size_t) pt + 1].time : 1.0e9;
                env.points[(size_t) pt] = { jlimit (lo, hi, rel), v };
            });
            break;
        }
        case Drag::none: break;
    }
}

void MultitrackView::mouseUp (const MouseEvent&)
{
    if (dragAutoTrack >= 0)
    {
        dragAutoTrack = dragAutoPoint = -1;
        session.commitGesture ("Automatizacion");
        return;
    }
    switch (drag)
    {
        case Drag::moveClip:  session.commitGesture ("Mover clip"); break;
        case Drag::trimLeft:
        case Drag::trimRight: session.commitGesture ("Recortar clip"); break;
        case Drag::envPoint:  session.commitGesture ("Editar envolvente"); break;
        default: break;
    }
    drag = Drag::none;
}

void MultitrackView::mouseMove (const MouseEvent& e)
{
    MouseCursor mc = MouseCursor::NormalCursor;
    if (lanesArea().contains (e.getPosition()))
    {
        const int track = trackAtY (e.y);
        const int ci = clipIndexAt (track, xToTime ((float) e.x));
        if (ci >= 0)
        {
            auto cr = clipRect (track, session.getState().tracks[(size_t) track].clips[(size_t) ci]);
            mc = (e.x < cr.getX() + 6 || e.x > cr.getRight() - 6) ? MouseCursor::LeftRightResizeCursor
                 : editEnvelopes ? MouseCursor::CrosshairCursor : MouseCursor::DraggingHandCursor;
        }
        else
            mc = MouseCursor::IBeamCursor;
    }
    setMouseCursor (mc);
}

void MultitrackView::mouseDoubleClick (const MouseEvent& e)
{
    if (! lanesArea().contains (e.getPosition()))
        return;
    const int track = trackAtY (e.y);
    const int ci = clipIndexAt (track, xToTime ((float) e.x));
    if (track < 0)
        return;
    const auto& tr = session.getState().tracks[(size_t) track];
    if (ci >= 0 && tr.clips[(size_t) ci].midi != nullptr)
    {
        if (onEditMidiClip) onEditMidiClip (tr.clips[(size_t) ci].id);
        return;
    }
    if (ci < 0 && tr.midi)
    {
        // clip nuevo de un compas en el compas donde se hizo doble clic
        const double bar = 240.0 / jmax (20.0, session.getState().bpm);
        const int id = createMidiClip (track, std::floor (jmax (0.0, xToTime ((float) e.x)) / bar) * bar);
        if (onEditMidiClip) onEditMidiClip (id);
        return;
    }
    if (ci >= 0 && onEditClipInWave && ! editEnvelopes)
        onEditClipInWave (tr.clips[(size_t) ci]);
}

void MultitrackView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown())
    {
        scrollY -= (int) (w.deltaY * trackH * 3);
        updateScrollBars();
        layoutHeaders();
        repaint();
        return;
    }
    if (e.mods.isAltDown())
    {
        trackH = jlimit (30, 300, trackH + (w.deltaY > 0 ? 10 : -10));
        updateScrollBars();
        layoutHeaders();
        repaint();
        return;
    }
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
    {
        const float d = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
        viewStart = jmax (0.0, viewStart - d * lanesArea().getWidth() / pps * 0.5);
        updateScrollBars();
        repaint();
        return;
    }
    const double anchor = xToTime ((float) e.x);
    pps = jlimit (0.5, 20000.0, pps * std::pow (2.0, w.deltaY * 2.0));
    viewStart = jmax (0.0, anchor - (e.x - lanesArea().getX()) / pps);
    updateScrollBars();
    repaint();
}

// ============================================================================
// Clips
// ============================================================================
void MultitrackView::clipMenu (int track, int ci)
{
    const auto& c = session.getState().tracks[(size_t) track].clips[(size_t) ci];
    const int id = c.id;
    PopupMenu m;
    if (c.midi != nullptr)
    {
        m.addItem ("Editar notas (piano roll)...", [this, id] { if (onEditMidiClip) onEditMidiClip (id); });
        m.addItem ("Cuantizar (Timing Correct del motor)", [this, id] {
            seq::TimingCorrect tc;
            if (getTimingCorrect) tc = getTimingCorrect();
            if (tc.division == seq::Division::off) tc.division = seq::Division::q16;
            const double bpmV = session.getState().bpm;
            session.modify ("Cuantizar clip MIDI", [id, tc, bpmV] (SessionState& s) {
                for (auto& t : s.tracks) for (auto& cc : t.clips)
                    if (cc.id == id && cc.midi != nullptr) cc.midi = midiclip::quantize (*cc.midi, cc.start - cc.offset, bpmV, tc);
            });
        });
        m.addItem ("Dividir en el cursor", c.start < session.cursor && c.end() > session.cursor, false, [this] { splitSelectedClip(); });
        m.addItem ("Duplicar", [this] { duplicateSelectedClip(); });
        m.addItem (c.muted ? "Activar clip" : "Silenciar clip", [this, id] {
            session.modify ("Silenciar clip", [id] (SessionState& s) { for (auto& t : s.tracks) for (auto& cc : t.clips) if (cc.id == id) cc.muted = ! cc.muted; });
        });
        m.addSeparator();
        m.addItem ("Eliminar clip", [this] { deleteSelectedClip(); });
        m.showMenuAsync ({});
        return;
    }
    m.addItem ("Dividir en el cursor", c.start < session.cursor && c.end() > session.cursor, false, [this] { splitSelectedClip(); });
    m.addItem ("Duplicar", [this] { duplicateSelectedClip(); });
    m.addItem ("Separar stems (voz, bateria, bajo, resto)...", [this] { commands.invokeDirectly (cmd::mtSeparateStems, true); });
    m.addItem (c.muted ? "Activar clip" : "Silenciar clip", [this, id] {
        session.modify ("Silenciar clip", [id] (SessionState& s) { for (auto& t : s.tracks) for (auto& cc : t.clips) if (cc.id == id) cc.muted = ! cc.muted; });
    });
    PopupMenu gain;
    for (float gdb : { -12.0f, -6.0f, -3.0f, 0.0f, 3.0f, 6.0f, 12.0f })
        gain.addItem ((gdb > 0 ? "+" : "") + String (gdb, 0) + " dB", true, std::abs (c.gainDb - gdb) < 0.01f, [this, id, gdb] {
            session.modify ("Ganancia de clip", [id, gdb] (SessionState& s) { for (auto& t : s.tracks) for (auto& cc : t.clips) if (cc.id == id) cc.gainDb = gdb; });
        });
    m.addSubMenu ("Ganancia del clip", gain);
    m.addItem ("Restablecer envolventes", [this, id] {
        session.modify ("Restablecer envolventes", [id] (SessionState& s) {
            for (auto& t : s.tracks) for (auto& cc : t.clips) if (cc.id == id) { cc.volume.points.clear(); cc.pan.points.clear(); }
        });
    });
    m.addItem ("Fundido de entrada/salida (envolvente)", [this, id] {
        session.modify ("Fundidos de clip", [id] (SessionState& s) {
            for (auto& t : s.tracks) for (auto& cc : t.clips) if (cc.id == id)
            {
                const double f = jmin (1.0, cc.length * 0.25);
                cc.volume.points = { { 0.0, 0.0f }, { f, 1.0f }, { cc.length - f, 1.0f }, { cc.length, 0.0f } };
            }
        });
    });
    m.addSeparator();
    m.addItem ("Editar copia en la vista de onda", [this, track, ci] {
        if (onEditClipInWave) onEditClipInWave (session.getState().tracks[(size_t) track].clips[(size_t) ci]);
    });
    m.addSeparator();
    m.addItem ("Eliminar clip", [this] { deleteSelectedClip(); });
    m.showMenuAsync ({});
}

void MultitrackView::splitSelectedClip()
{
    const int id = session.selectedClip;
    const double at = session.cursor;
    int newId = session.nextClipId();
    session.modify ("Dividir clip", [id, at, newId] (SessionState& s) {
        for (auto& t : s.tracks)
            for (size_t i = 0; i < t.clips.size(); ++i)
                if (t.clips[i].id == id && at > t.clips[i].start && at < t.clips[i].end())
                {
                    Clip right = t.clips[i];
                    const double d = at - right.start;
                    right.id = newId;
                    right.start = at;
                    right.offset += d;
                    right.length -= d;
                    for (auto* env : { &right.volume, &right.pan })
                    {
                        const float v0 = env->valueAt (d);
                        std::vector<EnvelopePoint> pts { { 0.0, v0 } };
                        for (auto& p : env->points) if (p.time > d) pts.push_back ({ p.time - d, p.value });
                        if (! env->points.empty()) env->points = pts;
                    }
                    auto& left = t.clips[i];
                    for (auto* env : { &left.volume, &left.pan })
                        if (! env->points.empty())
                        {
                            const float v1 = env->valueAt (d);
                            std::vector<EnvelopePoint> pts;
                            for (auto& p : env->points) if (p.time < d) pts.push_back (p);
                            pts.push_back ({ d, v1 });
                            env->points = pts;
                        }
                    left.length = d;
                    t.clips.push_back (right);
                    return;
                }
    });
}

void MultitrackView::duplicateSelectedClip()
{
    const int id = session.selectedClip;
    const int newId = session.nextClipId();
    session.modify ("Duplicar clip", [id, newId] (SessionState& s) {
        for (auto& t : s.tracks)
            for (auto& c : t.clips)
                if (c.id == id)
                {
                    Clip d = c;
                    d.id = newId;
                    d.start = c.end();
                    t.clips.push_back (d);
                    return;
                }
    });
    session.selectedClip = newId;
}

void MultitrackView::deleteSelectedClip()
{
    const int id = session.selectedClip;
    if (id < 0)
        return;
    session.modify ("Eliminar clip", [id] (SessionState& s) {
        for (auto& t : s.tracks)
            t.clips.erase (std::remove_if (t.clips.begin(), t.clips.end(), [id] (const Clip& c) { return c.id == id; }), t.clips.end());
    });
    session.selectedClip = -1;
}

void MultitrackView::insertAudio (std::shared_ptr<ClipAudio> audio, int track, double time, const String& actionName)
{
    if (audio == nullptr)
        return;
    const int id = session.nextClipId();
    const double len = audio->buffer.getNumSamples() / session.getSampleRate();
    track = jlimit (0, jmax (0, (int) session.getState().tracks.size() - 1), track);
    session.modify (actionName, [audio, track, time, id, len] (SessionState& s) {
        if (s.tracks.empty())
        {
            Track t;
            t.name = "Pista 1";
            s.tracks.push_back (t);
        }
        Clip c;
        c.id = id;
        c.audio = audio;
        c.start = jmax (0.0, time);
        c.length = len;
        s.tracks[(size_t) track].clips.push_back (c);
    });
    session.selectedClip = id;
}

void MultitrackView::scrollToTrack (int track)
{
    const auto lanes = lanesArea();
    const int top = track * trackH, bottom = top + trackH;
    if (top < scrollY) scrollY = top;
    else if (bottom > scrollY + lanes.getHeight()) scrollY = bottom - lanes.getHeight();
    scrollY = jmax (0, scrollY);
    updateScrollBars();
    layoutHeaders();
    repaint();
}

int MultitrackView::createMidiClip (int track, double time, double len)
{
    auto d = std::make_shared<MidiClipData>();
    d->name = "MIDI";
    if (len <= 0.0) len = 240.0 / jmax (20.0, session.getState().bpm);   // un compas de 4/4
    const int id = session.nextClipId();
    track = jlimit (0, jmax (0, (int) session.getState().tracks.size() - 1), track);
    session.modify ("Nuevo clip MIDI", [d, track, time, id, len] (SessionState& s) {
        if (! isPositiveAndBelow (track, (int) s.tracks.size())) return;
        Clip c;
        c.id = id;
        c.midi = d;
        c.start = jmax (0.0, time);
        c.length = len;
        s.tracks[(size_t) track].midi = true;
        s.tracks[(size_t) track].clips.push_back (c);
    });
    session.selectedClip = id;
    return id;
}

void MultitrackView::insertMidi (std::shared_ptr<MidiClipData> d, int track, double time, const String& actionName)
{
    if (d == nullptr)
        return;
    double len = 0.0;
    for (auto& n : d->notes) len = jmax (len, n.start + n.length);
    const double bar = 240.0 / jmax (20.0, session.getState().bpm);
    len = jmax (bar, std::ceil (len / bar - 1.0e-6) * bar);   // redondeado a compases
    const int id = session.nextClipId();
    track = jlimit (0, jmax (0, (int) session.getState().tracks.size() - 1), track);
    session.modify (actionName, [d, track, time, id, len] (SessionState& s) {
        if (! isPositiveAndBelow (track, (int) s.tracks.size())) return;
        Clip c;
        c.id = id;
        c.midi = d;
        c.start = jmax (0.0, time);
        c.length = len;
        s.tracks[(size_t) track].midi = true;
        s.tracks[(size_t) track].clips.push_back (c);
    });
    session.selectedClip = id;
}

void MultitrackView::insertFiles (const StringArray& files, int track, double time)
{
    StringArray errors;
    for (auto& path : files)
    {
        String err;
        if (File (path).hasFileExtension ("mid;midi;smf"))
        {
            double fileBpm = 120.0;
            auto d = midiclip::fromMidiFile (File (path), fileBpm, err);
            if (d == nullptr) { errors.add (err); continue; }
            if (! isPositiveAndBelow (track, (int) session.getState().tracks.size()) || ! session.getState().tracks[(size_t) track].midi)
            {
                track = session.addTrack();
                const auto nm = File (path).getFileNameWithoutExtension();
                session.modify ("Pista MIDI", [track, nm] (SessionState& s) { s.tracks[(size_t) track].midi = true; s.tracks[(size_t) track].name = nm; });
            }
            // el archivo trae su tiempo en segundos (a su tempo): se conserva tal cual
            insertMidi (d, track, time, "Insertar " + File (path).getFileName());
            ++track;
            continue;
        }
        auto audio = session.importAudio (File (path), formats, err);
        if (audio == nullptr)
        {
            errors.add (err);
            continue;
        }
        if (track >= (int) session.getState().tracks.size())
            session.addTrack();
        insertAudio (audio, track, time, "Insertar " + File (path).getFileName());
        ++track;
    }
    if (! errors.isEmpty() && onError)
        onError (errors.joinIntoString ("\n"));
}

bool MultitrackView::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (formats.findFormatForFileExtension (File (f).getFileExtension()) != nullptr || File (f).hasFileExtension ("mid;midi;smf"))
            return true;
    return false;
}

void MultitrackView::filesDropped (const StringArray& files, int x, int y)
{
    const int track = jmax (0, trackAtY (y));
    insertFiles (files, track, snap (jmax (0.0, xToTime ((float) x)), -1));
}

// ============================================================================
// Mezclador de buses
// ============================================================================
BusMixer::BusMixer (Session& s) : session (s)
{
    addAndMakeVisible (addBtn);
    addBtn.onClick = [this] { session.addBus(); };
    session.addChangeListener (this);
    rebuild();
    setSize (560, 360);
}

BusMixer::~BusMixer() { session.removeChangeListener (this); }

void BusMixer::changeListenerCallback (ChangeBroadcaster*)
{
    if (strips.size() != session.getState().buses.size())
        rebuild();
    else
        for (size_t i = 0; i < strips.size(); ++i)
        {
            const auto& b = session.getState().buses[i];
            if (! strips[i].vol->isMouseButtonDown()) strips[i].vol->setValue (b.volumeDb, dontSendNotification);
            if (! strips[i].pan->isMouseButtonDown()) strips[i].pan->setValue (b.pan * 100.0, dontSendNotification);
            strips[i].mute->setToggleState (b.mute, dontSendNotification);
        }
}

void BusMixer::rebuild()
{
    strips.clear();
    const auto& buses = session.getState().buses;
    for (size_t i = 0; i < buses.size(); ++i)
    {
        Strip st;
        const int idx = (int) i;
        st.name = std::make_unique<Label> (String(), buses[i].name);
        st.name->setEditable (false, true);
        st.name->onTextChange = [this, idx, lbl = st.name.get()] {
            const auto t = lbl->getText();
            session.modify ("Renombrar bus", [idx, t] (SessionState& s) { s.buses[(size_t) idx].name = t; });
        };
        st.vol = std::make_unique<Slider> (Slider::LinearHorizontal, Slider::TextBoxRight);
        st.vol->setRange (-60.0, 12.0, 0.1);
        st.vol->setSkewFactorFromMidPoint (-12.0);
        st.vol->setTextValueSuffix (" dB");
        st.vol->setValue (buses[i].volumeDb, dontSendNotification);
        st.vol->onDragStart = [this] { session.beginGesture(); };
        st.vol->onValueChange = [this, idx, s = st.vol.get()] { const float v = (float) s->getValue(); session.modifyLive ([idx, v] (SessionState& ss) { ss.buses[(size_t) idx].volumeDb = v; }); };
        st.vol->onDragEnd = [this] { session.commitGesture ("Volumen de bus"); };
        st.pan = std::make_unique<Slider> (Slider::LinearHorizontal, Slider::TextBoxRight);
        st.pan->setRange (-100.0, 100.0, 1.0);
        st.pan->setValue (buses[i].pan * 100.0, dontSendNotification);
        st.pan->onDragStart = [this] { session.beginGesture(); };
        st.pan->onValueChange = [this, idx, s = st.pan.get()] { const float v = (float) s->getValue() / 100.0f; session.modifyLive ([idx, v] (SessionState& ss) { ss.buses[(size_t) idx].pan = v; }); };
        st.pan->onDragEnd = [this] { session.commitGesture ("Paneo de bus"); };
        st.mute = std::make_unique<ToggleButton> ("Mute");
        st.mute->setToggleState (buses[i].mute, dontSendNotification);
        st.mute->onClick = [this, idx, b = st.mute.get()] { const bool m = b->getToggleState(); session.modify ("Mute de bus", [idx, m] (SessionState& s) { s.buses[(size_t) idx].mute = m; }); };
        for (Component* c : { (Component*) st.name.get(), (Component*) st.vol.get(), (Component*) st.pan.get(), (Component*) st.mute.get() })
            addAndMakeVisible (c);
        strips.push_back (std::move (st));
    }
    resized();
    repaint();
}

void BusMixer::paint (Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (12.0f));
    g.drawText ("Asigna pistas a un bus con el selector de salida de cada pista.", getLocalBounds().reduced (10).removeFromBottom (20), Justification::centredLeft);
    if (strips.empty())
        g.drawText ("No hay buses auxiliares.", getLocalBounds(), Justification::centred);
}

void BusMixer::resized()
{
    auto r = getLocalBounds().reduced (10);
    addBtn.setBounds (r.removeFromTop (26).removeFromLeft (140));
    r.removeFromTop (8);
    for (auto& st : strips)
    {
        auto row = r.removeFromTop (28);
        st.name->setBounds (row.removeFromLeft (90));
        st.mute->setBounds (row.removeFromRight (70));
        const int w = row.getWidth() / 2;
        st.vol->setBounds (row.removeFromLeft (w).reduced (2));
        st.pan->setBounds (row.reduced (2));
    }
}

// ============================================================================
// Carriles de automatizacion (Hito 14)
// ============================================================================
void MultitrackView::showAutoMenu()
{
    PopupMenu m;
    auto pick = [this] (const String& t, const String& label) {
        autoTarget = t;
        autoBtn.setButtonText ("Automatizacion: " + label);
        repaint();
    };
    m.addItem ("Ocultar automatizacion", true, autoTarget.isEmpty(), [pick] { pick ({}, "no"); });
    m.addSeparator();
    m.addItem ("Volumen", true, autoTarget == "vol", [pick] { pick ("vol", "Volumen"); });
    m.addItem ("Paneo", true, autoTarget == "pan", [pick] { pick ("pan", "Paneo"); });
    m.addItem ("Mute", true, autoTarget == "mute", [pick] { pick ("mute", "Mute"); });
    if (getFxTargets)
    {
        PopupMenu fx;
        for (auto& [id, name] : getFxTargets (session.selectedTrack))
            fx.addItem (name, true, autoTarget == id, [pick, id = id, name = name] { pick (id, name); });
        m.addSubMenu ("Parametro de insert (pista seleccionada)", fx, fx.getNumItems() > 0);
    }
    m.addSeparator();
    {
        PopupMenu modes;
        const int tr = session.selectedTrack;
        const auto& st = session.getState();
        const int cur = isPositiveAndBelow (tr, (int) st.tracks.size()) ? (int) st.tracks[(size_t) tr].autoMode : 1;
        for (int i = 0; i < 5; ++i)
            modes.addItem (autoModeNames()[i], true, i == cur, [this, tr, i] {
                session.modify ("Modo de automatizacion", [tr, i] (SessionState& s2) {
                    if (isPositiveAndBelow (tr, (int) s2.tracks.size())) s2.tracks[(size_t) tr].autoMode = (AutoMode) i;
                });
            });
        m.addSubMenu ("Modo de automatizacion de la pista seleccionada", modes);
    }
    m.addItem ("Borrar este carril en la pista seleccionada", autoTarget.isNotEmpty(), false, [this] {
        const int tr = session.selectedTrack;
        const auto tgt = autoTarget;
        session.modify ("Borrar automatizacion", [tr, tgt] (SessionState& st) {
            if (! isPositiveAndBelow (tr, (int) st.tracks.size())) return;
            auto& v = st.tracks[(size_t) tr].automation;
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const AutomationLane& l) { return l.target == tgt; }), v.end());
        });
    });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&autoBtn));
}

float MultitrackView::autoValueToY (float v, Rectangle<int> lane) const
{
    const auto r = lane.toFloat().reduced (0, 6);
    return r.getBottom() - jlimit (0.0f, 1.0f, v) * r.getHeight();
}

float MultitrackView::yToAutoValue (float y, Rectangle<int> lane) const
{
    const auto r = lane.toFloat().reduced (0, 6);
    float v = jlimit (0.0f, 1.0f, (r.getBottom() - y) / r.getHeight());
    if (autoTarget == "mute") v = v > 0.5f ? 1.0f : 0.0f;
    return v;
}

void MultitrackView::drawAutomation (Graphics& g, int track, Rectangle<int> lane)
{
    const auto& tr = session.getState().tracks[(size_t) track];
    const AutomationLane* l = nullptr;
    for (auto& x : tr.automation) if (x.target == autoTarget) l = &x;
    const Colour col (0xffffb347);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRect (lane.reduced (0, 2));
    // valor por defecto (sin carril): el valor fijo de la pista
    float def = 0.5f;
    if (autoTarget == "vol") def = automation::dbToVolNorm (tr.volumeDb);
    else if (autoTarget == "pan") def = tr.pan * 0.5f + 0.5f;
    else if (autoTarget == "mute") def = tr.mute ? 1.0f : 0.0f;
    Path p;
    const auto lanes = lanesArea();
    if (l == nullptr || l->points.empty())
    {
        const float y = autoValueToY (def, lane);
        g.setColour (col.withAlpha (0.4f));
        const float dashes[] = { 4.0f, 4.0f };
        g.drawDashedLine (Line<float> ((float) lanes.getX(), y, (float) lanes.getRight(), y), dashes, 2, 1.0f);
    }
    else
    {
        p.startNewSubPath ((float) lanes.getX(), autoValueToY (l->valueAt (xToTime ((float) lanes.getX())), lane));
        for (auto& pt : l->points)
            p.lineTo (timeToX (pt.time), autoValueToY (pt.value, lane));
        p.lineTo ((float) lanes.getRight(), autoValueToY (l->points.back().value, lane));
        g.setColour (col);
        g.strokePath (p, PathStrokeType (1.8f));
        for (auto& pt : l->points)
        {
            const float x = timeToX (pt.time), y = autoValueToY (pt.value, lane);
            if (x < lanes.getX() - 5 || x > lanes.getRight() + 5) continue;
            g.setColour (Colours::black);
            g.fillEllipse (x - 4, y - 4, 8, 8);
            g.setColour (col);
            g.drawEllipse (x - 4, y - 4, 8, 8, 1.5f);
        }
    }
    g.setColour (col);
    g.setFont (theme::uiFont (10.0f, true));
    g.drawText (automation::targetName (autoTarget) + "  [" + autoModeNames()[(int) tr.autoMode] + "]",
                lane.getX() + 4, lane.getY() + 2, 260, 12, Justification::centredLeft);
}

int MultitrackView::autoPointAt (int track, Point<float> pos) const
{
    const auto& tr = session.getState().tracks[(size_t) track];
    for (auto& l : tr.automation)
        if (l.target == autoTarget)
            for (int i = 0; i < (int) l.points.size(); ++i)
            {
                const float x = timeToX (l.points[(size_t) i].time), y = autoValueToY (l.points[(size_t) i].value, laneRect (track));
                if (std::abs (x - pos.x) < 6 && std::abs (y - pos.y) < 6)
                    return i;
            }
    return -1;
}

bool MultitrackView::autoMouseDown (const MouseEvent& e)
{
    const int track = trackAtY (e.y);
    if (track < 0)
        return false;
    selectTrack (track);
    const int pt = autoPointAt (track, e.position);
    const auto tgt = autoTarget;
    if (e.mods.isPopupMenu())
    {
        if (pt >= 0)
            session.modify ("Borrar punto de automatizacion", [track, pt, tgt] (SessionState& st) {
                if (auto* l = automation::findTarget (st.tracks[(size_t) track].automation, tgt))
                    if (isPositiveAndBelow (pt, (int) l->points.size()))
                        l->points.erase (l->points.begin() + pt);
            });
        return true;
    }
    if (pt >= 0)
    {
        dragAutoTrack = track;
        dragAutoPoint = pt;
        session.beginGesture();
        return true;
    }
    // nuevo punto
    const double t = jmax (0.0, xToTime (e.position.x));
    const float v = yToAutoValue (e.position.y, laneRect (track));
    session.beginGesture();
    session.modifyLive ([track, t, v, tgt, this] (SessionState& st) {
        auto& lanes = st.tracks[(size_t) track].automation;
        auto* l = automation::findTarget (lanes, tgt);
        if (l == nullptr)
        {
            AutomationLane nl;
            nl.target = tgt;
            nl.parseTarget();
            lanes.push_back (nl);
            l = &lanes.back();
        }
        auto it = std::lower_bound (l->points.begin(), l->points.end(), t, [] (const EnvelopePoint& p, double tt) { return p.time < tt; });
        dragAutoPoint = (int) (it - l->points.begin());
        l->points.insert (it, { t, v });
    });
    dragAutoTrack = track;
    return true;
}
}
