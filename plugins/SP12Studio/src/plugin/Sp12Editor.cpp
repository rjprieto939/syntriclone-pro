#include "plugin/Sp12Editor.h"
#include "plugin/Sp12Photo.h"
#include "gui/LcdFont5x7.h"
#if JucePlugin_Build_Standalone && ! defined (XS12_EMBEDDED)
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace
{
    const juce::Colour kCase (0xff4a4f5c), kCaseDark (0xff2f333d), kPanel (0xffd9dbe0), kBlue (0xff2d4f86), kBlueDark (0xff1d3763),
                       kLine (0xff9aa3b5), kInk (0xffe9edf5), kTitle (0xff1e2f57), kKeyBlue (0xff2e8fe0), kKeyRed (0xffe8352f),
                       kPad (0xff141416), kFaderCap (0xff27b7e8);

    enum Style { BlueKey = 0, RedKey, PadKey, BlackKey };

    // LEDs: (puerto, bit) -> posicion en la foto. Activos a nivel bajo.
    struct LedPos { int port; int bit; float x, y; juce::uint32 colour; };
    const LedPos kLeds[] = {
        { 0x8c, 7, 168, 190, 0xff3d8bff }, { 0x8c, 6, 322, 190, 0xff3d8bff }, { 0x8c, 5, 484, 190, 0xff3d8bff },
        { 0x8c, 4, 563, 190, 0xffff3020 }, { 0x8c, 2, 190, 336, 0xff3d8bff }, { 0x8c, 1, 190, 377, 0xff3d8bff },
        { 0x8c, 0, 190, 478, 0xff3d8bff }, { 0x90, 7, 190, 498, 0xff3d8bff }, { 0x90, 6, 190, 519, 0xff3d8bff },
        { 0x90, 5, 188, 597, 0xff3d8bff }, { 0x90, 4, 188, 613, 0xff3d8bff }, { 0x90, 3, 188, 630, 0xff3d8bff },
        { 0x90, 2, 188, 646, 0xff3d8bff }, { 0x90, 1, 802, 596, 0xff30e070 }, { 0x90, 0, 857, 596, 0xffff3020 } };

    juce::Rectangle<float> centred (float cx, float cy, float w, float h) { return { cx - w / 2, cy - h / 2, w, h }; }

    void text (juce::Graphics& g, const juce::String& t, float x, float y, float size, float s, juce::Colour c,
               juce::Justification j = juce::Justification::centred, bool bold = true, float w = 120)
    {
        g.setColour (c);
        g.setFont (juce::FontOptions (size * 1.22f * s, bold ? juce::Font::bold : juce::Font::plain));
        auto r = juce::Rectangle<float> (x - w / 2, y - size, w, size * 2).transformedBy (juce::AffineTransform::scale (s));
        if (j == juce::Justification::left) r = juce::Rectangle<float> (x, y - size, w, size * 2).transformedBy (juce::AffineTransform::scale (s));
        g.drawText (t, r, j, false);
    }
}

//==============================================================================
class Sp12Editor::Button final : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    Button (Sp12Editor& e, Sp12Key k, int st) : ed (e), key (k), style (st) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.5f);
        const juce::Colour base = style == RedKey ? kKeyRed : style == BlueKey ? kKeyBlue : kPad;
        // sombra y cuerpo
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0, 2.0f), 3.0f);
        auto body = down ? r.translated (0, 1.5f) : r;
        juce::ColourGradient grad (base.brighter (style == PadKey ? 0.25f : 0.35f), body.getX(), body.getY(), base.darker (0.35f), body.getX(), body.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (body, 3.0f);
        if (style == PadKey)
        {
            auto top = body.reduced (body.getWidth() * 0.12f);
            juce::ColourGradient tg (juce::Colour (0xff2a2a2e), top.getX(), top.getY(), juce::Colour (0xff0b0b0d), top.getX(), top.getBottom(), false);
            g.setGradientFill (tg);
            g.fillRoundedRectangle (top, 2.0f);
        }
        g.setColour (juce::Colours::white.withAlpha (down ? 0.05f : 0.18f));
        g.drawRoundedRectangle (body.reduced (0.8f), 3.0f, 1.0f);
        if (padIndex >= 0)
        {
            if (dragOver)
            {
                g.setColour (juce::Colour (0xff27b7e8));
                g.drawRoundedRectangle (body.expanded (1.0f), 4.0f, 2.5f);
            }
            const auto name = ed.proc.importedName (padIndex);
            if (name.isNotEmpty())
            {
                g.setColour (juce::Colour (0xff27b7e8));
                g.fillEllipse (body.getRight() - 7.0f, body.getY() + 3.0f, 4.0f, 4.0f);
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.setFont (juce::FontOptions (juce::jmax (7.0f, body.getHeight() * 0.2f)));
                g.drawFittedText (name, body.reduced (3.0f).toNearestInt(), juce::Justification::centred, 2, 0.7f);
            }
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (body, 3.0f, 1.0f);
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        if (padIndex < 0) return false;
        for (const auto& f : files)
            if (juce::File (f).hasFileExtension ("wav;mp3;aif;aiff;flac;ogg")) return true;
        return false;
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dragOver = false;
        for (const auto& f : files)
            if (juce::File (f).hasFileExtension ("wav;mp3;aif;aiff;flac;ogg"))
            {
                ed.showMessage (ed.proc.dropSample (padIndex, juce::File (f)));
                break;
            }
        repaint();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (padIndex >= 0 && e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addSectionHeader ("Pad " + juce::String (padIndex + 1));
            m.addItem (1, "Cargar WAV/MP3 en este pad...");
            m.addItem (2, "Volver al sonido de fabrica", ed.proc.importedName (padIndex).isNotEmpty());
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
            {
                if (r == 2) { ed.proc.restorePad (padIndex); ed.showMessage ("Pad " + juce::String (padIndex + 1) + ": sonido de fabrica"); ed.repaint(); }
                if (r == 1)
                {
                    ed.chooser = std::make_unique<juce::FileChooser> ("Sonido para el pad " + juce::String (padIndex + 1),
                                                                      juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg");
                    ed.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                             [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) ed.showMessage (ed.proc.dropSample (padIndex, fc.getResult())); });
                }
            });
            return;
        }
        mouseDownKey();
    }
    void mouseDownKey()
    {
        // DELETE/ERASE: con el raton no se puede sostener junto al pad, asi que queda pulsada hasta otro clic
        // (se borra grabando: RECORD/EDIT + RUN/STOP, ERASE hundida y mantener el pad mientras da la vuelta)
        if (key.row == sp12keys::del.row && key.bit == sp12keys::del.bit)
        {
            if (ed.latchedErase == this) { ed.releaseErase(); return; }
            if (ed.recording())
            {
                // grabando: ERASE queda hundida; cada pad que toques queda sostenido borrando sus golpes
                ed.latchedErase = this; down = true; repaint(); ed.proc.keyDown (key);
                ed.showMessage ("ERASE: toca los pads a borrar (quedan hundidos mientras da la vuelta). Otro clic en ERASE o STOP termina.");
                return;
            }
            // sin grabar es una tecla normal (no se queda hundida ni silencia los pads)
            down = true; repaint(); ed.proc.keyDown (key);
            return;
        }
        if (padIndex >= 0 && ed.latchedErase != nullptr)
        {
            if (down) { down = false; repaint(); ed.proc.keyUp (key); ed.erasePads.removeAllInstancesOf (this); }
            else      { down = true;  repaint(); ed.proc.keyDown (key); ed.erasePads.addIfNotAlreadyThere (this); }
            return;
        }
        if (ed.latchedErase != nullptr) ed.releaseErase();   // cualquier otra tecla (STOP...) suelta ERASE
        // con el raton no se pueden pulsar dos teclas: RECORD/EDIT queda pulsada hasta la siguiente tecla
        const bool latchable = key.row == sp12keys::record.row && key.bit == sp12keys::record.bit;
        if (latchable)
        {
            if (ed.latched == this) { release(); return; }
            ed.latched = this;
        }
        down = true; repaint();
        ed.proc.keyDown (key);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && padIndex >= 0) return;
        if (ed.latched == this || ed.latchedErase == this || ed.erasePads.contains (this)) return;
        release();
        if (ed.latched != nullptr) ed.latched->release();
    }
    void release()
    {
        if (ed.latched == this) ed.latched = nullptr;
        down = false; repaint();
        ed.proc.keyUp (key);
    }
    void setVisualDown (bool d) { if (d != down) { down = d; repaint(); } }
    Sp12Editor& ed;
    Sp12Key key;
    int style;
    int padIndex = -1;
    bool down = false, dragOver = false;
};

//==============================================================================
class Sp12Editor::Fader final : public juce::Component
{
public:
    Fader (Sp12Processor& p, int i) : proc (p), index (i) { proc.setSlider (index, value); }
    void paint (juce::Graphics& g) override
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        const float slotX = w / 2;
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (slotX - 2.5f, h * 0.02f, 5.0f, h * 0.9f, 2.0f);
        const float capH = h * 0.12f, capW = w * 1.0f;
        const float y = h * 0.02f + (1.0f - value) * (h * 0.9f - capH);
        juce::Rectangle<float> cap (slotX - capW / 2, y, capW, capH);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.fillRect (cap.translated (0, 2));
        juce::ColourGradient cg (kFaderCap.brighter (0.3f), cap.getX(), cap.getY(), kFaderCap.darker (0.4f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRect (cap);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.drawHorizontalLine ((int) cap.getCentreY(), cap.getX() + 2, cap.getRight() - 2);
    }
    void mouseDown (const juce::MouseEvent& e) override { startY = e.position.y; startV = value; }
    void mouseDrag (const juce::MouseEvent& e) override { set (startV - (e.position.y - startY) / (getHeight() * 0.85f)); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { set (value + w.deltaY * 0.15f); }
    void set (float v) { value = juce::jlimit (0.0f, 1.0f, v); proc.setSlider (index, value); repaint(); }
    Sp12Processor& proc;
    int index;
    float value = 200.0f / 255.0f, startY = 0, startV = 0;
};

//==============================================================================
class Sp12Editor::Knob final : public juce::Component
{
public:
    Knob (std::atomic<float>& t) : target (t) {}
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (r.translated (0, 2));
        juce::ColourGradient cg (juce::Colour (0xff4a4a4e), r.getX(), r.getY(), juce::Colour (0xff111113), r.getRight(), r.getBottom(), false);
        g.setGradientFill (cg);
        g.fillEllipse (r);
        g.setColour (juce::Colour (0xff6c6c72));
        g.drawEllipse (r.reduced (r.getWidth() * 0.18f), 1.0f);
        const float a = juce::MathConstants<float>::pi * (-0.75f + 1.5f * target.load());
        const auto c = r.getCentre();
        const float len = r.getWidth() * 0.42f;
        g.setColour (juce::Colours::white);
        g.drawLine (c.x, c.y, c.x + std::sin (a) * len, c.y - std::cos (a) * len, 2.0f);
    }
    void mouseDown (const juce::MouseEvent&) override { startV = target.load(); }
    void mouseDrag (const juce::MouseEvent& e) override { target = juce::jlimit (0.0f, 1.0f, startV - e.getDistanceFromDragStartY() / 150.0f); repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { target = juce::jlimit (0.0f, 1.0f, target.load() + w.deltaY * 0.1f); repaint(); }
    std::atomic<float>& target;
    float startV = 0;
};

//==============================================================================
class Sp12Editor::Lcd final : public juce::Component
{
public:
    explicit Lcd (Sp12Processor& p) : proc (p) {}
    void update()
    {
        const auto pn = proc.panel();
        if (pn.serial != shown.serial || pn.displayOn != shown.displayOn) { shown = pn; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        juce::ColourGradient bg (juce::Colour (0xffe9efe3), 0, 0, juce::Colour (0xffcfd8c9), 0, r.getHeight(), false);
        g.setGradientFill (bg);
        g.fillRect (r);
        if (! shown.displayOn && proc.running()) return;
        const float cw = r.getWidth() / 16.6f, chh = r.getHeight() / 2.25f;
        const float px = cw / 6.0f, py = chh / 9.0f;
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 16; ++col)
            {
                const uint8_t c = shown.ddram[(size_t) ((row ? 0x40 : 0) + col)];
                const float x0 = cw * 0.3f + col * cw, y0 = chh * 0.12f + row * chh * 1.05f;
                for (int y = 0; y < 8; ++y)
                {
                    uint8_t bits = 0;
                    if (c < 8) bits = shown.cgram[(size_t) (c * 8 + y)] & 0x1f;
                    else if (c >= 32 && c < 127 && y < 7) bits = sp12::kFont5x7[c - 32][y];
                    for (int x = 0; x < 5; ++x)
                    {
                        const bool on = (bits >> (4 - x)) & 1;
                        g.setColour (on ? juce::Colour (0xff1c2418) : juce::Colour (0x0a000000));
                        g.fillRect (x0 + x * px, y0 + y * py, px * 0.88f, py * 0.88f);
                    }
                }
            }
    }
    Sp12Processor& proc;
    Sp12Processor::Panel shown;
};

//==============================================================================
Sp12Editor::Sp12Editor (Sp12Processor& p) : AudioProcessorEditor (p), proc (p)
{
    midiScanTicks = 59;   // primera comprobacion de las entradas MIDI enseguida
    using namespace sp12keys;
    // modulos superiores
    add (setup, BlueKey, 167, 213, 22);
    add (cassette, BlueKey, 321, 213, 22);
    add (sp12keys::sync, BlueKey, 483, 213, 22);
    add (sample, RedKey, 563, 213, 22);
    // programacion
    add (songSeg, BlueKey, 167, 357, 22);
    const Sp12Key prog[8] = { trigger, repeat, subsong, sp12keys::end, insert, del, tempoChange, mixChange };
    for (int i = 0; i < 8; ++i) add (prog[i], BlueKey, 258.0f + i * 54.6f, 357, 22);
    // performance
    add (performance, BlueKey, 167, 498, 22);
    add (sp12keys::select, BlueKey, 166, 627, 22);
    for (int i = 0; i < 8; ++i) add (pads[i], PadKey, 258.0f + i * 54.6f, 627, 36).padIndex = i;
    for (int i = 0; i < 8; ++i)
    {
        faders.push_back (std::make_unique<Fader> (proc, i));
        addAndMakeVisible (*faders.back());
        place (*faders.back(), { 258.0f + i * 54.6f - 19, 433, 38, 134 });
    }
    // control maestro
    add (tempo, BlueKey, 731, 293, 22);
    add (left, BlueKey, 772, 293, 22);
    add (right, BlueKey, 813, 293, 22);
    add (enter, BlueKey, 855, 293, 22);
    const float kx[3] = { 757, 794, 830 }, ky[3] = { 423, 460, 497 };
    for (int d = 1; d <= 9; ++d) add (digits[d], BlueKey, kx[(d - 1) % 3], ky[(d - 1) / 3], 22);
    add (digits[0], BlueKey, 794, 534, 22);
    // transporte
    add (tap, BlackKey, 747, 625, 34);
    add (run, BlackKey, 802, 625, 34);
    add (record, RedKey, 857, 625, 30);

    knobs.push_back (std::make_unique<Knob> (proc.inputGain));        place (*knobs.back(), centred (640, 213, 32, 32));
    knobs.push_back (std::make_unique<Knob> (proc.mixVolume));        place (*knobs.back(), centred (757, 355, 34, 34));
    knobs.push_back (std::make_unique<Knob> (proc.metronomeVolume));  place (*knobs.back(), centred (830, 355, 34, 34));
    for (auto& k : knobs) addAndMakeVisible (*k);

    lcd = std::make_unique<Lcd> (proc);
    addAndMakeVisible (*lcd);
    place (*lcd, { 731, 188, 127, 48 });

    folderButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Carpeta con las EPROM de la SP-12 Turbo y las ROM de sonidos (pueden estar en .zip)",
                                                       proc.romFolder().isDirectory() ? proc.romFolder() : juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().isDirectory()) { proc.setRomFolder (fc.getResult()); repaint(); } });
    };
    addAndMakeVisible (folderButton);
    place (folderButton, { 760, 785, 170, 22 });

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio (kW / kH);
    setResizeLimits (640, (int) (640 * kH / kW), 3000, (int) (3000 * kH / kW));
    // ventana grande para que el panel se lea bien: el 90 % de la altura de la pantalla
    int h = 960;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        h = juce::jlimit (700, 2400, (int) (d->userArea.getHeight() * 0.9));
    int w = (int) (h * kW / kH);
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (w > d->userArea.getWidth() * 0.96) { w = (int) (d->userArea.getWidth() * 0.96); h = (int) (w * kH / kW); }
    setSize (w, h);
    startTimerHz (30);
}

Sp12Editor::~Sp12Editor() = default;

void Sp12Editor::showMessage (const juce::String& m)
{
    message = m;
    messageUntil = juce::Time::getMillisecondCounter() + 3500;
    for (auto& b : buttons) if (b->padIndex >= 0) b->repaint();
    repaint();
}

Sp12Editor::Button& Sp12Editor::add (Sp12Key k, int style, float cx, float cy, float size)
{
    buttons.push_back (std::make_unique<Button> (*this, k, style));
    addAndMakeVisible (*buttons.back());
    place (*buttons.back(), centred (cx, cy, size, size));
    return *buttons.back();
}

void Sp12Editor::place (juce::Component& c, juce::Rectangle<float> d) { placed.push_back ({ &c, d }); }

void Sp12Editor::resized()
{
    const float s = (float) getWidth() / kW;
    for (auto& [c, r] : placed) c->setBounds (r.transformedBy (juce::AffineTransform::scale (s)).toNearestInt());
    art = {};
}

void Sp12Editor::timerCallback()
{
    // Para pruebas sin tarjeta de sonido: XS12_SNAPSHOT=archivo.png:segundos[:teclas] hace correr la maquina
    // desde aqui y guarda una captura de la ventana.
    static const auto snap = juce::SystemStats::getEnvironmentVariable ("XS12_SNAPSHOT", {});
    if (snap.isNotEmpty())
    {
        static int ticks = 0;
        juce::AudioBuffer<float> buf (2 + 8, 1470);
        juce::MidiBuffer mb;
        static const bool midiTest = juce::SystemStats::getEnvironmentVariable ("XS12_MIDI_TEST", {}).isNotEmpty();
        static const bool uiTest = juce::SystemStats::getEnvironmentVariable ("XS12_UI_TEST", {}).isNotEmpty();
        if (uiTest && ticks == 390) { juce::String m; proc.recorder.startMidi(); proc.recorder.startWav (juce::File ("/tmp/xs12rec.wav"), m); }
        if (uiTest && ticks == 430) { juce::String m; proc.recorder.stopWav(); proc.recorder.stopMidi (juce::File ("/tmp/xs12rec.mid"), m); std::fprintf (stderr, "midi: %s\n", m.toRawUTF8()); }
        if (uiTest && ticks == 400) for (auto& b : buttons) if (b->padIndex == 0) { b->mouseDownKey(); }
        if (uiTest && ticks == 402) for (auto& b : buttons) if (b->padIndex == 0) { b->release(); }
        if (uiTest && ticks >= 398 && ticks < 412) { juce::AudioBuffer<float> tb (10, 1470); juce::MidiBuffer tm; }
        if (midiTest && ticks == 420) { mb.addEvent (juce::MidiMessage::noteOn (10, 36, (juce::uint8) 100), 0); mb.addEvent (juce::MidiMessage::noteOff (10, 36), 5); mb.addEvent (juce::MidiMessage::controllerEvent (1, 70, 20), 10); }
        proc.processBlock (buf, mb);
        if (uiTest && ticks >= 398 && ticks < 412) std::fprintf (stderr, "ui tic %d pico %.3f\n", ticks, buf.getMagnitude (0, 0, buf.getNumSamples()));
        if (midiTest && ticks >= 420 && ticks < 440) std::fprintf (stderr, "tic %d pico %.3f\n", ticks, buf.getMagnitude (0, 0, buf.getNumSamples()));   // ~33 ms de maquina por tic a 44,1 kHz
        const auto parts = juce::StringArray::fromTokens (snap, ":", "");
        static const auto drop = juce::SystemStats::getEnvironmentVariable ("XS12_DROP", {});   // pad:archivo
        if (drop.isNotEmpty() && ticks == 300)
            showMessage (proc.dropSample (drop.upToFirstOccurrenceOf (":", false, false).getIntValue(), juce::File (drop.fromFirstOccurrenceOf (":", false, false))));
        if (++ticks == (int) (parts[1].getFloatValue() * 30.0f))
        {
            juce::FileOutputStream out { juce::File (parts[0]) };
            if (out.openedOk()) { out.setPosition (0); out.truncate(); juce::PNGImageFormat().writeImageToStream (createComponentSnapshot (getLocalBounds()), out); }
        }
    }
    lcd->update();
    proc.pollCapture();
   #if JucePlugin_Build_Standalone && ! defined (XS12_EMBEDDED)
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
    for (size_t i = 0; i < faders.size() && i < 8; ++i)   // los faders siguen a las perillas de la MPK
        if (const float v = proc.midiFader[i].exchange (-1.0f); v >= 0.0f) { faders[i]->value = v; faders[i]->repaint(); }
    const auto pn = proc.panel();
    {   // ERASE hundida: se suelta sola al terminar de grabar
        const bool rec = proc.running() && ! (pn.led90 & 1);
        if (latchedErase != nullptr && wasRecording && ! rec) releaseErase();
        wasRecording = rec;
    }
    if (pn.led8c != shown8c || pn.led90 != shown90)
    {
        shown8c = pn.led8c; shown90 = pn.led90; repaint();
        for (auto& b : buttons) if (b->padIndex >= 0) b->repaint();
    }
    if (messageUntil != 0 && juce::Time::getMillisecondCounter() > messageUntil) { messageUntil = 0; repaint(); }
}

void Sp12Editor::paint (juce::Graphics& g)
{
    if (art.isNull() || art.getWidth() != getWidth())
    {
        art = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
        juce::Graphics ig (art);
        drawArt (ig, (float) getWidth() / kW);
    }
    g.drawImageAt (art, 0, 0);
    drawLeds (g);
    if (messageUntil != 0)
    {
        const float s = (float) getWidth() / kW;
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (juce::Rectangle<float> (300, 728, 440, 26).transformedBy (juce::AffineTransform::scale (s)), 4 * s);
        text (g, message, 520, 741, 11, s, juce::Colours::white, juce::Justification::centred, false, 430);
    }
    else if (proc.running())
    {
        const float s = (float) getWidth() / kW;
        text (g, "Arrastra WAV o MP3 a un pad  -  clic derecho en un pad para mas opciones", 400, 741, 9, s, juce::Colours::white.withAlpha (0.55f), juce::Justification::centred, false, 520);
    }
    if (! proc.running())
    {
        const float s = (float) getWidth() / kW;
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.fillRect (juce::Rectangle<float> (300, 740, 440, 40).transformedBy (juce::AffineTransform::scale (s)));
        text (g, proc.status(), 520, 760, 12, s, juce::Colours::white, juce::Justification::centred, true, 430);
    }
}

bool Sp12Editor::recording() const { return proc.running() && ! (proc.panel().led90 & 1); }

void Sp12Editor::releaseErase()
{
    for (auto* b : erasePads) b->release();
    erasePads.clear();
    if (auto* e = latchedErase) { latchedErase = nullptr; e->release(); }
}

void Sp12Editor::drawLeds (juce::Graphics& g)
{
    const float s = (float) getWidth() / kW;
    for (const auto& l : kLeds)
    {
        const uint8_t reg = l.port == 0x8c ? shown8c : shown90;
        const bool on = proc.running() && ! ((reg >> l.bit) & 1);
        const auto c = juce::Colour (l.colour);
        auto r = centred (l.x, l.y, 7, 7).transformedBy (juce::AffineTransform::scale (s));
        if (on)
        {
            g.setColour (c.withAlpha (0.35f));
            g.fillEllipse (r.expanded (3.0f * s));
            g.setColour (c.brighter (0.4f));
        }
        else g.setColour (c.darker (2.2f).withSaturation (0.5f));
        g.fillEllipse (r);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawEllipse (r, 0.8f);
    }
}

void Sp12Editor::drawArt (juce::Graphics& g, float s)
{
    auto S = [s] (juce::Rectangle<float> r) { return r.transformedBy (juce::AffineTransform::scale (s)); };
    g.fillAll (juce::Colour (0xff1b1d22));
    // caja
    juce::ColourGradient cg (kCase.brighter (0.15f), 0, 60 * s, kCaseDark, 0, 780 * s, false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (S ({ 78, 62, 868, 712 }), 14 * s);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (S ({ 78, 62, 868, 712 }), 14 * s, 2 * s);
    // panel claro
    g.setColour (kPanel);
    g.fillRoundedRectangle (S ({ 112, 100, 798, 620 }), 6 * s);

    // marca propia
    g.setColour (kTitle); g.setFont (juce::FontOptions (30.0f * s, juce::Font::bold | juce::Font::italic)); g.drawText ("XS-12", S ({ 140, 108, 120, 40 }), juce::Justification::left, false);
    text (g, "turbo sampling percussion", 232, 133, 12, s, kTitle, juce::Justification::left, true, 260);
    text (g, "XStudio Suite", 820, 703, 15, s, kTitle, juce::Justification::centred, true, 220);

    auto box = [&] (float x, float y, float w, float h, const juce::String& title)
    {
        g.setColour (kBlue);
        g.fillRoundedRectangle (S ({ x, y, w, h }), 6 * s);
        g.setColour (kBlueDark);
        g.drawRoundedRectangle (S ({ x, y, w, h }), 6 * s, 1.5f * s);
        // franja del titulo
        g.setColour (kPanel);
        g.fillRect (S ({ x + 2, y + 2, w - 4, 20 }));
        g.setColour (juce::Colour (0xff8a2b3a));
        g.fillRect (S ({ x + 2, y + 19, w - 4, 1.2f }));
        g.setColour (kLine);
        g.fillRect (S ({ x + 2, y + 21, w - 4, 1.5f }));
        g.setColour (kTitle);
        g.setFont (juce::FontOptions (17.0f * s).withStyle ("Italic"));
        g.drawText (title, S ({ x + 10, y + 1, w, 20 }), juce::Justification::left, false);
    };
    box (127, 147, 146, 141, "Set-up");
    box (283, 147, 156, 141, "Cassette/Disk");
    box (449, 147, 68, 141, "Sync");
    box (527, 147, 157, 141, "Sample");
    box (127, 299, 557, 92, "Programming");
    box (127, 402, 557, 280, "Performance");
    box (695, 147, 199, 425, "Master Control");
    // caja de transporte
    g.setColour (kBlue);
    g.fillRoundedRectangle (S ({ 695, 579, 199, 104 }), 6 * s);

    auto lines = [&] (float x, float y, const juce::StringArray& l, float dy = 9.6f, float size = 6.6f)
    {
        for (int i = 0; i < l.size(); ++i) text (g, l[i], x, y + i * dy, size, s, kInk, juce::Justification::left, false, 160);
    };
    lines (190, 188, { "11 MULTI PITCH", "12 MULTI LEVEL", "13 EDIT MULTI MODE", "14 DYNAMIC BUTTONS", "15 DEFINE MIX", "16 SELECT MIX", "17 CHANNEL ASSIGN",
                       "18 DECAY/TUNE SELECT", "19 LOOP/TRUNCATE", "20 DELETE SOUND", "21 1st SONG STEP", "22 MIDI PARAMETERS", "23 SPECIAL" }, 7.4f, 6.1f);
    lines (300, 243, { "1 CASSETTE", "2 DISK" });
    lines (375, 210, { "1 SAVE SEQUENCES", "2 SAVE SOUNDS", "3 LOAD SEQUENCES", "4 LOAD SEGMENT#", "5 LOAD SOUNDS", "6 LOAD SOUND#",
                       "7 VERIFY SEQUENCES", "8 VERIFY SOUNDS", "9 CATALOG", "0 FORMAT" }, 7.7f, 5.8f);
    g.setColour (kInk);
    g.drawVerticalLine ((int) (370 * s), 205 * s, 285 * s);
    lines (457, 240, { "1 INTERNAL", "2 MIDI", "3 SMPTE", "4 CLICK" }, 8.5f, 6.6f);
    text (g, "SAMPLE", 563, 236, 6, s, kInk);
    text (g, "GAIN", 640, 236, 6, s, kInk);
    lines (533, 250, { "1 VU MODE", "2 ASSIGN VOICE", "3 LEVEL", "4 THRESHOLD SET", "5 SAMPLE LENGTH" }, 7.6f, 6.2f);
    lines (612, 250, { "6 RE-SAMPLE", "7 ARM SAMPLING", "9 FORCE SAMPLING" }, 7.6f, 6.2f);

    text (g, "SONG", 214, 336, 6, s, kInk, juce::Justification::left, false, 40);
    text (g, "SEGMENT", 214, 377, 6, s, kInk, juce::Justification::left, false, 50);
    const char* up[8] = { "TRIGGER", "REPEAT", "SUBSONG", "END", "INSERT", "DELETE", "TEMPO\nCHANGE", "MIX\nCHANGE" };
    const char* dn[8] = { "METRONOME", "SWING", "COPY", "TIME\nSIGNATURE", "SEGMENT\nLENGTH", "ERASE", "AUTO\nCORRECT", "STEP\nPROGRAM" };
    for (int i = 0; i < 8; ++i)
    {
        const float x = 258.0f + i * 54.6f;
        g.setColour (kInk);
        g.setFont (juce::FontOptions (7.0f * s, juce::Font::bold));
        g.drawFittedText (up[i], S ({ x - 30, 322, 60, 20 }).toNearestInt(), juce::Justification::centredBottom, 2);
        g.drawFittedText (dn[i], S ({ x - 30, 371, 60, 18 }).toNearestInt(), juce::Justification::centredTop, 2);
    }

    // performance
    lines (214, 478, { "TUNE/DECAY", "MIX", "MULTI MODE" }, 20.5f, 6.0f);
    for (int k = 0; k < 9; ++k)
    {
        g.setColour (kInk.withAlpha (0.55f));
        g.drawHorizontalLine ((int) ((445 + k * 13.5f) * s), 238 * s, 662 * s);
    }
    for (int i = 0; i < 8; ++i) text (g, juce::String (i + 1), 258.0f + i * 54.6f, 574, 7, s, kInk, juce::Justification::centred, false, 30);
    text (g, "SELECT", 214, 621, 6, s, kInk, juce::Justification::left, false, 40);
    const char* selNum[4] = { "4", "3", "2", "1" };
    for (int i = 0; i < 4; ++i) text (g, selNum[i], 200, 597.0f + i * 16.3f, 5.5f, s, kInk, juce::Justification::left, false, 20);
    const char* l1[8] = { "USER 1\nHIHAT 1", "USER 2\nHIHAT 2", "USER 3\nHIHAT 3", "USER 4\nCLAPS 1", "USER 5\nCLAPS 2", "USER 6\nRIDE 1", "USER 7\nRIDE 2", "USER 8\nCRASH" };
    const char* l2[8] = { "TOM 1\nBASS 1", "TOM 2\nBASS 2", "TOM 3\nSNARE 1", "TOM 4\nSNARE 2", "EL. TOM 1\nEL. SNARE 1", "EL. TOM 2\nEL. SNARE 2", "EL. TOM 3\nRIM", "EL. TOM 4\nCOWBELL" };
    for (int i = 0; i < 8; ++i)
    {
        const float x = 258.0f + i * 54.6f;
        g.setColour (kInk);
        g.setFont (juce::FontOptions (6.4f * s, juce::Font::bold));
        g.drawFittedText (l1[i], S ({ x - 28, 586, 56, 16 }).toNearestInt(), juce::Justification::centred, 2);
        g.drawFittedText (l2[i], S ({ x - 28, 650, 56, 16 }).toNearestInt(), juce::Justification::centred, 2);
    }

    // control maestro
    g.setColour (juce::Colour (0xff20232a));
    g.fillRoundedRectangle (S ({ 725, 182, 139, 60 }), 3 * s);
    text (g, "TEMPO", 731, 312, 6, s, kInk);
    text (g, juce::String::charToString (0x2190), 772, 276, 9, s, kInk);
    text (g, juce::String::charToString (0x2192), 813, 276, 9, s, kInk);
    text (g, "ENTER", 855, 312, 6, s, kInk);
    text (g, "MIX\nVOLUME", 757, 384, 5.6f, s, kInk);
    text (g, "METRONOME\nVOLUME", 830, 384, 5.6f, s, kInk);
    const float kx[3] = { 757, 794, 830 }, ky[3] = { 423, 460, 497 };
    for (int d = 1; d <= 9; ++d) text (g, juce::String (d), kx[(d - 1) % 3], ky[(d - 1) / 3] - 17, 6, s, kInk);
    text (g, "NO", 757, 519, 6, s, kInk);
    text (g, "0", 794, 517, 6, s, kInk);
    text (g, "YES", 830, 519, 6, s, kInk);
    text (g, "TAP/REPEAT", 747, 652, 5.6f, s, kInk);
    text (g, "RUN/STOP", 802, 652, 5.6f, s, kInk);
    text (g, "RECORD/EDIT", 857, 652, 5.6f, s, kInk);
}

//==============================================================================
namespace
{
    struct PcKey { int code; Sp12Key key; };
}

bool Sp12Editor::keyPressed (const juce::KeyPress& k)
{
    using namespace sp12keys;
    int code = k.getKeyCode();
    if (code >= 'a' && code <= 'z') code -= 32;
    const PcKey map[] = { { 'A', pads[0] }, { 'S', pads[1] }, { 'D', pads[2] }, { 'F', pads[3] }, { 'G', pads[4] }, { 'H', pads[5] }, { 'J', pads[6] }, { 'K', pads[7] },
                          { juce::KeyPress::spaceKey, run }, { 'R', record }, { 'T', tap }, { 'E', del }, { juce::KeyPress::returnKey, enter },
                          { juce::KeyPress::leftKey, left }, { juce::KeyPress::rightKey, right },
                          { '0', digits[0] }, { '1', digits[1] }, { '2', digits[2] }, { '3', digits[3] }, { '4', digits[4] },
                          { '5', digits[5] }, { '6', digits[6] }, { '7', digits[7] }, { '8', digits[8] }, { '9', digits[9] } };
    for (const auto& m : map)
        if (code == m.code)
        {
            for (auto& h : heldKeys) if (h.first == code) return true;
            heldKeys.push_back ({ code, m.key });
            proc.keyDown (m.key);
            return true;
        }
    return false;
}

bool Sp12Editor::keyStateChanged (bool)
{
    for (auto it = heldKeys.begin(); it != heldKeys.end();)
    {
        if (! juce::KeyPress::isKeyCurrentlyDown (it->first)) { proc.keyUp (it->second); it = heldKeys.erase (it); }
        else ++it;
    }
    return false;
}

//==============================================================================
juce::AudioProcessorEditor* makeSp12Editor (Sp12Processor& proc)
{
    auto* photo = makeSp12Photo (proc);                          // con la foto del usuario si esta; si no, el panel dibujado
    auto* ed = new xstudio::BridgedEditor (proc, photo != nullptr ? (juce::AudioProcessorEditor*) photo : new Sp12Editor (proc), photo != nullptr ? photo->aspect() : Sp12Editor::kW / Sp12Editor::kH, "XS-12 TURBO", juce::Colour (0xffd23a2a));
    auto& bar = ed->getBar();
    auto* barPtr = &bar;
    auto* procPtr = &proc;
    bar.isOn = [procPtr] { return procPtr->powered(); };
    bar.setOn = [procPtr, ed] (bool on) { procPtr->setPowered (on); if (auto* p = ed->getPanel()) p->repaint(); };
    bar.statusText = [procPtr] { return procPtr->status(); };
    bar.add ({ "Carpeta EPROM...", "Elige la carpeta con las EPROM de la SP-12 Turbo (SP12A26/B26, SP12MS1-4, LS12, LS34). Se hace una copia privada.",
        [procPtr, barPtr] (juce::Component&)
        {
            xstudio::chooseFile ("Carpeta con las EPROM", procPtr->romFolder(), {},
                                 juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                 [procPtr, barPtr] (const juce::File& f) { procPtr->setRomFolder (f); barPtr->say (procPtr->status()); });
        }, {} });
    bar.add ({ "Sonidos en pads", "Pon un WAV/MP3 en un pad del banco actual (tambien arrastrandolo al pad) o vuelve al sonido de fabrica",
        [procPtr, barPtr, ed] (juce::Component& b)
        {
            juce::PopupMenu m;
            m.addSectionHeader ("Banco actual: " + juce::String::charToString (juce::juce_wchar ('A' + procPtr->currentBank())));
            for (int pad = 0; pad < 8; ++pad)
            {
                juce::PopupMenu sub;
                sub.addItem ("Cargar WAV/MP3...", [procPtr, barPtr, ed, pad]
                {
                    xstudio::chooseFile ("Sonido para el pad " + juce::String (pad + 1), juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                         "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                         [procPtr, barPtr, ed, pad] (const juce::File& f) { barPtr->say (procPtr->dropSample (pad, f)); ed->repaint(); });
                });
                const auto name = procPtr->importedName (pad);
                sub.addItem ("Volver al sonido de fabrica", name.isNotEmpty(), false, [procPtr, barPtr, ed, pad] { procPtr->restorePad (pad); barPtr->say ("Pad " + juce::String (pad + 1) + ": sonido de fabrica"); ed->repaint(); });
                m.addSubMenu ("Pad " + juce::String (pad + 1) + (name.isNotEmpty() ? "   (" + name + ")" : juce::String()), sub);
            }
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b));
        }, {} });
    xstudio::addCommonItems (bar, proc, proc.recorder, "XS-12", ".xs12");
    bar.add ({ "MIDI...", "Controladores MIDI (la MPK mini toca los pads y mueve los faders)",
        [] (juce::Component& b)
        {
            juce::AudioDeviceManager* dm = nullptr;
           #if JucePlugin_Build_Standalone && ! defined (XS12_EMBEDDED)
            if (auto* holder = juce::StandalonePluginHolder::getInstance()) dm = &holder->deviceManager;
           #endif
            xstudio::midiDevicesMenu (b, dm, "Dentro de XStudio o de un DAW, el MIDI lo reparte el anfitrion");
        }, {} });
    bar.refresh();
    return ed;
}
