#include "ui/ChannelSettings.h"
#include "ui/CreateView.h"
#include "seq/NativeSynths.h"
#include "seq/PluginInstrument.h"

namespace syntri
{
using namespace juce;
using namespace seq;

namespace
{
    void styleKnob (Slider& s)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
        s.setColour (Slider::rotarySliderFillColourId, theme::wave);
        s.setColour (Slider::thumbColourId, theme::cursor);
    }

    /** Rejilla de perillas / selectores enlazados a parametros del Sampler. */
    class ParamPanel : public Component, private Timer
    {
    public:
        ParamPanel (SampleChannel& s, StringArray ids, int columns = 6) : sc (s), cols (columns)
        {
            for (auto& id : ids)
            {
                const int pi = sc.indexOf (id);
                if (pi < 0) continue;
                const auto& info = sc.getParamInfo()[(size_t) pi];
                auto* lbl = labels.add (new Label ({}, info.name));
                lbl->setJustificationType (Justification::centred);
                lbl->setFont (theme::uiFont (11.0f));
                addAndMakeVisible (lbl);
                if (! info.choices.isEmpty())
                {
                    auto* cb = new ComboBox();
                    cb->addItemList (info.choices, 1);
                    cb->setSelectedItemIndex ((int) sc.get (pi), dontSendNotification);
                    cb->onChange = [this, pi, cb] { sc.set (pi, (float) cb->getSelectedItemIndex()); if (onChanged) onChanged(); if (onAudition) onAudition(); };
                    controls.add (cb);
                    addAndMakeVisible (cb);
                }
                else
                {
                    auto* sl = new Slider();
                    styleKnob (*sl);
                    sl->setRange (info.min, info.max, info.decimals == 0 ? 1.0 : std::pow (10.0, -info.decimals));
                    if (info.skewMid > info.min && info.skewMid < info.max) sl->setSkewFactorFromMidPoint (info.skewMid);
                    sl->setTextValueSuffix (info.unit.isNotEmpty() ? " " + info.unit : String());
                    sl->setValue (sc.get (pi), dontSendNotification);
                    sl->onValueChange = [this, pi, sl] { sc.set (pi, (float) sl->getValue()); if (onChanged) onChanged(); };
                    sl->setDoubleClickReturnValue (true, info.def);
                    sl->onDragEnd = [this] { if (onAudition) onAudition(); };
                    controls.add (sl);
                    addAndMakeVisible (sl);
                }
                indices.push_back (pi);
            }
            startTimerHz (8);
        }
        std::function<void()> onChanged, onAudition;
        void resized() override
        {
            const int n = controls.size();
            if (n == 0) return;
            const int c = jmin (cols, n), rowsN = (n + c - 1) / c;
            const int w = getWidth() / c, h = jmin (110, getHeight() / jmax (1, rowsN));
            for (int i = 0; i < n; ++i)
            {
                Rectangle<int> cell ((i % c) * w, (i / c) * h, w, h);
                labels[i]->setBounds (cell.removeFromTop (16));
                if (dynamic_cast<ComboBox*> (controls[i]) != nullptr) controls[i]->setBounds (cell.reduced (6, 0).withHeight (26).withY (cell.getY() + 14));
                else controls[i]->setBounds (cell.reduced (4, 0));
            }
        }

    private:
        SampleChannel& sc;
        int cols;
        OwnedArray<Label> labels;
        OwnedArray<Component> controls;
        std::vector<int> indices;
        void timerCallback() override
        {
            // refleja cambios hechos fuera (presets, automatizacion)
            for (int i = 0; i < controls.size(); ++i)
            {
                const float v = sc.get (indices[(size_t) i]);
                if (auto* sl = dynamic_cast<Slider*> (controls[i])) { if (! sl->isMouseButtonDown() && std::abs (sl->getValue() - v) > 1e-4) sl->setValue (v, dontSendNotification); }
                else if (auto* cb = dynamic_cast<ComboBox*> (controls[i])) { if (cb->getSelectedItemIndex() != (int) v) cb->setSelectedItemIndex ((int) v, dontSendNotification); }
            }
        }
    };

    /** Onda de la muestra con marcadores de inicio y final arrastrables y zona de bucle. */
    class SampleView : public Component
    {
    public:
        explicit SampleView (SampleChannel& s) : sc (s) {}
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds();
            g.setColour (theme::waveBg);
            g.fillRect (r);
            auto smp = sc.getSample();
            if (smp == nullptr || smp->getNumSamples() == 0)
            {
                g.setColour (theme::textDim);
                g.drawText ("Sin muestra: usa \"Cargar muestra...\" o arrastra un archivo de audio aqui", r, Justification::centred);
                return;
            }
            const int len = smp->getNumSamples();
            const float x0 = r.getX() + sc.get ("start") / 100.0f * r.getWidth(), x1 = r.getX() + sc.get ("end") / 100.0f * r.getWidth();
            g.setColour (Colours::black.withAlpha (0.5f));
            g.fillRect ((float) r.getX(), (float) r.getY(), x0 - r.getX(), (float) r.getHeight());
            g.fillRect (x1, (float) r.getY(), r.getRight() - x1, (float) r.getHeight());
            if (sc.get ("loop") > 0.5f) { g.setColour (Colour (0x2200ff66)); g.fillRect (x0, (float) r.getY(), x1 - x0, (float) r.getHeight()); }
            g.setColour (theme::wave);
            const float mid = (float) r.getCentreY(), h = r.getHeight() * 0.46f;
            const bool rev = sc.get ("reverse") > 0.5f;
            for (int x = 0; x < r.getWidth(); ++x)
            {
                int s0 = (int) ((int64) x * len / r.getWidth()), s1 = jmax (s0 + 1, (int) ((int64) (x + 1) * len / r.getWidth()));
                if (rev) { const int a = len - s1, b = len - s0; s0 = jmax (0, a); s1 = jmax (s0 + 1, b); }
                float mn = 0, mx = 0;
                for (int c = 0; c < smp->getNumChannels(); ++c)
                {
                    auto rg = FloatVectorOperations::findMinAndMax (smp->getReadPointer (c, s0), jmin (s1, len) - s0);
                    mn = jmin (mn, rg.getStart()); mx = jmax (mx, rg.getEnd());
                }
                g.drawVerticalLine (r.getX() + x, mid - mx * h, mid - mn * h + 1.0f);
            }
            g.setColour (theme::cursor);
            g.drawLine (x0, (float) r.getY(), x0, (float) r.getBottom(), 2.0f);
            g.drawLine (x1, (float) r.getY(), x1, (float) r.getBottom(), 2.0f);
            g.setFont (theme::monoFont (10.0f, true));
            g.drawText ("INICIO", (int) x0 + 3, r.getY() + 2, 60, 12, Justification::centredLeft);
            g.drawText ("FINAL", (int) x1 - 50, r.getY() + 2, 47, 12, Justification::centredRight);
            g.setColour (theme::textDim);
            g.drawText (sc.sampleName + "  " + String (len / jmax (1.0, sc.getSampleRate()), 2) + " s  " + String ((int) sc.getSampleRate()) + " Hz"
                            + (smp->getNumChannels() > 1 ? "  estereo" : "  mono"),
                        r.reduced (6, 2), Justification::bottomLeft);
            theme::drawBevel (g, r, true);
        }
        void mouseDown (const MouseEvent& e) override
        {
            const float pct = jlimit (0.0f, 100.0f, (float) e.x / jmax (1, getWidth()) * 100.0f);
            dragEnd = std::abs (pct - sc.get ("end")) < std::abs (pct - sc.get ("start"));
            mouseDrag (e);
        }
        void mouseDrag (const MouseEvent& e) override
        {
            const float pct = jlimit (0.0f, 100.0f, (float) e.x / jmax (1, getWidth()) * 100.0f);
            if (dragEnd) sc.set ("end", jmax (sc.get ("start") + 1.0f, pct));
            else sc.set ("start", jmin (sc.get ("end") - 1.0f, pct));
            repaint();
        }

    private:
        SampleChannel& sc;
        bool dragEnd = false;
    };

    /** Teclado para elegir la nota raiz (clic = raiz, la tecla suena). */
    class RootKeyboard : public Component
    {
    public:
        RootKeyboard (SampleChannel& s, SequencerEngine& e, int ch) : sc (s), engine (e), channel (ch) {}
        static constexpr int lowNote = 24, highNote = 108;
        void paint (Graphics& g) override
        {
            const int root = (int) sc.get ("root");
            int whites = 0;
            for (int n = lowNote; n <= highNote; ++n) if (! MidiMessage::isMidiNoteBlack (n)) ++whites;
            const float ww = (float) getWidth() / whites;
            int wi = 0;
            for (int n = lowNote; n <= highNote; ++n)
                if (! MidiMessage::isMidiNoteBlack (n))
                {
                    Rectangle<float> k (wi * ww, 0, ww - 1, (float) getHeight());
                    g.setColour (n == root ? Colour (0xffff7a1a) : Colour (0xffe8e8e8));
                    g.fillRect (k);
                    if (n % 12 == 0)
                    {
                        g.setColour (Colours::black);
                        g.setFont (theme::uiFont (9.0f));
                        g.drawText ("C" + String (n / 12 - 1), k.toNearestInt().removeFromBottom (14), Justification::centred);
                    }
                    ++wi;
                }
            wi = 0;
            for (int n = lowNote; n <= highNote; ++n)
            {
                if (! MidiMessage::isMidiNoteBlack (n)) { ++wi; continue; }
                Rectangle<float> k (wi * ww - ww * 0.32f, 0, ww * 0.64f, getHeight() * 0.6f);
                g.setColour (n == root ? Colour (0xffff7a1a) : Colour (0xff202020));
                g.fillRect (k);
            }
        }
        void mouseDown (const MouseEvent& e) override
        {
            const int n = noteAt (e.position);
            if (n < 0) return;
            sc.set ("root", (float) n);
            engine.selectedChannel = channel;
            engine.keyInput (n, 100);
            held = n;
            repaint();
            if (onChanged) onChanged();
        }
        void mouseUp (const MouseEvent&) override { if (held >= 0) engine.keyInput (held, 0); held = -1; }
        std::function<void()> onChanged;

    private:
        SampleChannel& sc;
        SequencerEngine& engine;
        int channel, held = -1;
        int noteAt (Point<float> p) const
        {
            int whites = 0;
            for (int n = lowNote; n <= highNote; ++n) if (! MidiMessage::isMidiNoteBlack (n)) ++whites;
            const float ww = (float) getWidth() / whites;
            int wi = 0;
            if (p.y < getHeight() * 0.6f)
                for (int n = lowNote; n <= highNote; ++n)
                {
                    if (! MidiMessage::isMidiNoteBlack (n)) { ++wi; continue; }
                    if (Rectangle<float> (wi * ww - ww * 0.32f, 0, ww * 0.64f, getHeight() * 0.6f).contains (p)) return n;
                }
            wi = 0;
            for (int n = lowNote; n <= highNote; ++n)
                if (! MidiMessage::isMidiNoteBlack (n))
                {
                    if (p.x >= wi * ww && p.x < (wi + 1) * ww) return n;
                    ++wi;
                }
            return -1;
        }
    };

    /** Grafica AHDSR editable (arrastrar los puntos). */
    class EnvelopeView : public Component, private Timer
    {
    public:
        explicit EnvelopeView (SampleChannel& s) : sc (s) { startTimerHz (10); }
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().reduced (6).toFloat();
            g.setColour (theme::waveBg);
            g.fillRect (getLocalBounds());
            const auto pts = points (r);
            Path p;
            p.startNewSubPath (r.getX(), r.getBottom());
            for (auto& pt : pts) p.lineTo (pt);
            g.setColour (theme::wave.withAlpha (0.18f));
            Path fill (p);
            fill.lineTo (pts.back().x, r.getBottom());
            fill.closeSubPath();
            g.fillPath (fill);
            g.setColour (theme::wave);
            g.strokePath (p, PathStrokeType (2.0f));
            const char* names[] = { "A", "H", "D", "S", "R" };
            for (size_t i = 0; i < pts.size(); ++i)
            {
                g.setColour (Colours::black);
                g.fillEllipse (pts[i].x - 5, pts[i].y - 5, 10, 10);
                g.setColour (theme::cursor);
                g.drawEllipse (pts[i].x - 5, pts[i].y - 5, 10, 10, 1.5f);
                g.setFont (theme::uiFont (10.0f, true));
                g.drawText (names[i], (int) pts[i].x - 8, (int) pts[i].y - 20, 16, 12, Justification::centred);
            }
            theme::drawBevel (g, getLocalBounds(), true);
        }
        void mouseDown (const MouseEvent& e) override
        {
            const auto pts = points (getLocalBounds().reduced (6).toFloat());
            dragIdx = -1;
            float best = 14.0f;
            for (size_t i = 0; i < pts.size(); ++i)
                if (pts[i].getDistanceFrom (e.position) < best) { best = pts[i].getDistanceFrom (e.position); dragIdx = (int) i; }
        }
        void mouseDrag (const MouseEvent& e) override
        {
            if (dragIdx < 0) return;
            auto r = getLocalBounds().reduced (6).toFloat();
            const float seg = r.getWidth() / 5.0f;
            auto msFromX = [&] (float x, float origin, float maxMs) { return jlimit (0.0f, maxMs, std::pow (jlimit (0.0f, 1.0f, (x - origin) / seg), 2.0f) * maxMs); };
            const auto pts = points (r);
            switch (dragIdx)
            {
                case 0: sc.set ("attack", msFromX (e.position.x, r.getX(), 5000.0f)); break;
                case 1: sc.set ("hold", msFromX (e.position.x, pts[0].x, 5000.0f)); break;
                case 2:
                    sc.set ("decay", jmax (1.0f, msFromX (e.position.x, pts[1].x, 10000.0f)));
                    sc.set ("sustain", jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight()));
                    break;
                case 3: sc.set ("sustain", jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight())); break;
                default: sc.set ("release", jmax (1.0f, msFromX (e.position.x, pts[3].x, 10000.0f))); break;
            }
            repaint();
        }

    private:
        SampleChannel& sc;
        int dragIdx = -1;
        void timerCallback() override { if (! isMouseButtonDown()) repaint(); }
        std::vector<Point<float>> points (Rectangle<float> r) const
        {
            const float seg = r.getWidth() / 5.0f;
            auto xOf = [seg] (float ms, float maxMs) { return std::sqrt (jlimit (0.0f, 1.0f, ms / maxMs)) * seg; };
            const float top = r.getY(), bot = r.getBottom(), sus = bot - sc.get ("sustain") * r.getHeight();
            const float xa = r.getX() + xOf (sc.get ("attack"), 5000.0f);
            const float xh = xa + xOf (sc.get ("hold"), 5000.0f);
            const float xd = xh + xOf (sc.get ("decay"), 10000.0f);
            const float xs = xd + seg * 0.6f;
            const float xr = xs + xOf (sc.get ("release"), 10000.0f);
            return { { xa, top }, { xh, top }, { xd, sus }, { xs, sus }, { xr, bot } };
        }
    };

    /** Barra de botones de la muestra (cargar, editar en Onda, escuchar). */
    class SampleButtons : public Component
    {
    public:
        SampleButtons()
        {
            for (auto* b : { &loadBtn, &waveBtn, &playBtn, &normBtn })
                addAndMakeVisible (b);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            const int w = r.getWidth() / 4;
            for (auto* b : { &loadBtn, &waveBtn, &playBtn, &normBtn })
                b->setBounds (r.removeFromLeft (w).reduced (2, 0));
        }
        TextButton loadBtn { "Cargar muestra..." }, waveBtn { "Editar en la vista de Onda" }, playBtn { "Escuchar" }, normBtn { "Normalizar" };
    };
    /** Botones de la muestra + teclado de la nota raiz. */
    class SampleMiddle : public Component
    {
    public:
        SampleMiddle (SampleChannel& s, SequencerEngine& e, int ch) : kb (s, e, ch) { addAndMakeVisible (btns); addAndMakeVisible (kb); }
        void resized() override { auto r = getLocalBounds(); btns.setBounds (r.removeFromTop (28)); r.removeFromTop (4); kb.setBounds (r); }
        SampleButtons btns;
        RootKeyboard kb;
    };

    /** Pestana con una vista grande arriba y perillas abajo. */
    class TabPage : public Component
    {
    public:
        TabPage (Component* topView, Component* middle, ParamPanel* knobs, int topH, int midH)
            : top (topView), mid (middle), panel (knobs), topHeight (topH), midHeight (midH)
        {
            for (auto* c : { top.get(), mid.get(), (Component*) panel.get() })
                if (c != nullptr) addAndMakeVisible (c);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6);
            if (top) { top->setBounds (r.removeFromTop (topHeight)); r.removeFromTop (6); }
            if (mid) { mid->setBounds (r.removeFromTop (midHeight)); r.removeFromTop (6); }
            if (panel) panel->setBounds (r);
        }
        std::vector<std::unique_ptr<Component>> extras;

    private:
        std::unique_ptr<Component> top, mid;
        std::unique_ptr<ParamPanel> panel;
        int topHeight, midHeight;
    };

}

ChannelSettings::ChannelSettings (SequencerEngine& e, CreateView& o, int ch)
    : engine (e), owner (o), channel (ch), skin (hw::skinFor ("channel")), look (skin)
{
    setLookAndFeel (&look);
    auto* inst = engine.getInstrument (channel);
    instrument = inst;
    sampler = dynamic_cast<SampleChannel*> (inst);

    // ---- franja superior: PAN, VOL, PITCH y pista FX (como FL Studio)
    for (auto* k : { &panKnob, &volKnob, &pitchKnob })
    {
        k->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        k->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
        k->setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        addAndMakeVisible (k);
    }
    volKnob.setRange (0.0, 1.0, 0.001);
    panKnob.setRange (-1.0, 1.0, 0.01);
    pitchKnob.setRange (-24.0, 24.0, 1.0);
    volKnob.setValue (SequencerEngine::normFromVol (engine.channelVolume[(size_t) channel].load()), dontSendNotification);
    panKnob.setValue (engine.channelPan[(size_t) channel].load(), dontSendNotification);
    pitchKnob.setValue (engine.channelPitch[(size_t) channel].load(), dontSendNotification);
    volKnob.setDoubleClickReturnValue (true, SequencerEngine::normFromVol (1.0f));
    panKnob.setDoubleClickReturnValue (true, 0.0);
    pitchKnob.setDoubleClickReturnValue (true, 0.0);
    volKnob.setTooltip ("Volumen del canal (doble clic = 0 dB)");
    panKnob.setTooltip ("Paneo del canal (doble clic = centro)");
    pitchKnob.setTooltip ("Transposicion del canal en semitonos (doble clic = 0)");
    volKnob.onValueChange = [this] {
        engine.channelVolume[(size_t) channel] = SequencerEngine::volFromNorm ((float) volKnob.getValue());
        owner.recordAutomation (channel, "vol", (float) volKnob.getValue());
        owner.rack.repaint();
        repaint (topArea);
    };
    panKnob.onValueChange = [this] {
        engine.channelPan[(size_t) channel] = (float) panKnob.getValue();
        owner.recordAutomation (channel, "pan", (float) panKnob.getValue() * 0.5f + 0.5f);
        owner.rack.repaint();
        repaint (topArea);
    };
    pitchKnob.onValueChange = [this] { engine.channelPitch[(size_t) channel] = (int) pitchKnob.getValue(); repaint (topArea); };
    pitchKnob.onDragEnd = [this] {
        if (engine.isPlaying()) return;
        engine.selectedChannel = channel;
        engine.keyInput (60, 100);
        SafePointer<ChannelSettings> safe (this);
        Timer::callAfterDelay (400, [safe] { if (safe != nullptr) safe->engine.keyInput (60, 0); });
    };
    fxBtn.setTooltip ("Efectos de este canal (VST3 o nativos)");
    fxBtn.onClick = [this] { if (owner.onOpenChannelFx) owner.onOpenChannelFx (channel); };
    rollBtn.setTooltip ("Abre las notas de este canal en el piano roll");
    rollBtn.onClick = [this] { owner.openInPianoRoll (channel); };
    addAndMakeVisible (fxBtn);
    addAndMakeVisible (rollBtn);

    // ---- pestanas
    if (sampler != nullptr)
    {
        auto& sc = *sampler;
        auto* view = new SampleView (sc);
        auto* middle = new SampleMiddle (sc, engine, channel);
        auto* btns = &middle->btns;
        auto* kb = &middle->kb;
        auto* sp = new ParamPanel (sc, { "root", "tune", "fine", "start", "end", "loop", "reverse", "keytrack" }, 8);
        auto* page = new TabPage (view, middle, sp, 170, 96);
        auto refreshAll = [view, kb, sp] { view->repaint(); kb->repaint(); sp->repaint(); };
        kb->onChanged = refreshAll;
        sp->onChanged = [view, kb] { view->repaint(); kb->repaint(); };
        // escucha en tiempo real: al soltar un control suena la nota raiz con el sonido nuevo
        auto audition = [this] {
            if (engine.isPlaying()) return;
            const int root = (int) sampler->get ("root");
            engine.selectedChannel = channel;
            engine.keyInput (root, 100);
            SafePointer<ChannelSettings> safe (this);
            Timer::callAfterDelay (450, [safe, root] { if (safe != nullptr) safe->engine.keyInput (root, 0); });
        };
        sp->onAudition = audition;
        btns->playBtn.onClick = [this] { if (sampler->getSample() != nullptr) engine.previewAudio (sampler->getSample(), sampler->getSampleRate()); };
        btns->waveBtn.onClick = [this] { if (owner.onEditChannelInWave) owner.onEditChannelInWave (channel); };
        btns->normBtn.onClick = [this, view] {
            auto s = sampler->getSample();
            if (s == nullptr) return;
            AudioBuffer<float> b (*s);
            const float m = b.getMagnitude (0, b.getNumSamples());
            if (m > 0.0f) b.applyGain (0.98f / m);
            sampler->setSample (std::move (b), sampler->getSampleRate(), sampler->sampleName, {});
            view->repaint();
        };
        btns->loadBtn.onClick = [this, view] {
            if (owner.formats == nullptr) return;
            chooser = std::make_unique<FileChooser> ("Muestra para el canal", File(), owner.formats->getWildcardForAllFormats());
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, view] (const FileChooser& c) {
                const auto f = c.getResult();
                std::unique_ptr<AudioFormatReader> r (f.existsAsFile() ? owner.formats->createReaderFor (f) : nullptr);
                if (r == nullptr) return;
                const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 600.0));
                AudioBuffer<float> b ((int) jlimit (1u, 2u, r->numChannels), len);
                r->read (&b, 0, len, 0, true, true);
                sampler->setSample (std::move (b), r->sampleRate, f.getFileNameWithoutExtension(), f.getFullPathName());
                view->repaint();
                owner.rack.repaint();
                repaint (topArea);
            });
        };
        addPage ("SMP", page);
        auto* env = new EnvelopeView (sc);
        auto* ep = new ParamPanel (sc, { "attack", "hold", "decay", "sustain", "release", "poly", "ftype", "cutoff", "reso", "fenv" }, 5);
        ep->onAudition = audition;
        addPage ("INS", new TabPage (env, nullptr, ep, 170, 0));
        auto* fx = new ParamPanel (sc, { "echomix", "echotime", "echofb", "echoping", "arp", "arprate", "arpoct", "arpgate", "vol", "pan" }, 4);
        fx->onAudition = audition;
        addPage ("FUNC", new TabPage (nullptr, nullptr, fx, 0, 0));
    }
    else if (auto* panel = owner.createInstrumentPanel (channel))
    {
        // panel del instrumento nativo (OB-8, FM-6, 303, cajas de ritmos...) dentro de la ventana del canal
        String tabName = "PLUGIN";
        if (auto* ps = dynamic_cast<ParamInstrument*> (inst)) tabName = ps->getTypeName().toUpperCase().substring (0, 14);
        addPage (tabName, panel);
    }
    addPage ("MISC", makeMiscPage());

    int w = 640, h = 380;
    for (auto& p : pages)
        if (p.comp != nullptr && p.name != "MISC")
        {
            w = jmax (w, p.comp->getWidth());
            h = jmax (h, p.comp->getHeight());
        }
    if (sampler != nullptr) { w = jmax (w, 780); h = jmax (h, 520); }
    setSize (w, topH + tabH + h);
    showPage (0);
    startTimerHz (8);
}

ChannelSettings::~ChannelSettings()
{
    pages.clear();
    setLookAndFeel (nullptr);
}

void ChannelSettings::addPage (const String& name, Component* c)
{
    Page p;
    p.name = name;
    p.comp.reset (c);
    p.tab = std::make_unique<TextButton> (name);
    p.tab->setClickingTogglesState (false);
    const int idx = (int) pages.size();
    p.tab->onClick = [this, idx] { showPage (idx); };
    addAndMakeVisible (*p.tab);
    addChildComponent (*p.comp);
    pages.push_back (std::move (p));
}

void ChannelSettings::showPage (int i)
{
    current = jlimit (0, (int) pages.size() - 1, i);
    for (int k = 0; k < (int) pages.size(); ++k)
    {
        pages[(size_t) k].comp->setVisible (k == current);
        pages[(size_t) k].tab->setToggleState (k == current, dontSendNotification);
    }
    resized();
}

Component* ChannelSettings::makeMiscPage()
{
    struct Misc : public Component
    {
        Misc (ChannelSettings& o) : cs (o)
        {
            for (auto* b : { &mixBtn, &fxB, &rollB, &changeB, &menuB })
                addAndMakeVisible (b);
            mixBtn.onClick = [this] { cs.chooseMixerTrack(); };
            fxB.onClick = [this] { if (cs.owner.onOpenChannelFx) cs.owner.onOpenChannelFx (cs.channel); };
            rollB.onClick = [this] { cs.owner.openInPianoRoll (cs.channel); };
            changeB.onClick = [this] { cs.owner.showInstrumentPicker (cs.channel); };
            menuB.onClick = [this] { cs.owner.showChannelMenu (cs.channel); };
        }
        void paint (Graphics& g) override
        {
            hw::drawSection (g, box, "Canal", cs.skin);
            g.setColour (cs.skin.silk);
            g.setFont (Font (FontOptions (13.0f)));
            const int t = cs.engine.channelMixTrack[(size_t) cs.channel].load();
            g.drawText ("Pista de la mezcladora: " + (t == 0 ? String ("automatica (propia)") : String (t)), info, Justification::centredLeft);
        }
        void resized() override
        {
            box = getLocalBounds().reduced (12).withHeight (260);
            auto r = box.reduced (16).withTrimmedTop (16);
            info = r.removeFromTop (24);
            for (auto* b : { &mixBtn, &fxB, &rollB, &changeB, &menuB })
            {
                r.removeFromTop (8);
                b->setBounds (r.removeFromTop (30).withWidth (320));
            }
        }
        ChannelSettings& cs;
        Rectangle<int> box, info;
        TextButton mixBtn { "PISTA DE LA MEZCLADORA..." }, fxB { "EFECTOS DEL CANAL (VST3 / NATIVOS)..." }, rollB { "ABRIR EN EL PIANO ROLL" },
                   changeB { "CAMBIAR INSTRUMENTO..." }, menuB { "MAS OPCIONES DEL CANAL..." };
    };
    return new Misc (*this);
}

void ChannelSettings::chooseMixerTrack()
{
    PopupMenu m;
    const int cur = engine.channelMixTrack[(size_t) channel].load();
    m.addItem (1, "Automatica (pista propia)", true, cur == 0);
    for (int i = 1; i <= 32; ++i) m.addItem (i + 1, "Pista " + String (i), true, cur == i);
    m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (fxDisplay)), [sp = SafePointer<ChannelSettings> (this)] (int r) {
        if (sp == nullptr || r <= 0) return;
        sp->engine.channelMixTrack[(size_t) sp->channel] = r - 1;
        sp->repaint();
    });
}

void ChannelSettings::mouseDown (const MouseEvent& e)
{
    if (fxDisplay.contains (e.getPosition())) chooseMixerTrack();
}

void ChannelSettings::timerCallback()
{
    if (! volKnob.isMouseButtonDown())
        volKnob.setValue (SequencerEngine::normFromVol (engine.channelVolume[(size_t) channel].load()), dontSendNotification);
    if (! panKnob.isMouseButtonDown())
        panKnob.setValue (engine.channelPan[(size_t) channel].load(), dontSendNotification);
    repaint (topArea);
    // el canal cambio de instrumento o desaparecio: la ventana se cierra
    if ((const void*) engine.getInstrument (channel) != instrument)
    {
        stopTimer();
        if (auto* dw = findParentComponentOfClass<DocumentWindow>())
            MessageManager::callAsync ([sp = Component::SafePointer<DocumentWindow> (dw)] { if (sp != nullptr) delete sp.getComponent(); });
    }
}

void ChannelSettings::paint (Graphics& g)
{
    hw::drawPanel (g, getLocalBounds(), skin);
    // franja superior oscura con relieve
    g.setGradientFill (ColourGradient (Colour (0xff5d646c), 0, (float) topArea.getY(), Colour (0xff3a3f45), 0, (float) topArea.getBottom(), false));
    g.fillRect (topArea);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawHorizontalLine (topArea.getBottom(), 0, (float) getWidth());
    // nombre del canal en pantalla
    hw::drawDisplay (g, nameArea, skin.display, owner.channelName (channel).toUpperCase(),
                     "VOL " + String (Decibels::gainToDecibels (engine.channelVolume[(size_t) channel].load(), -60.0f), 1) + " dB   PAN "
                         + (std::abs (engine.channelPan[(size_t) channel].load()) < 0.01f ? String ("C") : String (roundToInt (engine.channelPan[(size_t) channel].load() * 100)))
                         + "   PITCH " + String (engine.channelPitch[(size_t) channel].load()));
    // display de la pista FX (como el numero de mezcladora de FL)
    {
        const int t = engine.channelMixTrack[(size_t) channel].load();
        hw::drawDisplay (g, fxDisplay, hw::DisplayType::ledRed, t == 0 ? String ("--") : String (t).paddedLeft ('0', 2));
    }
    // barra de pestanas
    g.setColour (Colours::black.withAlpha (0.3f));
    g.fillRect (tabArea);
}

void ChannelSettings::paintOverChildren (Graphics& g)
{
    g.setColour (skin.silk);
    g.setFont (Font (FontOptions ("Arial", 10.0f, Font::bold)));
    g.drawText ("PAN", labelPan, Justification::centred);
    g.drawText ("VOL", labelVol, Justification::centred);
    g.drawText ("PITCH", labelPitch, Justification::centred);
    g.drawText ("FX", fxDisplay.translated (0, -14).withHeight (12), Justification::centred);
}

void ChannelSettings::resized()
{
    auto r = getLocalBounds();
    topArea = r.removeFromTop (topH);
    auto t = topArea.reduced (8, 6);
    auto knobCell = [&] (Slider& s, Rectangle<int>& label) {
        auto c = t.removeFromLeft (52);
        label = c.removeFromBottom (14);
        s.setBounds (c);
    };
    knobCell (panKnob, labelPan);
    knobCell (volKnob, labelVol);
    t.removeFromLeft (6);
    knobCell (pitchKnob, labelPitch);
    t.removeFromLeft (10);
    auto right = t.removeFromRight (230);
    fxDisplay = right.removeFromRight (56).withTrimmedTop (16).withTrimmedBottom (4);
    right.removeFromRight (8);
    auto btns = right.reduced (0, 6);
    fxBtn.setBounds (btns.removeFromTop (btns.getHeight() / 2).reduced (0, 2));
    rollBtn.setBounds (btns.reduced (0, 2));
    nameArea = t.reduced (4, 4);
    tabArea = r.removeFromTop (tabH);
    auto tr = tabArea.reduced (6, 3);
    for (auto& p : pages)
        p.tab->setBounds (tr.removeFromLeft (jmax (64, (int) (p.name.length() * 9 + 24))).reduced (2, 0));
    for (auto& p : pages)
        if (p.comp != nullptr) p.comp->setBounds (r);
}
}
