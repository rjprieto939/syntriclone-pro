#include "ui/MixerConsole.h"
#include "fx/NativeInserts.h"
#include "fx/NativeInsertBase.h"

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
    constexpr int masterW = 124, sideW = 246, numSlots = 8;
    constexpr int eqParam[4] = { 2, 4, 3, 10 };      // graves, medios, su frecuencia, agudos (orden de los mandos del insert "eq")
    constexpr int kLowFreq = 1, kLow = 2, kMidFreq = 3, kMid = 4, kMidQ = 5, kMid2Freq = 6, kMid2 = 7, kMid2Q = 8, kHighFreq = 9, kHigh = 10;
    const float eqDefault[11] = { 20, 100, 0, 400, 0, 1, 3000, 0, 1, 10000, 0 };
}

int ConsoleEq::find (const PluginRack* r)
{
    if (r != nullptr) for (int i = 0; i < r->size(); ++i) if (r->getSlotIdentifier (i).contains ("native:eq")) return i;
    return -1;
}
float ConsoleEq::get (const PluginRack* r, int param)
{
    const int i = find (r); auto* p = i >= 0 ? r->getPlugin (i) : nullptr; if (p == nullptr) return eqDefault[param];
    if (auto* q = dynamic_cast<fx::NParam*> (p->getParameters()[param])) return q->real();
    return eqDefault[param];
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
    solo.setColour (TextButton::buttonOnColourId, Colour (0xff20b060));
    mute.setColour (TextButton::buttonOnColourId, Colour (0xffd0a020));
    arm.setColour (TextButton::buttonOnColourId, Colour (0xffc83a3a));
    arm.setTooltip ("Armar para grabar");
    addAndMakeVisible (fx);
    fx.setTooltip ("Efectos de la tira: VST3 o nativos en cadena");
    fx.onClick = [this] { owner.select (insertKey()); if (owner.openRack) owner.openRack (insertKey(), title()); };
    for (auto* k : { &lo, &hi })
    {
        addAndMakeVisible (k);
        k->setRange (-15.0, 15.0, 0.1); k->setDoubleClickReturnValue (true, 0.0); k->setTextValueSuffix (" dB"); k->setPopupDisplayEnabled (true, true, nullptr);
        const int param = k == &lo ? kLow : kHigh;
        k->onValueChange = [this, k, param] { owner.setEq (insertKey(), title(), param, (float) k->getValue()); };
    }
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
    name.setFont (theme::uiFont (11.5f));
    name.setMinimumHorizontalScale (0.7f);
    name.setBorderSize ({ 0, 2, 0, 2 });
    fader.getProperties().set ("metal", true);
    name.setEditable (false, kind != Kind::master);
    name.onTextChange = [this] {
        const auto t = name.getText();
        const int i2 = index;
        if (kind == Kind::track) owner.getSession().modify ("Renombrar", [i2, t] (SessionState& st) { st.tracks[(size_t) i2].name = t; });
        else if (kind == Kind::bus) owner.getSession().modify ("Renombrar bus", [i2, t] (SessionState& st) { st.buses[(size_t) i2].name = t; });
    };
    for (auto* c : getChildren()) c->addMouseListener (this, false);      // tocar cualquier mando elige la tira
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
    autoMode.setColour (ComboBox::textColourId, mode == AutoMode::off ? theme::textDim : mode == AutoMode::read ? theme::green : theme::red);
    for (auto* k : { &pan, &lo, &hi }) k->setColour (Slider::rotarySliderFillColourId, colour());
    fader.setColour (Slider::trackColourId, colour());
    syncEq();
    repaint();
}

Colour ChannelStrip::colour() const
{
    const auto& st = owner.getSession().getState();
    if (kind == Kind::master) return theme::wave;
    if (kind == Kind::bus) return theme::violet;
    return isPositiveAndBelow (index, (int) st.tracks.size()) ? Colour (st.tracks[(size_t) index].colour) : theme::wave;
}

void ChannelStrip::syncEq()
{
    auto* rack = owner.rackFor ? owner.rackFor (insertKey(), title(), false) : nullptr;
    if (! lo.isMouseButtonDown()) lo.setValue (ConsoleEq::get (rack, kLow), dontSendNotification);
    if (! hi.isMouseButtonDown()) hi.setValue (ConsoleEq::get (rack, kHigh), dontSendNotification);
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
    const int key = insertKey();
    owner.select (key);
    if (e.eventComponent != this) return;
    if (meterArea.expanded (4).contains (e.getPosition()))
    {
        clip = false;
        repaint();
        return;
    }
    if (! insertArea.contains (e.getPosition())) return;
    if (e.mods.isPopupMenu())
    {
        // Agregar rapido un insert
        owner.getHost().showPluginMenu ([this, key] (const PluginDescription& d) {
            if (auto* r = owner.rackFor ? owner.rackFor (key, title(), true) : nullptr)
            {
                String err;
                if (r->add (d, err)) r->showEditor (r->size() - 1);
                owner.repaint();
            }
        });
        return;
    }
    auto* rack = owner.rackFor ? owner.rackFor (key, title(), false) : nullptr;
    for (int i = 0; i < 5; ++i)
        if (slotRect (i).contains (e.getPosition()))
        {
            if (rack != nullptr && i < rack->size()) { rack->setBypassed (i, ! rack->isBypassed (i)); owner.repaint(); }
            else if (owner.openRack) owner.openRack (key, title());
            return;
        }
}

void ChannelStrip::resized()
{
    auto r = getLocalBounds().reduced (7, 0);
    r.removeFromTop (30);
    name.setBounds (r.removeFromTop (20));
    r.removeFromTop (3);
    insertArea = r.removeFromTop (17);
    r.removeFromTop (5);
    auto io = r.removeFromTop (21);
    output.setBounds (io);
    r.removeFromTop (3);
    autoMode.setBounds (r.removeFromTop (21));
    r.removeFromTop (5);
    pan.setBounds (r.removeFromTop (44).withSizeKeepingCentre (44, 44));
    r.removeFromTop (4);
    auto b = r.removeFromTop (22);
    if (kind == Kind::bus) mute.setBounds (b.reduced (1, 0));
    else if (kind == Kind::track)
    {
        const int bw = b.getWidth() / 3;
        mute.setBounds (b.removeFromLeft (bw).reduced (1, 0));
        solo.setBounds (b.removeFromLeft (bw).reduced (1, 0));
        arm.setBounds (b.reduced (1, 0));
    }
    r.removeFromTop (6);
    r.removeFromBottom (8);
    fx.setBounds (r.removeFromBottom (22).reduced (1, 0));
    r.removeFromBottom (4);
    const bool knobs = getHeight() > 470;
    lo.setVisible (knobs); hi.setVisible (knobs);
    if (knobs)
    {
        auto k = r.removeFromBottom (46).withTrimmedTop (10);
        lo.setBounds (k.removeFromLeft (k.getWidth() / 2).withSizeKeepingCentre (34, 34));
        hi.setBounds (k.withSizeKeepingCentre (34, 34));
        r.removeFromBottom (2);
    }
    readoutArea = Rectangle<int> (2, r.getBottom() - 16, getWidth() - 4, 16);
    r.removeFromBottom (16);
    const bool m = kind == Kind::master;
    fader.setBounds (r.withTrimmedLeft (m ? 36 : 22).withTrimmedRight (m ? 22 : 20));
    meterArea = { m ? 11 : 9, fader.getY() + 4, m ? 26 : 16, fader.getHeight() - 8 };
}

void ChannelStrip::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.5f);
    const bool sel = owner.selectedKey() == insertKey();
    const auto base = theme::panel, col = colour();
    g.setGradientFill (ColourGradient::vertical (base.interpolatedWith (col, 0.42f), 0.0f, base.interpolatedWith (col, 0.22f), (float) getHeight()));
    g.fillRoundedRectangle (r, 7.0f);
    {
        Path top; top.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), 28.0f, 7.0f, 7.0f, true, true, false, false);
        g.setGradientFill (ColourGradient::vertical (base.interpolatedWith (col, sel ? 0.95f : 0.70f), 0.0f, base.interpolatedWith (col, sel ? 0.75f : 0.5f), 28.0f));
        g.fillPath (top);
    }
    if (sel) { g.setColour (theme::wave.withAlpha (0.25f)); g.drawRoundedRectangle (r.expanded (0.5f), 7.5f, 3.0f); }
    g.setColour (sel ? theme::wave.brighter (0.4f) : col.withAlpha (0.8f)); g.drawRoundedRectangle (r, 7.0f, sel ? 1.6f : 1.0f);
    g.setColour (Colours::white); g.setFont (theme::uiFont (15.0f, true));
    g.drawText (kind == Kind::master ? String ("MASTER") : kind == Kind::bus ? "BUS " + String (index + 1) : String (index + 1), getLocalBounds().withHeight (30), Justification::centred);

    // ranuras 1-5: encendida = hay un efecto; clic = lo activa o lo salta
    auto* rack = owner.rackFor ? owner.rackFor (insertKey(), title(), false) : nullptr;
    for (int i = 0; i < 5; ++i)
    {
        const auto s = slotRect (i).toFloat();
        const bool has = rack != nullptr && i < rack->size(), on = has && ! rack->isBypassed (i);
        g.setColour (theme::lcdBg.withAlpha (0.6f)); g.fillRoundedRectangle (s, 3.0f);
        if (on) { g.setColour (col.withAlpha (0.55f)); g.fillRoundedRectangle (s, 3.0f); }
        g.setColour (has ? Colours::white : theme::textDim.withAlpha (0.6f)); g.setFont (theme::uiFont (10.0f, has));
        g.drawText (String (i + 1), s, Justification::centred);
    }
    g.setFont (theme::uiFont (9.0f, true)); g.setColour (theme::textDim.brighter (0.2f));
    if (kind == Kind::bus) g.drawText ("AL MASTER", output.getBounds(), Justification::centred);
    if (kind == Kind::master) { g.drawText ("SALIDA", output.getBounds(), Justification::centred); }
    if (lo.isVisible())
    {
        g.drawText ("GRAVES", lo.getBounds().withHeight (10).translated (0, -9).expanded (6, 0), Justification::centred);
        g.drawText ("AGUDOS", hi.getBounds().withHeight (10).translated (0, -9).expanded (6, 0), Justification::centred);
    }
    // medidor de barras con retencion de pico
    const int cw = meterArea.getWidth() / 2;
    for (int c = 0; c < 2; ++c)
    {
        const Rectangle<int> b (meterArea.getX() + c * cw, meterArea.getY(), cw - 1, meterArea.getHeight());
        g.setColour (theme::lcdBg); g.fillRoundedRectangle (b.toFloat().expanded (1.0f), 2.0f);
        auto pos = [] (float v) { return jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 66.0f); };
        const float lit = pos (peak[c]), pk = pos (hold[c]);
        const int n = b.getHeight() / 4;
        for (int i = 0; i < n; ++i)
        {
            const float at = (float) i / (float) jmax (1, n - 1);
            g.setColour (at <= lit && lit > 0.0f ? (at > 0.90f ? theme::red : at > 0.66f ? theme::wave.interpolatedWith (theme::hot, (at - 0.66f) / 0.24f) : theme::wave) : theme::bevelLight.withAlpha (0.25f));
            g.fillRect (b.getX(), b.getBottom() - (i + 1) * 4 + 1, b.getWidth(), 3);
        }
        if (pk > 0.01f) { g.setColour (pk > 0.90f ? theme::red : theme::amber); g.fillRect ((float) b.getX(), (float) b.getBottom() - pk * (float) b.getHeight(), (float) b.getWidth(), 2.0f); }
    }
    if (clip) { g.setColour (theme::red); g.fillRoundedRectangle (meterArea.toFloat().withHeight (4.0f).translated (0, -5.0f), 1.5f); }
    // escala y lectura
    g.setFont (theme::uiFont (9.0f));
    for (int db : { 12, 6, 0, -6, -12, -18, -24, -36, -60, -90 })
    {
        const int y = (int) fader.getPositionOfValue (db) + fader.getY();
        g.setColour (theme::textDim.withAlpha (0.5f)); g.fillRect (fader.getX() + 3, y, 5, 1);
        g.setColour (theme::text.withAlpha (0.75f)); g.drawText (db > 0 ? "+" + String (db) : db == -90 ? String ("-inf") : String (db), getWidth() - 28, y - 6, 23, 12, Justification::centredRight);
    }
    const double v = fader.getValue();
    g.setColour (theme::lcdText); g.setFont (theme::monoFont (10.0f, true));
    g.drawText (v <= -89.9 ? String ("-inf dB") : String (v, 1) + " dB", readoutArea, Justification::centred);
}

// ============================================================================
MixerConsole::MixerConsole (Session& s, PluginHost& h) : session (s), host (h)
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    for (auto* b : { &playBtn, &trackBtn, &busBtn, &resetBtn, &addFxBtn }) addAndMakeVisible (b);
    playBtn.setColour (TextButton::buttonColourId, Colour (0xff1f9a52));
    playBtn.onClick = [this] { if (isPlaying && isPlaying()) { if (onStop) onStop(); } else if (onPlay) onPlay(); };
    trackBtn.onClick = [this] { session.addTrack(); };
    busBtn.setTooltip ("Bus auxiliar: manda varias pistas a el y tratalas juntas");
    busBtn.onClick = [this] { if (session.getState().buses.size() < 16) session.addBus(); };
    resetBtn.setTooltip ("Todos los volumenes a 0 dB, paneo al centro y sin M ni S (se puede deshacer)");
    resetBtn.onClick = [this] {
        session.modify ("Mixer a cero", [] (SessionState& st) {
            for (auto& t : st.tracks) { t.volumeDb = t.pan = 0.0f; t.mute = t.solo = false; }
            for (auto& b : st.buses) { b.volumeDb = b.pan = 0.0f; b.mute = false; }
            st.masterDb = 0.0f;
        });
    };
    addFxBtn.setTooltip ("Anade, quita, ordena o abre los efectos de la tira elegida (VST3 o nativos)");
    addFxBtn.onClick = [this] { if (auto* c = chosen(); c != nullptr && openRack) openRack (c->insertKey(), c->title()); };
    for (int i = 0; i < 4; ++i)
    {
        eq[i].setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        eq[i].setTextBoxStyle (Slider::TextBoxBelow, false, 54, 15);
        if (i == 2) { eq[i].setRange (100.0, 8000.0, 1.0); eq[i].setSkewFactorFromMidPoint (800.0); eq[i].setDoubleClickReturnValue (true, 400.0); }
        else { eq[i].setRange (-15.0, 15.0, 0.1); eq[i].setDoubleClickReturnValue (true, 0.0); }
        eq[i].setTextValueSuffix (i == 2 ? " Hz" : " dB");
        eq[i].onValueChange = [this, i] { if (auto* c = chosen()) setEq (c->insertKey(), c->title(), eqParam[i], (float) eq[i].getValue()); };
        addAndMakeVisible (eq[i]);
    }
    session.addChangeListener (this);
    if (const auto& t = session.getState().tracks; ! t.empty()) selected = t[(size_t) jlimit (0, (int) t.size() - 1, session.selectedTrack)].uid;
    rebuild();
    startTimerHz (30);
    setSize (1240, 700);
}

MixerConsole::~MixerConsole() { stopTimer(); session.removeChangeListener (this); strips.clear(); }

ChannelStrip* MixerConsole::chosen() const
{
    for (auto* s : strips) if (s->insertKey() == selected) return s;
    return strips.getLast();
}
PluginRack* MixerConsole::chosenRack (bool create) const { auto* c = chosen(); return c != nullptr && rackFor ? rackFor (c->insertKey(), c->title(), create) : nullptr; }

void MixerConsole::select (int key)
{
    if (selected == key) return;
    selected = key;
    syncEq();
    repaint();
}

void MixerConsole::syncEq()
{
    const auto* rack = chosenRack();
    for (int i = 0; i < 4; ++i) if (! eq[i].isMouseButtonDown()) eq[i].setValue (ConsoleEq::get (rack, eqParam[i]), dontSendNotification);
}

void MixerConsole::setEq (int key, const String& name, int param, float value)
{
    auto* rack = rackFor ? rackFor (key, name, true) : nullptr;
    if (rack == nullptr) return;
    int slot = ConsoleEq::find (rack);
    if (slot < 0)
    {
        if (std::abs (value - eqDefault[param]) < 0.05f) return;
        for (auto& d : fx::nativeInsertDescriptions())
            if (d.fileOrIdentifier == "native:eq") { String err; rack->add (d, err); break; }
        slot = ConsoleEq::find (rack);
    }
    if (auto* p = slot >= 0 ? rack->getPlugin (slot) : nullptr)
        if (auto* q = dynamic_cast<fx::NParam*> (p->getParameters()[param])) q->setValueNotifyingHost (q->toNorm (value));
    syncEq();
    for (auto* s : strips) if (s->insertKey() == key) s->syncEq();
    repaint (curveArea);
}

void MixerConsole::rebuild()
{
    strips.clear();
    const auto& st = session.getState();
    for (int i = 0; i < (int) st.tracks.size(); ++i)
        content.addAndMakeVisible (strips.add (new ChannelStrip (*this, ChannelStrip::Kind::track, i)));
    for (int i = 0; i < (int) st.buses.size(); ++i)
        content.addAndMakeVisible (strips.add (new ChannelStrip (*this, ChannelStrip::Kind::bus, i)));
    addAndMakeVisible (strips.add (new ChannelStrip (*this, ChannelStrip::Kind::master, 0)));
    lastTracks = (int) st.tracks.size();
    lastBuses = (int) st.buses.size();
    syncEq();
    resized();
    repaint();
}

void MixerConsole::paint (Graphics& g)
{
    g.fillAll (theme::background);
    theme::drawPanelTop (g, headArea);
    {
        auto h = headArea.reduced (10, 6);
        const auto wv = h.removeFromRight (190); h.removeFromRight (8);
        const auto sp = h.removeFromRight (150); h.removeFromRight (8);
        const float db = Decibels::gainToDecibels (strips.isEmpty() ? 0.0f : strips.getLast()->level(), -70.0f);
        g.setColour (db > -0.1f ? theme::red : theme::text); g.setFont (theme::uiFont (16.0f, true));
        g.drawText (db <= -69.0f ? String ("-inf dB") : String (db, 1) + " dB", h.removeFromRight (90), Justification::centredRight);
        for (auto& b : { wv, sp }) { g.setColour (theme::lcdBg); g.fillRoundedRectangle (b.toFloat(), 4.0f); g.setColour (theme::bevelLight); g.drawRoundedRectangle (b.toFloat().reduced (0.5f), 4.0f, 1.0f); }
        const auto s = sp.reduced (4, 3);
        const float bw = (float) s.getWidth() / (float) bands.size();
        g.setGradientFill (ColourGradient::vertical (theme::hot, (float) s.getY(), theme::wave, (float) s.getBottom()));
        for (int i = 0; i < (int) bands.size(); ++i) { const float bh = bands[(size_t) i] * (float) s.getHeight(); g.fillRect ((float) s.getX() + (float) i * bw, (float) s.getBottom() - bh, bw - 1.0f, bh); }
        const auto w = wv.reduced (4, 3);
        g.setColour (theme::wave);
        for (int x = 0; x < w.getWidth(); ++x)
        {
            float pk = 0.0f;
            for (int k = x * 1024 / w.getWidth(); k < (x + 1) * 1024 / w.getWidth(); ++k) pk = jmax (pk, std::abs (scope[(size_t) jmin (1023, k)]));
            const float hh = jmax (1.0f, jmin (1.0f, pk) * (float) w.getHeight());
            g.fillRect ((float) (w.getX() + x), (float) w.getCentreY() - hh * 0.5f, 1.0f, hh);
        }
    }
    // ---- efectos y ecualizador de la tira elegida
    g.setColour (theme::panel); g.fillRoundedRectangle (sideArea.toFloat(), 8.0f);
    g.setColour (theme::bevelLight); g.drawRoundedRectangle (sideArea.toFloat().reduced (0.5f), 8.0f, 1.0f);
    auto* who = chosen();
    g.setColour (theme::text); g.setFont (theme::uiFont (13.0f, true));
    g.drawText ("Efectos - " + (who != nullptr ? who->title() : String()), sideArea.reduced (12, 8).withHeight (20), Justification::centredLeft, true);
    auto* rack = chosenRack();
    for (int i = 0; i < numSlots; ++i)
    {
        const auto r = fxRect (i).toFloat();
        if (rack != nullptr && i < rack->size())
        {
            const bool on = ! rack->isBypassed (i);
            g.setColour (theme::lcdBg); g.fillRoundedRectangle (r, 5.0f);
            g.setColour (on ? theme::palette (i * 2 + 6) : theme::bevelLight); g.fillEllipse (r.getX() + 8, r.getCentreY() - 4, 8, 8);
            g.setColour (on ? theme::text : theme::textDim); g.setFont (theme::uiFont (12.5f));
            g.drawText (rack->getSlotName (i), r.withTrimmedLeft (24).withTrimmedRight (8), Justification::centredLeft, true);
        }
        else
        {
            Path p, d; p.addRoundedRectangle (r.reduced (0.5f), 5.0f);
            const float dash[] = { 4.0f, 3.0f };
            PathStrokeType (1.0f).createDashedStroke (d, p, dash, 2);
            g.setColour (theme::bevelLight.withAlpha (0.8f)); g.fillPath (d);
            g.setColour (theme::textDim.withAlpha (0.7f)); g.setFont (theme::uiFont (12.0f)); g.drawText ("(vacio)", r.withTrimmedLeft (24), Justification::centredLeft);
        }
    }
    const char* nm[] = { "GRAVES", "MEDIOS", "FREC.", "AGUDOS" };
    g.setFont (theme::uiFont (9.5f, true)); g.setColour (theme::textDim);
    for (int i = 0; i < 4; ++i) g.drawText (nm[i], eq[i].getBounds().withHeight (12).translated (0, -12), Justification::centred);
    // curva real del "EQ de canal" de la cadena
    g.setColour (theme::waveBg); g.fillRoundedRectangle (curveArea.toFloat(), 5.0f);
    g.setColour (theme::grid);
    const auto cv = curveArea.toFloat().reduced (1.0f);
    auto xOf = [&] (double f) { return cv.getX() + (float) (std::log10 (f / 20.0) / 3.0) * cv.getWidth(); };
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) g.drawVerticalLine ((int) xOf (f), cv.getY(), cv.getBottom());
    for (int k = 1; k < 4; ++k) g.drawHorizontalLine ((int) (cv.getY() + cv.getHeight() * (float) k / 4.0f), cv.getX(), cv.getRight());
    {
        using C = dsp::IIR::Coefficients<float>;
        const double sr = 44100.0;
        auto v = [rack] (int p) { return ConsoleEq::get (rack, p); }; auto gain = [&v] (int p) { return Decibels::decibelsToGain (v (p)); };
        const C::Ptr c[] = { C::makeLowShelf (sr, v (kLowFreq), 0.707f, gain (kLow)), C::makePeakFilter (sr, v (kMidFreq), v (kMidQ), gain (kMid)),
                             C::makePeakFilter (sr, v (kMid2Freq), v (kMid2Q), gain (kMid2)), C::makeHighShelf (sr, v (kHighFreq), 0.707f, gain (kHigh)) };
        const C::Ptr hp = v (0) > 20.5f ? C::makeHighPass (sr, v (0), 0.707f) : C::Ptr();
        Path p;
        for (float x = cv.getX(); x <= cv.getRight(); x += 2.0f)
        {
            const double f = 20.0 * std::pow (10.0, 3.0 * (x - cv.getX()) / cv.getWidth());
            double mag = hp != nullptr ? hp->getMagnitudeForFrequency (f, sr) : 1.0;
            for (auto& k : c) mag *= k->getMagnitudeForFrequency (f, sr);
            const float y = jlimit (cv.getY(), cv.getBottom(), cv.getCentreY() - (float) (Decibels::gainToDecibels (mag) / 18.0) * cv.getHeight() * 0.5f);
            x == cv.getX() ? p.startNewSubPath (x, y) : p.lineTo (x, y);
        }
        Path f (p); f.lineTo (cv.getRight(), cv.getCentreY()); f.lineTo (cv.getX(), cv.getCentreY()); f.closeSubPath();
        g.setGradientFill (ColourGradient::horizontal (theme::wave.withAlpha (0.35f), cv.getX(), theme::hot.withAlpha (0.35f), cv.getRight())); g.fillPath (f);
        g.setGradientFill (ColourGradient::horizontal (theme::wave, cv.getX(), theme::hot, cv.getRight())); g.strokePath (p, PathStrokeType (2.0f));
    }
    g.setColour (theme::bevelLight); g.drawRoundedRectangle (curveArea.toFloat().reduced (0.5f), 5.0f, 1.0f);
}

void MixerConsole::mouseDown (const MouseEvent& e)
{
    auto* rack = chosenRack();
    for (int i = 0; i < numSlots; ++i)
        if (fxRect (i).contains (e.getPosition()))
        {
            if (rack == nullptr || i >= rack->size()) { if (addFxBtn.onClick) addFxBtn.onClick(); }
            else if (e.x < fxRect (i).getX() + 22) { rack->setBypassed (i, ! rack->isBypassed (i)); repaint(); }
            else rack->showEditor (i);
            return;
        }
}

void MixerConsole::resized()
{
    auto r = getLocalBounds().reduced (6);
    headArea = r.removeFromTop (40);
    {
        auto h = headArea.reduced (10, 7);
        for (auto& [b, w] : std::initializer_list<std::pair<Component*, int>> { { &playBtn, 64 }, { &trackBtn, 72 }, { &busBtn, 64 }, { &resetBtn, 104 } }) { b->setBounds (h.removeFromLeft (w)); h.removeFromLeft (6); }
    }
    r.removeFromTop (6);
    if (! strips.isEmpty()) strips.getLast()->setBounds (r.removeFromLeft (masterW));
    r.removeFromLeft (8);
    sideArea = r.removeFromRight (sideW);
    r.removeFromRight (8);
    auto s = sideArea.reduced (10, 8);
    curveArea = s.removeFromBottom (jlimit (40, 110, sideArea.getHeight() - 34 - numSlots * 27 - 118));
    s.removeFromBottom (6);
    auto k = s.removeFromBottom (58);
    for (auto& e : eq) e.setBounds (k.removeFromLeft (56));
    addFxBtn.setBounds (sideArea.getX() + 10, fxRect (numSlots).getY(), sideW - 20, 24);
    viewport.setBounds (r);
    const int n = strips.size() - 1, gap = lastBuses > 0 ? 8 : 0, wide = n * stripW + gap;
    const int h = r.getHeight() - (wide > r.getWidth() ? 12 : 0);
    int x = 0;
    for (int i = 0; i < n; ++i)
    {
        if (strips[i]->kind == ChannelStrip::Kind::bus && strips[i]->index == 0) x += gap;
        strips[i]->setBounds (x, 0, stripW - 3, h);
        x += stripW;
    }
    content.setSize (jmax (r.getWidth(), wide), h);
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
    if (wasPlaying != playing) { playBtn.setButtonText (playing ? "STOP" : "PLAY"); playBtn.setToggleState (playing, dontSendNotification); }
    wasPlaying = playing;
    for (auto* s : strips)
        s->updateMeter();
    // onda y espectro de la salida
    std::array<float, 2048> buf {};
    const int at = session.scopePos.load();
    for (int i = 0; i < 1024; ++i)
    {
        auto& v = session.scope[(size_t) ((at + i) & 1023)];
        scope[(size_t) i] = v.load (std::memory_order_relaxed);
        if (! playing) v.store (0.0f, std::memory_order_relaxed);
        buf[(size_t) i] = scope[(size_t) i] * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / 1023.0f));
    }
    fft.performFrequencyOnlyForwardTransform (buf.data(), true);
    for (int b = 0; b < (int) bands.size(); ++b)
    {
        const int a0 = jmax (1, (int) std::pow (512.0, (double) b / 40.0)), a1 = jmax (a0 + 1, (int) std::pow (512.0, (double) (b + 1) / 40.0));
        float pk = 0.0f;
        for (int k = a0; k < jmin (512, a1); ++k) pk = jmax (pk, buf[(size_t) k]);
        bands[(size_t) b] = jmax (jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (pk / 256.0f, -72.0f) + 72.0f) / 72.0f), bands[(size_t) b] * 0.86f);
    }
    // si el EQ se mueve desde su ventana o por automatizacion, los mandos lo siguen
    if (++ticks % 8 == 0) { syncEq(); for (auto* s : strips) s->syncEq(); repaint (sideArea); }
    repaint (headArea);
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
