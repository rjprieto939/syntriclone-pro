#include "ui/FM6Editor.h"

namespace syntri
{
using namespace juce;
using namespace seq;

namespace
{
    const Colour panelTop (0xff2b2d31), panelBody (0xff1c1d20), stripCol (0xff24262a), accent (0xffe0a030), lcdBg (0xff1d2a12), lcdText (0xffb8f25a);

    class FMLook : public LookAndFeel_V4
    {
    public:
        void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override
        {
            auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
            const float d = jmin (r.getWidth(), r.getHeight());
            auto c = r.withSizeKeepingCentre (d, d);
            // cuerpo con un poco de volumen
            ColourGradient grad (Colour (0xff4a4d53), c.getCentreX(), c.getY(), Colour (0xff141518), c.getCentreX(), c.getBottom(), false);
            g.setGradientFill (grad);
            g.fillEllipse (c);
            g.setColour (Colours::black.withAlpha (0.7f));
            g.drawEllipse (c, 1.2f);
            const float ang = a0 + pos * (a1 - a0);
            Path arc;
            arc.addCentredArc (c.getCentreX(), c.getCentreY(), d * 0.5f + 1.5f, d * 0.5f + 1.5f, 0.0f, a0, ang, true);
            g.setColour (accent.withAlpha (0.85f));
            g.strokePath (arc, PathStrokeType (2.0f));
            Path p;
            p.addRoundedRectangle (-1.5f, -d * 0.42f, 3.0f, d * 0.3f, 1.0f);
            g.setColour (Colours::white.withAlpha (0.9f));
            g.fillPath (p, AffineTransform::rotation (ang).translated (c.getCentreX(), c.getCentreY()));
        }
        void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider&) override
        {
            // fader con ranura y tapa metalica
            const float cx = x + w * 0.5f;
            g.setColour (Colours::black);
            g.fillRoundedRectangle (cx - 2.5f, (float) y, 5.0f, (float) h, 2.0f);
            g.setColour (accent.withAlpha (0.55f));
            g.fillRoundedRectangle (cx - 1.5f, pos, 3.0f, y + h - pos, 1.5f);
            Rectangle<float> cap (cx - 10.0f, pos - 6.0f, 20.0f, 12.0f);
            ColourGradient grad (Colour (0xffd9d9d9), cap.getX(), cap.getY(), Colour (0xff6b6b6b), cap.getX(), cap.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (cap, 2.0f);
            g.setColour (Colours::black);
            g.drawHorizontalLine ((int) pos, cap.getX() + 2, cap.getRight() - 2);
        }
    };
    FMLook& look() { static FMLook l; return l; }
}

FM6Editor::FM6Editor (SequencerEngine& e, int ch) : engine (e), channel (ch)
{
    fm = dynamic_cast<FM6Synth*> (engine.getInstrument (channel));
    jassert (fm != nullptr);
    setLookAndFeel (&look());
    for (int o = 1; o <= 6; ++o)
    {
        const String k (o);
        addKnob ("r" + k, "RATIO");
        addKnob ("d" + k, "DETUNE");
        addKnob ("l" + k, "NIVEL", true);
        addKnob ("a" + k, "A");
        addKnob ("dc" + k, "D");
        addKnob ("s" + k, "S");
        addKnob ("rl" + k, "R");
        addKnob ("v" + k, "VEL");
    }
    for (auto id : { "fb", "lfor", "lfop", "lfoa", "tr", "glide", "vol" })
        addKnob (id, String (id) == "fb" ? "FEEDBACK" : String (id) == "lfor" ? "LFO VEL" : String (id) == "lfop" ? "LFO TONO"
                     : String (id) == "lfoa" ? "LFO AMP" : String (id) == "tr" ? "TRANSP" : String (id) == "glide" ? "GLIDE" : "VOLUMEN");
    monoBox.addItemList ({ "POLI", "MONO" }, 1);
    monoBox.onChange = [this] { fm->set ("mono", (float) monoBox.getSelectedItemIndex()); };
    algDown.onClick = [this] { fm->set ("alg", jmax (0.0f, fm->get ("alg") - 1)); repaint(); };
    algUp.onClick = [this] { fm->set ("alg", jmin (31.0f, fm->get ("alg") + 1)); repaint(); };
    categoryBox.onChange = [this] {
        // primer preset de la categoria
        const auto cat = categoryBox.getText();
        for (auto& n : presetNames)
            if (FM6Synth::categoryOf (n) == cat || (cat == "PROPIOS" && ParamInstrument::isUserPreset (n))) { selectPreset (n); return; }
    };
    presetBox.onChange = [this] {
        const int i = presetBox.getSelectedId() - 1;
        if (isPositiveAndBelow (i, (int) presetNames.size())) selectPreset (presetNames[(size_t) i]);
    };
    auto step = [this] (int d) {
        int cur = -1;
        for (int i = 0; i < (int) presetNames.size(); ++i) if (presetNames[(size_t) i] == fm->presetName) cur = i;
        selectPreset (presetNames[(size_t) jlimit (0, (int) presetNames.size() - 1, cur + d)]);
    };
    prevBtn.onClick = [step] { step (-1); };
    nextBtn.onClick = [step] { step (1); };
    saveBtn.onClick = [this] {
        auto* w = new AlertWindow ("Guardar preset", "Nombre del preset:", MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", fm->presetName.fromFirstOccurrenceOf (" - ", false, false).isNotEmpty() ? fm->presetName.fromFirstOccurrenceOf (" - ", false, false) + " (mio)" : fm->presetName + " (mio)");
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r) {
            if (r == 1 && fm->saveUserPreset (w->getTextEditorContents ("name")).isNotEmpty()) { rebuildPresets(); refresh(); }
        }), true);
    };
    delBtn.onClick = [this] {
        if (! ParamInstrument::isUserPreset (fm->presetName)) return;
        fm->deleteUserPreset (fm->presetName);
        rebuildPresets();
        refresh();
    };
    playBtn.onStateChange = [this] {
        static bool down = false;
        const bool now = playBtn.isDown();
        if (now == down) return;
        down = now;
        engine.selectedChannel = channel;
        engine.keyInput (60, now ? 100 : 0);
    };
    for (Component* c : { (Component*) &categoryBox, (Component*) &presetBox, (Component*) &monoBox, (Component*) &prevBtn, (Component*) &nextBtn,
                          (Component*) &algDown, (Component*) &algUp, (Component*) &saveBtn, (Component*) &delBtn, (Component*) &playBtn })
        addAndMakeVisible (c);
    rebuildPresets();
    refresh();
    setSize (1080, 780);
    startTimerHz (20);
}

FM6Editor::Knob* FM6Editor::addKnob (const String& id, const String& label, bool vertical)
{
    const int pi = fm->indexOf (id);
    if (pi < 0) return nullptr;
    const auto& info = fm->getParamInfo()[(size_t) pi];
    auto k = std::make_unique<Knob>();
    k->param = pi;
    k->s = std::make_unique<Slider> (vertical ? Slider::LinearVertical : Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
    k->s->setRange (info.min, info.max, info.decimals == 0 ? 1.0 : 0.0);
    if (info.skewMid > info.min && info.skewMid < info.max) k->s->setSkewFactorFromMidPoint (info.skewMid);
    k->s->setNumDecimalPlacesToDisplay (info.decimals);
    k->s->setTextBoxStyle (Slider::TextBoxBelow, false, 54, 14);
    k->s->setColour (Slider::textBoxTextColourId, lcdText);
    k->s->setColour (Slider::textBoxBackgroundColourId, Colour (0xff0e120a));
    k->s->setColour (Slider::textBoxOutlineColourId, Colours::black);
    k->s->setDoubleClickReturnValue (true, info.def);
    k->s->onDragEnd = [this] {
        if (engine.isPlaying()) return;   // escucha en tiempo real al soltar el mando
        engine.selectedChannel = channel;
        engine.keyInput (60, 100);
        SafePointer<FM6Editor> safe (this);
        Timer::callAfterDelay (600, [safe] { if (safe != nullptr) safe->engine.keyInput (60, 0); });
    };
    k->s->setTooltip (info.group + " " + info.name + " (doble clic = valor por defecto)");
    k->s->onValueChange = [this, pi, s = k->s.get()] {
        fm->set (pi, (float) s->getValue());
        if (onChanged) onChanged();
        if (onParamMoved && s->isMouseButtonDown())
        {
            const auto& inf = fm->getParamInfo()[(size_t) pi];
            onParamMoved (pi, (float) ((s->getValue() - inf.min) / jmax (1.0e-6f, inf.max - inf.min)));
        }
        repaint (opArea);
    };
    k->l = std::make_unique<Label> (String(), label);
    k->l->setJustificationType (Justification::centred);
    k->l->setFont (theme::uiFont (10.0f, true));
    k->l->setColour (Label::textColourId, Colour (0xffc9c9c9));
    addAndMakeVisible (*k->s);
    addAndMakeVisible (*k->l);
    knobs.push_back (std::move (k));
    return knobs.back().get();
}

void FM6Editor::rebuildPresets()
{
    presetNames.clear();
    presetBox.clear (dontSendNotification);
    categoryBox.clear (dontSendNotification);
    StringArray cats;
    String lastCat;
    int id = 1;
    for (auto& p : fm->allPresets())
    {
        presetNames.push_back (p.name);
        const auto cat = ParamInstrument::isUserPreset (p.name) ? String ("PROPIOS") : FM6Synth::categoryOf (p.name);
        if (cat != lastCat) { presetBox.addSectionHeading (cat); lastCat = cat; }
        if (! cats.contains (cat)) cats.add (cat);
        presetBox.addItem (p.name.fromFirstOccurrenceOf (" - ", false, false).isNotEmpty() ? p.name.fromFirstOccurrenceOf (" - ", false, false) : p.name, id++);
    }
    categoryBox.addItemList (cats, 1);
}

void FM6Editor::selectPreset (const String& name)
{
    fm->applyPreset (name);
    refresh();
    if (onChanged) onChanged();
}

void FM6Editor::refresh()
{
    for (auto& k : knobs) k->s->setValue (fm->get (k->param), dontSendNotification);
    monoBox.setSelectedItemIndex ((int) fm->get ("mono"), dontSendNotification);
    for (int i = 0; i < (int) presetNames.size(); ++i)
        if (presetNames[(size_t) i] == fm->presetName) presetBox.setSelectedId (i + 1, dontSendNotification);
    const auto cat = ParamInstrument::isUserPreset (fm->presetName) ? String ("PROPIOS") : FM6Synth::categoryOf (fm->presetName);
    for (int i = 0; i < categoryBox.getNumItems(); ++i)
        if (categoryBox.getItemText (i) == cat) categoryBox.setSelectedItemIndex (i, dontSendNotification);
    delBtn.setEnabled (ParamInstrument::isUserPreset (fm->presetName));
    repaint();
}

void FM6Editor::timerCallback()
{
    repaint (opArea);
    if (! isMouseButtonDown (true))
        for (auto& k : knobs)
            if (std::abs (k->s->getValue() - fm->get (k->param)) > 1e-4) { refresh(); break; }
}

void FM6Editor::drawAlgorithm (Graphics& g, Rectangle<int> r) const
{
    const auto& al = fm6Algorithm ((int) fm->get ("alg"));
    // niveles: los portadores abajo; cada modulador una fila por encima de su destino
    int level[6] {};
    for (int pass = 0; pass < 6; ++pass)
        for (auto& [src, dst] : al.edges) level[src] = jmax (level[src], level[dst] + 1);
    int maxLevel = 0;
    for (int l : level) maxLevel = jmax (maxLevel, l);
    std::array<Point<float>, 6> pos;
    std::array<int, 8> countAt {}, idxAt {};
    for (int o = 0; o < 6; ++o) ++countAt[(size_t) level[o]];
    const float bw = 26.0f, bh = 18.0f;
    for (int o = 0; o < 6; ++o)
    {
        const int lv = level[o];
        const float rowY = r.getBottom() - 16.0f - lv * (r.getHeight() - 30.0f) / jmax (1, maxLevel + 1) - bh;
        const float colW = r.getWidth() / (float) jmax (1, countAt[(size_t) lv]);
        pos[(size_t) o] = { r.getX() + colW * (idxAt[(size_t) lv]++ + 0.5f), rowY };
    }
    g.setColour (lcdText.withAlpha (0.8f));
    for (auto& [src, dst] : al.edges)
        g.drawLine (pos[(size_t) src].x, pos[(size_t) src].y + bh, pos[(size_t) dst].x, pos[(size_t) dst].y, 1.5f);
    // portadoras a la salida
    const float outY = (float) r.getBottom() - 6.0f;
    float minX = 1e9f, maxX = -1e9f;
    for (int c : al.carriers) { minX = jmin (minX, pos[(size_t) c].x); maxX = jmax (maxX, pos[(size_t) c].x); g.drawLine (pos[(size_t) c].x, pos[(size_t) c].y + bh, pos[(size_t) c].x, outY, 1.5f); }
    g.drawLine (minX, outY, maxX, outY, 1.5f);
    for (int o = 0; o < 6; ++o)
    {
        Rectangle<float> b (pos[(size_t) o].x - bw / 2, pos[(size_t) o].y, bw, bh);
        const bool carrier = std::find (al.carriers.begin(), al.carriers.end(), o) != al.carriers.end();
        g.setColour (carrier ? lcdText : lcdBg.brighter (0.4f));
        g.fillRect (b);
        g.setColour (lcdText);
        g.drawRect (b, 1.2f);
        g.setColour (carrier ? lcdBg : lcdText);
        g.setFont (theme::monoFont (11.0f, true));
        g.drawText (String (o + 1), b, Justification::centred);
        if (o == al.feedbackOp && fm->get ("fb") > 0.0f)
        {
            g.setColour (lcdText);
            Path p;
            p.startNewSubPath (b.getRight(), b.getCentreY());
            p.lineTo (b.getRight() + 7, b.getCentreY());
            p.lineTo (b.getRight() + 7, b.getY() - 5);
            p.lineTo (b.getCentreX(), b.getY() - 5);
            p.lineTo (b.getCentreX(), b.getY());
            g.strokePath (p, PathStrokeType (1.2f));
        }
    }
}

void FM6Editor::paint (Graphics& g)
{
    // chasis
    g.fillAll (panelBody);
    auto top = getLocalBounds().removeFromTop (150);
    ColourGradient metal (Colour (0xff3b3e44), 0, 0, Colour (0xff23252a), 0, (float) top.getBottom(), false);
    g.setGradientFill (metal);
    g.fillRect (top);
    g.setColour (Colours::white.withAlpha (0.03f));
    for (int y = 0; y < top.getBottom(); y += 2) g.drawHorizontalLine (y, 0, (float) getWidth());   // cepillado
    g.setColour (Colours::black);
    g.drawHorizontalLine (top.getBottom(), 0, (float) getWidth());
    // nombre del instrumento
    g.setColour (accent);
    g.setFont (Font (FontOptions (30.0f, Font::bold)).withExtraKerningFactor (0.08f));
    g.drawText ("FM-6", 16, 10, 140, 34, Justification::centredLeft);
    g.setColour (Colour (0xffb0b0b0));
    g.setFont (theme::uiFont (10.5f, true));
    g.drawText ("SINTETIZADOR FM DE 6 OPERADORES  -  32 ALGORITMOS", 16, 44, 330, 14, Justification::centredLeft);
    // LCD
    g.setColour (Colours::black);
    g.fillRoundedRectangle (lcdArea.expanded (4).toFloat(), 4.0f);
    g.setColour (lcdBg);
    g.fillRect (lcdArea);
    g.setColour (lcdText);
    g.setFont (theme::monoFont (16.0f, true));
    const auto name = fm->presetName.fromFirstOccurrenceOf (" - ", false, false).isNotEmpty() ? fm->presetName.fromFirstOccurrenceOf (" - ", false, false) : fm->presetName;
    g.drawText (name.toUpperCase(), lcdArea.reduced (8, 4).removeFromTop (22), Justification::centredLeft, true);
    g.setFont (theme::monoFont (12.0f, false));
    g.drawText ("CAT: " + (ParamInstrument::isUserPreset (fm->presetName) ? String ("PROPIOS") : FM6Synth::categoryOf (fm->presetName))
                    + "   ALG " + String ((int) fm->get ("alg") + 1).paddedLeft ('0', 2) + "   FB " + String (fm->get ("fb"), 1)
                    + "   " + (fm->get ("mono") > 0.5f ? "MONO" : "POLI 16"),
                lcdArea.reduced (8, 4).withTrimmedTop (24).removeFromTop (18), Justification::centredLeft);
    // diagrama del algoritmo
    g.setColour (Colours::black);
    g.fillRoundedRectangle (algArea.expanded (4).toFloat(), 4.0f);
    g.setColour (lcdBg);
    g.fillRect (algArea);
    drawAlgorithm (g, algArea.reduced (6));
    g.setColour (Colour (0xffb0b0b0));
    g.setFont (theme::uiFont (10.0f, true));
    g.drawText ("ALGORITMO", algArea.getX(), algArea.getBottom() + 4, algArea.getWidth(), 12, Justification::centred);

    // tiras de operador
    const auto& al = fm6Algorithm ((int) fm->get ("alg"));
    for (int o = 0; o < 6; ++o)
    {
        auto row = opRows[(size_t) o];
        g.setColour (o % 2 ? stripCol : stripCol.brighter (0.04f));
        g.fillRect (row);
        const bool carrier = std::find (al.carriers.begin(), al.carriers.end(), o) != al.carriers.end();
        auto tag = row.removeFromLeft (54);
        g.setColour (carrier ? accent : Colour (0xff6d8fb3));
        g.fillRect (tag.reduced (4));
        g.setColour (Colours::black);
        g.setFont (theme::monoFont (14.0f, true));
        g.drawText ("OP" + String (o + 1), tag.reduced (4).withTrimmedBottom (14), Justification::centred);
        g.setFont (theme::uiFont (9.0f, true));
        g.drawText (carrier ? "SALIDA" : "MOD", tag.reduced (4).removeFromBottom (16), Justification::centred);
        // medidor del operador
        auto m = meterAreas[(size_t) o];
        g.setColour (Colours::black);
        g.fillRect (m);
        const float lv = jlimit (0.0f, 1.0f, fm->opMeter[(size_t) o].load());
        g.setColour (lv > 0.85f ? Colours::red : accent);
        g.fillRect (m.withTop (m.getBottom() - (int) (lv * m.getHeight())));
        // envolvente
        auto ea = envAreas[(size_t) o].toFloat();
        g.setColour (lcdBg);
        g.fillRect (ea);
        const String k (o + 1);
        const float A = fm->get ("a" + k), D = fm->get ("dc" + k), S = fm->get ("s" + k), R = fm->get ("rl" + k);
        const float seg = ea.getWidth() / 4.0f;
        auto xo = [seg] (float t, float mx) { return std::sqrt (jlimit (0.0f, 1.0f, t / mx)) * seg; };
        const float x1 = ea.getX() + xo (A, 10.0f), x2 = x1 + xo (D, 20.0f), x3 = x2 + seg * 0.6f, x4 = x3 + xo (R, 10.0f);
        const float yb = ea.getBottom() - 2, yt = ea.getY() + 3, ys = yb - S * (yb - yt);
        Path p;
        p.startNewSubPath (ea.getX(), yb);
        p.lineTo (x1, yt); p.lineTo (x2, ys); p.lineTo (x3, ys); p.lineTo (x4, yb);
        g.setColour (lcdText);
        g.strokePath (p, PathStrokeType (1.5f));
    }
    // seccion global
    g.setColour (stripCol.darker (0.2f));
    g.fillRect (globalArea);
    g.setColour (Colour (0xffb0b0b0));
    g.setFont (theme::uiFont (10.5f, true));
    g.drawText ("GLOBAL  /  LFO", globalArea.reduced (8, 4), Justification::topLeft);
}

void FM6Editor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (150).reduced (12, 10);
    top.removeFromLeft (340);
    algArea = top.removeFromRight (230).withTrimmedBottom (16);
    top.removeFromRight (16);
    lcdArea = top.removeFromTop (52).reduced (4);
    top.removeFromTop (8);
    auto pr = top.removeFromTop (26);
    categoryBox.setBounds (pr.removeFromLeft (120)); pr.removeFromLeft (4);
    prevBtn.setBounds (pr.removeFromLeft (26)); pr.removeFromLeft (2);
    nextBtn.setBounds (pr.removeFromLeft (26)); pr.removeFromLeft (4);
    presetBox.setBounds (pr);
    top.removeFromTop (6);
    auto br = top.removeFromTop (26);
    algDown.setBounds (br.removeFromLeft (26)); br.removeFromLeft (2);
    algUp.setBounds (br.removeFromLeft (26)); br.removeFromLeft (8);
    monoBox.setBounds (br.removeFromLeft (80)); br.removeFromLeft (8);
    playBtn.setBounds (br.removeFromLeft (70)); br.removeFromLeft (8);
    saveBtn.setBounds (br.removeFromLeft (80)); br.removeFromLeft (4);
    delBtn.setBounds (br.removeFromLeft (70));
    // parte baja: global a la derecha, operadores a la izquierda
    globalArea = r.removeFromRight (190).reduced (4);
    opArea = r.reduced (4);
    const int rowH = opArea.getHeight() / 6;
    for (int o = 0; o < 6; ++o)
    {
        auto row = Rectangle<int> (opArea.getX(), opArea.getY() + o * rowH, opArea.getWidth(), rowH - 2);
        opRows[(size_t) o] = row;
        auto x = row.withTrimmedLeft (58);
        meterAreas[(size_t) o] = x.removeFromLeft (8).reduced (0, 8);
        x.removeFromLeft (6);
        auto place = [&] (int idx, int w) {
            auto& k = knobs[(size_t) idx];
            auto cell = x.removeFromLeft (w);
            k->l->setBounds (cell.removeFromTop (12));
            k->s->setBounds (cell);
        };
        const int base = o * 8;
        place (base + 0, 70); place (base + 1, 70); place (base + 2, 56);
        x.removeFromLeft (8);
        envAreas[(size_t) o] = x.removeFromLeft (150).reduced (2, 12);
        x.removeFromLeft (8);
        place (base + 3, 64); place (base + 4, 64); place (base + 5, 64); place (base + 6, 64); place (base + 7, 64);
    }
    auto g = globalArea.reduced (6).withTrimmedTop (18);
    const int gw = g.getWidth() / 2, gh = jmin (110, g.getHeight() / 4);
    for (int i = 0; i < 7; ++i)
    {
        auto& k = knobs[(size_t) (48 + i)];
        Rectangle<int> cell (g.getX() + (i % 2) * gw, g.getY() + (i / 2) * gh, gw, gh);
        k->l->setBounds (cell.removeFromTop (12));
        k->s->setBounds (cell);
    }
}
}
