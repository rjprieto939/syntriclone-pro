#include "ui/MixerConsole.h"
#include "fx/NativeInserts.h"

namespace syntri
{
using namespace juce;

namespace
{
    // Escala del fader tipo consola: 0 dB a ~3/4 de recorrido
    const NormalisableRange<double> faderRange = [] {
        NormalisableRange<double> r (-90.0, 12.0, 0.1);
        r.setSkewForCentre (-12.0);
        return r;
    }();
    const Colour stripBg (0xff3a414a), stripDark (0xff23282e), lcdGreen (0xff8dff8d);
}

// ============================================================================
ChannelStrip::ChannelStrip (MixerConsole& o, Kind k, int i) : kind (k), index (i), owner (o)
{
    addAndMakeVisible (fader);
    fader.setNormalisableRange (faderRange);
    fader.setDoubleClickReturnValue (true, 0.0);
    fader.setPopupDisplayEnabled (true, true, nullptr);
    fader.setTextValueSuffix (" dB");
    addAndMakeVisible (pan);
    pan.setRange (-100, 100, 1);
    pan.setDoubleClickReturnValue (true, 0);
    pan.setPopupDisplayEnabled (true, true, nullptr);
    pan.setVisible (kind != Kind::master);

    auto& s = owner.getSession();
    fader.onDragStart = [&s] { s.beginGesture(); };
    pan.onDragStart = [&s] { s.beginGesture(); };
    fader.onDragEnd = [&s] { s.commitGesture ("Fader"); };
    pan.onDragEnd = [&s] { s.commitGesture ("Paneo"); };
    fader.onValueChange = [this] {
        const float v = (float) fader.getValue();
        const int idx = index;
        auto& ss = owner.getSession();
        if (kind == Kind::track) ss.modifyLive ([idx, v] (SessionState& st) { if (isPositiveAndBelow (idx, (int) st.tracks.size())) st.tracks[(size_t) idx].volumeDb = v; });
        else if (kind == Kind::bus) ss.modifyLive ([idx, v] (SessionState& st) { if (isPositiveAndBelow (idx, (int) st.buses.size())) st.buses[(size_t) idx].volumeDb = v; });
        else ss.modifyLive ([v] (SessionState& st) { st.masterDb = v; });
        repaint (readoutArea);
    };
    pan.onValueChange = [this] {
        const float v = (float) pan.getValue() / 100.0f;
        const int idx = index;
        auto& ss = owner.getSession();
        if (kind == Kind::track) ss.modifyLive ([idx, v] (SessionState& st) { if (isPositiveAndBelow (idx, (int) st.tracks.size())) st.tracks[(size_t) idx].pan = v; });
        else if (kind == Kind::bus) ss.modifyLive ([idx, v] (SessionState& st) { if (isPositiveAndBelow (idx, (int) st.buses.size())) st.buses[(size_t) idx].pan = v; });
    };

    for (auto* b : { &solo, &mute, &arm })
    {
        addAndMakeVisible (b);
        b->setClickingTogglesState (true);
    }
    solo.setColour (TextButton::buttonOnColourId, Colour (0xffd8c23a));
    mute.setColour (TextButton::buttonOnColourId, Colour (0xffd8913a));
    arm.setColour (TextButton::buttonOnColourId, Colour (0xffc83a3a));
    solo.setVisible (kind == Kind::track);
    arm.setVisible (kind == Kind::track);
    mute.setVisible (kind != Kind::master);
    solo.onClick = [this] { const bool v = solo.getToggleState(); const int i2 = index; owner.getSession().modify ("Solo", [i2, v] (SessionState& st) { st.tracks[(size_t) i2].solo = v; }); };
    arm.onClick = [this] { const bool v = arm.getToggleState(); const int i2 = index; owner.getSession().modify ("Armar pista", [i2, v] (SessionState& st) { st.tracks[(size_t) i2].armed = v; }); };
    mute.onClick = [this] {
        latchMute = true;
        const bool v = mute.getToggleState();
        const int i2 = index;
        if (kind == Kind::track) owner.getSession().modify ("Mute", [i2, v] (SessionState& st) { st.tracks[(size_t) i2].mute = v; });
        else owner.getSession().modify ("Mute de bus", [i2, v] (SessionState& st) { st.buses[(size_t) i2].mute = v; });
    };

    addAndMakeVisible (autoMode);
    autoMode.addItemList (autoModeNames(), 1);
    autoMode.setTooltip ("Automatizacion: Off / Read (lee) / Touch (escribe mientras tocas) / Latch (sigue escribiendo al soltar) / Write (escribe todo)");
    autoMode.onChange = [this] {
        const int m = autoMode.getSelectedItemIndex();
        const int i2 = index;
        const auto k = kind;
        owner.getSession().modify ("Modo de automatizacion", [i2, m, k] (SessionState& st) {
            if (k == Kind::track && isPositiveAndBelow (i2, (int) st.tracks.size())) st.tracks[(size_t) i2].autoMode = (AutoMode) m;
            else if (k == Kind::bus && isPositiveAndBelow (i2, (int) st.buses.size())) st.buses[(size_t) i2].autoMode = (AutoMode) m;
            else if (k == Kind::master) st.masterAutoMode = (AutoMode) m;
        });
    };
    addAndMakeVisible (output);
    output.setVisible (kind == Kind::track);
    output.onChange = [this] {
        const int o2 = output.getSelectedItemIndex();
        const int i2 = index;
        owner.getSession().modify ("Salida de pista", [i2, o2] (SessionState& st) { st.tracks[(size_t) i2].output = o2; });
    };

    addAndMakeVisible (name);
    name.setJustificationType (Justification::centred);
    name.setFont (theme::uiFont (12.0f, true));
    name.setEditable (false, kind != Kind::master);
    name.onTextChange = [this] {
        const auto t = name.getText();
        const int i2 = index;
        if (kind == Kind::track) owner.getSession().modify ("Renombrar", [i2, t] (SessionState& st) { st.tracks[(size_t) i2].name = t; });
        else if (kind == Kind::bus) owner.getSession().modify ("Renombrar bus", [i2, t] (SessionState& st) { st.buses[(size_t) i2].name = t; });
    };
    refresh();
}

int ChannelStrip::insertKey() const
{
    const auto& st = owner.getSession().getState();
    if (kind == Kind::master) return Session::masterInsertKey;
    if (kind == Kind::bus) return Session::busInsertKey (index);
    return isPositiveAndBelow (index, (int) st.tracks.size()) ? st.tracks[(size_t) index].uid : 0;
}

String ChannelStrip::title() const
{
    const auto& st = owner.getSession().getState();
    if (kind == Kind::master) return "MAESTRO";
    if (kind == Kind::bus) return isPositiveAndBelow (index, (int) st.buses.size()) ? st.buses[(size_t) index].name : String();
    return isPositiveAndBelow (index, (int) st.tracks.size()) ? st.tracks[(size_t) index].name : String();
}

void ChannelStrip::refresh()
{
    const auto& st = owner.getSession().getState();
    float vol = 0.0f, pn = 0.0f;
    bool m = false, s = false, a = false;
    if (kind == Kind::track && isPositiveAndBelow (index, (int) st.tracks.size()))
    {
        const auto& t = st.tracks[(size_t) index];
        vol = t.volumeDb; pn = t.pan; m = t.mute; s = t.solo; a = t.armed;
        output.clear (dontSendNotification);
        output.addItem ("Maestro", 1);
        for (size_t b = 0; b < st.buses.size(); ++b)
            output.addItem (st.buses[b].name, (int) b + 2);
        output.setSelectedItemIndex (jlimit (0, (int) st.buses.size(), t.output), dontSendNotification);
    }
    else if (kind == Kind::bus && isPositiveAndBelow (index, (int) st.buses.size()))
    {
        const auto& b = st.buses[(size_t) index];
        vol = b.volumeDb; pn = b.pan; m = b.mute;
    }
    else
        vol = st.masterDb;
    if (! fader.isMouseButtonDown()) fader.setValue (vol, dontSendNotification);
    if (! pan.isMouseButtonDown()) pan.setValue (pn * 100.0f, dontSendNotification);
    mute.setToggleState (m, dontSendNotification);
    solo.setToggleState (s, dontSendNotification);
    arm.setToggleState (a, dontSendNotification);
    if (! name.isBeingEdited()) name.setText (title(), dontSendNotification);
    autoMode.setSelectedItemIndex ((int) Session::modeFor (st, autoIndex()), dontSendNotification);
    const auto mode = Session::modeFor (st, autoIndex());
    autoMode.setColour (ComboBox::textColourId, mode == AutoMode::off ? theme::textDim : mode == AutoMode::read ? Colour (0xff7dff9a)
                                                : Colour (0xffff6b5a));
    repaint();
}

int ChannelStrip::autoIndex() const
{
    return kind == Kind::master ? Session::masterAutoIndex : kind == Kind::bus ? Session::busAutoIndex (index) : index;
}

void ChannelStrip::automationTick (bool playing, double now)
{
    auto& s = owner.getSession();
    const int ai = autoIndex();
    const auto mode = Session::modeFor (s.getState(), ai);
    if (! playing)
    {
        lastWriteTime = -1.0;
        latchVol = latchPan = latchMute = false;
        latchedFx.clear();
        lastFx.clear();
        s.setTouched (ai, 0);
        return;
    }
    const bool writeAll = mode == AutoMode::write;
    const bool touchVolNow = fader.isMouseButtonDown(), touchPanNow = pan.isMouseButtonDown();
    if (mode == AutoMode::latch) { latchVol = latchVol || touchVolNow; latchPan = latchPan || touchPanNow; }
    const bool wVol = writeAll || ((mode == AutoMode::touch || mode == AutoMode::latch) && (touchVolNow || latchVol));
    const bool wPan = kind != Kind::master && (writeAll || ((mode == AutoMode::touch || mode == AutoMode::latch) && (touchPanNow || latchPan)));
    const bool wMute = kind != Kind::master && (writeAll || (mode == AutoMode::latch && latchMute));
    const bool wFx = mode == AutoMode::write || mode == AutoMode::latch;
    s.setTouched (ai, (juce::uint8) ((wVol ? Session::touchVol : 0) | (wPan ? Session::touchPan : 0) | (wMute ? Session::touchMute : 0)
                                     | (wFx ? Session::touchFx : 0)));
    const double t0 = lastWriteTime < 0.0 ? now : lastWriteTime;
    bool wrote = false;
    if (wVol) { s.writeAutomation (ai, "vol", t0, now, automation::dbToVolNorm ((float) fader.getValue())); wrote = true; }
    if (wPan) { s.writeAutomation (ai, "pan", t0, now, (float) pan.getValue() / 200.0f + 0.5f); wrote = true; }
    if (wMute) { s.writeAutomation (ai, "mute", t0, now, mute.getToggleState() ? 1.0f : 0.0f); wrote = true; }
    // Parametros de los inserts: se graban los que el usuario mueve (y en Write siguen escribiendose)
    if (wFx && owner.rackFor)
        if (auto* rack = owner.rackFor (insertKey(), title(), false))
            for (int sl = 0; sl < rack->size(); ++sl)
                for (int p = 0; p < jmin (128, rack->getNumParameters (sl)); ++p)
                {
                    const float v = rack->getParameterValue (sl, p);
                    const auto key = std::make_pair (sl, p);
                    auto it = lastFx.find (key);
                    if (it != lastFx.end() && std::abs (it->second - v) > 1.0e-4f)
                        latchedFx.insert (key);
                    lastFx[key] = v;
                    if (latchedFx.count (key))
                    {
                        s.writeAutomation (ai, "fx:" + String (sl) + ":" + String (p), t0, now, v);
                        wrote = true;
                    }
                }
    if (wrote) owner.noteAutomationWritten();
    lastWriteTime = now;
}

void ChannelStrip::updateMeter()
{
    auto& s = owner.getSession();
    // Los controles siguen la automatizacion en lectura
    {
        const int ai = autoIndex();
        const auto mode = Session::modeFor (s.getState(), ai);
        const auto tb = s.getTouched (ai);
        const bool playing = owner.isPlaying && owner.isPlaying();
        if (playing && mode != AutoMode::off)
        {
            if (const auto* lanes = Session::lanesFor (s.getState(), ai))
            {
                if ((tb & Session::touchVol) == 0 && ! fader.isMouseButtonDown() && automation::find (*lanes, AutomationLane::vol) != nullptr)
                {
                    fader.setValue (s.getLiveVolumeDb (ai), dontSendNotification);
                    repaint (readoutArea);
                }
                if ((tb & Session::touchPan) == 0 && ! pan.isMouseButtonDown() && kind != Kind::master && automation::find (*lanes, AutomationLane::pan) != nullptr)
                    pan.setValue (s.getLivePan (ai) * 100.0f, dontSendNotification);
            }
        }
    }
    float p[2] {};
    if (kind == Kind::track) p[0] = p[1] = s.getTrackPeak (index);
    else if (kind == Kind::bus) p[0] = p[1] = s.getBusPeak (index);
    else { p[0] = s.getMasterPeak (0); p[1] = s.getMasterPeak (1); }
    for (int ch = 0; ch < 2; ++ch)
    {
        peak[ch] = p[ch] > peak[ch] ? p[ch] : peak[ch] * 0.88f;
        if (peak[ch] >= hold[ch]) { hold[ch] = peak[ch]; holdTicks[ch] = 40; }
        else if (--holdTicks[ch] <= 0) hold[ch] *= 0.95f;
        if (p[ch] >= 1.0f) clip = true;
    }
    repaint (meterArea.expanded (2));
}

void ChannelStrip::mouseDown (const MouseEvent& e)
{
    if (meterArea.expanded (2, 20).contains (e.getPosition()) && e.y < meterArea.getY() + 6)
    {
        clip = false;
        repaint();
        return;
    }
    if (! insertArea.contains (e.getPosition()))
        return;
    const int key = insertKey();
    if (e.mods.isPopupMenu())
    {
        // Agregar rapido un insert
        owner.getHost().showPluginMenu ([this, key] (const PluginDescription& d) {
            if (auto* r = owner.rackFor ? owner.rackFor (key, title(), true) : nullptr)
            {
                String err;
                if (r->add (d, err)) r->showEditor (r->size() - 1);
                repaint();
            }
        });
        return;
    }
    if (owner.openRack)
        owner.openRack (key, title());
}

void ChannelStrip::resized()
{
    auto r = getLocalBounds().reduced (4);
    auto top = r.removeFromTop (16);
    if (kind == Kind::track) output.setBounds (r.removeFromTop (20));
    else r.removeFromTop (20);
    ignoreUnused (top);
    r.removeFromTop (2);
    autoMode.setBounds (r.removeFromTop (20));
    r.removeFromTop (16);
    insertArea = r.removeFromTop (5 * 15);
    r.removeFromTop (6);
    pan.setBounds (r.removeFromTop (44).withSizeKeepingCentre (44, 44));
    r.removeFromTop (4);
    auto btns = r.removeFromTop (22);
    const int bw = btns.getWidth() / 3;
    solo.setBounds (btns.removeFromLeft (bw).reduced (1, 0));
    mute.setBounds (btns.removeFromLeft (bw).reduced (1, 0));
    arm.setBounds (btns.reduced (1, 0));
    if (kind == Kind::bus) mute.setBounds (solo.getBounds().getUnion (arm.getBounds()));
    r.removeFromTop (6);
    name.setBounds (r.removeFromBottom (22));
    r.removeFromBottom (2);
    readoutArea = r.removeFromBottom (18);
    r.removeFromBottom (4);
    auto faderCol = r;
    scaleArea = faderCol.removeFromLeft (22);
    meterArea = faderCol.removeFromRight (16).reduced (0, 6);
    fader.setBounds (faderCol);
}

void ChannelStrip::paint (Graphics& g)
{
    auto r = getLocalBounds();
    // Cuerpo metalico con biselado
    ColourGradient grad (stripBg.brighter (0.08f), 0, 0, stripBg.darker (0.15f), (float) getWidth(), 0, false);
    g.setGradientFill (grad);
    g.fillRect (r);
    theme::drawBevel (g, r, false);

    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (10.0f, true));
    g.drawText (kind == Kind::master ? "MASTER" : kind == Kind::bus ? "BUS" : "I/O", 4, 4, getWidth() - 8, 12, Justification::centred);
    if (kind != Kind::track)
    {
        g.setColour (theme::textDim);
        g.drawText ("-> Maestro", 4, 22, getWidth() - 8, 16, Justification::centred);
    }

    // Inserts (5 ranuras, como Pro Tools)
    g.setColour (theme::textDim);
    g.drawText ("INSERTS", insertArea.getX(), insertArea.getY() - 14, insertArea.getWidth(), 12, Justification::centred);
    PluginRack* rack = owner.rackFor ? owner.rackFor (insertKey(), title(), false) : nullptr;
    for (int i = 0; i < 5; ++i)
    {
        auto slot = Rectangle<int> (insertArea.getX(), insertArea.getY() + i * 15, insertArea.getWidth(), 14);
        g.setColour (stripDark);
        g.fillRect (slot);
        theme::drawBevel (g, slot, true);
        if (rack != nullptr && i < rack->size())
        {
            g.setColour (rack->isBypassed (i) ? theme::textDim : Colour (0xff9fd3ff));
            g.setFont (theme::uiFont (10.0f));
            g.drawText (rack->getSlotName (i), slot.reduced (3, 0), Justification::centredLeft, true);
        }
    }

    // Escala de dB junto al fader
    g.setFont (theme::monoFont (9.0f));
    const auto fb = fader.getBounds();
    const int top = fb.getY() + 10, bottom = fb.getBottom() - 10;
    for (double db : { 12.0, 6.0, 0.0, -5.0, -10.0, -20.0, -30.0, -40.0, -60.0, -90.0 })
    {
        const double prop = faderRange.convertTo0to1 (db);
        const int y = bottom - (int) (prop * (bottom - top));
        g.setColour (db == 0.0 ? theme::text : theme::textDim);
        g.drawText (db <= -90.0 ? String (CharPointer_UTF8 ("\xe2\x88\x9e")) : String ((int) db), scaleArea.getX(), y - 5, scaleArea.getWidth(), 10, Justification::centredRight);
        g.drawHorizontalLine (y, (float) scaleArea.getRight() + 1, (float) scaleArea.getRight() + 5);
    }

    // Medidor estereo (verde / amarillo / rojo) con retencion de pico
    g.setColour (Colours::black);
    g.fillRect (meterArea);
    const int mw = meterArea.getWidth() / 2;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto bar = Rectangle<int> (meterArea.getX() + ch * mw + 1, meterArea.getY() + 1, mw - 2, meterArea.getHeight() - 2);
        auto toY = [&] (float lin) {
            const double db = Decibels::gainToDecibels (lin, -90.0f);
            return bar.getBottom() - (int) (faderRange.convertTo0to1 (jlimit (-90.0, 12.0, db)) * bar.getHeight());
        };
        const int y = toY (peak[ch]);
        for (int yy = bar.getBottom(); yy > y; yy -= 2)
        {
            const double db = faderRange.convertFrom0to1 ((double) (bar.getBottom() - yy) / bar.getHeight());
            g.setColour (db > -3 ? theme::meterRed : db > -12 ? theme::meterYellow : Colour (0xff3ad84f));
            g.fillRect (bar.getX(), yy - 1, bar.getWidth(), 1);
        }
        if (hold[ch] > 0.0001f)
        {
            g.setColour (Colours::white);
            g.fillRect (bar.getX(), toY (hold[ch]), bar.getWidth(), 1);
        }
    }
    g.setColour (clip ? theme::meterRed : theme::meterRed.withAlpha (0.2f));
    g.fillRect (meterArea.getX(), meterArea.getY() - 6, meterArea.getWidth(), 4);

    // Lectura numerica (estilo LCD)
    g.setColour (Colours::black);
    g.fillRect (readoutArea);
    g.setColour (lcdGreen);
    g.setFont (theme::monoFont (11.0f, true));
    const double v = fader.getValue();
    g.drawText (v <= -89.9 ? String ("-inf") : String (v, 1), readoutArea, Justification::centred);

    // Color de la pista
    if (kind == Kind::track)
    {
        const auto& st = owner.getSession().getState();
        if (isPositiveAndBelow (index, (int) st.tracks.size()))
        {
            g.setColour (Colour (st.tracks[(size_t) index].colour));
            g.fillRect (name.getBounds().getX(), name.getBounds().getBottom(), name.getWidth(), 3);
        }
    }
}

// ============================================================================
MixerConsole::MixerConsole (Session& s, PluginHost& h) : session (s), host (h)
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    session.addChangeListener (this);
    rebuild();
    startTimerHz (30);
    setSize (1100, 640);
}

MixerConsole::~MixerConsole() { session.removeChangeListener (this); }

void MixerConsole::rebuild()
{
    strips.clear();
    const auto& st = session.getState();
    for (int i = 0; i < (int) st.tracks.size(); ++i)
        content.addAndMakeVisible (strips.add (new ChannelStrip (*this, ChannelStrip::Kind::track, i)));
    for (int i = 0; i < (int) st.buses.size(); ++i)
        content.addAndMakeVisible (strips.add (new ChannelStrip (*this, ChannelStrip::Kind::bus, i)));
    content.addAndMakeVisible (strips.add (new ChannelStrip (*this, ChannelStrip::Kind::master, 0)));
    lastTracks = (int) st.tracks.size();
    lastBuses = (int) st.buses.size();
    resized();
}

void MixerConsole::paint (Graphics& g) { g.fillAll (Colour (0xff15191d)); }

void MixerConsole::resized()
{
    viewport.setBounds (getLocalBounds());
    const int h = jmax (420, getHeight() - (viewport.getHorizontalScrollBar().isVisible() ? 14 : 0));
    int x = 0;
    for (auto* s : strips)
    {
        if (s->kind == ChannelStrip::Kind::master || (s->kind == ChannelStrip::Kind::bus && s->index == 0))
            x += 10; // separacion antes de buses y maestro
        s->setBounds (x, 0, stripW, h);
        x += stripW + 2;
    }
    content.setSize (x, h);
}

void MixerConsole::timerCallback()
{
    const bool playing = isPlaying && isPlaying();
    const double now = playTime ? playTime() : 0.0;
    for (auto* s : strips)
        s->automationTick (playing, now);
    if (wasPlaying && ! playing && wroteAutomation)
    {
        wroteAutomation = false;
        session.commitGesture ("Escribir automatizacion");
    }
    wasPlaying = playing;
    for (auto* s : strips)
        s->updateMeter();
}

void MixerConsole::changeListenerCallback (ChangeBroadcaster*)
{
    const auto& st = session.getState();
    if ((int) st.tracks.size() != lastTracks || (int) st.buses.size() != lastBuses)
        rebuild();
    else
        for (auto* s : strips)
            s->refresh();
}
}
