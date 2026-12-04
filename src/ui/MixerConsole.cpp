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
    name.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 11.5f, Font::bold)));
    name.setColour (Label::textColourId, hw::displayInk (hw::DisplayType::vfdBlue));
    fader.getProperties().set ("noNumbers", true);
    fader.getProperties().set ("noScale", true);
    fader.getProperties().set ("capColour", (kind == Kind::master ? Colour (0xffd23a2e) : kind == Kind::bus ? Colour (0xff3a7bd5) : Colour (0xffe2e2e2)).toString());
    pan.getProperties().set ("capColour", Colour (0xffe6e6e6).toString());
    solo.getProperties().set ("litColour", Colour (0xffffd23a).toString());
    mute.getProperties().set ("litColour", Colour (0xffff8f2a).toString());
    arm.getProperties().set ("litColour", Colour (0xffff3030).toString());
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
    // modulo de canal de consola: chapa cepillada, borde y tornillos
    hw::Skin s = owner.skin;
    const Colour base = kind == Kind::master ? Colour (0xff5a4a4a) : kind == Kind::bus ? Colour (0xff3f4a5a) : Colour (0xff4a4f55);
    s.panel = base.brighter (0.15f);
    s.panel2 = base.darker (0.35f);
    hw::drawPanel (g, r, s);
    g.setColour (Colours::black.withAlpha (0.75f));
    g.drawRect (r, 1);
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawVerticalLine (1, 0, (float) getHeight());
    for (auto p : { Point<float> (8, 6), Point<float> ((float) getWidth() - 8, 6), Point<float> (8, (float) getHeight() - 6), Point<float> ((float) getWidth() - 8, (float) getHeight() - 6) })
        hw::drawScrew (g, p, 3.0f);

    g.setColour (s.silk.withAlpha (0.8f));
    g.setFont (Font (FontOptions ("Arial", 9.5f, Font::bold)));
    g.drawText (kind == Kind::master ? "MASTER" : kind == Kind::bus ? "BUS" : "I/O", 4, 4, getWidth() - 8, 12, Justification::centred);
    if (kind != Kind::track)
        g.drawText ("-> MAESTRO", 4, 22, getWidth() - 8, 16, Justification::centred);

    // Inserts (5 ranuras, como Pro Tools): ventanitas oscuras embutidas
    g.drawText ("INSERTS", insertArea.getX(), insertArea.getY() - 14, insertArea.getWidth(), 12, Justification::centred);
    PluginRack* rack = owner.rackFor ? owner.rackFor (insertKey(), title(), false) : nullptr;
    for (int i = 0; i < 5; ++i)
    {
        auto slot = Rectangle<int> (insertArea.getX(), insertArea.getY() + i * 15, insertArea.getWidth(), 14);
        g.setColour (Colour (0xff0a0c0e));
        g.fillRoundedRectangle (slot.toFloat(), 2.0f);
        g.setColour (Colours::white.withAlpha (0.1f));
        g.drawHorizontalLine (slot.getBottom(), (float) slot.getX() + 1, (float) slot.getRight() - 1);
        if (rack != nullptr && i < rack->size())
        {
            g.setColour (rack->isBypassed (i) ? Colour (0xff5a6670) : hw::displayInk (hw::DisplayType::vfdBlue));
            g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 9.5f, Font::plain)));
            g.drawText (rack->getSlotName (i), slot.reduced (3, 0), Justification::centredLeft, true);
        }
    }

    // Escala de dB serigrafiada junto al fader
    g.setFont (Font (FontOptions ("Arial", 8.5f, Font::bold)));
    const auto fb = fader.getBounds();
    const int top = fb.getY() + 10, bottom = fb.getBottom() - 10;
    for (double db : { 12.0, 6.0, 0.0, -5.0, -10.0, -20.0, -30.0, -40.0, -60.0, -90.0 })
    {
        const double prop = faderRange.convertTo0to1 (db);
        const int y = bottom - (int) (prop * (bottom - top));
        g.setColour (db == 0.0 ? s.silk : s.silk.withAlpha (0.7f));
        g.drawText (db <= -90.0 ? String (CharPointer_UTF8 ("\xe2\x88\x9e")) : String ((int) db), scaleArea.getX(), y - 5, scaleArea.getWidth(), 10, Justification::centredRight);
        g.drawHorizontalLine (y, (float) scaleArea.getRight() + 1, (float) scaleArea.getRight() + 5);
    }

    // Medidores de LED estereo con retencion de pico y LED de saturacion
    const int mw = meterArea.getWidth() / 2;
    for (int ch = 0; ch < 2; ++ch)
        hw::drawLedMeter (g, { meterArea.getX() + ch * mw, meterArea.getY(), mw - 1, meterArea.getHeight() }, peak[ch], hold[ch]);
    {
        auto led = Rectangle<float> ((float) meterArea.getCentreX() - 4.0f, (float) meterArea.getY() - 10.0f, 8.0f, 8.0f);
        if (clip) { g.setColour (Colour (0xffff2a1a).withAlpha (0.4f)); g.fillEllipse (led.expanded (3.0f)); }
        g.setColour (clip ? Colour (0xffff2a1a) : Colour (0xff3a0c08));
        g.fillEllipse (led);
    }

    // Lectura numerica en pantalla
    const double v = fader.getValue();
    hw::drawDisplay (g, readoutArea.expanded (2, 3), hw::DisplayType::ledRed, v <= -89.9 ? String ("-inf") : String (v, 1));

    // Franja de nombre (scribble strip) con el color de la pista
    hw::drawDisplay (g, name.getBounds().expanded (2), hw::DisplayType::vfdBlue, {});
    if (kind == Kind::track)
    {
        const auto& st = owner.getSession().getState();
        if (isPositiveAndBelow (index, (int) st.tracks.size()))
        {
            g.setColour (Colour (st.tracks[(size_t) index].colour));
            g.fillRect (name.getBounds().getX(), name.getBounds().getBottom() + 3, name.getWidth(), 3);
        }
    }
}

// ============================================================================
MixerConsole::MixerConsole (Session& s, PluginHost& h) : session (s), host (h)
{
    setLookAndFeel (&look);
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    session.addChangeListener (this);
    rebuild();
    startTimerHz (30);
    setSize (1100, 640);
}

MixerConsole::~MixerConsole() { session.removeChangeListener (this); strips.clear(); setLookAndFeel (nullptr); }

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

void MixerConsole::paint (Graphics& g)
{
    // bastidor de la consola: madera a los lados como las mesas de estudio
    hw::drawPanel (g, getLocalBounds(), skin);
}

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
