#include "ui/MpcMixer.h"
#include "ui/CreateView.h"
#include "core/PluginHost.h"

namespace syntri
{
using namespace juce;
using namespace syntri::seq;

namespace
{
    constexpr int stripW = 90, masterW = 124, sideW = 246, numSlots = 8;
    float volToDb (float v) { return v <= 0.0001f ? -70.0f : 20.0f * std::log10 (v); }
    float dbToVol (double db) { return db <= -69.9 ? 0.0f : (float) Decibels::decibelsToGain (db); }
    String cleanName (const String& s) { const auto t = s.fromFirstOccurrenceOf (" ", false, false); return s.initialSectionContainingOnly ("0123456789").isNotEmpty() && t.isNotEmpty() ? t : s; }
}

// ============================================================================ tira
Rectangle<int> MpcMixer::Strip::slotRect (int i) const { const int w = (getWidth() - 16) / 4; return { 8 + i * w, 52, w - 2, 17 }; }
Rectangle<int> MpcMixer::Strip::meterArea() const { return { 11, fader.getY() + 4, master() ? 26 : 13, fader.getHeight() - 8 }; }

void MpcMixer::Strip::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    r.removeFromTop (pad >= 0 || master() ? 52 : 74);
    pan.setBounds (r.removeFromTop (46).withSizeKeepingCentre (44, 44));
    r.removeFromTop (4);
    auto ms = r.removeFromTop (22);
    mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (2, 0));
    solo.setBounds (ms.reduced (2, 0));
    r.removeFromTop (6);
    r.removeFromBottom (8);
    if (pad < 0) { fx.setBounds (r.removeFromBottom (22).reduced (2, 0)); r.removeFromBottom (4); }
    if (pad < 0 && ! master())
    {
        auto k = r.removeFromBottom (46).withTrimmedTop (10);
        lo.setBounds (k.removeFromLeft (k.getWidth() / 2).withSizeKeepingCentre (34, 34));
        hi.setBounds (k.withSizeKeepingCentre (34, 34));
        r.removeFromBottom (2);
    }
    r.removeFromBottom (16);   // lectura en dB
    fader.setBounds (r.withTrimmedLeft (master() ? 34 : 18).withTrimmedRight (master() ? 22 : 20));
}

void MpcMixer::Strip::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.5f);
    const bool sel = mixer.selected == channel && (pad < 0 || mixer.engine.sixteenLevelsPad.load() == pad);
    const auto base = theme::panel;
    g.setGradientFill (ColourGradient::vertical (base.interpolatedWith (colour, 0.42f), 0.0f, base.interpolatedWith (colour, 0.22f), (float) getHeight()));
    g.fillRoundedRectangle (r, 7.0f);
    {
        Path top; top.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), 28.0f, 7.0f, 7.0f, true, true, false, false);
        g.setGradientFill (ColourGradient::vertical (base.interpolatedWith (colour, sel ? 0.95f : 0.70f), 0.0f, base.interpolatedWith (colour, sel ? 0.75f : 0.5f), 28.0f));
        g.fillPath (top);
    }
    if (sel) { g.setColour (theme::wave.withAlpha (0.25f)); g.drawRoundedRectangle (r.expanded (0.5f), 7.5f, 3.0f); }
    g.setColour (sel ? theme::wave.brighter (0.4f) : colour.withAlpha (0.8f)); g.drawRoundedRectangle (r, 7.0f, sel ? 1.6f : 1.0f);
    g.setColour (Colours::white);
    g.setFont (theme::uiFont (master() ? 14.0f : 15.0f, true));
    g.drawText (number, getLocalBounds().withHeight (30), Justification::centred);
    g.setFont (theme::uiFont (11.5f));
    g.setColour (theme::text);
    g.drawFittedText (name, 5, 31, getWidth() - 10, 18, Justification::centred, 1, 0.7f);
    if (pad < 0 && ! master())
    {
        // ranuras 1-4: encendida = hay un efecto; clic = lo activa o lo salta
        auto* rack = mixer.owner.fxRackFor != nullptr ? mixer.owner.fxRackFor (channel) : nullptr;
        for (int i = 0; i < 4; ++i)
        {
            const auto s = slotRect (i).toFloat();
            const bool has = rack != nullptr && i < rack->size(), on = has && ! rack->isBypassed (i);
            g.setColour (theme::lcdBg.withAlpha (0.6f)); g.fillRoundedRectangle (s, 3.0f);
            if (on) { g.setColour (colour.withAlpha (0.55f)); g.fillRoundedRectangle (s, 3.0f); }
            g.setColour (has ? Colours::white : theme::textDim.withAlpha (0.6f)); g.setFont (theme::uiFont (10.0f, has));
            g.drawText (String (i + 1), s, Justification::centred);
        }
        g.setColour (theme::textDim.brighter (0.2f)); g.setFont (theme::uiFont (8.5f, true));
        g.drawText ("GRAVES", lo.getBounds().withHeight (10).translated (0, -9).expanded (6, 0), Justification::centred);
        g.drawText ("AGUDOS", hi.getBounds().withHeight (10).translated (0, -9).expanded (6, 0), Justification::centred);
    }
    // medidor de barras con retencion de pico
    const auto m = meterArea();
    const int cols = master() ? 2 : 1, cw = m.getWidth() / cols;
    for (int c = 0; c < cols; ++c)
    {
        const Rectangle<int> b (m.getX() + c * cw, m.getY(), cw - (cols > 1 ? 2 : 0), m.getHeight());
        g.setColour (theme::lcdBg); g.fillRoundedRectangle (b.toFloat().expanded (1.0f), 2.0f);
        auto pos = [] (float v) { return jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 66.0f); };
        const float lit = pos (meter[c]), pk = pos (hold[c]);
        const int n = b.getHeight() / 4;
        for (int i = 0; i < n; ++i)
        {
            const float at = (float) i / (float) jmax (1, n - 1);
            const auto col = at > 0.90f ? theme::red : at > 0.66f ? theme::wave.interpolatedWith (theme::hot, (at - 0.66f) / 0.24f) : theme::wave;
            g.setColour (at <= lit && lit > 0.0f ? col : theme::bevelLight.withAlpha (0.25f));
            g.fillRect (b.getX(), b.getBottom() - (i + 1) * 4 + 1, b.getWidth(), 3);
        }
        if (pk > 0.01f) { g.setColour (pk > 0.90f ? theme::red : theme::amber); g.fillRect ((float) b.getX(), (float) b.getBottom() - pk * (float) b.getHeight(), (float) b.getWidth(), 2.0f); }
    }
    // escala y lectura
    g.setFont (theme::uiFont (9.0f)); 
    for (int db : { 6, 0, -6, -12, -18, -24, -36, -60 })
    {
        if ((double) db > fader.getMaximum()) continue;
        const int y = (int) fader.getPositionOfValue (db) + fader.getY();
        g.setColour (theme::textDim.withAlpha (0.5f)); g.fillRect (fader.getX() + 3, y, 5, 1);
        g.setColour (theme::text.withAlpha (0.75f)); g.drawText (db > 0 ? "+" + String (db) : db == -60 ? String ("-inf") : String (db), getWidth() - 27, y - 6, 22, 12, Justification::centredRight);
    }
    g.setColour (theme::lcdText); g.setFont (theme::monoFont (10.0f, true));
    g.drawText (fader.getValue() <= -69.9 ? String ("-inf dB") : String (fader.getValue(), 1) + " dB", 4, fader.getBottom() + 1, getWidth() - 8, 14, Justification::centred);
}

void MpcMixer::Strip::mouseDown (const MouseEvent& e)
{
    if (pad >= 0) mixer.engine.sixteenLevelsPad = pad;
    mixer.select (channel);
    if (e.eventComponent != this || pad >= 0 || master()) return;
    if (auto* rack = mixer.owner.fxRackFor != nullptr ? mixer.owner.fxRackFor (channel) : nullptr)
        for (int i = 0; i < jmin (4, rack->size()); ++i)
            if (slotRect (i).contains (e.getPosition())) { rack->setBypassed (i, ! rack->isBypassed (i)); repaint(); }
}

// ============================================================================ consola
MpcMixer::MpcMixer (SequencerEngine& e, CreateView& o) : engine (e), owner (o), scope (1024, 0.0f)
{
    for (auto* b : { &channelsTab, &padsTab })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (771);
        addAndMakeVisible (b);
    }
    channelsTab.setToggleState (true, dontSendNotification);
    channelsTab.onClick = [this] { showPads = false; rebuild(); };
    padsTab.onClick = [this] { showPads = true; rebuild(); };
    for (auto* b : { &resetBtn, &playBtn, &addFxBtn }) addAndMakeVisible (b);
    playBtn.setColour (TextButton::buttonColourId, Colour (0xff1f9a52));
    playBtn.onClick = [this] { if (engine.isPlaying()) { if (owner.onStop) owner.onStop(); } else if (owner.onPlay) owner.onPlay(); };
    addFxBtn.setTooltip ("Anade, quita, ordena o abre los efectos del canal elegido (VST3 o nativos)");
    addFxBtn.onClick = [this] { if (owner.onOpenChannelFx) owner.onOpenChannelFx (selected); };
    resetBtn.onClick = [this] {
        for (int c = 0; c < SequencerEngine::maxChannels; ++c)
        {
            engine.channelVolume[(size_t) c] = 1.0f; engine.channelPan[(size_t) c] = 0.0f;
            engine.channelMute[(size_t) c] = false; engine.channelSolo[(size_t) c] = false;
            auto& q = engine.channelEq[(size_t) c];
            q.lowDb = 0.0f; q.midDb = 0.0f; q.midHz = 1000.0f; q.highDb = 0.0f;
        }
        for (auto& m : engine.getDrumSampler().padMute) m = false;
        for (auto& m : engine.getDrumSampler().padSolo) m = false;
        rebuild();
        changed();
    };
    for (int i = 0; i < 4; ++i)
    {
        eq[i].setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        eq[i].setTextBoxStyle (Slider::TextBoxBelow, false, 54, 15);
        if (i == 2) { eq[i].setRange (200.0, 8000.0, 1.0); eq[i].setSkewFactorFromMidPoint (1200.0); eq[i].setDoubleClickReturnValue (true, 1000.0); }
        else { eq[i].setRange (-15.0, 15.0, 0.1); eq[i].setDoubleClickReturnValue (true, 0.0); }
        eq[i].setTextValueSuffix (i == 2 ? " Hz" : " dB");
        eq[i].onValueChange = [this, i] {
            if (selected >= SequencerEngine::maxChannels) return;
            auto& q = engine.channelEq[(size_t) selected];
            const float v = (float) eq[i].getValue();
            if (i == 0) q.lowDb = v; else if (i == 1) q.midDb = v; else if (i == 2) q.midHz = v; else q.highDb = v;
            for (auto& s : strips) if (s->channel == selected && s->pad < 0) { s->lo.setValue (q.lowDb.load(), dontSendNotification); s->hi.setValue (q.highDb.load(), dontSendNotification); }
            repaint (curveArea);
        };
        eq[i].onDragEnd = [this] { changed(); };
        addAndMakeVisible (eq[i]);
    }
    viewport.setViewedComponent (&holder, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);
    masterStrip = std::make_unique<Strip> (*this, 64, -1);
    auto& m = *masterStrip;
    m.number = "MASTER"; m.name = "Salida de Crear"; m.colour = theme::wave;
    m.fader.setRange (-70.0, 6.0, 0.1); m.fader.setSkewFactorFromMidPoint (-12.0); m.fader.setDoubleClickReturnValue (true, volToDb (0.8f));
    m.fader.setValue (volToDb (engine.masterLevel.load()), dontSendNotification);
    m.fader.onValueChange = [this] { engine.masterLevel = dbToVol (masterStrip->fader.getValue()); masterStrip->repaint(); };
    m.pan.setRange (0.0, 1.0, 0.01); m.pan.setValue (engine.metronomeLevel.load(), dontSendNotification);
    m.pan.setTooltip ("Volumen del metronomo");
    m.pan.onValueChange = [this] { engine.metronomeLevel = (float) masterStrip->pan.getValue(); };
    m.mute.setClickingTogglesState (true);
    m.mute.setTooltip ("Silencia toda la salida de Crear");
    m.mute.onClick = [this] {
        // el nivel anterior se guarda en el propio boton
        if (masterStrip->mute.getToggleState()) { masterStrip->mute.getProperties().set ("nivel", engine.masterLevel.load()); engine.masterLevel = 0.0f; }
        else engine.masterLevel = (float) masterStrip->mute.getProperties().getWithDefault ("nivel", 0.8);
        masterStrip->fader.setValue (volToDb (engine.masterLevel.load()), dontSendNotification);
    };
    m.solo.setButtonText ("MET");
    m.solo.setClickingTogglesState (true);
    m.solo.setToggleState (engine.metronome.load(), dontSendNotification);
    m.solo.setTooltip ("Metronomo");
    m.solo.onClick = [this] { engine.metronome = masterStrip->solo.getToggleState(); };
    m.fx.onClick = [this] { select (64); if (owner.onOpenChannelFx) owner.onOpenChannelFx (64); };
    for (Component* c : { (Component*) &m.fader, (Component*) &m.pan, (Component*) &m.mute, (Component*) &m.solo, (Component*) &m.fx }) m.addAndMakeVisible (c);
    m.fader.getProperties().set ("metal", true);
    addAndMakeVisible (m);
    selected = jlimit (0, SequencerEngine::maxChannels - 1, engine.selectedChannel.load());
    rebuild();
    startTimerHz (25);
    setSize (1240, 700);
}

MpcMixer::~MpcMixer() { stopTimer(); strips.clear(); }

void MpcMixer::changed()
{
    owner.edited();
    owner.repaint();
}

void MpcMixer::select (int c)
{
    selected = c;
    if (c < 64) owner.selectChannel (c);
    syncEq();
    repaint();
}

void MpcMixer::syncEq()
{
    const bool ok = selected < SequencerEngine::maxChannels;
    for (auto& k : eq) k.setEnabled (ok);
    if (! ok) return;
    auto& q = engine.channelEq[(size_t) selected];
    const float v[] = { q.lowDb.load(), q.midDb.load(), q.midHz.load(), q.highDb.load() };
    for (int i = 0; i < 4; ++i) eq[i].setValue (v[i], dontSendNotification);
}

void MpcMixer::rebuild()
{
    strips.clear();
    holder.removeAllChildren();
    builtChannels = engine.getNumInstruments();
    builtBank = engine.padBank.load();
    auto knob = [] (Slider& k, double lo, double hi, double step, double def, double v, Colour c) {
        k.setRange (lo, hi, step);
        k.setDoubleClickReturnValue (true, def);
        k.setValue (v, dontSendNotification);
        k.setPopupDisplayEnabled (true, true, nullptr);
        k.setColour (Slider::rotarySliderFillColourId, c);
    };
    const int count = showPads ? 16 : jmin (builtChannels, (int) SequencerEngine::maxChannels);
    auto& smp = engine.getDrumSampler();
    for (int i = 0; i < count; ++i)
    {
        const int pad = showPads ? builtBank * 16 + i : -1, c = showPads ? 0 : i;
        auto s = std::make_unique<Strip> (*this, c, pad);
        const auto pd = smp.getPad (jmax (0, pad));
        if (showPads)
        {
            s->number = padLabel (pad); s->name = pd.name;
            s->colour = engine.padColour[(size_t) pad] != 0 ? Colour (engine.padColour[(size_t) pad]) : theme::palette (i);
        }
        else
        {
            s->number = c == 0 ? String ("PADS") : String (c); s->name = c == 0 ? String ("Bateria") : cleanName (owner.channelName (c));
            s->colour = engine.channelColour[(size_t) c] != 0 ? Colour (engine.channelColour[(size_t) c]) : c == 0 ? theme::amber : theme::palette (c - 1);
        }
        knob (s->pan, -1.0, 1.0, 0.01, 0.0, showPads ? pd.pan : engine.channelPan[(size_t) c].load(), s->colour);
        s->pan.setTooltip ("Paneo");
        s->fader.setRange (-70.0, showPads ? 6.0 : 12.0, 0.1);
        s->fader.setSkewFactorFromMidPoint (-12.0);
        s->fader.setDoubleClickReturnValue (true, 0.0);
        s->fader.setValue (volToDb (showPads ? pd.level : engine.channelVolume[(size_t) c].load()), dontSendNotification);
        s->fader.setColour (Slider::trackColourId, s->colour);
        s->fader.getProperties().set ("metal", true);
        auto* st = s.get();
        if (showPads)
        {
            s->pan.onValueChange = [this, st, pad] { auto& sp = engine.getDrumSampler(); auto p = sp.getPad (pad); p.pan = (float) st->pan.getValue(); sp.setPad (pad, p); };
            s->fader.onValueChange = [this, st, pad] { auto& sp = engine.getDrumSampler(); auto p = sp.getPad (pad); p.level = dbToVol (st->fader.getValue()); sp.setPad (pad, p); st->repaint(); };
            s->mute.setToggleState (smp.padMute[(size_t) pad].load(), dontSendNotification);
            s->solo.setToggleState (smp.padSolo[(size_t) pad].load(), dontSendNotification);
            s->mute.onClick = [this, st, pad] { engine.getDrumSampler().padMute[(size_t) pad] = st->mute.getToggleState(); changed(); };
            s->solo.onClick = [this, st, pad] { engine.getDrumSampler().padSolo[(size_t) pad] = st->solo.getToggleState(); changed(); };
        }
        else
        {
            s->pan.onValueChange = [this, st, c] { engine.channelPan[(size_t) c] = (float) st->pan.getValue(); };
            s->fader.onValueChange = [this, st, c] { engine.channelVolume[(size_t) c] = dbToVol (st->fader.getValue()); st->repaint(); };
            s->mute.setToggleState (engine.channelMute[(size_t) c].load(), dontSendNotification);
            s->solo.setToggleState (engine.channelSolo[(size_t) c].load(), dontSendNotification);
            s->mute.onClick = [this, st, c] { engine.channelMute[(size_t) c] = st->mute.getToggleState(); changed(); };
            s->solo.onClick = [this, st, c] { engine.channelSolo[(size_t) c] = st->solo.getToggleState(); changed(); };
            auto& q = engine.channelEq[(size_t) c];
            knob (s->lo, -15.0, 15.0, 0.1, 0.0, q.lowDb.load(), s->colour);
            knob (s->hi, -15.0, 15.0, 0.1, 0.0, q.highDb.load(), s->colour);
            s->lo.setTextValueSuffix (" dB"); s->hi.setTextValueSuffix (" dB");
            s->lo.onValueChange = [this, st, c] { engine.channelEq[(size_t) c].lowDb = (float) st->lo.getValue(); if (selected == c) { syncEq(); repaint (curveArea); } };
            s->hi.onValueChange = [this, st, c] { engine.channelEq[(size_t) c].highDb = (float) st->hi.getValue(); if (selected == c) { syncEq(); repaint (curveArea); } };
            s->fx.setTooltip ("Efectos del canal: VST3 o nativos en cadena (reverb, compresor, EQ...)");
            s->fx.onClick = [this, c] { select (c); if (owner.onOpenChannelFx) owner.onOpenChannelFx (c); };
            for (Component* k : { (Component*) &s->lo, (Component*) &s->hi, (Component*) &s->fx }) s->addAndMakeVisible (k);
        }
        for (auto* k : { &s->pan, &s->lo, &s->hi, &s->fader }) k->onDragEnd = [this] { changed(); };
        s->mute.setClickingTogglesState (true);
        s->solo.setClickingTogglesState (true);
        s->mute.setColour (TextButton::buttonOnColourId, Colour (0xffd0a020));
        s->solo.setColour (TextButton::buttonOnColourId, Colour (0xff20b060));
        for (Component* k : { (Component*) &s->fader, (Component*) &s->pan, (Component*) &s->mute, (Component*) &s->solo }) s->addAndMakeVisible (k);
        holder.addAndMakeVisible (*s);
        strips.push_back (std::move (s));
    }
    if (showPads || (selected != 64 && selected >= count)) selected = 0;
    syncEq();
    resized();
    repaint();
}

void MpcMixer::timerCallback()
{
    if ((showPads && builtBank != engine.padBank.load()) || (! showPads && builtChannels != engine.getNumInstruments())) { rebuild(); return; }
    playBtn.setButtonText (engine.isPlaying() ? "STOP" : "PLAY");
    playBtn.setToggleState (engine.isPlaying(), dontSendNotification);
    auto feed = [] (Strip& s, int i, float p) {
        s.meter[i] = jmax (p, s.meter[i] * 0.85f);
        if (s.meter[i] >= s.hold[i]) { s.hold[i] = s.meter[i]; s.holdTicks[i] = 30; }
        else if (--s.holdTicks[i] <= 0) s.hold[i] *= 0.9f;
    };
    for (auto& s : strips)
    {
        feed (*s, 0, s->pad >= 0 ? engine.getDrumSampler().padPeak[(size_t) s->pad].exchange (0.0f) : engine.channelPeak[(size_t) s->channel].exchange (0.0f));
        // el fader sigue lo que se mueva desde el rack o la automatizacion
        if (s->pad < 0 && ! s->fader.isMouseButtonDown()) s->fader.setValue (volToDb (engine.channelVolume[(size_t) s->channel].load()), dontSendNotification);
        s->repaint();
    }
    auto& m = *masterStrip;
    m.colour = theme::wave;
    for (int c = 0; c < 2; ++c) feed (m, c, engine.masterPeak[(size_t) c].exchange (0.0f));
    if (! m.fader.isMouseButtonDown()) m.fader.setValue (volToDb (engine.masterLevel.load()), dontSendNotification);
    m.repaint();
    // onda y espectro de la salida
    std::array<float, 2048> buf {};
    const int at = engine.scopePos.load();
    for (int i = 0; i < 1024; ++i) { scope[(size_t) i] = engine.scope[(size_t) ((at + i) & 1023)]; buf[(size_t) i] = scope[(size_t) i] * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / 1023.0f)); }
    fft.performFrequencyOnlyForwardTransform (buf.data(), true);
    for (int b = 0; b < (int) bands.size(); ++b)
    {
        const int a0 = jmax (1, (int) std::pow (512.0, (double) b / 40.0)), a1 = jmax (a0 + 1, (int) std::pow (512.0, (double) (b + 1) / 40.0));
        float pk = 0.0f;
        for (int k = a0; k < jmin (512, a1); ++k) pk = jmax (pk, buf[(size_t) k]);
        const float v = jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (pk / 256.0f, -72.0f) + 72.0f) / 72.0f);
        bands[(size_t) b] = jmax (v, bands[(size_t) b] * 0.86f);
    }
    repaint (headArea);
    repaint (sideArea);
}

void MpcMixer::paint (Graphics& g)
{
    g.fillAll (theme::background);
    theme::drawPanelTop (g, headArea);
    {
        auto h = headArea.reduced (10, 6);
        const auto wv = h.removeFromRight (190); h.removeFromRight (8);
        const auto sp = h.removeFromRight (150); h.removeFromRight (8);
        const float db = Decibels::gainToDecibels (jmax (masterStrip->hold[0], masterStrip->hold[1]), -70.0f);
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
    // ---- efectos y ecualizador del canal elegido
    g.setColour (theme::panel); g.fillRoundedRectangle (sideArea.toFloat(), 8.0f);
    g.setColour (theme::bevelLight); g.drawRoundedRectangle (sideArea.toFloat().reduced (0.5f), 8.0f, 1.0f);
    const String who = selected == 64 ? String ("Master") : selected == 0 ? String ("Pads") : owner.channelName (selected);
    g.setColour (theme::text); g.setFont (theme::uiFont (13.0f, true));
    g.drawText ("Efectos - " + who, sideArea.reduced (12, 8).withHeight (20), Justification::centredLeft, true);
    auto* rack = owner.fxRackFor != nullptr ? owner.fxRackFor (selected) : nullptr;
    for (int i = 0; i < numSlots; ++i)
    {
        const auto r = fxRect (i).toFloat();
        const bool has = rack != nullptr && i < rack->size();
        if (has)
        {
            const bool on = ! rack->isBypassed (i);
            const auto c = theme::palette (i * 2 + 6);
            g.setColour (theme::lcdBg); g.fillRoundedRectangle (r, 5.0f);
            g.setColour (on ? c : theme::bevelLight); g.fillEllipse (r.getX() + 8, r.getCentreY() - 4, 8, 8);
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
    // curva real del EQ: graves 100 Hz, medios ajustables, agudos 8 kHz
    g.setColour (theme::waveBg); g.fillRoundedRectangle (curveArea.toFloat(), 5.0f);
    g.setColour (theme::grid);
    const auto cv = curveArea.toFloat().reduced (1.0f);
    auto xOf = [&] (double f) { return cv.getX() + (float) (std::log10 (f / 20.0) / 3.0) * cv.getWidth(); };
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) g.drawVerticalLine ((int) xOf (f), cv.getY(), cv.getBottom());
    for (int k = 1; k < 4; ++k) g.drawHorizontalLine ((int) (cv.getY() + cv.getHeight() * (float) k / 4.0f), cv.getX(), cv.getRight());
    if (selected < SequencerEngine::maxChannels)
    {
        auto& q = engine.channelEq[(size_t) selected];
        const double sr = 44100.0;
        const auto lo = dsp::IIR::Coefficients<float>::makeLowShelf (sr, 100.0f, 0.707f, Decibels::decibelsToGain (q.lowDb.load()));
        const auto mi = dsp::IIR::Coefficients<float>::makePeakFilter (sr, q.midHz.load(), 0.9f, Decibels::decibelsToGain (q.midDb.load()));
        const auto hi = dsp::IIR::Coefficients<float>::makeHighShelf (sr, 8000.0f, 0.707f, Decibels::decibelsToGain (q.highDb.load()));
        Path p;
        for (float x = cv.getX(); x <= cv.getRight(); x += 2.0f)
        {
            const double f = 20.0 * std::pow (10.0, 3.0 * (x - cv.getX()) / cv.getWidth());
            const double mag = lo->getMagnitudeForFrequency (f, sr) * mi->getMagnitudeForFrequency (f, sr) * hi->getMagnitudeForFrequency (f, sr);
            const float y = jlimit (cv.getY(), cv.getBottom(), cv.getCentreY() - (float) (Decibels::gainToDecibels (mag) / 18.0) * cv.getHeight() * 0.5f);
            x == cv.getX() ? p.startNewSubPath (x, y) : p.lineTo (x, y);
        }
        Path f (p); f.lineTo (cv.getRight(), cv.getCentreY()); f.lineTo (cv.getX(), cv.getCentreY()); f.closeSubPath();
        g.setGradientFill (ColourGradient::horizontal (theme::wave.withAlpha (0.35f), cv.getX(), theme::hot.withAlpha (0.35f), cv.getRight())); g.fillPath (f);
        g.setGradientFill (ColourGradient::horizontal (theme::wave, cv.getX(), theme::hot, cv.getRight())); g.strokePath (p, PathStrokeType (2.0f));
    }
    g.setColour (theme::bevelLight); g.drawRoundedRectangle (curveArea.toFloat().reduced (0.5f), 5.0f, 1.0f);
}

void MpcMixer::mouseDown (const MouseEvent& e)
{
    auto* rack = owner.fxRackFor != nullptr ? owner.fxRackFor (selected) : nullptr;
    for (int i = 0; i < numSlots; ++i)
        if (fxRect (i).contains (e.getPosition()))
        {
            if (rack == nullptr || i >= rack->size()) { if (owner.onOpenChannelFx) owner.onOpenChannelFx (selected); }
            else if (e.x < fxRect (i).getX() + 22) { rack->setBypassed (i, ! rack->isBypassed (i)); repaint(); }
            else rack->showEditor (i);
            return;
        }
}

void MpcMixer::mouseDoubleClick (const MouseEvent&) {}

void MpcMixer::resized()
{
    auto r = getLocalBounds().reduced (6);
    headArea = r.removeFromTop (40);
    {
        auto h = headArea.reduced (10, 7);
        for (auto& [b, w] : std::initializer_list<std::pair<Component*, int>> { { &playBtn, 64 }, { &channelsTab, 90 }, { &padsTab, 64 }, { &resetBtn, 104 } }) { b->setBounds (h.removeFromLeft (w)); h.removeFromLeft (6); }
    }
    r.removeFromTop (6);
    masterStrip->setBounds (r.removeFromLeft (masterW));
    r.removeFromLeft (8);
    sideArea = r.removeFromRight (sideW);
    r.removeFromRight (8);
    auto s = sideArea.reduced (10, 8);
    curveArea = s.removeFromBottom (jlimit (60, 110, sideArea.getHeight() - 34 - numSlots * 27 - 118));
    s.removeFromBottom (6);
    auto k = s.removeFromBottom (58);
    for (auto& e : eq) e.setBounds (k.removeFromLeft (56));
    s.removeFromBottom (18);
    addFxBtn.setBounds (sideArea.getX() + 10, fxRect (numSlots).getY(), sideW - 20, 24);
    viewport.setBounds (r);
    const bool scroll = (int) strips.size() * stripW > r.getWidth();
    const int h = r.getHeight() - (scroll ? 12 : 0);
    holder.setSize (jmax (r.getWidth(), (int) strips.size() * stripW), h);
    for (size_t i = 0; i < strips.size(); ++i)
        strips[i]->setBounds ((int) i * stripW, 0, stripW - 3, h);
}
}
