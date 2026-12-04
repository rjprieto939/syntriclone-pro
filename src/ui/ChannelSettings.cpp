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

ChannelSettings::ChannelSettings (SequencerEngine& e, CreateView& o, int ch) : engine (e), owner (o), channel (ch)
{
    sampler = dynamic_cast<SampleChannel*> (engine.getInstrument (channel));
    title.setText (owner.channelName (channel), dontSendNotification);
    title.setFont (theme::monoFont (15.0f, true));
    title.setColour (Label::textColourId, theme::cursor);
    for (Component* c : { (Component*) &title, (Component*) &volKnob, (Component*) &panKnob, (Component*) &volLbl, (Component*) &panLbl,
                          (Component*) &mixLbl, (Component*) &mixBox, (Component*) &editorBtn, (Component*) &rollBtn })
        addAndMakeVisible (c);
    styleKnob (volKnob);
    styleKnob (panKnob);
    volKnob.setRange (0.0, 1.0, 0.001);
    panKnob.setRange (-1.0, 1.0, 0.01);
    volKnob.setValue (SequencerEngine::normFromVol (engine.channelVolume[(size_t) channel].load()), dontSendNotification);
    panKnob.setValue (engine.channelPan[(size_t) channel].load(), dontSendNotification);
    volKnob.textFromValueFunction = [] (double v) { return String (Decibels::gainToDecibels (SequencerEngine::volFromNorm ((float) v), -60.0f), 1) + " dB"; };
    panKnob.textFromValueFunction = [] (double v) { return std::abs (v) < 0.01 ? String ("C") : (v < 0 ? "L" : "R") + String (roundToInt (std::abs (v) * 100)); };
    volKnob.updateText();
    panKnob.updateText();
    volKnob.setDoubleClickReturnValue (true, SequencerEngine::normFromVol (1.0f));
    panKnob.setDoubleClickReturnValue (true, 0.0);
    volKnob.onValueChange = [this] {
        engine.channelVolume[(size_t) channel] = SequencerEngine::volFromNorm ((float) volKnob.getValue());
        owner.recordAutomation (channel, "vol", (float) volKnob.getValue());
        owner.rack.repaint();
    };
    panKnob.onValueChange = [this] {
        engine.channelPan[(size_t) channel] = (float) panKnob.getValue();
        owner.recordAutomation (channel, "pan", (float) panKnob.getValue() * 0.5f + 0.5f);
        owner.rack.repaint();
    };
    for (auto* l : { &volLbl, &panLbl, &mixLbl })
    {
        l->setJustificationType (Justification::centred);
        l->setFont (theme::uiFont (11.0f, true));
    }
    mixBox.addItem ("Automatica (pista propia)", 1);
    for (int i = 1; i <= 32; ++i) mixBox.addItem ("Pista " + String (i) + " del multipista", i + 1);
    mixBox.setSelectedId (engine.channelMixTrack[(size_t) channel].load() + 1, dontSendNotification);
    mixBox.onChange = [this] { engine.channelMixTrack[(size_t) channel] = mixBox.getSelectedId() - 1; };
    mixBox.setTooltip ("Pista de la mezcladora del multipista a la que va este canal al exportar \"Canales -> Multipista\" (varias canales pueden ir a la misma pista)");
    rollBtn.onClick = [this] { owner.openInPianoRoll (channel); };
    editorBtn.onClick = [this] {
        auto* inst = engine.getInstrument (channel);
        if (auto* pi = dynamic_cast<PluginInstrument*> (inst)) pi->showEditor();
        else if (dynamic_cast<ParamInstrument*> (inst) != nullptr) owner.showSynthEditor (channel);
        else owner.showChannelMenu (channel);
    };
    editorBtn.setVisible (sampler == nullptr);

    if (sampler != nullptr)
    {
        auto& sc = *sampler;
        tabs = std::make_unique<TabbedComponent> (TabbedButtonBar::TabsAtTop);
        tabs->setTabBarDepth (26);
        // Muestra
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
            if (engine.isPlaying()) return;   // si el patron suena ya se oye el cambio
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
                title.setText (owner.channelName (channel), dontSendNotification);
                view->repaint();
                owner.rack.repaint();
            });
        };
        tabs->addTab ("MUESTRA", theme::panel, page, true);
        // Envolvente / instrumento
        auto* env = new EnvelopeView (sc);
        auto* ep = new ParamPanel (sc, { "attack", "hold", "decay", "sustain", "release", "poly", "ftype", "cutoff", "reso", "fenv" }, 5);
        ep->onAudition = audition;
        tabs->addTab ("ENVOLVENTE / FILTRO", theme::panel, new TabPage (env, nullptr, ep, 170, 0), true);
        // Efectos y arpegiador
        auto* fx = new ParamPanel (sc, { "echomix", "echotime", "echofb", "echoping", "arp", "arprate", "arpoct", "arpgate", "vol", "pan" }, 4);
        fx->onAudition = audition;
        tabs->addTab ("ECO / ARPEGIADOR", theme::panel, new TabPage (nullptr, nullptr, fx, 0, 0), true);
        addAndMakeVisible (*tabs);
    }
    setSize (760, sampler != nullptr ? 600 : 170);
    startTimerHz (6);
}

ChannelSettings::~ChannelSettings()
{
    tabs.reset();
}

void ChannelSettings::timerCallback()
{
    if (! volKnob.isMouseButtonDown())
        volKnob.setValue (SequencerEngine::normFromVol (engine.channelVolume[(size_t) channel].load()), dontSendNotification);
    if (! panKnob.isMouseButtonDown())
        panKnob.setValue (engine.channelPan[(size_t) channel].load(), dontSendNotification);
}

void ChannelSettings::paint (Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (theme::panel);
    g.fillRect (getLocalBounds().removeFromTop (110));
}

void ChannelSettings::resized()
{
    auto r = getLocalBounds().reduced (8);
    auto top = r.removeFromTop (100);
    title.setBounds (top.removeFromTop (22));
    auto k = top.removeFromLeft (90);
    volLbl.setBounds (k.removeFromTop (14));
    volKnob.setBounds (k);
    k = top.removeFromLeft (90);
    panLbl.setBounds (k.removeFromTop (14));
    panKnob.setBounds (k);
    top.removeFromLeft (16);
    auto m = top.removeFromLeft (260);
    mixLbl.setBounds (m.removeFromTop (18));
    mixBox.setBounds (m.removeFromTop (28));
    top.removeFromLeft (12);
    auto b = top.removeFromLeft (220);
    rollBtn.setBounds (b.removeFromTop (28));
    b.removeFromTop (6);
    editorBtn.setBounds (b.removeFromTop (28));
    r.removeFromTop (6);
    if (tabs != nullptr) tabs->setBounds (r);
}
}
