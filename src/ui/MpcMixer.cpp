#include "ui/MpcMixer.h"
#include "ui/CreateView.h"

namespace syntri
{
using namespace juce;
using namespace syntri::seq;

namespace
{
    constexpr int stripW = 96;
    float volToDb (float v) { return v <= 0.0001f ? -70.0f : 20.0f * std::log10 (v); }
}

void MpcMixer::Strip::resized()
{
    auto r = getLocalBounds().reduced (6, 8);
    name.setBounds (r.removeFromTop (34));
    r.removeFromTop (6);
    if (hasEq)
    {
        Slider* eq[4] = { &eqHi, &eqMid, &eqHz, &eqLo };
        for (int i = 0; i < 4; ++i)
        {
            auto row = r.removeFromTop (46);
            eqLbl[i].setBounds (row.removeFromTop (12));
            eq[i]->setBounds (row.withSizeKeepingCentre (44, 34));
        }
        r.removeFromTop (4);
    }
    if (hasFx) fx.setBounds (r.removeFromTop (24).reduced (8, 1));
    r.removeFromTop (2);
    pan.setBounds (r.removeFromTop (46).withSizeKeepingCentre (46, 42));
    auto ms = r.removeFromTop (26);
    mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (2, 1));
    solo.setBounds (ms.reduced (2, 1));
    r.removeFromTop (8);
    r.removeFromBottom (6);
    fader.setBounds (r.withTrimmedRight (20));
}

void MpcMixer::Strip::paint (Graphics& g)
{
    auto r = getLocalBounds();
    // modulo de canal: chapa cepillada con borde, tornillos y bandas separadoras
    hw::Skin s = *skin;
    s.panel = stripColour.brighter (0.15f);
    s.panel2 = stripColour.darker (0.35f);
    hw::drawPanel (g, r, s);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.drawRect (r, 1);
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawVerticalLine (1, 0, (float) getHeight());
    hw::drawScrew (g, { 9.0f, 5.0f }, 3.0f);
    hw::drawScrew (g, { getWidth() - 9.0f, 5.0f }, 3.0f);
    hw::drawScrew (g, { 9.0f, getHeight() - 5.0f }, 3.0f);
    hw::drawScrew (g, { getWidth() - 9.0f, getHeight() - 5.0f }, 3.0f);
    // franja de nombre (scribble strip)
    auto nb = name.getBounds().expanded (2);
    hw::drawDisplay (g, nb, hw::DisplayType::vfdBlue, {});
    if (hasEq)
    {
        g.setColour (Colours::black.withAlpha (0.4f));
        auto eqArea = Rectangle<int> (4, eqHi.getY() - 16, getWidth() - 8, eqLo.getBottom() - eqHi.getY() + 20);
        g.drawRoundedRectangle (eqArea.toFloat(), 3.0f, 1.0f);
        g.setColour (s.silk.withAlpha (0.6f));
        g.setFont (Font (FontOptions ("Arial", 8.5f, Font::bold)));
        g.drawText ("EQ", eqArea.getX() + 4, eqArea.getY() + 1, 20, 10, Justification::centredLeft);
    }
    g.setColour (s.silk.withAlpha (0.7f));
    g.setFont (Font (FontOptions ("Arial", 8.5f, Font::bold)));
    g.drawText ("PAN", pan.getBounds().withHeight (10).translated (0, -6), Justification::centred);
    g.drawText ("L", pan.getX() - 2, pan.getBottom() - 12, 10, 10, Justification::centred);
    g.drawText ("R", pan.getRight() - 8, pan.getBottom() - 12, 10, 10, Justification::centred);
    // medidor de LED con retencion de pico
    const auto fb = fader.getBounds();
    hw::drawLedMeter (g, { fb.getRight() + 3, fb.getY() + 2, 10, fb.getHeight() - 28 }, meter, hold);
}

MpcMixer::MpcMixer (SequencerEngine& e, CreateView& o) : engine (e), owner (o), skin (hw::skinFor ("mixer")), look (skin)
{
    setLookAndFeel (&look);
    for (auto* b : { &channelsTab, &padsTab })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (771);
        addAndMakeVisible (b);
    }
    channelsTab.setToggleState (true, dontSendNotification);
    channelsTab.onClick = [this] { showPads = false; rebuild(); };
    padsTab.onClick = [this] { showPads = true; rebuild(); };
    addAndMakeVisible (resetBtn);
    addAndMakeVisible (masterFxBtn);
    masterFxBtn.setTooltip ("Efectos en la salida maestra de la vista Crear (limitador, EQ, VST3...)");
    masterFxBtn.onClick = [this] { if (owner.onOpenChannelFx) owner.onOpenChannelFx (64); };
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
    viewport.setViewedComponent (&holder, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);
    rebuild();
    startTimerHz (25);
    setSize (1000, 720);
}

void MpcMixer::changed()
{
    owner.edited();
    owner.repaint();
}

void MpcMixer::rebuild()
{
    strips.clear();
    holder.removeAllChildren();
    auto makeKnob = [] (Slider& k, double mn, double mx, double def, const String& suffix, double skewMid) {
        k.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k.setRange (mn, mx, 0.1);
        if (skewMid > 0) k.setSkewFactorFromMidPoint (skewMid);
        k.setDoubleClickReturnValue (true, def);
        k.setTextValueSuffix (suffix);
        k.setPopupDisplayEnabled (true, true, nullptr);
    };
    if (! showPads)
    {
        builtChannels = engine.getNumInstruments();
        for (int c = 0; c < jmin (builtChannels, SequencerEngine::maxChannels); ++c)
        {
            auto s = std::make_unique<Strip>();
            s->name.setText (owner.channelName (c), dontSendNotification);
            s->stripColour = Colour (0xff4a4f55);
            s->name.setJustificationType (Justification::centred);
            s->name.setFont (theme::uiFont (11.0f, true));
            s->name.setMinimumHorizontalScale (0.6f);
            const char* lbls[4] = { "AGUDOS", "MEDIOS", "FREC.", "GRAVES" };
            Slider* eq[4] = { &s->eqHi, &s->eqMid, &s->eqHz, &s->eqLo };
            auto& q = engine.channelEq[(size_t) c];
            for (int i = 0; i < 4; ++i)
            {
                s->eqLbl[i].setText (lbls[i], dontSendNotification);
                s->eqLbl[i].setFont (theme::uiFont (9.5f, true));
                s->eqLbl[i].setJustificationType (Justification::centred);
                s->eqLbl[i].setColour (Label::textColourId, Colour (0xffe6e9ec));
                eq[i]->getProperties().set ("capColour", (i == 0 ? Colour (0xffd8463b) : i == 1 ? Colour (0xff3fae5a) : i == 2 ? Colour (0xff2f8f4a) : Colour (0xff3a7bd5)).toString());
                if (i == 2) makeKnob (*eq[i], 200.0, 8000.0, 1000.0, " Hz", 1200.0);
                else makeKnob (*eq[i], -15.0, 15.0, 0.0, " dB", 0);
                s->addAndMakeVisible (s->eqLbl[i]);
                s->addAndMakeVisible (*eq[i]);
            }
            s->eqHi.setValue (q.highDb.load(), dontSendNotification);
            s->eqMid.setValue (q.midDb.load(), dontSendNotification);
            s->eqHz.setValue (q.midHz.load(), dontSendNotification);
            s->eqLo.setValue (q.lowDb.load(), dontSendNotification);
            s->eqHi.onValueChange = [this, c, k = &s->eqHi] { engine.channelEq[(size_t) c].highDb = (float) k->getValue(); };
            s->eqMid.onValueChange = [this, c, k = &s->eqMid] { engine.channelEq[(size_t) c].midDb = (float) k->getValue(); };
            s->eqHz.onValueChange = [this, c, k = &s->eqHz] { engine.channelEq[(size_t) c].midHz = (float) k->getValue(); };
            s->eqLo.onValueChange = [this, c, k = &s->eqLo] { engine.channelEq[(size_t) c].lowDb = (float) k->getValue(); };
            for (auto* k : eq) k->onDragEnd = [this] { changed(); };
            makeKnob (s->pan, -1.0, 1.0, 0.0, "", 0);
            s->pan.setRange (-1.0, 1.0, 0.01);
            s->pan.setValue (engine.channelPan[(size_t) c].load(), dontSendNotification);
            s->pan.onValueChange = [this, c, k = &s->pan] { engine.channelPan[(size_t) c] = (float) k->getValue(); };
            s->pan.onDragEnd = [this] { changed(); };
            s->fader.setRange (-70.0, 12.0, 0.1);
            s->fader.setSkewFactorFromMidPoint (-12.0);
            s->fader.setTextValueSuffix (" dB");
            s->fader.setTextBoxStyle (Slider::TextBoxBelow, false, 60, 18);
            s->fader.setDoubleClickReturnValue (true, 0.0);
            s->fader.setValue (volToDb (engine.channelVolume[(size_t) c].load()), dontSendNotification);
            s->fader.onValueChange = [this, c, f = &s->fader] {
                const double db = f->getValue();
                engine.channelVolume[(size_t) c] = db <= -69.9 ? 0.0f : (float) Decibels::decibelsToGain (db);
            };
            s->fader.onDragEnd = [this] { changed(); };
            s->mute.setClickingTogglesState (true);
            s->solo.setClickingTogglesState (true);
            s->mute.setColour (TextButton::buttonOnColourId, Colour (0xffd0a020));
            s->solo.setColour (TextButton::buttonOnColourId, Colour (0xff20a0d0));
            s->mute.setToggleState (engine.channelMute[(size_t) c].load(), dontSendNotification);
            s->solo.setToggleState (engine.channelSolo[(size_t) c].load(), dontSendNotification);
            s->mute.onClick = [this, c, b = &s->mute] { engine.channelMute[(size_t) c] = b->getToggleState(); changed(); };
            s->solo.onClick = [this, c, b = &s->solo] { engine.channelSolo[(size_t) c] = b->getToggleState(); changed(); };
            s->peak = [this, c] { return engine.channelPeak[(size_t) c].exchange (0.0f); };
            s->hasFx = true;
            s->fx.setTooltip ("Efectos del canal: VST3 o nativos en cadena (reverb, compresor, EQ...)");
            s->fx.setColour (TextButton::buttonColourId, engine.channelFx[(size_t) c].load() != nullptr && ! engine.channelFx[(size_t) c].load()->isEmpty()
                                                              ? Colour (0xff3a6a2a) : Colour (0xff2a2f36));
            s->fx.onClick = [this, c] { if (owner.onOpenChannelFx) owner.onOpenChannelFx (c); };
            s->addAndMakeVisible (s->fx);
            strips.push_back (std::move (s));
        }
    }
    else
    {
        builtBank = engine.padBank.load();
        auto& smp = engine.getDrumSampler();
        for (int i = 0; i < 16; ++i)
        {
            const int pad = builtBank * 16 + i;
            auto s = std::make_unique<Strip>();
            s->hasEq = false;
            const auto pd = smp.getPad (pad);
            s->name.setText (padLabel (pad) + "\n" + pd.name, dontSendNotification);
            s->stripColour = Colour (0xff3e444b);
            s->name.setJustificationType (Justification::centred);
            s->name.setFont (theme::uiFont (11.0f, true));
            s->name.setMinimumHorizontalScale (0.6f);
            makeKnob (s->pan, -1.0, 1.0, 0.0, "", 0);
            s->pan.setRange (-1.0, 1.0, 0.01);
            s->pan.setValue (pd.pan, dontSendNotification);
            s->pan.onValueChange = [this, pad, k = &s->pan] {
                auto& sp = engine.getDrumSampler();
                auto p = sp.getPad (pad);
                p.pan = (float) k->getValue();
                sp.setPad (pad, p);
            };
            s->pan.onDragEnd = [this] { changed(); };
            s->fader.setRange (-70.0, 6.0, 0.1);
            s->fader.setSkewFactorFromMidPoint (-12.0);
            s->fader.setTextValueSuffix (" dB");
            s->fader.setTextBoxStyle (Slider::TextBoxBelow, false, 60, 18);
            s->fader.setDoubleClickReturnValue (true, 0.0);
            s->fader.setValue (volToDb (pd.level), dontSendNotification);
            s->fader.onValueChange = [this, pad, f = &s->fader] {
                auto& sp = engine.getDrumSampler();
                auto p = sp.getPad (pad);
                const double db = f->getValue();
                p.level = db <= -69.9 ? 0.0f : (float) Decibels::decibelsToGain (db);
                sp.setPad (pad, p);
            };
            s->fader.onDragEnd = [this] { changed(); };
            s->mute.setClickingTogglesState (true);
            s->solo.setClickingTogglesState (true);
            s->mute.setColour (TextButton::buttonOnColourId, Colour (0xffd0a020));
            s->solo.setColour (TextButton::buttonOnColourId, Colour (0xff20a0d0));
            s->mute.setToggleState (smp.padMute[(size_t) pad].load(), dontSendNotification);
            s->solo.setToggleState (smp.padSolo[(size_t) pad].load(), dontSendNotification);
            s->mute.onClick = [this, pad, b = &s->mute] { engine.getDrumSampler().padMute[(size_t) pad] = b->getToggleState(); changed(); };
            s->solo.onClick = [this, pad, b = &s->solo] { engine.getDrumSampler().padSolo[(size_t) pad] = b->getToggleState(); changed(); };
            s->peak = [this, pad, last = std::make_shared<int> (engine.padHits[(size_t) pad].load())] {
                const int h = engine.padHits[(size_t) pad].load();
                if (h == *last) return 0.0f;
                *last = h;
                return jlimit (0.0f, 1.0f, engine.padActivity[(size_t) pad].load() / 127.0f);
            };
            strips.push_back (std::move (s));
        }
    }
    for (auto& s : strips)
    {
        s->skin = &skin;
        s->name.setColour (Label::textColourId, hw::displayInk (hw::DisplayType::vfdBlue));
        s->name.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 11.0f, Font::bold)));
        s->pan.getProperties().set ("capColour", Colour (0xffe6e6e6).toString());
        s->mute.getProperties().set ("litColour", Colour (0xffffb020).toString());
        s->solo.getProperties().set ("litColour", Colour (0xff35c8ff).toString());
        s->fx.getProperties().set ("litColour", Colour (0xff4cd964).toString());
        s->fx.setClickingTogglesState (false);
        s->fx.setToggleState (s->hasFx && s->fx.findColour (TextButton::buttonColourId) == Colour (0xff3a6a2a), dontSendNotification);
        s->fader.setTextBoxStyle (Slider::TextBoxBelow, false, 62, 18);
        s->fader.getProperties().set ("noNumbers", true);
        s->fader.setColour (Slider::textBoxTextColourId, hw::displayInk (hw::DisplayType::ledRed));
        s->fader.setColour (Slider::textBoxBackgroundColourId, hw::displayBack (hw::DisplayType::ledRed));
        s->fader.setColour (Slider::textBoxOutlineColourId, Colours::black);
        for (Component* c : { (Component*) &s->name, (Component*) &s->fader, (Component*) &s->pan, (Component*) &s->mute, (Component*) &s->solo })
            s->addAndMakeVisible (c);
        holder.addAndMakeVisible (*s);
    }
    resized();
}

void MpcMixer::timerCallback()
{
    if (showPads && builtBank != engine.padBank.load()) { rebuild(); return; }
    if (! showPads && builtChannels != engine.getNumInstruments()) { rebuild(); return; }
    for (auto& s : strips)
    {
        const float p = s->peak ? s->peak() : 0.0f;
        s->meter = jmax (p, s->meter * 0.85f);
        if (s->meter >= s->hold) { s->hold = s->meter; s->holdTicks = 30; }
        else if (--s->holdTicks <= 0) s->hold *= 0.9f;
        s->repaint();
    }
}

void MpcMixer::paint (Graphics& g)
{
    hw::drawPanel (g, getLocalBounds(), skin);
    auto head = getLocalBounds().removeFromTop (76);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRect (head);
    g.setColour (skin.silk.withAlpha (0.75f));
    g.setFont (theme::uiFont (11.0f));
    g.drawText (showPads ? "Pads del banco actual: nivel, paneo, mute y solo (como el mixer de programa de la MPC)"
                         : "Canales del rack: EQ de 3 bandas (agudos 8 kHz, medios ajustables, graves 100 Hz), paneo, mute, solo y volumen",
                getLocalBounds().reduced (10).removeFromTop (60).removeFromBottom (20), Justification::centredLeft);
}

void MpcMixer::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (30);
    channelsTab.setBounds (top.removeFromLeft (170));
    top.removeFromLeft (6);
    padsTab.setBounds (top.removeFromLeft (170));
    resetBtn.setBounds (top.removeFromRight (130));
    top.removeFromRight (6);
    masterFxBtn.setBounds (top.removeFromRight (120));
    r.removeFromTop (30);
    viewport.setBounds (r);
    const int h = r.getHeight() - 12;
    holder.setSize (jmax (r.getWidth(), (int) strips.size() * stripW), h);
    for (size_t i = 0; i < strips.size(); ++i)
        strips[i]->setBounds ((int) i * stripW, 0, stripW - 2, h);
}
}
