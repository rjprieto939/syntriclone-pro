#include "ui/OB8Editor.h"
#include "ui/InAppWindow.h"

namespace syntri
{
using namespace juce;
using namespace seq;

namespace
{
    const Colour panel (0xff141414), panelLine (0xff3a3a3a), silk (0xffe8e4d8), blueSilk (0xff6fa8dc), ledRed (0xffff3b2f), wood (0xff6b3f22);

    class OBLook : public LookAndFeel_V4
    {
    public:
        void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override
        {
            auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
            const float d = jmin (r.getWidth(), r.getHeight());
            auto c = r.withSizeKeepingCentre (d, d);
            // escala serigrafiada
            g.setColour (silk.withAlpha (0.5f));
            for (int i = 0; i <= 10; ++i)
            {
                const float a = a0 + (a1 - a0) * i / 10.0f;
                const float r0 = d * 0.5f + 1.0f, r1 = d * 0.5f + (i % 5 == 0 ? 4.0f : 2.5f);
                g.drawLine (c.getCentreX() + std::sin (a) * r0, c.getCentreY() - std::cos (a) * r0,
                            c.getCentreX() + std::sin (a) * r1, c.getCentreY() - std::cos (a) * r1, 1.0f);
            }
            // mando negro con faldon y tapa
            auto body = c.reduced (2.0f);
            ColourGradient grad (Colour (0xff3c3c3c), body.getCentreX(), body.getY(), Colour (0xff050505), body.getCentreX(), body.getBottom(), false);
            g.setGradientFill (grad);
            g.fillEllipse (body);
            g.setColour (Colour (0xff222222));
            g.fillEllipse (body.reduced (d * 0.16f));
            const float ang = a0 + pos * (a1 - a0);
            g.setColour (Colours::white);
            g.drawLine (body.getCentreX() + std::sin (ang) * d * 0.12f, body.getCentreY() - std::cos (ang) * d * 0.12f,
                        body.getCentreX() + std::sin (ang) * d * 0.42f, body.getCentreY() - std::cos (ang) * d * 0.42f, 2.0f);
        }
        void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down) override
        {
            auto r = b.getLocalBounds().toFloat().reduced (1.0f);
            const bool isSwitch = b.getProperties().contains ("ob8switch");
            g.setColour (down ? Colour (0xff9a9a9a) : over ? Colour (0xffcfcfcf) : Colour (0xffbdbdbd));
            g.fillRoundedRectangle (isSwitch ? r.withTrimmedTop (12.0f) : r, 2.0f);
            if (isSwitch)
            {
                // LED encima del pulsador, como en el frontal original
                auto led = Rectangle<float> (r.getCentreX() - 4.0f, r.getY() + 1.0f, 8.0f, 8.0f);
                g.setColour (b.getToggleState() ? ledRed : Colour (0xff3a0e0c));
                g.fillEllipse (led);
                if (b.getToggleState()) { g.setColour (ledRed.withAlpha (0.3f)); g.fillEllipse (led.expanded (3.0f)); }
            }
        }
        void drawButtonText (Graphics& g, TextButton& b, bool, bool) override
        {
            auto r = b.getLocalBounds();
            if (b.getProperties().contains ("ob8switch")) r.removeFromTop (12);
            g.setColour (Colours::black);
            g.setFont (theme::uiFont (10.0f, true));
            g.drawFittedText (b.getButtonText(), r.reduced (2), Justification::centred, 1);
        }
    };
    OBLook& look() { static OBLook l; return l; }

    String categoryOf (const String& n) { return n.contains (" - ") ? n.upToFirstOccurrenceOf (" - ", false, false) : String ("OTROS"); }
}

OB8Editor::OB8Editor (SequencerEngine& e, int ch) : engine (e), channel (ch)
{
    ob = dynamic_cast<OB8Synth*> (engine.getInstrument (channel));
    jassert (ob != nullptr);
    setLookAndFeel (&look());
    addSection ("MODULACION (LFO)", 0, { { "lfor", "VELOC." }, { "lfow", "FORMA" }, { "lfo1", "VCO 1" }, { "lfo2", "VCO 2" }, { "lfopw", "PW" }, { "lfof", "FILTRO" }, { "lfodel", "RETARDO" } });
    addSection ("VCO 1", 0, { { "oct1", "OCTAVA" }, { "saw1", "SIERRA" }, { "pul1", "PULSO" }, { "tri1", "TRIANG." }, { "lvl1", "NIVEL" } });
    addSection ("VCO 2", 0, { { "freq2", "FRECUENCIA" }, { "det2", "FINO" }, { "saw2", "SIERRA" }, { "pul2", "PULSO" }, { "tri2", "TRIANG." }, { "sync", "SYNC" }, { "fenv2", "ENV > VCO2" }, { "lvl2", "NIVEL" } });
    addSection ("MEZCLA", 0, { { "pw", "ANCHO PULSO" }, { "noise", "RUIDO" } });
    addSection ("FILTRO", 1, { { "cutoff", "CORTE" }, { "reso", "RESONANCIA" }, { "fenv", "ENVOLVENTE" }, { "poles", "4 POLOS" }, { "ktrack", "TECLADO" } });
    addSection ("ENV. FILTRO", 1, { { "fa", "ATAQUE" }, { "fd", "CAIDA" }, { "fs", "SOSTEN." }, { "fr", "LIBERAC." } });
    addSection ("ENV. VOLUMEN", 1, { { "aa", "ATAQUE" }, { "ad", "CAIDA" }, { "as", "SOSTEN." }, { "ar", "LIBERAC." } });
    addSection ("PAGE 2 / RENDIMIENTO", 2, { { "mode", "MODO" }, { "split", "DIVISION" }, { "l2tr", "CAPA 2" }, { "vdet", "DESAF. VOCES" }, { "porta", "PORTAMENTO" },
                                             { "spread", "ESTEREO" }, { "drift", "ANALOGICO" }, { "vibr", "VIBRATO VEL." }, { "vibd", "VIBRATO PROF." }, { "vol", "VOLUMEN" } });

    categoryBox.onChange = [this] {
        const auto cat = categoryBox.getText();
        for (auto& n : presetNames)
            if (categoryOf (n) == cat || (cat == "PROPIOS" && ParamInstrument::isUserPreset (n))) { selectPreset (n); return; }
    };
    presetBox.onChange = [this] {
        const int i = presetBox.getSelectedId() - 1;
        if (isPositiveAndBelow (i, (int) presetNames.size())) selectPreset (presetNames[(size_t) i]);
    };
    auto step = [this] (int d) {
        int cur = -1;
        for (int i = 0; i < (int) presetNames.size(); ++i) if (presetNames[(size_t) i] == ob->presetName) cur = i;
        selectPreset (presetNames[(size_t) jlimit (0, (int) presetNames.size() - 1, cur + d)]);
    };
    prevBtn.onClick = [step] { step (-1); };
    nextBtn.onClick = [step] { step (1); };
    saveBtn.onClick = [this] {
        auto* w = new InAppAlert ("Guardar preset", "Nombre del preset:", MessageBoxIconType::NoIcon);
        const auto base = ob->presetName.fromFirstOccurrenceOf (" - ", false, false);
        w->addTextEditor ("name", (base.isNotEmpty() ? base : ob->presetName) + " (mio)");
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r) {
            if (r == 1 && ob->saveUserPreset (w->getTextEditorContents ("name")).isNotEmpty()) { rebuildPresets(); refresh(); }
        }), true);
    };
    delBtn.onClick = [this] {
        if (! ParamInstrument::isUserPreset (ob->presetName)) return;
        ob->deleteUserPreset (ob->presetName);
        rebuildPresets();
        refresh();
    };
    playBtn.onStateChange = [this] {
        static bool down = false;
        const bool now = playBtn.isDown();
        if (now == down) return;
        down = now;
        engine.selectedChannel = channel;
        // acorde para escuchar la polifonia
        for (int n : { 48, 55, 60, 64 }) engine.keyInput (n, now ? 100 : 0);
    };
    for (Component* c : { (Component*) &categoryBox, (Component*) &presetBox, (Component*) &prevBtn, (Component*) &nextBtn,
                          (Component*) &saveBtn, (Component*) &delBtn, (Component*) &playBtn })
        addAndMakeVisible (c);
    rebuildPresets();
    refresh();
    setSize (1180, 640);
    startTimerHz (15);
}

OB8Editor::~OB8Editor() { setLookAndFeel (nullptr); }

void OB8Editor::audition()
{
    if (engine.isPlaying()) return;   // escucha en tiempo real al soltar el control
    engine.selectedChannel = channel;
    engine.keyInput (60, 100);
    SafePointer<OB8Editor> safe (this);
    Timer::callAfterDelay (600, [safe] { if (safe != nullptr) safe->engine.keyInput (60, 0); });
}

void OB8Editor::addSection (const String& title, int row, std::initializer_list<std::pair<const char*, const char*>> ids)
{
    auto sec = std::make_unique<Section>();
    sec->title = title;
    sec->row = row;
    for (auto& [id, label] : ids)
    {
        const int pi = ob->indexOf (id);
        if (pi < 0) continue;
        const auto& info = ob->getParamInfo()[(size_t) pi];
        auto c = std::make_unique<Ctl>();
        c->param = pi;
        auto moved = [this, pi] (float value, bool byUser) {
            ob->set (pi, value);
            if (onChanged) onChanged();
            if (onParamMoved && byUser)
            {
                const auto& inf = ob->getParamInfo()[(size_t) pi];
                onParamMoved (pi, (value - inf.min) / jmax (1.0e-6f, inf.max - inf.min));
            }
        };
        if (info.choices.size() == 2)
        {
            c->sw = std::make_unique<TextButton> (label);
            c->sw->getProperties().set ("ob8switch", true);
            c->sw->setClickingTogglesState (true);
            c->sw->onClick = [this, moved, s = c->sw.get()] { moved (s->getToggleState() ? 1.0f : 0.0f, true); audition(); };
            c->sw->setTooltip (info.group + ": " + info.name + " (" + info.choices.joinIntoString (" / ") + ")");
        }
        else if (info.choices.size() > 2)
        {
            c->combo = std::make_unique<ComboBox>();
            c->combo->addItemList (info.choices, 1);
            c->combo->onChange = [this, moved, cb = c->combo.get()] { moved ((float) cb->getSelectedItemIndex(), true); audition(); };
            c->combo->setTooltip (info.group + ": " + info.name);
        }
        else
        {
            c->knob = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
            c->knob->setRange (info.min, info.max, info.decimals == 0 ? 1.0 : 0.0);
            if (info.skewMid > info.min && info.skewMid < info.max) c->knob->setSkewFactorFromMidPoint (info.skewMid);
            c->knob->setNumDecimalPlacesToDisplay (info.decimals);
            c->knob->setTextValueSuffix (info.unit.isNotEmpty() ? " " + info.unit : String());
            c->knob->setTextBoxStyle (Slider::TextBoxBelow, false, 64, 14);
            c->knob->setColour (Slider::textBoxTextColourId, ledRed);
            c->knob->setColour (Slider::textBoxBackgroundColourId, Colour (0xff0a0303));
            c->knob->setColour (Slider::textBoxOutlineColourId, Colours::black);
            c->knob->setDoubleClickReturnValue (true, info.def);
            c->knob->setTooltip (info.group + ": " + info.name + " (doble clic = valor por defecto)");
            c->knob->onValueChange = [moved, s = c->knob.get()] { moved ((float) s->getValue(), s->isMouseButtonDown()); };
            c->knob->onDragEnd = [this] { audition(); };
        }
        if (! c->sw)
        {
            c->label = std::make_unique<Label> (String(), label);
            c->label->setJustificationType (Justification::centred);
            c->label->setFont (theme::uiFont (10.0f, true));
            c->label->setColour (Label::textColourId, silk);
            addAndMakeVisible (*c->label);
        }
        addAndMakeVisible (c->comp());
        sec->ctls.push_back (std::move (c));
    }
    sections.push_back (std::move (sec));
}

void OB8Editor::rebuildPresets()
{
    presetNames.clear();
    presetBox.clear (dontSendNotification);
    categoryBox.clear (dontSendNotification);
    StringArray cats;
    String lastCat;
    int id = 1;
    for (auto& p : ob->allPresets())
    {
        presetNames.push_back (p.name);
        const auto cat = ParamInstrument::isUserPreset (p.name) ? String ("PROPIOS") : categoryOf (p.name);
        if (cat != lastCat) { presetBox.addSectionHeading (cat); lastCat = cat; }
        if (! cats.contains (cat)) cats.add (cat);
        const auto shortName = p.name.fromFirstOccurrenceOf (" - ", false, false);
        presetBox.addItem (shortName.isNotEmpty() ? shortName : p.name, id++);
    }
    categoryBox.addItemList (cats, 1);
}

void OB8Editor::selectPreset (const String& name)
{
    ob->applyPreset (name);
    refresh();
    if (onChanged) onChanged();
}

void OB8Editor::refresh()
{
    for (auto& s : sections)
        for (auto& c : s->ctls)
        {
            const float v = ob->get (c->param);
            if (c->knob) c->knob->setValue (v, dontSendNotification);
            if (c->sw) c->sw->setToggleState (v > 0.5f, dontSendNotification);
            if (c->combo) c->combo->setSelectedItemIndex ((int) std::round (v), dontSendNotification);
        }
    for (int i = 0; i < (int) presetNames.size(); ++i)
        if (presetNames[(size_t) i] == ob->presetName) presetBox.setSelectedId (i + 1, dontSendNotification);
    const auto cat = ParamInstrument::isUserPreset (ob->presetName) ? String ("PROPIOS") : categoryOf (ob->presetName);
    for (int i = 0; i < categoryBox.getNumItems(); ++i)
        if (categoryBox.getItemText (i) == cat) categoryBox.setSelectedItemIndex (i, dontSendNotification);
    repaint();
}

void OB8Editor::timerCallback()
{
    repaint (displayArea);
    if (isMouseButtonDown (true)) return;
    // si la automatizacion o un preset cambian valores, refleja el estado
    for (auto& s : sections)
        for (auto& c : s->ctls)
        {
            const float v = ob->get (c->param);
            if ((c->knob && std::abs (c->knob->getValue() - v) > 1e-4) || (c->sw && c->sw->getToggleState() != (v > 0.5f))
                || (c->combo && c->combo->getSelectedItemIndex() != (int) std::round (v)))
            { refresh(); return; }
        }
}

void OB8Editor::paint (Graphics& g)
{
    auto r = getLocalBounds();
    // laterales de madera
    for (auto side : { r.removeFromLeft (18), r.removeFromRight (18) })
    {
        ColourGradient wg (wood.brighter (0.2f), (float) side.getX(), 0, wood.darker (0.5f), (float) side.getRight(), 0, false);
        g.setGradientFill (wg);
        g.fillRect (side);
        g.setColour (Colours::black.withAlpha (0.25f));
        for (int y = 6; y < side.getHeight(); y += 11) g.drawHorizontalLine (y, (float) side.getX() + 2, (float) side.getRight() - 2);
    }
    g.setColour (panel);
    g.fillRect (r);
    // franja superior y logo
    g.setColour (Colour (0xff0b0b0b));
    g.fillRect (headerArea);
    g.setColour (silk);
    g.setFont (theme::uiFont (26.0f, true));
    g.drawText ("OB-8", headerArea.withWidth (110).translated (16, 0), Justification::centredLeft);
    g.setColour (blueSilk);
    g.setFont (theme::uiFont (11.0f, true));
    g.drawText ("SINTE POLIFONICO DE 8 VOCES  -  estilo Oberheim", headerArea.withTrimmedLeft (110).withWidth (330).translated (16, 0), Justification::centredLeft);
    // pantalla de LED rojos
    g.setColour (Colour (0xff1a0000));
    g.fillRoundedRectangle (displayArea.toFloat(), 3.0f);
    g.setColour (Colours::black);
    g.drawRoundedRectangle (displayArea.toFloat(), 3.0f, 2.0f);
    g.setColour (ledRed);
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 17.0f, Font::bold)));
    const auto shortName = ob->presetName.fromFirstOccurrenceOf (" - ", false, false);
    g.drawText ((shortName.isNotEmpty() ? shortName : ob->presetName).toUpperCase(), displayArea.reduced (8, 0), Justification::centredLeft);
    g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 12.0f, Font::plain)));
    g.drawText ("VOCES " + String (ob->getActiveVoices()) + "/8", displayArea.reduced (8, 0), Justification::centredRight);
    // secciones serigrafiadas
    for (auto& s : sections)
    {
        auto a = s->area;
        g.setColour (panelLine);
        g.drawRoundedRectangle (a.toFloat().reduced (2.0f), 4.0f, 1.0f);
        auto t = a.removeFromTop (18).reduced (6, 0);
        g.setColour (blueSilk);
        g.fillRect (t.withHeight (2).withY (t.getCentreY()));
        g.setColour (panel);
        const auto tw = GlyphArrangement::getStringWidthInt (theme::uiFont (11.0f, true), s->title) + 12;
        g.fillRect (t.withSizeKeepingCentre (tw, t.getHeight()));
        g.setColour (silk);
        g.setFont (theme::uiFont (11.0f, true));
        g.drawText (s->title, t, Justification::centred);
    }
}

void OB8Editor::resized()
{
    auto r = getLocalBounds().reduced (18, 0);
    headerArea = r.removeFromTop (54);
    auto h = headerArea.reduced (8, 10);
    h.removeFromLeft (450);
    playBtn.setBounds (h.removeFromRight (70)); h.removeFromRight (6);
    delBtn.setBounds (h.removeFromRight (62)); h.removeFromRight (4);
    saveBtn.setBounds (h.removeFromRight (70)); h.removeFromRight (10);
    nextBtn.setBounds (h.removeFromRight (28));
    presetBox.setBounds (h.removeFromRight (190)); h.removeFromRight (2);
    prevBtn.setBounds (h.removeFromRight (28)); h.removeFromRight (6);
    categoryBox.setBounds (h.removeFromRight (110)); h.removeFromRight (10);
    displayArea = h;
    r.reduce (6, 6);
    const int rows = 3, rowH = r.getHeight() / rows;
    for (int row = 0; row < rows; ++row)
    {
        auto rr = r.removeFromTop (rowH);
        int total = 0;
        for (auto& s : sections) if (s->row == row) total += (int) s->ctls.size();
        if (total == 0) continue;
        const int full = rr.getWidth();
        for (auto& s : sections)
        {
            if (s->row != row) continue;
            s->area = rr.removeFromLeft (full * (int) s->ctls.size() / total);
            auto in = s->area.reduced (6).withTrimmedTop (16);
            const int cw = in.getWidth() / jmax (1, (int) s->ctls.size());
            for (auto& c : s->ctls)
            {
                auto cell = in.removeFromLeft (cw).reduced (2);
                if (c->sw) { c->sw->setBounds (cell.withSizeKeepingCentre (jmin (cell.getWidth(), 64), 40)); continue; }
                c->label->setBounds (cell.removeFromBottom (16));
                if (c->combo) c->combo->setBounds (cell.withSizeKeepingCentre (cell.getWidth(), 24));
                else c->knob->setBounds (cell);
            }
        }
    }
}
}
