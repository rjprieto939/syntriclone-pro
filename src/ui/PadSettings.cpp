#include "ui/PadSettings.h"
#include "ui/CreateView.h"
#include "seq/Chop.h"

namespace syntri
{
using namespace juce;
using namespace seq;

// ============================================================================
// Forma de onda con marcadores de inicio (verde) y final (rojo)
// ============================================================================
struct PadSettings::WaveView : public Component
{
    WaveView (PadSettings& o) : owner (o) {}
    PadSettings& owner;
    int64 viewStart = 0, viewLen = 1;
    int dragging = 0;   // 1 inicio, 2 final, 3 mover vista
    int64 dragAnchor = 0;
    float dragX = 0;

    std::shared_ptr<const AudioBuffer<float>> data() const { return owner.getPadData().original; }
    int length() const { auto d = data(); return d != nullptr ? d->getNumSamples() : 0; }
    Rectangle<int> area() const { return getLocalBounds().reduced (8).withTrimmedTop (14); }
    float toX (int64 s) const { const auto r = area(); return r.getX() + (float) ((double) (s - viewStart) / jmax ((int64) 1, viewLen) * r.getWidth()); }
    int64 toSample (float x) const { const auto r = area(); return jlimit ((int64) 0, (int64) length(), viewStart + (int64) ((x - r.getX()) / jmax (1, r.getWidth()) * (double) viewLen)); }
    void showAll() { viewStart = 0; viewLen = jmax (1, length()); repaint(); }

    void paint (Graphics& g) override
    {
        const auto r = area();
        g.setColour (Colour (0xff0b1014));
        g.fillRoundedRectangle (r.toFloat().expanded (3), 4.0f);
        auto d = data();
        const auto pd = owner.getPadData();
        if (d == nullptr || d->getNumSamples() == 0)
        {
            g.setColour (Colours::white.withAlpha (0.5f));
            g.drawText ("Pad vacio: carga una muestra o arrastrala aqui", r, Justification::centred);
            return;
        }
        const int len = d->getNumSamples();
        const int st = pd.startSample, en = pd.endSample > pd.startSample ? pd.endSample : len;
        // region activa sombreada
        const float xs = toX (st), xe = toX (en);
        g.setColour (Colour (0xff1c3a28).withAlpha (0.6f));
        g.fillRect (Rectangle<float> (xs, (float) r.getY(), jmax (1.0f, xe - xs), (float) r.getHeight()));
        // onda (cada canal en su mitad)
        const int chans = d->getNumChannels();
        for (int c = 0; c < chans; ++c)
        {
            const float h = (float) r.getHeight() / chans;
            const float mid = r.getY() + h * (c + 0.5f);
            g.setColour (Colours::white.withAlpha (0.06f));
            g.drawHorizontalLine ((int) mid, (float) r.getX(), (float) r.getRight());
            for (int x = 0; x < r.getWidth(); ++x)
            {
                const int64 s0 = viewStart + (int64) ((double) x / r.getWidth() * viewLen);
                const int64 s1 = jmax (s0 + 1, viewStart + (int64) ((double) (x + 1) / r.getWidth() * viewLen));
                if (s0 >= len) break;
                const auto rg = FloatVectorOperations::findMinAndMax (d->getReadPointer (c, (int) s0), (int) (jmin ((int64) len, s1) - s0));
                const bool in = s0 >= st && s0 < en;
                g.setColour (in ? Colour (0xff5fe39a) : Colour (0xff3a5a48));
                g.drawVerticalLine (r.getX() + x, mid - rg.getEnd() * h * 0.46f, mid - rg.getStart() * h * 0.46f + 1.0f);
            }
        }
        // marcadores
        auto marker = [&] (float x, Colour c, const String& t, bool left) {
            g.setColour (c);
            g.drawLine (x, (float) r.getY() - 10, x, (float) r.getBottom(), 2.0f);
            Path tri;
            tri.addTriangle (x, (float) r.getY() - 10, left ? x + 10 : x - 10, (float) r.getY() - 10, x, (float) r.getY());
            g.fillPath (tri);
            g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 10.0f, Font::bold)));
            g.drawText (t, left ? (int) x + 12 : (int) x - 62, r.getY() - 13, 50, 11, left ? Justification::centredLeft : Justification::centredRight);
        };
        marker (xs, Colour (0xff3fe06a), "INICIO", true);
        marker (xe, Colour (0xffff4a3a), "FINAL", false);
        // regla de tiempo
        g.setColour (Colours::white.withAlpha (0.55f));
        g.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 10.0f, Font::plain)));
        const double sr = pd.originalRate;
        g.drawText (String ((double) st / sr, 3) + " s  ->  " + String ((double) en / sr, 3) + " s   (" + String ((double) (en - st) / sr, 3) + " s)",
                    r.withHeight (14).translated (0, r.getHeight() - 14), Justification::centredRight);
    }

    void mouseDown (const MouseEvent& e) override
    {
        const auto pd = owner.getPadData();
        const int len = length();
        if (len == 0) return;
        const float xs = toX (pd.startSample), xe = toX (pd.endSample > pd.startSample ? pd.endSample : len);
        if (e.mods.isRightButtonDown() || e.mods.isMiddleButtonDown()) { dragging = 3; dragAnchor = viewStart; dragX = e.position.x; return; }
        if (std::abs (e.position.x - xs) < 8) dragging = 1;
        else if (std::abs (e.position.x - xe) < 8) dragging = 2;
        else dragging = e.position.x < (xs + xe) * 0.5f ? 1 : 2;   // clic: mueve el marcador mas cercano
        mouseDrag (e);
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (dragging == 3)
        {
            const auto r = area();
            viewStart = jlimit ((int64) 0, jmax ((int64) 0, (int64) length() - viewLen), dragAnchor - (int64) ((e.position.x - dragX) / r.getWidth() * viewLen));
            repaint();
            return;
        }
        auto pd = owner.getPadData();
        const int len = length();
        const int s = (int) toSample (e.position.x);
        const int end = pd.endSample > pd.startSample ? pd.endSample : len;
        if (dragging == 1) pd.startSample = jlimit (0, end - 32, s);
        else if (dragging == 2) { const int ne = jlimit (pd.startSample + 32, len, s); pd.endSample = ne >= len ? 0 : ne; }
        owner.setPadData (pd);
        repaint();
    }
    void mouseUp (const MouseEvent&) override
    {
        if (dragging == 1 || dragging == 2) owner.playRegion (0);   // escucha en tiempo real al soltar
        dragging = 0;
    }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        const int len = length();
        if (len == 0) return;
        const int64 at = toSample (e.position.x);
        const double f = w.deltaY > 0 ? 0.8 : 1.25;
        viewLen = jlimit ((int64) 64, (int64) len, (int64) (viewLen * f));
        viewStart = jlimit ((int64) 0, (int64) len - viewLen, at - (int64) ((at - viewStart) * f));
        repaint();
    }
};

struct PadSettings::KeyListener : public MidiKeyboardState::Listener
{
    KeyListener (PadSettings& o) : owner (o) {}
    PadSettings& owner;
    void handleNoteOn (MidiKeyboardState*, int, int note, float) override
    {
        MessageManager::callAsync ([sp = SafePointer<PadSettings> (&owner), note] { if (sp != nullptr) sp->playRegion (note - 60); });
    }
    void handleNoteOff (MidiKeyboardState*, int, int, float) override {}
};

// ============================================================================
PadSettings::PadSettings (SequencerEngine& e, CreateView& o, int p)
    : engine (e), owner (o), pad (p), skin (hw::skinFor ("channel")), look (skin)
{
    setLookAndFeel (&look);
    auto pd = getPadData();
    for (auto* k : { &panKnob, &volKnob, &pitchKnob })
    {
        k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k->setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        addAndMakeVisible (k);
    }
    panKnob.setRange (-1.0, 1.0, 0.01);
    volKnob.setRange (0.0, 1.0, 0.001);
    pitchKnob.setRange (-36.0, 36.0, 0.1);
    panKnob.setValue (pd.pan, dontSendNotification);
    volKnob.setValue (pd.level, dontSendNotification);
    pitchKnob.setValue (pd.tune, dontSendNotification);
    panKnob.setDoubleClickReturnValue (true, 0.0);
    volKnob.setDoubleClickReturnValue (true, 1.0);
    pitchKnob.setDoubleClickReturnValue (true, 0.0);
    auto upd = [this] {
        auto q = getPadData();
        q.pan = (float) panKnob.getValue();
        q.level = (float) volKnob.getValue();
        q.tune = (float) pitchKnob.getValue();
        setPadData (q);
        repaint (topArea);
    };
    panKnob.onValueChange = upd;
    volKnob.onValueChange = upd;
    pitchKnob.onValueChange = upd;
    for (auto* k : { &panKnob, &volKnob, &pitchKnob }) k->onDragEnd = [this] { playRegion (0); };

    for (int i = 0; i < 3; ++i)
    {
        addAndMakeVisible (tabs[i]);
        tabs[i].onClick = [this, i] { showTab (i); };
    }
    wave = std::make_unique<WaveView> (*this);
    addChildComponent (*wave);
    for (auto* b : { &playBtn, &resetBtn, &silenceBtn, &revBtn, &normBtn, &cropBtn, &loadBtn, &waveBtn })
        addChildComponent (b);
    revBtn.setClickingTogglesState (true);
    revBtn.setToggleState (pd.reverse, dontSendNotification);
    playBtn.onClick = [this] { playRegion (0); };
    resetBtn.setTooltip ("Vuelve a usar toda la muestra y muestra la onda completa");
    resetBtn.onClick = [this] { auto q = getPadData(); q.startSample = 0; q.endSample = 0; setPadData (q); wave->showAll(); };
    silenceBtn.onClick = [this] {
        auto q = getPadData();
        if (q.original == nullptr) return;
        const auto& d = *q.original;
        const float thr = Decibels::decibelsToGain (-50.0f);
        auto pk = [&d] (int i) { float m = 0; for (int c = 0; c < d.getNumChannels(); ++c) m = jmax (m, std::abs (d.getSample (c, i))); return m; };
        int s = 0, e2 = d.getNumSamples();
        while (s < e2 - 1 && pk (s) < thr) ++s;
        while (e2 > s + 1 && pk (e2 - 1) < thr) --e2;
        q.startSample = s;
        q.endSample = e2 >= d.getNumSamples() ? 0 : jmin (d.getNumSamples(), e2 + (int) (q.originalRate * 0.005));
        setPadData (q);
        wave->repaint();
        playRegion (0);
    };
    revBtn.onClick = [this] { auto q = getPadData(); q.reverse = revBtn.getToggleState(); setPadData (q); playRegion (0); };
    normBtn.onClick = [this] {
        auto q = getPadData();
        if (q.original == nullptr) return;
        AudioBuffer<float> b (*q.original);
        const float m = b.getMagnitude (0, b.getNumSamples());
        if (m <= 0) return;
        b.applyGain (0.98f / m);
        auto& smp = engine.getDrumSampler();
        auto keep = q;
        smp.setPadSample (pad, std::move (b), q.originalRate, q.name);
        auto np = smp.getPad (pad);
        keep.original = np.original; keep.engineData = np.engineData; keep.engineRate = np.engineRate; keep.sourcePath = {};
        smp.setPad (pad, keep);
        wave->repaint();
        playRegion (0);
    };
    cropBtn.setTooltip ("Recorta de verdad la muestra a la region elegida (como TRUNCATE de la MPC)");
    cropBtn.onClick = [this] {
        auto q = getPadData();
        if (q.original == nullptr) return;
        const int en = q.endSample > q.startSample ? q.endSample : q.original->getNumSamples();
        auto t = chop::truncate (*q.original, q.startSample, en, q.originalRate, 2.0f);
        auto& smp = engine.getDrumSampler();
        auto keep = q;
        smp.setPadSample (pad, std::move (t), q.originalRate, q.name);
        auto np = smp.getPad (pad);
        keep.original = np.original; keep.engineData = np.engineData; keep.engineRate = np.engineRate;
        keep.sourcePath = {}; keep.startSample = 0; keep.endSample = 0;
        smp.setPad (pad, keep);
        wave->showAll();
        owner.notify ("RECORTE " + padLabel (pad));
    };
    loadBtn.onClick = [this] { if (owner.onLoadPadSample) owner.onLoadPadSample (pad); };
    waveBtn.onClick = [this] { if (owner.onEditPadInWave) owner.onEditPadInWave (pad); };

    // ---- INS: envolvente, filtro, disparo, voz, choke, grupo de mute
    struct Knobs : public Component
    {
        struct K { String id, name, unit; double mn, mx, def, skew; Slider s; };
        std::vector<std::unique_ptr<K>> ks;
        std::vector<std::unique_ptr<ComboBox>> combos;
        StringArray comboNames;
        std::function<void (const String&, double)> onChange;
        std::function<double (const String&)> getter;
        void add (const String& id, const String& name, double mn, double mx, double def, const String& unit, double skew = 0)
        {
            auto k = std::make_unique<K>();
            k->id = id; k->name = name; k->unit = unit; k->mn = mn; k->mx = mx; k->def = def; k->skew = skew;
            k->s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            k->s.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
            k->s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
            k->s.setRange (mn, mx, (mx - mn) > 50 ? 1.0 : 0.01);
            if (skew > mn && skew < mx) k->s.setSkewFactorFromMidPoint (skew);
            k->s.setTextValueSuffix (unit.isEmpty() ? String() : " " + unit);
            k->s.setDoubleClickReturnValue (true, def);
            k->s.setColour (Slider::textBoxTextColourId, hw::displayInk (hw::DisplayType::vfdBlue));
            k->s.setColour (Slider::textBoxBackgroundColourId, hw::displayBack (hw::DisplayType::vfdBlue));
            auto* kp = k.get();
            k->s.onValueChange = [this, kp] { if (onChange) onChange (kp->id, kp->s.getValue()); };
            addAndMakeVisible (k->s);
            ks.push_back (std::move (k));
        }
        void addCombo (const String& id, const String& name, StringArray items)
        {
            auto c = std::make_unique<ComboBox>();
            c->addItemList (items, 1);
            c->setName (id);
            auto* cp = c.get();
            c->onChange = [this, cp] { if (onChange) onChange (cp->getName(), cp->getSelectedItemIndex()); };
            addAndMakeVisible (*c);
            comboNames.add (name);
            combos.push_back (std::move (c));
        }
        void refresh()
        {
            for (auto& k : ks) k->s.setValue (getter (k->id), dontSendNotification);
            for (auto& c : combos) c->setSelectedItemIndex ((int) getter (c->getName()), dontSendNotification);
        }
        void paint (Graphics& g) override
        {
            g.setColour (Colours::white.withAlpha (0.85f));
            g.setFont (Font (FontOptions ("Arial", 10.0f, Font::bold)));
            for (auto& k : ks) g.drawText (k->name.toUpperCase(), k->s.getBounds().withHeight (14).translated (0, -15), Justification::centred);
            for (size_t i = 0; i < combos.size(); ++i)
                g.drawText (comboNames[(int) i].toUpperCase(), combos[i]->getBounds().withHeight (14).translated (0, -15), Justification::centredLeft);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14, 22);
            const int perRow = jmax (1, r.getWidth() / 96);
            int i = 0;
            for (auto& k : ks)
            {
                k->s.setBounds (r.getX() + (i % perRow) * 96, r.getY() + (i / perRow) * 120, 86, 96);
                ++i;
            }
            const int rows = (i + perRow - 1) / perRow;
            int y = r.getY() + rows * 120 + 6;
            int x = r.getX();
            for (auto& c : combos)
            {
                if (x + 200 > r.getRight()) { x = r.getX(); y += 50; }
                c->setBounds (x, y, 190, 26);
                x += 206;
            }
        }
    };
    auto getter = [this] (const String& id) -> double {
        const auto q = getPadData();
        if (id == "attack") return q.attackMs;
        if (id == "decay") return q.decayMs;
        if (id == "cutoff") return q.cutoff;
        if (id == "reso") return q.resonance;
        if (id == "fenv") return q.filterEnv;
        if (id == "veltofilt") return q.velToFilter;
        if (id == "vel") return q.velToLevel * 100.0;
        if (id == "srate") return q.sampleRateHz <= 0 ? 48000.0 : q.sampleRateHz;
        if (id == "bits") return q.bits <= 0 ? 24.0 : q.bits;
        if (id == "rev") return q.reverbSend * 100.0;
        if (id == "mode") return q.oneShot ? 0 : 1;
        if (id == "poly") return q.poly ? 0 : 1;
        if (id == "choke") return q.muteGroup;
        if (id == "group") return engine.getDrumSampler().noteGroup[(size_t) pad].load();
        return 0;
    };
    auto setter = [this] (const String& id, double v) {
        auto q = getPadData();
        if (id == "attack") q.attackMs = (float) v;
        else if (id == "decay") q.decayMs = (float) v;
        else if (id == "cutoff") q.cutoff = (float) v;
        else if (id == "reso") q.resonance = (float) v;
        else if (id == "fenv") q.filterEnv = (float) v;
        else if (id == "veltofilt") q.velToFilter = (float) v;
        else if (id == "vel") q.velToLevel = (float) (v / 100.0);
        else if (id == "srate") q.sampleRateHz = v >= 47999.0 ? 0.0f : (float) v;
        else if (id == "bits") q.bits = v >= 23.5 ? 0 : (int) v;
        else if (id == "rev") q.reverbSend = (float) (v / 100.0);
        else if (id == "mode") q.oneShot = v < 0.5;
        else if (id == "poly") q.poly = v < 0.5;
        else if (id == "choke") q.muteGroup = (int) v;
        else if (id == "group") { engine.getDrumSampler().noteGroup[(size_t) pad] = (int) v; return; }
        setPadData (q);
    };
    auto* ins = new Knobs();
    ins->getter = getter;
    ins->onChange = setter;
    ins->add ("attack", "Ataque", 0, 500, 0, "ms", 50);
    ins->add ("decay", "Caida (0=todo)", 0, 5000, 0, "ms", 500);
    ins->add ("cutoff", "Corte", 80, 20000, 20000, "Hz", 1500);
    ins->add ("reso", "Resonancia", 0, 1, 0, "");
    ins->add ("fenv", "Env. filtro", -1, 1, 0, "");
    ins->add ("veltofilt", "Vel -> filtro", -1, 1, 0, "");
    ins->addCombo ("mode", "Disparo", { "ONE SHOT", "NOTE ON (mientras se mantiene)" });
    ins->addCombo ("poly", "Voz", { "POLY", "MONO" });
    {
        StringArray ch { "Choke: ninguno" };
        for (int i = 1; i <= 32; ++i) ch.add ("Choke grupo " + String (i));
        ins->addCombo ("choke", "Grupo de silencio (choke)", ch);
        StringArray ng { "Ninguno" };
        for (int i = 1; i <= 8; ++i) ng.add ("Grupo " + String (i));
        ins->addCombo ("group", "Grupo de mute (note group)", ng);
    }
    ins->refresh();
    insPage.reset (ins);
    addChildComponent (*insPage);
    auto* fn = new Knobs();
    fn->getter = getter;
    fn->onChange = setter;
    fn->add ("vel", "Velocidad -> nivel", 0, 100, 100, "%");
    fn->add ("srate", "Sample rate", 4000, 48000, 48000, "Hz", 16000);
    fn->add ("bits", "Bits", 4, 24, 24, "");
    fn->add ("rev", "Envio a reverb", 0, 100, 0, "%");
    fn->refresh();
    funcPage.reset (fn);
    addChildComponent (*funcPage);

    keyboard = std::make_unique<MidiKeyboardComponent> (keyState, MidiKeyboardComponent::horizontalKeyboard);
    keyboard->setAvailableRange (36, 96);
    keyboard->setLowestVisibleKey (36);
    keyboard->setWantsKeyboardFocus (false);
    keyboard->setColour (MidiKeyboardComponent::keyDownOverlayColourId, skin.accent.withAlpha (0.7f));
    keyListener = std::make_unique<KeyListener> (*this);
    keyState.addListener (keyListener.get());
    addAndMakeVisible (*keyboard);

    setSize (900, topH + tabH + 380 + keysH);
    showTab (0);
    wave->showAll();
    startTimerHz (8);
}

PadSettings::~PadSettings()
{
    keyState.removeListener (keyListener.get());
    insPage.reset();
    funcPage.reset();
    setLookAndFeel (nullptr);
}

Pad PadSettings::getPadData() const { return engine.getDrumSampler().getPad (pad); }

void PadSettings::setPadData (const Pad& p)
{
    engine.getDrumSampler().setPad (pad, p);
    owner.rack.repaint();
    owner.pads.repaint();
}

void PadSettings::showTab (int i)
{
    current = i;
    for (int k = 0; k < 3; ++k) tabs[k].setToggleState (k == i, dontSendNotification);
    wave->setVisible (i == 0);
    for (auto* b : { &playBtn, &resetBtn, &silenceBtn, &revBtn, &normBtn, &cropBtn, &loadBtn, &waveBtn }) b->setVisible (i == 0);
    insPage->setVisible (i == 1);
    funcPage->setVisible (i == 2);
    if (i == 1) static_cast<Component*> (insPage.get())->repaint();
    resized();
}

void PadSettings::playRegion (int semis)
{
    // escucha la region del pad con sus ajustes de nivel y afinacion (sin grabar en la secuencia)
    const auto q = getPadData();
    if (q.original == nullptr) return;
    const int len = q.original->getNumSamples();
    const int st = jlimit (0, len, q.startSample), en = q.endSample > q.startSample ? jmin (len, q.endSample) : len;
    if (en - st < 16) return;
    AudioBuffer<float> b (q.original->getNumChannels(), en - st);
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        b.copyFrom (c, 0, *q.original, c, st, en - st);
        if (q.reverse) b.reverse (c, 0, b.getNumSamples());
    }
    b.applyGain (q.level);
    const double ratio = std::pow (2.0, (q.tune + semis) / 12.0);
    engine.previewAudio (std::make_shared<const AudioBuffer<float>> (std::move (b)), q.originalRate * ratio);
}

void PadSettings::timerCallback()
{
    const auto q = getPadData();
    if (! panKnob.isMouseButtonDown()) panKnob.setValue (q.pan, dontSendNotification);
    if (! volKnob.isMouseButtonDown()) volKnob.setValue (q.level, dontSendNotification);
    if (! pitchKnob.isMouseButtonDown()) pitchKnob.setValue (q.tune, dontSendNotification);
    repaint (topArea);
}

void PadSettings::paint (Graphics& g)
{
    hw::drawPanel (g, getLocalBounds(), skin);
    g.setGradientFill (ColourGradient (Colour (0xff5d646c), 0, (float) topArea.getY(), Colour (0xff3a3f45), 0, (float) topArea.getBottom(), false));
    g.fillRect (topArea);
    const auto q = getPadData();
    const auto& smp = engine.getDrumSampler();
    hw::drawDisplay (g, nameArea, skin.display, "PAD " + padLabel (pad) + ": " + q.name.toUpperCase(),
                     "VOL " + String (roundToInt (q.level * 100)) + "%   PAN " + (std::abs (q.pan) < 0.01f ? String ("C") : String (roundToInt (q.pan * 100)))
                         + "   PITCH " + String (q.tune, 1) + (smp.padMute[(size_t) pad].load() ? "   [MUTE]" : ""));
    g.setColour (skin.silk);
    g.setFont (Font (FontOptions ("Arial", 10.0f, Font::bold)));
    g.drawText ("PAN", labelPan, Justification::centred);
    g.drawText ("VOL", labelVol, Justification::centred);
    g.drawText ("PITCH", labelPitch, Justification::centred);
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillRect (tabArea);
    auto kb = keysArea.expanded (3);
    g.setColour (Colours::black);
    g.fillRect (kb);
}

void PadSettings::resized()
{
    auto r = getLocalBounds();
    topArea = r.removeFromTop (topH);
    auto t = topArea.reduced (8, 6);
    auto knob = [&] (Slider& s, Rectangle<int>& lbl) { auto c = t.removeFromLeft (52); lbl = c.removeFromBottom (14); s.setBounds (c); };
    knob (panKnob, labelPan);
    knob (volKnob, labelVol);
    t.removeFromLeft (6);
    knob (pitchKnob, labelPitch);
    t.removeFromLeft (10);
    nameArea = t.reduced (4, 4);
    tabArea = r.removeFromTop (tabH);
    auto tr = tabArea.reduced (6, 3);
    for (auto& b : tabs) b.setBounds (tr.removeFromLeft (70).reduced (2, 0));
    keysArea = r.removeFromBottom (keysH).reduced (8, 4);
    keyboard->setBounds (keysArea);
    keyboard->setKeyWidth (jmax (10.0f, keysArea.getWidth() / 36.0f));
    auto body = r.reduced (6);
    insPage->setBounds (body);
    funcPage->setBounds (body);
    auto btns = body.removeFromBottom (32);
    const int bw = btns.getWidth() / 8;
    for (auto* b : { &playBtn, &resetBtn, &silenceBtn, &revBtn, &normBtn, &cropBtn, &loadBtn, &waveBtn })
        b->setBounds (btns.removeFromLeft (bw).reduced (2, 2));
    wave->setBounds (body);
}
}
