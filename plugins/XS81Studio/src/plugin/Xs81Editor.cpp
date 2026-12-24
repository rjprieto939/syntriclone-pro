#include "plugin/Xs81Editor.h"
#include "plugin/Xs81Photo.h"
#if JucePlugin_Build_Standalone && ! defined (XS81_EMBEDDED)
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace
{
    enum Style { Drum = 0, Pad, White, Red, Func };
    const juce::Colour kPanel (0xff17181b), kStripe (0xff2f6fb8), kInk (0xffe8e8e4), kWood (0xff6b3a1f);

    juce::Rectangle<float> box (float cx, float cy, float w, float h) { return { cx - w / 2, cy - h / 2, w, h }; }
    constexpr float kCol[8] = { 140, 222, 306, 388, 470, 552, 634, 716 };
    constexpr float kRow[3] = { 527, 595, 663 };
    constexpr float kFaderX[10] = { 157, 237, 318, 398, 478, 558, 636, 714, 794, 905 };
    const char* kDrumLabels[8][3] = { { "1", "2", "3" }, { "1", "2", "3" }, { "CLOSED", "ACCENT", "OPEN" }, { "1", "2", "3" },
                                      { "4", "5", "6" }, { "RIDE 1", "RIDE 2", "CRASH" }, { "TAMB 1", "TAMB 2", "RIMSHOT" },
                                      { "SHAKER 1", "SHAKER 2", "CLAPS" } };
    // fader del panel -> tarjeta de voz (P6 es el de los platillos)
    constexpr int kFaderVoice[9] = { 0, 1, 2, 3, 4, 7, 5, 6, -1 };

    void text (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, float s, juce::Colour c,
               juce::Justification j = juce::Justification::centred, bool bold = false)
    {
        g.setColour (c);
        g.setFont (juce::FontOptions (size * 1.15f * s, bold ? juce::Font::bold : juce::Font::plain).withHorizontalScale (1.05f));
        g.drawText (t, r.transformedBy (juce::AffineTransform::scale (s)), j, false);
    }
}

//==============================================================================
class Xs81Editor::Key final : public juce::Component
{
public:
    Key (Xs81Editor& e, Xs81Key k, int st, juce::String t) : ed (e), key (k), style (st), label (std::move (t)) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (r.translated (0, 2.5f), 2.5f);
        auto body = down ? r.translated (0, 1.5f) : r;
        // marco exterior (bisel del hueco)
        g.setColour (juce::Colour (0xff050506));
        g.fillRoundedRectangle (body, 2.5f);
        auto cap = body.reduced (body.getWidth() * 0.09f);
        juce::Colour top, bottom;
        switch (style)
        {
            case White: top = juce::Colour (0xfff3efe2); bottom = juce::Colour (0xffcfc9b5); break;
            case Red: top = juce::Colour (0xffe8382f); bottom = juce::Colour (0xffa8160f); break;
            case Func: top = juce::Colour (0xff2a2a2d); bottom = juce::Colour (0xff111113); break;
            default: top = juce::Colour (0xff27272a); bottom = juce::Colour (0xff0d0d0f); break;
        }
        if (down) { top = top.darker (0.25f); bottom = bottom.darker (0.25f); }
        juce::ColourGradient grad (top, cap.getX(), cap.getY(), bottom, cap.getX(), cap.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (cap, 1.8f);
        g.setColour (juce::Colours::white.withAlpha (style == White ? 0.5f : 0.09f));
        g.drawLine (cap.getX() + 2, cap.getY() + 1, cap.getRight() - 2, cap.getY() + 1, 1.0f);
        if (label.isNotEmpty())
        {
            g.setColour (style == White ? juce::Colour (0xff222222) : juce::Colour (0xffeeeeea));
            g.setFont (juce::FontOptions (cap.getHeight() * 0.62f, juce::Font::bold));
            g.drawText (label, cap, juce::Justification::centred, false);
        }
    }
    bool isDrum() const { return key.port >= 3 && key.port <= 5; }
    void mouseDown (const juce::MouseEvent&) override
    {
        // ERASE: grabando queda hundida; cada instrumento que toques queda sostenido y se borra al pasar
        if (key.port == xs81keys::erase.port && key.bit == xs81keys::erase.bit)
        {
            if (ed.latchedErase == this) { ed.releaseErase(); return; }
            if (ed.recording())
            {
                ed.latchedErase = this; down = true; repaint(); ed.proc.keyDown (key);
                ed.showMessage ("ERASE: toca los instrumentos a borrar (quedan hundidos mientras da la vuelta). ERASE otra vez termina.");
                return;
            }
        }
        else if (ed.latchedErase != nullptr && isDrum())
        {
            if (down) { down = false; repaint(); ed.proc.keyUp (key); ed.erased.removeAllInstancesOf (this); }
            else      { down = true;  repaint(); ed.proc.keyDown (key); ed.erased.addIfNotAlreadyThere (this); }
            return;
        }
        else if (ed.latchedErase != nullptr) ed.releaseErase();
        // con el raton no se pueden pulsar dos teclas: RECORD queda pulsada hasta la siguiente tecla
        const bool latchable = key.port == xs81keys::record.port && key.bit == xs81keys::record.bit;
        if (latchable)
        {
            if (ed.latched == this) { release(); return; }
            ed.latched = this;
        }
        down = true; repaint();
        ed.proc.keyDown (key);
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (ed.latched == this || ed.latchedErase == this || ed.erased.contains (this)) return;
        release();
        if (ed.latched != nullptr) ed.latched->release();
    }
    void release()
    {
        if (ed.latched == this) ed.latched = nullptr;
        down = false; repaint();
        ed.proc.keyUp (key);
    }
    Xs81Editor& ed;
    Xs81Key key;
    int style;
    juce::String label;
    bool down = false;
};

//==============================================================================
class Xs81Editor::Fader final : public juce::Component
{
public:
    Fader (Xs81Editor& e, int i) : ed (e), index (i) {}
    void paint (juce::Graphics& g) override
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        const float capH = w * 0.82f, travel = h - capH;
        // ranura
        g.setColour (juce::Colour (0xff020203));
        g.fillRoundedRectangle (w / 2 - 2.5f, capH * 0.45f, 5.0f, h - capH * 0.9f, 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawLine (w / 2 + 2.5f, capH * 0.45f, w / 2 + 2.5f, h - capH * 0.45f, 1.0f);
        const float v = ed.proc.fader (index);
        const float y = (1.0f - v) * travel;
        juce::Rectangle<float> cap (0, y, w, capH);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (cap.translated (2.0f, 4.0f), 3.0f);
        juce::ColourGradient cg (juce::Colour (0xff3b3b3f), cap.getX(), cap.getY(), juce::Colour (0xff0c0c0e), cap.getX(), cap.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (cap, 3.0f);
        // estrias de la perilla
        for (int k = 0; k < 6; ++k)
        {
            const float yy = cap.getY() + cap.getHeight() * (0.18f + k * 0.12f);
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawLine (cap.getX() + 3, yy, cap.getRight() - 3, yy, 1.4f);
            g.setColour (juce::Colours::white.withAlpha (0.13f));
            g.drawLine (cap.getX() + 3, yy + 1.2f, cap.getRight() - 3, yy + 1.2f, 0.8f);
        }
        g.setColour (juce::Colours::white.withAlpha (0.75f));
        g.fillRect (cap.getX() + 4, cap.getCentreY() - 1.0f, cap.getWidth() - 8, 2.0f);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { ed.cardMenu (index); return; }
        startY = e.position.y; startV = ed.proc.fader (index);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        const float travel = getHeight() - getWidth() * 0.82f;
        set (startV - (e.position.y - startY) / juce::jmax (1.0f, travel));
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { set (ed.proc.fader (index) + w.deltaY * 0.15f); }
    void set (float v) { ed.proc.setFader (index, juce::jlimit (0.0f, 1.0f, v)); repaint(); }
    Xs81Editor& ed;
    int index;
    float startY = 0, startV = 0;
};

//==============================================================================
// TUNE de cada canal: el trimpot PITCH ADJ. de la tarjeta de voz, sacado al panel
class Xs81Editor::Knob final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Knob (Xs81Editor& e, int v) : ed (e), voice (v) { setTooltip ("TUNE: arrastra arriba/abajo. Doble clic = afinacion normal."); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const auto c = r.getCentre();
        // marcas de la escala
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        for (int k = 0; k <= 10; ++k)
        {
            const float a = juce::MathConstants<float>::pi * (-0.75f + 1.5f * k / 10.0f);
            const float r0 = r.getWidth() * 0.47f, r1 = r.getWidth() * (k == 5 ? 0.56f : 0.52f);
            g.drawLine (c.x + std::sin (a) * r0, c.y - std::cos (a) * r0, c.x + std::sin (a) * r1, c.y - std::cos (a) * r1, k == 5 ? 1.6f : 1.0f);
        }
        auto body = r.reduced (r.getWidth() * 0.16f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillEllipse (body.translated (1.5f, 2.5f));
        juce::ColourGradient kg (juce::Colour (0xff4a4a50), body.getX(), body.getY(), juce::Colour (0xff09090b), body.getRight(), body.getBottom(), false);
        g.setGradientFill (kg);
        g.fillEllipse (body);
        g.setColour (juce::Colour (0xff6f7078));
        g.drawEllipse (body.reduced (body.getWidth() * 0.16f), 1.0f);
        const float v = ed.proc.pitch (voice);
        const float a = juce::MathConstants<float>::pi * (-0.75f + 1.5f * v);
        const float len = body.getWidth() * 0.46f;
        g.setColour (juce::Colours::white);
        g.drawLine (c.x + std::sin (a) * len * 0.25f, c.y - std::cos (a) * len * 0.25f, c.x + std::sin (a) * len, c.y - std::cos (a) * len, 2.2f);
    }
    void mouseDown (const juce::MouseEvent&) override { startV = ed.proc.pitch (voice); }
    void mouseDrag (const juce::MouseEvent& e) override { set (startV - e.getDistanceFromDragStartY() / 160.0f); }
    void mouseDoubleClick (const juce::MouseEvent&) override { set (0.5f); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { set (ed.proc.pitch (voice) + w.deltaY * 0.08f); }
    void set (float v)
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        ed.proc.setPitch (voice, v);
        const int pct = (int) std::lround ((v - 0.5f) * 100.0f);
        ed.showMessage (juce::String ("TUNE ") + xs81::DmxMachine::voiceName (voice) + ": " + (pct == 0 ? juce::String ("normal") : (pct > 0 ? "+" : "") + juce::String (pct)));
        repaint();
    }
    Xs81Editor& ed;
    int voice;
    float startV = 0.5f;
};

//==============================================================================
class Xs81Editor::Display final : public juce::Component
{
public:
    explicit Display (Xs81Processor& p) : proc (p) {}
    void update()
    {
        const auto pn = proc.panel();
        if (pn.serial != shown.serial || ! drawnOnce) { shown = pn; drawnOnce = true; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        juce::ColourGradient bg (juce::Colour (0xff2a0505), 0, 0, juce::Colour (0xff120202), 0, r.getHeight(), false);
        g.setGradientFill (bg);
        g.fillRect (r);
        const float cw = r.getWidth() / 16.0f, ch = r.getHeight() * 0.62f;
        const float y0 = (r.getHeight() - ch) * 0.5f;
        for (int i = 0; i < 16; ++i)
        {
            const uint16_t seg = proc.running() ? xs81::DmxMachine::segments (shown.text[(size_t) i]) : 0;
            drawChar (g, seg, cw * i + cw * 0.2f, y0, cw * 0.58f, ch);
        }
        // reflejo del cristal
        g.setColour (juce::Colours::white.withAlpha (0.04f));
        g.fillRect (r.withHeight (r.getHeight() * 0.4f));
    }
    static void drawChar (juce::Graphics& g, uint16_t seg, float x, float y, float w, float h)
    {
        const float sl = w * 0.18f;   // inclinacion
        auto P = [&] (float fx, float fy) { return juce::Point<float> (x + fx * w + (1.0f - fy) * sl, y + fy * h); };
        const juce::Point<float> TL = P (0, 0), TM = P (0.5f, 0), TR = P (1, 0), ML = P (0, 0.5f), C = P (0.5f, 0.5f), MR = P (1, 0.5f),
                                 BL = P (0, 1), BM = P (0.5f, 1), BR = P (1, 1);
        const std::pair<juce::Point<float>, juce::Point<float>> lines[16] = {
            { TL, TM }, { TM, TR }, { TR, MR }, { MR, BR }, { BM, BR }, { BL, BM }, { ML, BL }, { TL, ML },
            { ML, C }, { C, MR }, { TM, C }, { C, BM }, { C, BL }, { TL, C }, { TR, C }, { C, BR } };
        const float th = juce::jmax (1.2f, w * 0.13f);
        for (int s = 0; s < 16; ++s)
        {
            const bool on = (seg >> s) & 1;
            auto a = lines[s].first, b = lines[s].second;
            const auto d = (b - a) * 0.08f;
            a += d; b -= d;
            if (on)
            {
                g.setColour (juce::Colour (0x55ff2a1a));
                g.drawLine ({ a, b }, th * 2.2f);
                g.setColour (juce::Colour (0xffff3b26));
            }
            else g.setColour (juce::Colour (0x1aff3b26));
            g.drawLine ({ a, b }, th);
        }
    }
    Xs81Processor& proc;
    Xs81Processor::Panel shown;
    bool drawnOnce = false;
};

//==============================================================================
Xs81Editor::Xs81Editor (Xs81Processor& p) : AudioProcessorEditor (p), proc (p)
{
    // instrumentos: 3 filas x 8 columnas
    for (int c = 0; c < 8; ++c)
        for (int r = 0; r < 3; ++r)
            add (xs81keys::drum (r, c), Drum, box (kCol[c], kRow[r], 52, 48));
    add (xs81keys::tempo, Func, box (803, 528, 50, 46));
    add (xs81keys::signature, Func, box (853, 528, 50, 46));
    add (xs81keys::quantize, Func, box (903, 528, 50, 46));
    add (xs81keys::play, White, box (856, 630, 50, 46));
    const Xs81Key rowA[4] = { xs81keys::swing, xs81keys::song, xs81keys::edit, xs81keys::step };
    const Xs81Key rowB[4] = { xs81keys::record, xs81keys::erase, xs81keys::copy, xs81keys::length };
    for (int i = 0; i < 4; ++i)
    {
        add (rowA[i], Func, box (995.0f + i * 49.0f, 597, 49, 46));
        add (rowB[i], i == 0 ? Red : Func, box (995.0f + i * 49.0f, 665, 49, 46));
    }
    // teclado numerico
    const int pad[4][3] = { { 7, 8, 9 }, { 4, 5, 6 }, { 1, 2, 3 }, { -1, 0, -2 } };
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 3; ++c)
        {
            const int d = pad[r][c];
            const auto k = d == -1 ? xs81keys::left : d == -2 ? xs81keys::right : xs81keys::digit (d);
            add (k, Pad, box (1009.0f + c * 49.0f, 358.0f + r * 48.5f, 47, 45), d == -1 ? "<" : d == -2 ? ">" : juce::String (d));
        }
    for (int i = 0; i < 10; ++i)
    {
        faders.push_back (std::make_unique<Fader> (*this, i));
        addAndMakeVisible (*faders.back());
        const float top = i == 9 ? 280.0f : 262.0f;
        place (*faders.back(), { kFaderX[i] - 25, top, 50, 205 });
    }
    // TUNE de los 8 canales, encima de su fader
    for (int i = 0; i < 8; ++i)
    {
        knobs.push_back (std::make_unique<Knob> (*this, kFaderVoice[i]));
        addAndMakeVisible (*knobs.back());
        place (*knobs.back(), box (kFaderX[i], 232, 46, 46));
    }
    display = std::make_unique<Display> (proc);
    addAndMakeVisible (*display);
    place (*display, { 948, 260, 192, 34 });

    folderButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Carpeta con el sistema (DMX F0/F1) y las ROM de sonido (pueden estar en .zip)",
                                                       juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().isDirectory()) { proc.setRomFolder (fc.getResult()); art = {}; repaint(); } });
    };
    addAndMakeVisible (folderButton);
    place (folderButton, { 1060, 786, 170, 22 });

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (kW / kH);
    setResizeLimits (800, (int) (800 * kH / kW), 3200, (int) (3200 * kH / kW));
    // ventana grande para que el panel se lea bien: el 90 % de la pantalla
    int w = 1280;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        w = juce::jmin ((int) (d->userArea.getWidth() * 0.95), (int) (d->userArea.getHeight() * 0.9 * kW / kH));
    w = juce::jmax (900, w);
    setSize (w, (int) (w * kH / kW));
    startTimerHz (30);
}

Xs81Editor::~Xs81Editor() = default;

Xs81Editor::Key& Xs81Editor::add (Xs81Key k, int style, juce::Rectangle<float> r, const juce::String& t)
{
    keys.push_back (std::make_unique<Key> (*this, k, style, t));
    addAndMakeVisible (*keys.back());
    place (*keys.back(), r);
    return *keys.back();
}

void Xs81Editor::place (juce::Component& c, juce::Rectangle<float> d) { placed.push_back ({ &c, d }); }

void Xs81Editor::resized()
{
    const float s = (float) getWidth() / kW;
    for (auto& [c, r] : placed) c->setBounds (r.transformedBy (juce::AffineTransform::scale (s)).toNearestInt());
    art = {};
}

void Xs81Editor::showMessage (const juce::String& m)
{
    message = m;
    messageUntil = juce::Time::getMillisecondCounter() + 3500;
    repaint();
}

void Xs81Editor::cardMenu (int f)
{
    juce::PopupMenu m;
    const int voice = f < 9 ? kFaderVoice[f] : -1;
    if (voice < 0) { m.addItem ("Fader " + juce::String (f + 1), false, false, {}); m.showMenuAsync ({}); return; }
    m.addSectionHeader (juce::String ("Tarjeta de voz: ") + xs81::DmxMachine::voiceName (voice) + "  (" + proc.cardRomName (voice) + ")");
    juce::PopupMenu pitch;
    for (int pct = 0; pct <= 100; pct += 10)
        pitch.addItem ((pct == 50 ? "Normal" : (pct < 50 ? "Mas grave " : "Mas agudo ") + juce::String (std::abs (pct - 50))) + "",
                       true, std::abs (proc.pitch (voice) * 100.0f - pct) < 5.0f, [this, voice, pct] { proc.setPitch (voice, pct / 100.0f); });
    m.addSubMenu ("Afinacion (PITCH ADJ. de la tarjeta)", pitch);
    juce::PopupMenu rom;
    rom.addItem ("Kit de fabrica", [this, voice] { proc.chooseCardRom (voice, {}); showMessage ("Kit de fabrica"); });
    for (const auto& n : proc.availableSounds())
        rom.addItem (n, true, proc.cardRomName (voice) == n, [this, voice, n] { proc.chooseCardRom (voice, n); showMessage (juce::String (xs81::DmxMachine::voiceName (voice)) + ": " + n); });
    m.addSubMenu ("ROM de la tarjeta", rom);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (faders[(size_t) f].get()));
}

bool Xs81Editor::recording() const { return proc.running() && juce::String (proc.panel().text.data(), 16).contains ("RECORD"); }

void Xs81Editor::releaseErase()
{
    for (auto* k : erased) k->release();
    erased.clear();
    if (auto* e = latchedErase) { latchedErase = nullptr; e->release(); }
}

void Xs81Editor::mouseDown (const juce::MouseEvent& e)
{
    const float s = (float) getWidth() / kW;
    if (juce::Rectangle<float> (1046 * s, 56 * s, 40 * s, 30 * s).contains (e.position))
    {
        proc.setPowered (! proc.powered());
        repaint();
    }
}

void Xs81Editor::timerCallback()
{
    {   // ERASE hundida: se suelta sola al salir de grabacion
        const bool rec = recording();
        if (latchedErase != nullptr && wasRecording && ! rec) releaseErase();
        wasRecording = rec;
    }
    display->update();
    if (++knobTicks % 15 == 0) for (auto& k : knobs) k->repaint();   // por si la afinacion cambio desde el menu
    for (size_t i = 0; i < faders.size(); ++i)
        if (proc.faderMovedByMidi[i].exchange (false)) faders[i]->repaint();
    if (messageUntil != 0 && juce::Time::getMillisecondCounter() > messageUntil) { messageUntil = 0; repaint(); }
   #if JucePlugin_Build_Standalone && ! defined (XS81_EMBEDDED)
    // version independiente: activa sola todas las entradas MIDI (la MPK mini aunque se enchufe despues)
    if (++midiScanTicks >= 60)
    {
        midiScanTicks = 0;
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            for (const auto& d : juce::MidiInput::getAvailableDevices())
                if (! holder->deviceManager.isMidiInputDeviceEnabled (d.identifier))
                    holder->deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
    }
   #endif
    // Para pruebas sin tarjeta de sonido: XS81_SNAPSHOT=archivo.png:segundos
    static const auto snap = juce::SystemStats::getEnvironmentVariable ("XS81_SNAPSHOT", {});
    if (snap.isNotEmpty())
    {
        static int ticks = 0;
        juce::AudioBuffer<float> buf (10, 1470);
        juce::MidiBuffer mb;
        if (ticks == 180) mb.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100), 0);
        if (ticks == 182) mb.addEvent (juce::MidiMessage::noteOff (10, 36), 0);
        proc.processBlock (buf, mb);
        const auto parts = juce::StringArray::fromTokens (snap, ":", "");
        if (++ticks == (int) (parts[1].getFloatValue() * 30.0f))
        {
            juce::FileOutputStream out { juce::File (parts[0]) };
            if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (createComponentSnapshot (getLocalBounds()), out); }
        }
    }
}

void Xs81Editor::paint (juce::Graphics& g)
{
    if (art.isNull() || art.getWidth() != getWidth())
    {
        art = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
        juce::Graphics ig (art);
        drawArt (ig, (float) getWidth() / kW);
    }
    g.drawImageAt (art, 0, 0);
    const float s = (float) getWidth() / kW;
    if (messageUntil != 0 || ! proc.running())
    {
        const auto t = messageUntil != 0 ? message : proc.status();
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.fillRoundedRectangle (juce::Rectangle<float> (330, 760, 600, 26).transformedBy (juce::AffineTransform::scale (s)), 4 * s);
        text (g, t, { 330, 760, 600, 26 }, 12, s, juce::Colours::white);
    }
}

void Xs81Editor::drawArt (juce::Graphics& g, float s)
{
    auto S = [s] (juce::Rectangle<float> r) { return r.transformedBy (juce::AffineTransform::scale (s)); };
    g.fillAll (juce::Colour (0xff101114));
    // laterales de nogal
    auto wood = [&] (juce::Rectangle<float> r)
    {
        juce::ColourGradient wg (kWood.brighter (0.25f), r.getX(), 0, kWood.darker (0.6f), r.getRight(), 0, false);
        wg.addColour (0.5, kWood);
        g.setGradientFill (wg);
        g.fillRoundedRectangle (S (r), 6 * s);
        juce::Random rnd (42);
        for (int i = 0; i < 70; ++i)
        {
            const float x = r.getX() + rnd.nextFloat() * r.getWidth();
            g.setColour (juce::Colour (0xff2a160a).withAlpha (0.12f + rnd.nextFloat() * 0.2f));
            g.drawLine (x * s, r.getY() * s, (x + rnd.nextFloat() * 4 - 2) * s, r.getBottom() * s, (0.6f + rnd.nextFloat()) * s);
        }
    };
    wood ({ 24, 34, 58, 760 });
    wood ({ 1182, 40, 62, 750 });
    // panel negro
    juce::ColourGradient pg (juce::Colour (0xff1d1e22), 0, 40 * s, juce::Colour (0xff111215), 0, 780 * s, false);
    g.setGradientFill (pg);
    g.fillRect (S ({ 76, 44, 1110, 732 }));
    // textura fina
    juce::Random rnd (7);
    for (int i = 0; i < 2600; ++i)
    {
        g.setColour (juce::Colours::white.withAlpha (rnd.nextFloat() * 0.025f));
        g.fillRect (S ({ 76 + rnd.nextFloat() * 1110, 44 + rnd.nextFloat() * 732, 1.4f, 1.4f }));
    }
    // lineas azules
    auto stripe = [&] (float y, float x0 = 112, float x1 = 1162, float a = 1.0f)
    {
        g.setColour (kStripe.withAlpha (0.85f * a));
        g.fillRect (S ({ x0, y, x1 - x0, 1.8f }));
    };
    stripe (82); stripe (88);
    for (float y = 205; y < 760; y += 22.2f) stripe (y);

    // logotipo propio (letras huecas inclinadas) y placa MIDI
    {
        juce::GlyphArrangement ga;
        juce::Font f (juce::FontOptions (112.0f * s, juce::Font::bold | juce::Font::italic));
        ga.addLineOfText (f, "XS-81", 150 * s, 178 * s);
        juce::Path p;
        ga.createPath (p);
        g.setColour (juce::Colour (0xff0d0d10));
        g.fillPath (p);
        g.setColour (kInk);
        g.strokePath (p, juce::PathStrokeType (2.6f * s));
    }
    {
        auto badge = S ({ 448, 136, 176, 54 });
        juce::ColourGradient bg (juce::Colour (0xffd8d8d6), badge.getX(), badge.getY(), juce::Colour (0xff8f8f8c), badge.getX(), badge.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (badge, 6 * s);
        juce::GlyphArrangement ga;
        ga.addFittedText (juce::Font (juce::FontOptions (40.0f * s, juce::Font::bold)), "MIDI", badge.getX(), badge.getY(), badge.getWidth(), badge.getHeight(), juce::Justification::centred, 1);
        juce::Path p;
        ga.createPath (p);
        g.setColour (juce::Colour (0xffbdbdb9));
        g.fillPath (p);
        g.setColour (juce::Colour (0xff2b2b2b));
        g.strokePath (p, juce::PathStrokeType (1.8f * s));
    }
    // etiqueta de la pila
    {
        auto l = S ({ 950, 100, 186, 72 });
        g.setColour (juce::Colour (0xffe9e1c9));
        g.fillRect (l);
        g.setColour (juce::Colour (0xff333333));
        g.setFont (juce::FontOptions (7.4f * s, juce::Font::bold));
        g.drawFittedText ("ESTA UNIDAD GUARDA LA MEMORIA CON UNA PILA RECARGABLE.\nEN XS-81 LA MEMORIA SE GUARDA EN TU COMPUTADORA AL CERRAR.",
                          l.reduced (8 * s).toNearestInt(), juce::Justification::centred, 5);
    }
    // interruptor rojo
    // interruptor rojo = encendido (clic para encender / apagar)
    g.setColour (juce::Colour (0xff3a0b08));
    g.fillRoundedRectangle (S ({ 1046, 56, 40, 30 }), 3 * s);
    {
        const bool on = proc.powered();
        g.setColour (on ? juce::Colour (0xffd8241b) : juce::Colour (0xff7a1510));
        g.fillRoundedRectangle (S ({ 1051, 60, 30, 22 }), 3 * s);
        g.setColour (juce::Colours::white.withAlpha (on ? 0.35f : 0.12f));
        g.fillRoundedRectangle (S (on ? juce::Rectangle<float> { 1053, 62, 26, 7 } : juce::Rectangle<float> { 1053, 73, 26, 7 }), 2 * s);
        text (g, on ? "ENCENDIDO" : "APAGADO", { 1026, 88, 80, 12 }, 7.5f, s, juce::Colour (0xffb9bcc4));
    }
    // marco de la pantalla
    g.setColour (juce::Colour (0xff050505));
    g.fillRoundedRectangle (S ({ 940, 253, 208, 48 }), 3 * s);

    // TUNE
    for (int i = 0; i < 8; ++i)
        text (g, "TUNE", { kFaderX[i] - 25, 194, 50, 12 }, 8.5f, s, kInk);
    // nombres de los faders
    const char* fl[10] = { "BASS", "SNARE", "HI-HAT", "", "", "CYMBAL", "PERC 1", "PERC 2", "METRONOME", "VOLUME" };
    for (int i = 0; i < 10; ++i)
        if (*fl[i] != 0) text (g, fl[i], { kFaderX[i] - 50, 470, 100, 20 }, i == 8 ? 10.5f : 12.5f, s, kInk);
    text (g, "TOMS", { 398, 470, 80, 20 }, 12.5f, s, kInk);
    g.setColour (kInk);
    g.fillRect (S ({ 364, 480, 32, 1.5f }));
    g.fillRect (S ({ 480, 480, 32, 1.5f }));
    // nombres bajo las teclas de instrumentos
    for (int c = 0; c < 8; ++c)
        for (int r = 0; r < 3; ++r)
            text (g, kDrumLabels[c][r], { kCol[c] - 40, kRow[r] + 26, 80, 14 }, 9.5f, s, kInk);
    text (g, "TEMPO", { 773, 553, 60, 14 }, 9.0f, s, kInk);
    text (g, "SIGNAT.", { 823, 553, 60, 14 }, 9.0f, s, kInk);
    text (g, "QUANTIZE", { 873, 553, 64, 14 }, 9.0f, s, kInk);
    text (g, "PLAY/STOP", { 816, 656, 80, 14 }, 9.5f, s, kInk);
    text (g, "CHECK", { 1003, 556, 50, 14 }, 9.0f, s, kInk);
    text (g, "PLAY", { 1068, 556, 40, 14 }, 9.0f, s, kInk);
    text (g, "RECORD", { 1118, 556, 50, 14 }, 9.0f, s, kInk);
    g.setColour (kInk);
    g.fillRect (S ({ 1050, 563, 18, 1.3f }));
    g.fillRect (S ({ 1106, 563, 14, 1.3f }));
    const char* ra[4] = { "SWING", "SONG", "EDIT", "STEP" };
    const char* rb[4] = { "RECORD", "ERASE", "COPY", "LENGTH" };
    for (int i = 0; i < 4; ++i)
    {
        text (g, ra[i], { 970.0f + i * 49.0f, 622, 50, 14 }, 9.0f, s, kInk);
        text (g, rb[i], { 970.0f + i * 49.0f, 690, 50, 14 }, 9.0f, s, kInk);
    }
    // marca propia abajo a la derecha
    text (g, "XStudio Suite", { 960, 722, 200, 30 }, 24.0f, s, kInk, juce::Justification::centredRight, true);
}

//==============================================================================
bool Xs81Editor::keyPressed (const juce::KeyPress& k)
{
    int code = k.getKeyCode();
    if (code >= 'a' && code <= 'z') code -= 32;
    const char* rows[3] = { "QWERTYUI", "ASDFGHJK", "ZXCVBNM," };
    std::optional<Xs81Key> key;
    for (int r = 0; r < 3 && ! key; ++r)
        for (int c = 0; c < 8; ++c)
            if (code == rows[r][c]) { key = xs81keys::drum (r, c); break; }
    if (! key)
    {
        if (code == juce::KeyPress::spaceKey) key = xs81keys::play;
        else if (code == juce::KeyPress::returnKey) key = xs81keys::record;
        else if (code == juce::KeyPress::leftKey) key = xs81keys::left;
        else if (code == juce::KeyPress::rightKey) key = xs81keys::right;
        else if (code >= '0' && code <= '9') key = xs81keys::digit (code - '0');
        else if (code >= juce::KeyPress::numberPad0 && code <= juce::KeyPress::numberPad9) key = xs81keys::digit (code - juce::KeyPress::numberPad0);
    }
    if (! key) return false;
    for (auto& h : heldKeys) if (h.first == code) return true;
    heldKeys.push_back ({ code, *key });
    proc.keyDown (*key);
    return true;
}

bool Xs81Editor::keyStateChanged (bool)
{
    for (auto it = heldKeys.begin(); it != heldKeys.end();)
    {
        if (! juce::KeyPress::isKeyCurrentlyDown (it->first)) { proc.keyUp (it->second); it = heldKeys.erase (it); }
        else ++it;
    }
    return false;
}

//==============================================================================
juce::AudioProcessorEditor* makeXs81Editor (Xs81Processor& proc)
{
    auto* photo = makeXs81Photo (proc);                          // con la foto del usuario si esta; si no, el panel dibujado
    auto* ed = new xstudio::BridgedEditor (proc, photo != nullptr ? (juce::AudioProcessorEditor*) photo : new Xs81Editor (proc), photo != nullptr ? photo->aspect() : Xs81Editor::kW / Xs81Editor::kH, "XS-81", juce::Colour (0xff3f86d8));
    auto& bar = ed->getBar();
    auto* barPtr = &bar;
    auto* procPtr = &proc;
    bar.isOn = [procPtr] { return procPtr->powered(); };
    bar.setOn = [procPtr, ed] (bool on) { procPtr->setPowered (on); if (auto* p = ed->getPanel()) p->repaint(); };
    bar.statusText = [procPtr] { return procPtr->status(); };
    bar.add ({ "Carpeta ROM...", "Elige la carpeta con el sistema (DMX F0/F1...) y las EPROM de sonido (.BIN o .ZIP). Se hace una copia privada.",
        [procPtr, barPtr] (juce::Component&)
        {
            xstudio::chooseFile ("Carpeta con las ROM del DMX", procPtr->romFolder(), {},
                                 juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                 [procPtr, barPtr] (const juce::File& f) { procPtr->setRomFolder (f); barPtr->say (procPtr->status()); });
        }, {} });
    bar.add ({ "Sonidos (EPROM)", "Cambia la EPROM de sonido de cada tarjeta de voz (tambien con clic derecho en su fader)",
        [procPtr, barPtr] (juce::Component& b)
        {
            juce::PopupMenu m;
            const auto sounds = procPtr->availableSounds();
            m.addSectionHeader (juce::String (sounds.size()) + " EPROM de sonido en la carpeta");
            for (int v = 0; v < 8; ++v)
            {
                juce::PopupMenu sub;
                sub.addItem ("Kit de fabrica", [procPtr, barPtr, v] { procPtr->chooseCardRom (v, {}); barPtr->say (juce::String (xs81::DmxMachine::voiceName (v)) + ": kit de fabrica"); });
                sub.addSeparator();
                for (const auto& n : sounds)
                    sub.addItem (n, true, procPtr->cardRomName (v) == n, [procPtr, barPtr, v, n] { procPtr->chooseCardRom (v, n); barPtr->say (juce::String (xs81::DmxMachine::voiceName (v)) + ": " + n); });
                m.addSubMenu (juce::String (xs81::DmxMachine::voiceName (v)) + "   (" + procPtr->cardRomName (v) + ")", sub);
            }
            m.addSeparator();
            m.addItem (-1, "Mas sonidos: pon sus .BIN o .ZIP en la carpeta de ROM (los .RAR hay que descomprimirlos)", false);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b));
        }, {} });
    bar.add ({ "Tempo...", "Escribe el tempo (la maquina pulsa TEMPO, los numeros y TEMPO) o sigue el tempo de XStudio / del DAW",
        [procPtr, barPtr] (juce::Component& b)
        {
            juce::PopupMenu m;
            for (int bpm : { 80, 90, 95, 100, 110, 120, 130, 140 })
                m.addItem (juce::String (bpm) + " BPM", [procPtr, barPtr, bpm] { procPtr->typeTempo (bpm); barPtr->say ("Tempo " + juce::String (bpm)); });
            m.addItem ("Otro tempo...", [procPtr, barPtr]
            {
                auto* w = new juce::AlertWindow ("Tempo", "Tempo nuevo (20-250 BPM):", juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("bpm", "120");
                w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([w, procPtr, barPtr] (int r)
                {
                    const int bpm = w->getTextEditorContents ("bpm").getIntValue();
                    if (r == 1 && bpm >= 20 && bpm <= 250) { procPtr->typeTempo (bpm); barPtr->say ("Tempo " + juce::String (bpm)); }
                }), true);
            });
            m.addSeparator();
            m.addItem ("Seguir el tempo de XStudio / del DAW (al parar)", true, procPtr->followHostTempo.load(),
                       [procPtr] { procPtr->followHostTempo = ! procPtr->followHostTempo.load(); });
            m.addSeparator();
            m.addItem (-1, "En el panel: TEMPO, numeros o < >, y TEMPO otra vez (tambien mientras toca)", false);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b));
        }, [procPtr] { return procPtr->followHostTempo.load(); } });
    xstudio::addCommonItems (bar, proc, proc.recorder, "XS-81", ".xs81");
    bar.add ({ "MIDI...", "Controladores MIDI (la MPK mini toca los instrumentos y mueve los faders)",
        [] (juce::Component& b)
        {
            juce::AudioDeviceManager* dm = nullptr;
           #if JucePlugin_Build_Standalone && ! defined (XS81_EMBEDDED)
            if (auto* holder = juce::StandalonePluginHolder::getInstance()) dm = &holder->deviceManager;
           #endif
            xstudio::midiDevicesMenu (b, dm, "Dentro de XStudio o de un DAW, el MIDI lo reparte el anfitrion");
        }, {} });
    bar.refresh();
    return ed;
}
