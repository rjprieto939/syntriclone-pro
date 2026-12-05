#include "ui/ThunderEditor.h"
#include "ui/InAppWindow.h"

namespace syntri
{
using namespace juce;
using namespace seq;

namespace
{
    const Colour panelBlack (0xff121212), silk (0xffeeeeea), silkDim (0xff9a9a96), ledRed (0xffff2a1a), ledOff (0xff3a0d0a),
                 keyGrey (0xffd9d9d4), keyDark (0xff2a2a2a), cheek (0xff070707);
    constexpr int W = 1240, H = 820, headerH = 34;

    class TDLook : public LookAndFeel_V4
    {
    public:
        void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
        {
            auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
            const bool big = s.getProperties().contains ("big");
            const float d = jmin (r.getWidth(), r.getHeight()) - (big ? 22.0f : 20.0f);
            auto c = r.withSizeKeepingCentre (d, d);
            const auto ctr = c.getCentre();
            // escala serigrafiada 0-10
            g.setFont (theme::uiFont (big ? 9.5f : 8.0f));
            for (int i = 0; i <= 10; ++i)
            {
                const float a = a0 + (a1 - a0) * i / 10.0f;
                const float r0 = d * 0.5f + 1.5f, r1 = d * 0.5f + 4.0f;
                g.setColour (silk.withAlpha (0.75f));
                g.drawLine (ctr.x + std::sin (a) * r0, ctr.y - std::cos (a) * r0, ctr.x + std::sin (a) * r1, ctr.y - std::cos (a) * r1, 1.0f);
                if (i % 2 == 0 || big)
                {
                    const float rt = d * 0.5f + 9.5f;
                    g.setColour (silkDim);
                    g.drawText (String (i), Rectangle<float> (ctr.x + std::sin (a) * rt - 8, ctr.y - std::cos (a) * rt - 5, 16, 10), Justification::centred);
                }
            }
            // sombra, faldon y tapa del mando
            g.setColour (Colours::black.withAlpha (0.6f));
            g.fillEllipse (c.translated (1.5f, 2.5f));
            ColourGradient skirt (Colour (0xff4a4a4a), c.getX(), c.getY(), Colour (0xff0a0a0a), c.getRight(), c.getBottom(), false);
            g.setGradientFill (skirt);
            g.fillEllipse (c);
            auto cap = c.reduced (d * 0.13f);
            ColourGradient capG (Colour (0xff2e2e2e), cap.getCentreX(), cap.getY(), Colour (0xff111111), cap.getCentreX(), cap.getBottom(), false);
            g.setGradientFill (capG);
            g.fillEllipse (cap);
            // estrias del mando
            g.setColour (Colours::white.withAlpha (0.05f));
            for (int i = 0; i < 24; ++i)
            {
                const float a = MathConstants<float>::twoPi * i / 24.0f;
                g.drawLine (ctr.x + std::sin (a) * d * 0.37f, ctr.y - std::cos (a) * d * 0.37f, ctr.x + std::sin (a) * d * 0.5f, ctr.y - std::cos (a) * d * 0.5f, 1.0f);
            }
            const float ang = a0 + pos * (a1 - a0);
            g.setColour (Colours::white);
            g.drawLine (ctr.x + std::sin (ang) * d * 0.1f, ctr.y - std::cos (ang) * d * 0.1f, ctr.x + std::sin (ang) * d * 0.47f, ctr.y - std::cos (ang) * d * 0.47f, big ? 3.0f : 2.2f);
        }
    };
    TDLook& look() { static TDLook l; return l; }

    void drawLed (Graphics& g, Point<float> c, float r, float bright)
    {
        g.setColour (ledOff);
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
        if (bright > 0.01f)
        {
            g.setColour (ledRed.withAlpha (0.25f * bright));
            g.fillEllipse (c.x - r * 2.2f, c.y - r * 2.2f, r * 4.4f, r * 4.4f);
            g.setColour (ledRed.withAlpha (jlimit (0.0f, 1.0f, bright)));
            g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
            g.setColour (Colours::white.withAlpha (0.45f * bright));
            g.fillEllipse (c.x - r * 0.4f, c.y - r * 0.55f, r * 0.7f, r * 0.6f);
        }
    }

    void drawRubberButton (Graphics& g, Rectangle<float> r, bool lit, bool light = false)
    {
        g.setColour (Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 3.0f);
        ColourGradient gr (light ? Colour (0xffe6e6e1) : Colour (0xff3a3a3a), r.getX(), r.getY(), light ? Colour (0xffb5b5b0) : Colour (0xff1c1c1c), r.getX(), r.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (r, 3.0f);
        if (lit)
        {
            g.setColour (ledRed.withAlpha (light ? 0.55f : 0.8f));
            g.fillRoundedRectangle (r.reduced (r.getWidth() * 0.18f, r.getHeight() * 0.22f), 2.0f);
            g.setColour (ledRed.withAlpha (0.18f));
            g.fillRoundedRectangle (r.expanded (2.0f), 4.0f);
        }
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }

    const char* row0Legend[] = { "\xc3\xb7" "8", "\xc3\xb7" "4", "\xc3\xb7" "2", "\xc3\xb7" "4/3", "x1", "x2", "x3/2", "x4", "A", "B", "C", "RND", "FWD", "BWD", "PP", "RND" };
    const char* row2Legend[] = { "TUNE", "DECAY", "P1", "P2", "VCF", "DRIVE", "FX", "LVL", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%" };
    const char* keyLegend[4][3] = { { "x2", "1/2", "2/3" }, { "x3", "1/3", "3/4" }, { "x4", "1/4", "4/5" }, { "x5", "1/8", "7/8" } };
    const int probVals[] = { 100, 90, 50, 25, 10 };
}

ThunderEditor::ThunderEditor (SequencerEngine& e, int ch) : engine (e), channel (ch)
{
    td = dynamic_cast<ThunderDrum*> (engine.getInstrument (channel));
    jassert (td != nullptr);
    setLookAndFeel (&look());
    setWantsKeyboardFocus (true);
    const char* vlabels[] = { "TUNE", "DECAY", "PARAM 1", "PARAM 2", "CUTOFF", "DRIVE", "FX SEND", "LEVEL" };
    for (int v = 0; v < 4; ++v)
    {
        for (int k = 0; k < 8; ++k) addKnob (td->indexOf (ThunderDrum::paramId (v, k)), vlabels[k], v, k);
        switches.push_back ({ td->indexOf (ThunderDrum::paramId (v, ThunderDrum::algo)), 3, {}, "ALGO", { "1", "2", "3" } });
        switches.push_back ({ td->indexOf (ThunderDrum::paramId (v, ThunderDrum::mode)), 3, {}, "MODE", { "1", "2", "3" } });
        switches.push_back ({ td->indexOf (ThunderDrum::paramId (v, ThunderDrum::vcf)), 3, {}, "VCF", { "HP", "BP", "LP" } });
    }
    addKnob (td->indexOf ("bbdTime"), "TIME");
    addKnob (td->indexOf ("bbdFb"), "FEEDBACK");
    addKnob (td->indexOf ("bbdLfo"), "LFO RATE");
    addKnob (td->indexOf ("bbdDepth"), "MOD. DEPTH");
    switches.push_back ({ td->indexOf ("bbdMode"), 2, {}, "MODE", { "SHORT", "LONG" } });
    switches.push_back ({ td->indexOf ("bbdColour"), 2, {}, "COLOUR", { "CLEAN", "VINTAGE" } });
    addKnob (td->indexOf ("volume"), "VOLUME");
    addKnob (td->indexOf ("masterSend"), "MASTER SEND");
    addKnob (td->indexOf ("compThr"), "COMP. THRSHLD");
    addKnob (td->indexOf ("compAmt"), "COMP. AMT");
    addKnob (td->indexOf ("modRate"), "RATE", -1, -1, true);
    addKnob (td->indexOf ("modLvl"), "MOD LVL");

    tempoKnob = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox);
    tempoKnob->getProperties().set ("big", true);
    tempoKnob->setRange (40.0, 240.0, 0.1);
    tempoKnob->setValue (engine.getTempo(), dontSendNotification);
    tempoKnob->setPopupDisplayEnabled (true, true, this);
    tempoKnob->setTextValueSuffix (" BPM");
    tempoKnob->setTooltip ("TEMPO (BPM de todo el proyecto)");
    tempoKnob->onValueChange = [this] { engine.setTempo (tempoKnob->getValue()); };
    addAndMakeVisible (*tempoKnob);

    auto mk = [this] (const char* id, const char* label, Mod m = none) { buttons.push_back ({ m, id, label, {} }); };
    mk ("shift", "SHIFT", shift); mk ("shuffle", "SHUFFLE", shuffle); mk ("last", "LAST", last); mk ("clear", "CLEAR", clear);
    mk ("rec", "REC"); mk ("play", "PLAY/STOP"); mk ("reset", "RESET");
    mk ("pattern", "PATTERN", pattern); mk ("kit", "KIT", kit); mk ("sync", "SYNC"); mk ("mod", "MOD", mod);
    mk ("ratchet", "RATCHET", ratchet); mk ("odds1", "ODDS1", odds1); mk ("odds2", "ODDS2", odds2); mk ("prob", "PROB", prob);
    mk ("wave", "WAVE");

    rebuildPresetBox();
    presetBox.setTextWhenNothingSelected ("Kits de fabrica y propios...");
    addAndMakeVisible (savePresetBtn);
    addAndMakeVisible (deletePresetBtn);
    savePresetBtn.setTooltip ("Guarda el sonido actual de las 4 voces, BBD y master como preset propio");
    savePresetBtn.onClick = [this] {
        auto* w = new InAppAlert ("Guardar preset", "Nombre del preset:", MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", ParamInstrument::isUserPreset (td->presetName) ? td->presetName.substring (ParamInstrument::userPrefix().length()) : td->presetName + " (mio)");
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r) {
            if (r == 1 && td->saveUserPreset (w->getTextEditorContents ("name")).isNotEmpty()) { rebuildPresetBox(); say ("Preset guardado"); if (onChanged) onChanged(); }
        }), true);
    };
    deletePresetBtn.setTooltip ("Borra el preset propio seleccionado");
    deletePresetBtn.onClick = [this] {
        if (! ParamInstrument::isUserPreset (td->presetName)) { say ("Solo se pueden borrar los presets propios"); return; }
        td->deleteUserPreset (td->presetName);
        td->presetName = td->presetName.substring (ParamInstrument::userPrefix().length());
        rebuildPresetBox();
        say ("Preset borrado");
    };
    presetBox.onChange = [this] {
        if (td->applyPreset (presetBox.getText())) { refresh(); if (onChanged) onChanged(); say ("Kit: " + presetBox.getText()); }
    };
    addAndMakeVisible (presetBox);
    setSize (W, H);
    refresh();
    startTimerHz (30);
}

ThunderEditor::~ThunderEditor() { setLookAndFeel (nullptr); }

void ThunderEditor::rebuildPresetBox()
{
    presetBox.clear (dontSendNotification);
    for (auto& p : td->allPresets()) presetBox.addItem (p.name, presetBox.getNumItems() + 1);
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == td->presetName) presetBox.setSelectedItemIndex (i, dontSendNotification);
}

void ThunderEditor::addKnob (int param, const String& label, int voice, int vp, bool big)
{
    if (param < 0) return;
    auto k = std::make_unique<Knob>();
    k->param = param; k->voice = voice; k->vp = vp; k->label = label; k->big = big;
    const auto& info = td->getParamInfo()[(size_t) param];
    k->s = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox);
    if (big) k->s->getProperties().set ("big", true);
    k->s->setRange (info.min, info.max, 0.0);
    k->s->setDoubleClickReturnValue (true, info.def);
    k->s->setPopupDisplayEnabled (true, true, this);
    k->s->setNumDecimalPlacesToDisplay (2);
    auto* kp = k.get();
    k->s->onValueChange = [this, kp] { knobMoved (*kp); };
    addAndMakeVisible (*k->s);
    knobs.push_back (std::move (k));
}

void ThunderEditor::knobMoved (Knob& k)
{
    const float v = (float) k.s->getValue();
    // paso seleccionado (clic derecho): el mando de esa voz escribe un parameter lock
    if (k.voice >= 0 && k.voice == selRow && selCol >= 0)
    {
        td->editTrack (selRow, [this, &k, v] (ThunderDrum::Track& t) { t.steps[(size_t) selCol].lock[(size_t) k.vp] = v; });
        say ("LOCK paso " + String (selCol + 1) + ": " + k.label + " = " + String (v * 10.0f, 1));
        return;
    }
    td->set (k.param, v);
    if (k.voice >= 0) td->recordMove (k.voice, k.vp, v);
    if (onChanged) onChanged();
    if (onParamMoved && k.s->isMouseButtonDown())
    {
        const auto& inf = td->getParamInfo()[(size_t) k.param];
        onParamMoved (k.param, (v - inf.min) / jmax (1.0e-6f, inf.max - inf.min));
    }
}

void ThunderEditor::refresh()
{
    for (auto& k : knobs)
        if (! k->s->isMouseButtonDown() && std::abs (k->s->getValue() - td->get (k->param)) > 1.0e-5)
            k->s->setValue (td->get (k->param), dontSendNotification);
    if (! tempoKnob->isMouseButtonDown() && std::abs (tempoKnob->getValue() - engine.getTempo()) > 0.01)
        tempoKnob->setValue (engine.getTempo(), dontSendNotification);
    for (int i = 0; i < presetBox.getNumItems(); ++i)
        if (presetBox.getItemText (i) == td->presetName) presetBox.setSelectedItemIndex (i, dontSendNotification);
    // descripcion del algoritmo de cada voz
    for (auto& k : knobs)
        if (k->voice >= 0)
        {
            const int a = (int) td->get (ThunderDrum::paramId (k->voice, ThunderDrum::algo));
            String tip = "VOICE " + String (k->voice + 1) + " - " + k->label;
            if (k->vp == ThunderDrum::p1) tip << " (" << ThunderDrum::p1Name (k->voice, a) << ")";
            if (k->vp == ThunderDrum::p2) tip << " (" << ThunderDrum::p2Name (k->voice, a) << ")";
            if (k->vp == ThunderDrum::decay) tip << " (al maximo: drone)";
            k->s->setTooltip (tip + "  - clic derecho en un paso para grabar un lock");
        }
}

void ThunderEditor::resized()
{
    panelArea = getLocalBounds().withTrimmedTop (headerH);
    presetBox.setBounds (getWidth() - 470, 5, 280, 24);
    savePresetBtn.setBounds (getWidth() - 184, 5, 110, 24);
    deletePresetBtn.setBounds (getWidth() - 70, 5, 60, 24);
    const int top = headerH + 10;
    for (int v = 0; v < 4; ++v)
    {
        voiceCols[(size_t) v] = { 34 + v * 200, top, 196, 482 };
        for (auto& k : knobs)
            if (k->voice == v)
            {
                const int col = k->vp % 2, row = k->vp / 2;
                k->s->setBounds (voiceCols[(size_t) v].getX() + 18 + col * 86, top + 60 + row * 86, 76, 76);
            }
    }
    bbdCol = { 842, top, 180, 482 };
    masterCol = { 1030, top, 180, 482 };
    auto placeKnobs = [this] (Rectangle<int> col, std::initializer_list<const char*> ids) {
        int i = 0;
        for (auto* id : ids)
        {
            const int pi = td->indexOf (id);
            for (auto& k : knobs)
                if (k->param == pi) k->s->setBounds (col.getX() + 10 + (i % 2) * 84, col.getY() + 60 + (i / 2) * 120, 76, 76);
            ++i;
        }
    };
    placeKnobs (bbdCol, { "bbdTime", "bbdFb", "bbdLfo", "bbdDepth" });
    placeKnobs (masterCol, { "volume", "masterSend", "compThr", "compAmt" });
    // interruptores
    int si = 0;
    for (int v = 0; v < 4; ++v)
        for (int k = 0; k < 3; ++k)
            switches[(size_t) si++].r = { voiceCols[(size_t) v].getX() + 8 + k * 62, top + 430, 56, 44 };
    switches[(size_t) si++].r = { bbdCol.getX() + 10, top + 430, 76, 44 };
    switches[(size_t) si++].r = { bbdCol.getX() + 94, top + 430, 76, 44 };

    // seccion inferior
    tempoArea = { 34, 540, 216, 250 };
    tempoKnob->setBounds (tempoArea.getX() + 48, 548, 120, 120);
    gridArea = { 262, 540, 16 * 40, 230 };
    keysArea = { 914, 540, 80, 230 };
    for (int v = 0; v < 4; ++v) keyRects[(size_t) v] = cellRect (v, 0).withX (keysArea.getX() + 6).withWidth (62).expanded (0, 2);
    modArea = { 1004, 540, 206, 250 };
    modLed = { modArea.getX() + 14, 556, 12, 12 };
    for (auto& k : knobs)
    {
        if (k->param == td->indexOf ("modRate")) k->s->setBounds (modArea.getX() + 34, 546, 104, 104);
        if (k->param == td->indexOf ("modLvl")) k->s->setBounds (modArea.getX() + 144, 566, 60, 60);
    }
    waveArea = { modArea.getX() + 8, 652, 120, 22 };
    for (auto& b : buttons)
    {
        static const std::map<String, std::pair<int, int>> tempoPos { { "shift", { 0, 0 } }, { "shuffle", { 1, 0 } }, { "last", { 2, 0 } }, { "clear", { 3, 0 } },
                                                                      { "rec", { 0, 1 } }, { "play", { 1, 1 } }, { "reset", { 3, 1 } } };
        static const std::map<String, std::pair<int, int>> modPos { { "pattern", { 0, 0 } }, { "kit", { 1, 0 } }, { "sync", { 2, 0 } }, { "mod", { 3, 0 } },
                                                                    { "ratchet", { 0, 1 } }, { "odds1", { 1, 1 } }, { "odds2", { 2, 1 } }, { "prob", { 3, 1 } } };
        if (auto it = tempoPos.find (b.id); it != tempoPos.end())
            b.r = { tempoArea.getX() + 4 + it->second.first * 53, 692 + it->second.second * 46, 44, 24 };
        else if (auto it2 = modPos.find (b.id); it2 != modPos.end())
            b.r = { modArea.getX() + 6 + it2->second.first * 50, 716 + it2->second.second * 42, 42, 22 };
        else if (b.id == "wave")
            b.r = { modArea.getX() + 152, 656, 42, 18 };
    }
}

Rectangle<int> ThunderEditor::cellRect (int row, int col) const
{
    static const int rowY[] = { 586, 624, 702, 740 };
    return { gridArea.getX() + col * 40 + 4, rowY[jlimit (0, 3, row)], 32, 30 };
}

void ThunderEditor::paint (Graphics& g)
{
    // cabecera del canal
    g.fillAll (Colour (0xff1b1b1d));
    g.setColour (Colours::white.withAlpha (0.7f));
    g.setFont (theme::uiFont (12.0f, true));
    g.drawText ("TRUENO DS-4  -  sintetizador de percusion (arquitectura estilo Perkons HD-01)", 10, 0, 700, headerH, Justification::centredLeft);
    if (flashTicks > 0)
    {
        g.setColour (Colour (0xffffb347));
        g.drawText (flash, 470, 0, 290, headerH, Justification::centredRight);
    }
    // frontal negro con mejillas negras y tornillos
    auto p = panelArea;
    g.setColour (panelBlack);
    g.fillRect (p);
    g.setColour (Colours::white.withAlpha (0.015f));
    for (int y = p.getY(); y < p.getBottom(); y += 3) g.drawHorizontalLine (y, (float) p.getX(), (float) p.getRight());
    for (auto r : { p.withWidth (22), p.withLeft (p.getRight() - 22) })
    {
        ColourGradient cg (Colour (0xff1d1d1d), (float) r.getX(), 0, cheek, (float) r.getRight(), 0, false);
        g.setGradientFill (cg);
        g.fillRect (r);
    }
    g.setColour (Colour (0xff6a6a6a));
    for (auto pt : { Point<float> (28.0f, (float) p.getY() + 6), Point<float> ((float) p.getRight() - 28, (float) p.getY() + 6),
                     Point<float> (28.0f, (float) p.getBottom() - 6), Point<float> ((float) p.getRight() - 28, (float) p.getBottom() - 6) })
    {
        g.setColour (Colour (0xff555555)); g.fillEllipse (pt.x - 3.5f, pt.y - 3.5f, 7, 7);
        g.setColour (Colour (0xff1a1a1a)); g.drawLine (pt.x - 2.5f, pt.y, pt.x + 2.5f, pt.y, 1.2f);
    }

    // columnas de voz
    auto title = [&g] (Rectangle<int> r, const String& t, float h = 13.0f) {
        g.setColour (silk);
        g.setFont (theme::uiFont (h, true));
        g.drawText (t, r, Justification::centred);
    };
    for (int v = 0; v < 4; ++v)
    {
        const auto c = voiceCols[(size_t) v];
        g.setColour (Colours::white.withAlpha (0.12f));
        if (v > 0) g.drawVerticalLine (c.getX() - 3, (float) c.getY(), (float) c.getBottom());
        drawLed (g, { (float) c.getCentreX() - 40.0f, (float) c.getY() + 12 }, 4.5f, jlimit (0.0f, 1.0f, td->voiceMeter (v) * 3.0f));
        title (c.withHeight (24).withTrimmedLeft (10), "VOICE " + String (v + 1));
        const int a = (int) td->get (ThunderDrum::paramId (v, ThunderDrum::algo)), m = (int) td->get (ThunderDrum::paramId (v, ThunderDrum::mode));
        g.setColour (silkDim);
        g.setFont (theme::uiFont (9.5f));
        g.drawText (ThunderDrum::algoName (v, a) + " / " + ThunderDrum::modeName (v, a, m), c.withY (c.getY() + 26).withHeight (14), Justification::centred);
        if (td->getPattern().tracks[(size_t) v].muted)
        {
            g.setColour (Colour (0xffff6a3d));
            g.drawText ("MUTE", c.withY (c.getY() + 4).withHeight (14).removeFromRight (40), Justification::centred);
        }
    }
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawVerticalLine (bbdCol.getX() - 4, (float) bbdCol.getY(), (float) bbdCol.getBottom());
    g.drawVerticalLine (masterCol.getX() - 4, (float) masterCol.getY(), (float) masterCol.getBottom());
    title (bbdCol.withHeight (24), "BBD");
    title (masterCol.withHeight (24), "MASTER");
    g.setColour (silkDim);
    g.setFont (theme::uiFont (9.5f));
    g.drawText ("delay de cubeta", bbdCol.withY (bbdCol.getY() + 26).withHeight (14), Justification::centred);
    g.drawText ("suma + compresor", masterCol.withY (masterCol.getY() + 26).withHeight (14), Justification::centred);
    // etiquetas de los mandos
    for (auto& k : knobs)
    {
        auto b = k->s->getBounds();
        g.setColour (silk);
        g.setFont (theme::uiFont (k->big ? 11.0f : 10.0f, true));
        if (k->param == td->indexOf ("modRate")) continue;
        g.drawText (k->label, b.getX() - 14, b.getBottom() - 2, b.getWidth() + 28, 14, Justification::centred);
        if (k->voice >= 0 && k->voice == selRow && selCol >= 0)
        {
            const float lk = td->getPattern().tracks[(size_t) selRow].steps[(size_t) selCol].lock[(size_t) k->vp];
            if (! std::isnan (lk))
            {
                g.setColour (Colour (0xffffb347));
                g.setFont (theme::uiFont (9.0f, true));
                g.drawText ("L " + String (lk * 10.0f, 1), b.getRight() - 30, b.getY(), 34, 12, Justification::centredRight);
            }
        }
    }
    // interruptores de palanca
    for (auto& s : switches)
    {
        if (s.param < 0) continue;
        const int pos = (int) std::round (td->get (s.param));
        g.setColour (silk);
        g.setFont (theme::uiFont (9.5f, true));
        g.drawText (s.title, s.r.withHeight (12), Justification::centred);
        g.setFont (theme::uiFont (8.5f));
        g.setColour (silkDim);
        auto leg = s.r.withY (s.r.getY() + 12).withHeight (11);
        for (int i = 0; i < s.positions; ++i)
            g.drawText (s.legends[i], leg.getX() + i * leg.getWidth() / s.positions, leg.getY(), leg.getWidth() / s.positions, 11, Justification::centred);
        auto slot = s.r.withTrimmedTop (25).reduced (4, 2).toFloat();
        g.setColour (Colour (0xff050505));
        g.fillRoundedRectangle (slot, 4.0f);
        g.setColour (Colour (0xff555555));
        g.drawRoundedRectangle (slot, 4.0f, 1.0f);
        // tuerca y palanca metalica
        const float px = slot.getX() + slot.getWidth() * (s.positions == 3 ? (0.18f + 0.32f * pos) : (pos == 0 ? 0.28f : 0.72f));
        const float cx = slot.getCentreX(), cy = slot.getCentreY();
        g.setColour (Colour (0xffa0a0a0));
        g.fillEllipse (cx - 5, cy - 5, 10, 10);
        Path lever;
        lever.startNewSubPath (cx, cy);
        lever.lineTo (px, cy - 2);
        g.setColour (Colour (0xffd8d8d8));
        g.strokePath (lever, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Colours::white);
        g.fillEllipse (px - 4.5f, cy - 6.5f, 9, 9);
    }

    // separacion de la mitad inferior
    g.setColour (Colours::white.withAlpha (0.18f));
    g.drawHorizontalLine (530, 34.0f, (float) W - 34);

    // seccion de tempo
    g.setColour (silk);
    g.setFont (theme::uiFont (11.0f, true));
    g.drawText ("TEMPO", tempoKnob->getBounds().translated (0, 112).withHeight (14), Justification::centred);
    g.setFont (theme::uiFont (10.0f));
    g.setColour (silkDim);
    g.drawText (String (engine.getTempo(), 1) + " BPM", tempoKnob->getBounds().translated (0, 125).withHeight (12), Justification::centred);

    // rejilla de pasos
    const auto ptn = td->getPattern();
    const int tick = (int) (Time::getMillisecondCounter() / 160);
    g.setFont (theme::uiFont (9.0f, true));
    auto group = [&g, this] (int y, int c0, int c1, const String& t) {
        auto r = Rectangle<int> (gridArea.getX() + c0 * 40 + 2, y, (c1 - c0 + 1) * 40 - 4, 12);
        g.setColour (silkDim);
        g.drawHorizontalLine (y + 6, (float) r.getX(), (float) r.getRight());
        g.setColour (panelBlack);
        const int tw = (int) (t.length() * 6.2f) + 10;
        g.fillRect (r.getCentreX() - tw / 2, y, tw, 12);
        g.setColour (silk);
        g.drawText (t, r, Justification::centred);
    };
    group (546, 0, 3, "DIVIDE"); group (546, 4, 7, "MULTIPLY"); group (546, 8, 11, "GROOVE"); group (546, 12, 15, "PLAY MODE");
    group (662, 0, 7, "MODULATION DESTINATION"); group (662, 8, 15, "MODULATION DEPTH");
    g.setFont (theme::uiFont (8.5f));
    for (int c = 0; c < 16; ++c)
    {
        g.setColour (silkDim);
        g.drawText (String (CharPointer_UTF8 (row0Legend[c])), gridArea.getX() + c * 40, 562, 40, 12, Justification::centred);
        g.drawText (row2Legend[c], gridArea.getX() + c * 40, 678, 40, 12, Justification::centred);
        g.drawText (String (c + 1), gridArea.getX() + c * 40, 770, 40, 12, Justification::centred);
    }
    for (int r = 0; r < 4; ++r)
    {
        const auto& tr = ptn.tracks[(size_t) r];
        const int ps = td->currentStep (r);
        for (int c = 0; c < 16; ++c)
        {
            const auto& st = tr.steps[(size_t) c];
            float led = 0.0f;
            bool accentMark = false, lockMark = false;
            for (float lk : st.lock) lockMark = lockMark || ! std::isnan (lk);
            switch (activeMod)
            {
                case shift:
                    led = (c < 8 && c == tr.rate) || (c >= 8 && c < 12 && tr.groove == c - 7) || (c >= 12 && tr.playMode == c - 12) ? 1.0f : 0.0f; break;
                case last: led = c == tr.last - 1 ? 1.0f : (c < tr.last ? 0.25f : 0.0f); break;
                case shuffle: led = c == tr.shuffle ? 1.0f : (c < tr.shuffle ? 0.25f : 0.0f); break;
                case ratchet: led = st.ratchet > 1 ? (tick % st.ratchet == 0 ? 1.0f : 0.55f) : (st.on ? 0.15f : 0.0f); break;
                case odds1: led = st.odds >= 1 && st.odds <= 4 ? 1.0f : (st.on ? 0.15f : 0.0f); break;
                case odds2: led = st.odds >= 5 ? 1.0f : (st.on ? 0.15f : 0.0f); break;
                case prob: led = st.prob < 100 ? 0.3f + 0.7f * st.prob / 100.0f : (st.on ? 0.15f : 0.0f); break;
                case mod:
                    if (c < 8) led = c == modDest[(size_t) r] ? 1.0f : (tr.modDepth[(size_t) c] > 0 ? 0.35f : 0.0f);
                    else led = (c - 7) * 0.1f <= tr.modDepth[(size_t) modDest[(size_t) r]] + 0.001f ? 1.0f : 0.0f;
                    break;
                case pattern: { const int slot = r * 16 + c; led = slot == td->currentPatternSlot ? 1.0f : td->patternSlotUsed (slot) ? 0.3f : 0.0f; break; }
                case kit: { const int slot = r * 16 + c; led = slot == td->currentKitSlot ? 1.0f : td->kitSlotUsed (slot) ? 0.3f : 0.0f; break; }
                default:
                    led = st.on ? (st.accent ? 1.0f : 0.6f) : 0.0f;
                    accentMark = st.on && st.accent;
                    if (c >= tr.last) led *= 0.3f;
                    break;
            }
            if (tr.muted && (activeMod == none || activeMod == clear)) led *= 0.35f;
            auto cr = cellRect (r, c).toFloat();
            const bool head = td->isRunning() && ps == c && activeMod != pattern && activeMod != kit;
            drawRubberButton (g, cr, false, true);
            drawLed (g, { cr.getCentreX(), cr.getY() + 9.0f }, 4.0f, jmax (led, head ? 0.45f : 0.0f));
            if (head) { g.setColour (Colours::white.withAlpha (0.8f)); g.drawRoundedRectangle (cr.expanded (1.5f), 3.0f, 1.5f); }
            if (accentMark) { g.setColour (Colour (0xffff8a00)); g.fillRect (cr.getX() + 5, cr.getBottom() - 7, cr.getWidth() - 10, 2.5f); }
            if (lockMark && activeMod == none) { g.setColour (Colour (0xff2a7fff)); g.fillEllipse (cr.getRight() - 8, cr.getBottom() - 8, 5, 5); }
            if (r == selRow && c == selCol && (tick % 2 == 0)) { g.setColour (Colour (0xffffb347)); g.drawRoundedRectangle (cr.expanded (2.5f), 3.0f, 2.0f); }
        }
    }
    // teclas de voz
    for (int v = 0; v < 4; ++v)
    {
        auto kr = keyRects[(size_t) v].toFloat();
        drawRubberButton (g, kr, v == pressedKey || td->voiceMeter (v) > 0.05f, false);
        g.setColour (silk);
        g.setFont (theme::uiFont (12.0f, true));
        g.drawText (String (v + 1), kr.withTrimmedRight (kr.getWidth() * 0.5f), Justification::centred);
        g.setColour (silkDim);
        g.setFont (theme::uiFont (7.5f));
        for (int i = 0; i < 3; ++i) g.drawText (keyLegend[v][i], kr.getRight() - 28, kr.getY() + 1 + i * 10, 26, 10, Justification::centredRight);
        if (ptn.tracks[(size_t) v].muted) { g.setColour (Colour (0xffff6a3d)); g.drawRoundedRectangle (kr.expanded (2.0f), 3.0f, 1.5f); }
    }
    // modulacion
    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawVerticalLine (modArea.getX() - 6, 540.0f, 790.0f);
    g.setColour (silk);
    g.setFont (theme::uiFont (12.0f, true));
    g.drawText ("MODULATION", modArea.getX(), 538, modArea.getWidth(), 14, Justification::centredRight);
    drawLed (g, modLed.getCentre().toFloat(), 5.0f, 0.5f + 0.5f * td->lfoValue());
    g.setFont (theme::uiFont (9.5f, true));
    g.drawText ("WAVE", waveArea.getX(), waveArea.getY() - 2, 40, 12, Justification::centredLeft);
    const int wave = (int) td->get ("modWave");
    for (int i = 0; i < 7; ++i)
    {
        const float cx = (float) waveArea.getX() + 8 + i * 17, cy = (float) waveArea.getY() + 18;
        drawLed (g, { cx, cy }, 3.2f, i == wave ? 1.0f : 0.0f);
        // icono de la forma
        Path ic;
        const float x0 = cx - 6, y0 = cy + 6;
        switch (i)
        {
            case 0: ic.startNewSubPath (x0, y0 + 3); ic.quadraticTo (x0 + 3, y0 - 2, x0 + 6, y0 + 3); ic.quadraticTo (x0 + 9, y0 + 8, x0 + 12, y0 + 3); break;
            case 1: ic.startNewSubPath (x0, y0 + 6); ic.lineTo (x0 + 12, y0); ic.lineTo (x0 + 12, y0 + 6); break;
            case 2: ic.startNewSubPath (x0, y0 + 6); ic.lineTo (x0 + 6, y0); ic.lineTo (x0 + 12, y0 + 6); break;
            case 3: ic.startNewSubPath (x0, y0 + 6); ic.lineTo (x0, y0); ic.lineTo (x0 + 6, y0); ic.lineTo (x0 + 6, y0 + 6); ic.lineTo (x0 + 12, y0 + 6); break;
            case 4: ic.startNewSubPath (x0, y0); ic.quadraticTo (x0 + 1, y0 + 6, x0 + 6, y0 + 6); ic.lineTo (x0 + 6, y0); ic.quadraticTo (x0 + 7, y0 + 6, x0 + 12, y0 + 6); break;
            case 5: ic.startNewSubPath (x0, y0); ic.lineTo (x0 + 12, y0 + 6); ic.lineTo (x0 + 12, y0); break;
            default: ic.startNewSubPath (x0, y0 + 4); ic.lineTo (x0 + 3, y0 + 4); ic.lineTo (x0 + 3, y0); ic.lineTo (x0 + 7, y0); ic.lineTo (x0 + 7, y0 + 6); ic.lineTo (x0 + 12, y0 + 6); break;
        }
        g.setColour (silkDim);
        g.strokePath (ic, PathStrokeType (1.0f));
    }
    for (auto& k : knobs)
        if (k->param == td->indexOf ("modRate"))
        {
            g.setColour (silk);
            g.setFont (theme::uiFont (10.0f, true));
            g.drawText ("RATE", k->s->getBounds().getX(), k->s->getBottom() - 6, k->s->getWidth(), 12, Justification::centred);
        }
    // botones de goma con su leyenda
    for (auto& b : buttons)
    {
        bool lit = b.mod != none && activeMod == b.mod;
        if (b.id == "rec") lit = td->recordMoves.load();
        if (b.id == "play") lit = td->isRunning();
        if (b.id == "sync") lit = td->get ("modSync") > 0.5f;
        g.setColour (silk);
        g.setFont (theme::uiFont (8.5f, true));
        if (b.id != "wave") g.drawText (b.label, b.r.getX() - 8, b.r.getY() - 13, b.r.getWidth() + 16, 12, Justification::centred);
        drawRubberButton (g, b.r.toFloat(), lit, false);
    }
    // nombre del modelo (propio, sin logotipos de marca)
    g.setColour (silk);
    g.setFont (Font (FontOptions (22.0f, Font::bold)).withExtraKerningFactor (0.18f));
    g.drawText ("TRUENO", 40, H - 36, 140, 28, Justification::centredLeft);
    g.setFont (theme::uiFont (10.0f));
    g.setColour (silkDim);
    g.drawText ("DS-4  DRUM SYNTHESIZER", 150, H - 30, 200, 18, Justification::centredLeft);
    g.drawText ("clic derecho en un paso: locks  -  Alt+clic: acento  -  modificadores: clic para enganchar", 370, H - 28, 560, 14, Justification::centredLeft);
}

void ThunderEditor::buttonClick (const Btn& b)
{
    if (b.mod != none)
    {
        activeMod = activeMod == b.mod ? none : b.mod;
        static const std::map<int, const char*> help {
            { shift, "SHIFT: fila 1-4 = divide/multiplica, groove, modo de reproduccion de esa pista" },
            { last, "LAST: pulsa el ultimo paso de cada pista" }, { shuffle, "SHUFFLE: el paso elegido = cantidad de swing" },
            { clear, "CLEAR: pulsa un paso para borrar sus locks (o la pista si no tiene)" },
            { pattern, "PATTERN: vacio = guardar, lleno = cargar, Alt+clic = borrar" }, { kit, "KIT: vacio = guardar, lleno = cargar, Alt+clic = borrar" },
            { mod, "MOD: pasos 1-8 = destino, 9-16 = profundidad del LFO para esa voz" },
            { ratchet, "RATCHET: clic en un paso = x1..x5 (mantener una tecla de voz = fill)" }, { odds1, "ODDS1: clic en un paso = 1/2, 1/3, 1/4, 1/8" },
            { odds2, "ODDS2: clic en un paso = 2/3, 3/4, 4/5, 7/8" }, { prob, "PROB: clic en un paso = 90%, 50%, 25%, 10%" } };
        if (activeMod != none) say (help.at (activeMod));
    }
    else if (b.id == "rec") { td->recordMoves = ! td->recordMoves.load(); say (td->recordMoves.load() ? "REC: mueve los mandos o toca las teclas de voz" : "REC apagado"); }
    else if (b.id == "play")
    {
        if (engine.isPlaying()) say ("Sigue al transporte del proyecto");
        else td->setStandalonePlay (! td->standalonePlaying());
    }
    else if (b.id == "reset") td->resetSequencer();
    else if (b.id == "sync") td->set ("modSync", td->get ("modSync") > 0.5f ? 0.0f : 1.0f);
    else if (b.id == "wave") td->set ("modWave", (float) (((int) td->get ("modWave") + 1) % 7));
    if (onChanged) onChanged();
    repaint();
}

void ThunderEditor::gridClick (int r, int c, bool alt, bool right)
{
    if (! isPositiveAndBelow (r, 4) || ! isPositiveAndBelow (c, 16)) return;
    if (right)
    {
        if (selRow == r && selCol == c) { selRow = selCol = -1; say ("Lock: sin paso"); }
        else { selRow = r; selCol = c; say ("Paso " + String (c + 1) + " de la voz " + String (r + 1) + ": gira sus mandos para el lock (Esc = salir)"); }
        repaint();
        return;
    }
    switch (activeMod)
    {
        case shift:
            td->editTrack (r, [c] (ThunderDrum::Track& t) {
                if (c < 8) t.rate = c;
                else if (c < 12) t.groove = t.groove == c - 7 ? 0 : c - 7;
                else t.playMode = c - 12;
            });
            break;
        case last: td->editTrack (r, [c] (ThunderDrum::Track& t) { t.last = c + 1; }); break;
        case shuffle: td->editTrack (r, [c] (ThunderDrum::Track& t) { t.shuffle = t.shuffle == c ? 0 : c; }); break;
        case clear:
        {
            bool hadLock = false;
            td->editTrack (r, [c, &hadLock, alt] (ThunderDrum::Track& t) {
                auto& st = t.steps[(size_t) c];
                for (float lk : st.lock) hadLock = hadLock || ! std::isnan (lk);
                if (hadLock && ! alt) st.lock.fill (std::numeric_limits<float>::quiet_NaN());
                else { for (auto& s : t.steps) s = ThunderDrum::Step(); }
            });
            say (hadLock && ! alt ? "Locks borrados" : "Pista " + String (r + 1) + " borrada");
            break;
        }
        case ratchet: td->editTrack (r, [c] (ThunderDrum::Track& t) { auto& s = t.steps[(size_t) c]; s.ratchet = s.ratchet % 5 + 1; s.on = true; }); break;
        case odds1: td->editTrack (r, [c] (ThunderDrum::Track& t) { auto& s = t.steps[(size_t) c]; s.odds = (s.odds >= 1 && s.odds < 4) ? s.odds + 1 : (s.odds == 4 ? 0 : 1); s.on = true; }); break;
        case odds2: td->editTrack (r, [c] (ThunderDrum::Track& t) { auto& s = t.steps[(size_t) c]; s.odds = (s.odds >= 5 && s.odds < 8) ? s.odds + 1 : (s.odds == 8 ? 0 : 5); s.on = true; }); break;
        case prob:
            td->editTrack (r, [c] (ThunderDrum::Track& t) {
                auto& s = t.steps[(size_t) c];
                int i = 0;
                while (i < 5 && probVals[i] != s.prob) ++i;
                s.prob = probVals[(i + 1) % 5];
                s.on = true;
            });
            break;
        case mod:
            if (c < 8) modDest[(size_t) r] = c;
            else td->editTrack (r, [this, r, c] (ThunderDrum::Track& t) {
                auto& d = t.modDepth[(size_t) modDest[(size_t) r]];
                const float nv = (c - 7) * 0.1f;
                d = std::abs (d - nv) < 0.001f ? 0.0f : nv;
            });
            break;
        case pattern:
        {
            const int slot = r * 16 + c;
            if (alt) { td->clearPatternSlot (slot); say ("Patron " + String (slot + 1) + " borrado"); }
            else if (td->patternSlotUsed (slot) && slot != td->currentPatternSlot) { td->loadPatternSlot (slot); say ("Patron " + String (slot + 1) + " cargado"); }
            else { td->savePatternSlot (slot); say ("Patron guardado en " + String (slot + 1)); }
            break;
        }
        case kit:
        {
            const int slot = r * 16 + c;
            if (alt) { td->clearKitSlot (slot); say ("Kit " + String (slot + 1) + " borrado"); }
            else if (td->kitSlotUsed (slot) && slot != td->currentKitSlot) { td->loadKitSlot (slot); refresh(); say ("Kit " + String (slot + 1) + " cargado"); }
            else { td->saveKitSlot (slot); say ("Kit guardado en " + String (slot + 1)); }
            break;
        }
        default:
            td->editTrack (r, [c, alt] (ThunderDrum::Track& t) {
                auto& s = t.steps[(size_t) c];
                if (alt) { s.accent = ! s.accent; s.on = true; }
                else s.on = ! s.on;
            });
            break;
    }
    if (onChanged) onChanged();
    repaint();
}

void ThunderEditor::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    const auto p = e.getPosition();
    for (auto& b : buttons)
        if (b.r.expanded (3).contains (p)) { buttonClick (b); return; }
    for (auto& s : switches)
        if (s.param >= 0 && s.r.contains (p))
        {
            const float rel = (float) (p.x - s.r.getX()) / (float) s.r.getWidth();
            td->set (s.param, (float) jlimit (0, s.positions - 1, (int) (rel * s.positions)));
            if (onChanged) onChanged();
            refresh();
            repaint();
            return;
        }
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 16; ++c)
            if (cellRect (r, c).expanded (3).contains (p)) { gridClick (r, c, e.mods.isAltDown() || e.mods.isCtrlDown(), e.mods.isPopupMenu()); return; }
    for (int v = 0; v < 4; ++v)
        if (keyRects[(size_t) v].contains (p))
        {
            pressedKey = v;
            if (activeMod == shift)
            {
                td->editTrack (v, [] (ThunderDrum::Track& t) { t.muted = ! t.muted; });
                say ("Voz " + String (v + 1) + (td->getPattern().tracks[(size_t) v].muted ? " silenciada" : " activa"));
            }
            else if (activeMod == ratchet && td->isRunning()) td->setFill (v, 2);
            else
            {
                td->triggerVoice (v, e.mods.isAltDown() ? 1.0f : 0.85f);
                if (td->recordMoves.load() && td->isRunning())
                {
                    const int s = td->currentStep (v);
                    if (s >= 0) td->editTrack (v, [s] (ThunderDrum::Track& t) { t.steps[(size_t) s].on = true; });
                }
            }
            repaint();
            return;
        }
}

void ThunderEditor::mouseUp (const MouseEvent&)
{
    if (pressedKey >= 0) td->setFill (pressedKey, 0);
    pressedKey = -1;
}

bool ThunderEditor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey) { selRow = selCol = -1; activeMod = none; repaint(); return true; }
    return false;
}

void ThunderEditor::timerCallback()
{
    if (flashTicks > 0) --flashTicks;
    static int n = 0;
    if (++n % 6 == 0) refresh();
    repaint();
}
}
