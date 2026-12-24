#include "plugin/Xs01Editor.h"
#include "plugin/Xs01Photo.h"

#if JucePlugin_Build_Standalone && ! defined (XS01_EMBEDDED)
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif

namespace
{
    const juce::Colour kWhite (0xffecebe6), kOrange (0xfff0893a), kCyan (0xff4fb9d8), kBody (0xff3b3d40);
    juce::Font font (float h, bool bold = true) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
    juce::Colour groupColour (int g) { return g == 1 ? kOrange : g == 2 ? kCyan : kWhite; }

    // secciones del panel: titulo, x inicial, x final, color
    struct Section { const char* title; float x0, x1; int group; };
    const Section kSections[] = { { "LFO", 196, 382, 2 }, { "VCO", 394, 700, 0 }, { "VCF", 712, 898, 1 }, { "VCA", 910, 972, 1 },
                                  { "EG", 984, 1212, 2 }, { "BREATH", 1224, 1384, 0 } };
}

//============================================================================== aspecto de los mandos
Xs01Look::Xs01Look()
{
    setColour (juce::TextButton::textColourOffId, kWhite);
    setColour (juce::TextButton::textColourOnId, kWhite);
}

void Xs01Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle style, juce::Slider& sl)
{
    const bool vert = style == juce::Slider::LinearVertical;
    auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float t = (float) (vert ? sl.getWidth() : sl.getHeight());
    auto slot = vert ? r.withSizeKeepingCentre (t * 0.13f, r.getHeight() + t * 0.2f) : r.withSizeKeepingCentre (r.getWidth() + t * 0.2f, t * 0.13f);
    // escala
    const int stops = sl.getInterval() >= 1.0 ? (int) (sl.getMaximum() - sl.getMinimum()) : 10;
    g.setColour (kWhite.withAlpha (0.45f));
    for (int i = 0; i <= stops; ++i)
    {
        const float f = (float) i / (float) stops, len = (stops < 10 || i % 5 == 0) ? 0.17f : 0.10f;
        if (vert) g.drawHorizontalLine ((int) (r.getBottom() - f * r.getHeight()), r.getCentreX() - t * (0.24f + len), r.getCentreX() - t * 0.24f);
        else g.drawVerticalLine ((int) (r.getX() + f * r.getWidth()), r.getCentreY() + t * 0.28f, r.getCentreY() + t * (0.28f + len));
    }
    g.setColour (juce::Colour (0xff08080a));
    g.fillRoundedRectangle (slot, t * 0.05f);
    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.drawRoundedRectangle (slot.expanded (0.8f), t * 0.06f, 0.8f);
    // capuchon negro con linea blanca
    auto cap = vert ? juce::Rectangle<float> (t * 0.52f, t * 0.36f).withCentre ({ r.getCentreX(), pos })
                    : juce::Rectangle<float> (t * 0.36f, t * 0.60f).withCentre ({ pos, r.getCentreY() });
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (cap.translated (t * 0.03f, t * 0.06f), t * 0.05f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff45464a), cap.getX(), cap.getY(), juce::Colour (0xff0e0e10), cap.getX(), cap.getBottom(), false));
    g.fillRoundedRectangle (cap, t * 0.05f);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawLine (cap.getX() + 2, cap.getY() + 0.8f, cap.getRight() - 2, cap.getY() + 0.8f, 0.8f);
    g.setColour (juce::Colours::white);
    if (vert) g.fillRect (cap.withSizeKeepingCentre (cap.getWidth(), juce::jmax (1.5f, t * 0.045f)));
    else g.fillRect (cap.withSizeKeepingCentre (juce::jmax (1.5f, t * 0.045f), cap.getHeight()));
}

void Xs01Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    // interruptor deslizante vertical: arriba = encendido
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    g.setColour (juce::Colour (0xff08080a));
    g.fillRoundedRectangle (r, 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.15f));
    g.drawRoundedRectangle (r, 2.0f, 1.0f);
    r.reduce (1.5f, 1.5f);
    auto k = b.getToggleState() ? r.withHeight (r.getHeight() * 0.54f) : r.withTop (r.getBottom() - r.getHeight() * 0.54f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff626469), k.getX(), k.getY(), juce::Colour (0xff2a2b2e), k.getX(), k.getBottom(), false));
    g.fillRoundedRectangle (k, 1.5f);
    for (int i = 1; i < 6; ++i)      // acanalado
    {
        const float y = k.getY() + k.getHeight() * (float) i / 6.0f;
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawLine (k.getX() + 1.5f, y, k.getRight() - 1.5f, y, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.drawLine (k.getX() + 1.5f, y + 1, k.getRight() - 1.5f, y + 1, 0.8f);
    }
}

void Xs01Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1);
    g.setColour (juce::Colour (b.getToggleState() ? 0xff6b431f : down ? 0xff18191b : over ? 0xff34363a : 0xff26272a));
    g.fillRoundedRectangle (r, 3);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.drawRoundedRectangle (r, 3, 1);
}

//============================================================================== ruedas
class Xs01Editor::Wheel final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Wheel (std::atomic<float>& v, bool springBack) : value (v), spring (springBack) { setTooltip (spring ? "Pitch bend: +-2 semitonos" : "Modulacion del LFO (destino VCO o VCF con el interruptor)"); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff060607));
        g.fillRoundedRectangle (r, 4);
        auto w = r.reduced (r.getWidth() * 0.14f, r.getHeight() * 0.03f);
        juce::ColourGradient cg (juce::Colour (0xff0b0b0c), 0, w.getY(), juce::Colour (0xff0b0b0c), 0, w.getBottom(), false);
        cg.addColour (0.5, juce::Colour (0xff5a5c60));
        g.setGradientFill (cg);
        g.fillRoundedRectangle (w, 3);
        // estrias que giran con el valor
        const float pos = position();
        for (int i = -14; i <= 14; ++i)
        {
            const float a = (float) i * 0.16f + (pos - 0.5f) * 1.9f;
            if (std::abs (a) > 1.45f) continue;
            const float y = w.getCentreY() - std::sin (a) * w.getHeight() * 0.5f;
            g.setColour (i == 0 ? juce::Colours::white : juce::Colours::black.withAlpha (0.65f));
            g.fillRect (w.getX(), y, w.getWidth(), i == 0 ? 2.5f : 1.3f);
        }
    }
    void mouseDown (const juce::MouseEvent&) override { start = position(); drag = true; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float p = juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() / ((float) getHeight() * 0.8f));
        value = spring ? p * 2 - 1 : p;
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override { drag = false; if (spring) value = 0.0f; repaint(); }
    void refresh() { if (value.load() != shown) { shown = value.load(); repaint(); } }
private:
    float position() const { return spring ? value.load() * 0.5f + 0.5f : value.load(); }
    std::atomic<float>& value;
    bool spring, drag = false;
    float start = 0, shown = -9;
};

//============================================================================== teclado de 32 teclas (F2 - C5)
class Xs01Editor::Keys final : public juce::Component
{
public:
    static constexpr int kFirst = 41, kLast = 72, kWhites = 19;
    explicit Keys (Xs01Processor& p) : proc (p) {}
    static bool black (int n) { return ((1 << (n % 12)) & 0x54a) != 0; }
    juce::Rectangle<float> area (int note) const
    {
        const float w = (float) getWidth() / kWhites, h = (float) getHeight();
        int i = 0;
        for (int n = kFirst; n < note; ++n) i += ! black (n);
        return black (note) ? juce::Rectangle<float> ((float) i * w - w * 0.29f, 0, w * 0.58f, h * 0.60f) : juce::Rectangle<float> ((float) i * w, 0, w, h);
    }
    int noteAt (juce::Point<float> p) const
    {
        for (int pass = 0; pass < 2; ++pass)
            for (int n = kFirst; n <= kLast; ++n)
                if (black (n) == (pass == 0) && area (n).contains (p)) return n;
        return -1;
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black);
        const float w = (float) getWidth() / kWhites;
        for (int pass = 0; pass < 2; ++pass)
            for (int n = kFirst; n <= kLast; ++n)
            {
                if (black (n) != (pass == 1)) continue;
                const bool on = proc.keyboard.isNoteOnForChannels (0xffff, n);
                auto r = area (n);
                if (pass == 0)
                {
                    auto k = r.reduced (0.8f, 0).withTrimmedBottom (on ? 0.0f : 3.0f);
                    g.setGradientFill (juce::ColourGradient (juce::Colour (on ? 0xffc9c7bd : 0xfff3f1e8), 0, 0, juce::Colour (on ? 0xffb4b2a8 : 0xffe2dfd3), 0, r.getBottom(), false));
                    g.fillRoundedRectangle (k, 3);
                    g.setColour (juce::Colours::black.withAlpha (on ? 0.28f : 0.12f));
                    g.fillRect (k.withHeight (on ? 12.0f : 6.0f));
                    if (n % 12 == 0 || n == kFirst)
                    {
                        g.setColour (juce::Colour (0xff77756c));
                        g.setFont (font (w * 0.20f));
                        g.drawText (n == kFirst ? juce::String ("F2") : "C" + juce::String (n / 12 - 1), k.removeFromBottom (w * 0.36f), juce::Justification::centred);
                    }
                }
                else
                {
                    g.setColour (juce::Colours::black.withAlpha (0.35f));
                    g.fillRoundedRectangle (r.translated (3, on ? 1.0f : 4.0f), 2);
                    g.setColour (juce::Colour (0xff060607));
                    g.fillRoundedRectangle (r, 2);
                    auto k = r.reduced (w * 0.05f, 0).withTrimmedBottom (r.getHeight() * (on ? 0.03f : 0.08f));
                    g.setGradientFill (juce::ColourGradient (juce::Colour (on ? 0xff1d1d1f : 0xff3a3a3d), 0, 0, juce::Colour (0xff151517), 0, k.getBottom(), false));
                    g.fillRoundedRectangle (k, 2);
                }
            }
    }
    void mouseDown (const juce::MouseEvent& e) override { if (auto* p = getParentComponent()) p->grabKeyboardFocus(); play (noteAt (e.position)); }
    void mouseDrag (const juce::MouseEvent& e) override { play (noteAt (e.position)); }
    void mouseUp (const juce::MouseEvent&) override { play (-1); }
    void play (int n)
    {
        if (n == current) return;
        const int old = current;
        current = n;
        if (n >= 0) proc.keyboard.noteOn (1, n, 0.8f);
        if (old >= 0) proc.keyboard.noteOff (1, old, 0.0f);
        repaint();
    }
    void refresh()
    {
        juce::uint32 m = 0;
        for (int n = kFirst; n <= kLast; ++n) if (proc.keyboard.isNoteOnForChannels (0xffff, n)) m |= 1u << (n - kFirst);
        if (m != shown) { shown = m; repaint(); }
    }
private:
    Xs01Processor& proc;
    int current = -1;
    juce::uint32 shown = 0;
};

//============================================================================== editor
Xs01Editor::Xs01Editor (Xs01Processor& p) : juce::AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);
    setWantsKeyboardFocus (true);
    setOpaque (true);

    const float y = 152, h = 128, w = 50;
    addFader ("lfoSpeed", { 202, y, w, h }, "SPEED", 2);
    addFader ("lfoPitch", { 264, y, w, h }, "PITCH", 2);
    addFader ("lfoVcf", { 326, y, w, h }, "VCF", 2);
    addSwitch ("glissOn", { 408, y + 36, 24, 50 }, "ON", "OFF", "GLISS", 0);
    addFader ("gliss", { 446, y, w, h }, "TIME", 0);
    addFader ("tune", { 508, y, w, h }, "PITCH", 0);
    addFader ("feet", { 570, y, w, h }, "FEET", 0);
    addFader ("wave", { 642, y, w, h }, "WAVE", 0);
    addFader ("cutoff", { 718, y, w, h }, "CUTOFF", 1);
    addFader ("reso", { 780, y, w, h }, "RESO", 1);
    addFader ("vcfEg", { 842, y, w, h }, "EG DEPTH", 1);
    addFader ("vcaEg", { 916, y, w, h }, "EG DEPTH", 1);
    addFader ("attack", { 990, y, w, h }, "A", 2);
    addFader ("decay", { 1046, y, w, h }, "D", 2);
    addFader ("sustain", { 1102, y, w, h }, "S", 2);
    addFader ("release", { 1158, y, w, h }, "R", 2);
    addSwitch ("brVcf", { 1232, y + 36, 22, 50 }, "ON", "OFF", "VCF", 0);
    addSwitch ("brVca", { 1266, y + 36, 22, 50 }, "ON", "OFF", "VCA", 0);
    addSwitch ("brPitch", { 1300, y + 36, 22, 50 }, "ON", "OFF", "PITCH", 0);
    addSwitch ("modDest", { 66, 258, 22, 36 }, "VCF", "VCO", {}, 0);
    addFader ("volume", { 128, y, w, h }, "VOLUME", 0);
    // barra superior
    addSwitch ("mode", { 676, 10, 20, 36 }, "POLY 4", "MONO", {}, 0);
    addSwitch ("prio", { 768, 10, 20, 36 }, "BAJA", "ULTIMA", {}, 0);
    addSwitch ("slope", { 860, 10, 20, 36 }, "24 dB", "12 dB", {}, 1);
    addSwitch ("speaker", { 952, 10, 20, 36 }, "SPEAKER", "LINE", {}, 0);
    // rack
    addSwitch ("chorus", { 330, 64, 20, 36 }, "ON", "OFF", {}, 2, true);
    addFader ("chorusMix", { 400, 68, 130, 30 }, "MIX", 2, true);
    addSwitch ("delay", { 720, 64, 20, 36 }, "ON", "OFF", {}, 1, true);
    addFader ("delayTime", { 790, 68, 130, 30 }, "TIEMPO", 1, true);
    addFader ("delayFb", { 990, 68, 130, 30 }, "REPES", 1, true);
    addFader ("delayMix", { 1190, 68, 130, 30 }, "MIX", 1, true);

    breath.setSliderStyle (juce::Slider::LinearVertical);
    breath.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    breath.setRange (0, 1);
    breath.setWantsKeyboardFocus (false);
    breath.setTooltip ("Presion del soplido (MIDI CC 2 o aftertouch)");
    breath.onValueChange = [this] { proc.breath = (float) breath.getValue(); };
    addAndMakeVisible (breath);

    bendWheel = std::make_unique<Wheel> (proc.bend, true);
    modWheel = std::make_unique<Wheel> (proc.mod, false);
    keys = std::make_unique<Keys> (proc);
    addAndMakeVisible (*bendWheel);
    addAndMakeVisible (*modWheel);
    addAndMakeVisible (*keys);

    for (auto* b : { &prev, &next, &preset, &rackButton }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (*b); }
    prev.onClick = [this] { proc.loadPreset ((proc.presetIndex() + proc.getNumPrograms() - 1) % proc.getNumPrograms()); };
    next.onClick = [this] { proc.loadPreset ((proc.presetIndex() + 1) % proc.getNumPrograms()); };
    preset.onClick = [this] { presetMenu(); };
    rackButton.setTooltip ("Muestra u oculta el chorus BBD y el eco de cinta");
    rackButton.onClick = [this] { rackOpen = ! rackOpen; updateRack(); };
    rackOpen = juce::SystemStats::getEnvironmentVariable ("XS01_RACK", {}).isNotEmpty();
    updateRack();

    float width = kW;
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        width = juce::jlimit (900.0f, kW * 1.5f, juce::jmin ((float) d->userArea.getWidth() * 0.9f, (float) d->userArea.getHeight() * 0.85f * kW / kH));
    setSize ((int) width, (int) (width * kH / kW));

   #if JucePlugin_Build_Standalone && ! defined (XS01_EMBEDDED)
    // version independiente: todas las entradas MIDI encendidas
    juce::MessageManager::callAsync ([]
    {
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
            for (const auto& d : juce::MidiInput::getAvailableDevices())
                holder->deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
    });
   #endif
    startTimerHz (30);
}

Xs01Editor::~Xs01Editor()
{
    releaseComputerKeys();
    keys->play (-1);
    setLookAndFeel (nullptr);
}

juce::Slider& Xs01Editor::addFader (const char* id, juce::Rectangle<float> r, const juce::String& label, int group, bool rack)
{
    auto* param = proc.apvts.getParameter (id);
    auto s = std::make_unique<juce::Slider> (r.getHeight() > r.getWidth() ? juce::Slider::LinearVertical : juce::Slider::LinearHorizontal, juce::Slider::NoTextBox);
    s->setWantsKeyboardFocus (false);
    s->setPopupDisplayEnabled (true, false, this);
    auto a = std::make_unique<juce::SliderParameterAttachment> (*param, *s);
    s->setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    s->setTooltip (param->getName (40));
    addAndMakeVisible (*s);
    faders.push_back ({ std::move (s), std::move (a), r, label, group, rack });
    return *faders.back().s;
}

void Xs01Editor::addSwitch (const char* id, juce::Rectangle<float> r, const juce::String& top, const juce::String& bottom, const juce::String& label, int group, bool rack)
{
    auto* param = proc.apvts.getParameter (id);
    auto b = std::make_unique<juce::ToggleButton>();
    b->setWantsKeyboardFocus (false);
    b->setTooltip (param->getName (40) + ": " + bottom + " / " + top);
    auto a = std::make_unique<juce::ButtonParameterAttachment> (*param, *b);
    addAndMakeVisible (*b);
    switches.push_back ({ std::move (b), std::move (a), r, top, bottom, label, group, rack });
}

void Xs01Editor::updateRack()
{
    for (auto& f : faders) if (f.rack) f.s->setVisible (rackOpen);
    for (auto& s : switches) if (s.rack) s.b->setVisible (rackOpen);
    rackButton.setToggleState (rackOpen, juce::dontSendNotification);
    repaint();
}

void Xs01Editor::presetMenu()
{
    juce::PopupMenu m;
    for (int b = 0; b < 2; ++b)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < xs01::kBankSize; ++i)
        {
            const int idx = b * xs01::kBankSize + i;
            sub.addItem (idx + 1, xs01::presets()[(size_t) idx].name, true, idx == proc.presetIndex());
        }
        m.addSubMenu (juce::String ("Banco ") + xs01::bankName (b), sub);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&preset),
                     [safe = juce::Component::SafePointer<Xs01Editor> (this)] (int r) { if (safe != nullptr && r > 0) safe->proc.loadPreset (r - 1); });
}

void Xs01Editor::resized()
{
    for (auto& f : faders) f.s->setBounds (S (f.r).toNearestInt());
    for (auto& s : switches) s.b->setBounds (S (s.r).toNearestInt());
    breath.setBounds (S ({ 1330, 152, 50, 128 }).toNearestInt());
    bendWheel->setBounds (S ({ 34, 146, 34, 98 }).toNearestInt());
    modWheel->setBounds (S ({ 82, 146, 34, 98 }).toNearestInt());
    keys->setBounds (S ({ 40, 346, 1320, 246 }).toNearestInt());
    prev.setBounds (S ({ 200, 14, 30, 28 }).toNearestInt());
    preset.setBounds (S ({ 234, 14, 330, 28 }).toNearestInt());
    next.setBounds (S ({ 568, 14, 30, 28 }).toNearestInt());
    rackButton.setBounds (S ({ 1080, 14, 130, 28 }).toNearestInt());

    // carcasa: plastico antracita con textura, enganches de correa y serigrafia fija
    if (getWidth() <= 0) return;
    body = juce::Image (juce::Image::RGB, getWidth(), getHeight(), true);
    juce::Graphics g (body);
    const float s = (float) getWidth() / kW;
    g.fillAll (juce::Colour (0xff101113));
    for (float x : { 0.0f, kW - 14.0f })       // enganches de la correa
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb9bbbf), 0, 292 * s, juce::Colour (0xff55575b), 0, 332 * s, false));
        g.fillRoundedRectangle (S ({ x, 292, 14, 40 }), 4 * s);
        g.setColour (juce::Colour (0xff1a1b1d));
        g.fillEllipse (S ({ x + 3, 308, 8, 8 }));
    }
    auto shell = S ({ 9, 3, kW - 18, kH - 6 });
    g.setGradientFill (juce::ColourGradient (kBody.brighter (0.12f), 0, 0, kBody.darker (0.35f), 0, (float) getHeight(), false));
    g.fillRoundedRectangle (shell, 20 * s);
    {
        juce::Graphics::ScopedSaveState save (g);
        juce::Path clip;
        clip.addRoundedRectangle (shell, 20 * s);
        g.reduceClipRegion (clip);
        juce::Random rnd (1982);
        const int dots = getWidth() * getHeight() / 22;
        for (int i = 0; i < dots; ++i)
        {
            g.setColour (rnd.nextBool() ? juce::Colours::white.withAlpha (0.035f) : juce::Colours::black.withAlpha (0.10f));
            g.fillRect (rnd.nextInt (getWidth()), rnd.nextInt (getHeight()), 1 + rnd.nextInt (2), 1);
        }
    }
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.drawRoundedRectangle (shell.reduced (1), 20 * s, 1.2f * s);
    // cama del teclado
    g.setColour (juce::Colour (0xff060607));
    g.fillRoundedRectangle (S ({ 34, 338, 1332, 260 }), 5 * s);
    // secciones y diagrama de senal
    for (auto& sec : kSections)
    {
        const auto c = groupColour (sec.group);
        g.setColour (c);
        g.fillRect (S ({ sec.x0, 122, sec.x1 - sec.x0, 2.5f }));
        g.setFont (font (14 * s));
        g.drawText (sec.title, S ({ sec.x0, 126, sec.x1 - sec.x0, 18 }), juce::Justification::centred);
    }
    auto arrow = [&] (float x0, float x1, float yy, juce::Colour c)
    {
        g.setColour (c);
        g.drawArrow ({ x0 * s, yy * s, x1 * s, yy * s }, 1.6f * s, 7 * s, 7 * s);
    };
    // camino del sonido: VCO > VCF > VCA > salida; el LFO y la EG llegan por debajo
    g.setFont (font (10.5f * s));
    auto box = [&] (float x, float wd, const char* t, juce::Colour c)
    {
        g.setColour (c);
        g.drawRoundedRectangle (S ({ x, 307, wd, 17 }), 2 * s, 1.2f * s);
        g.drawText (t, S ({ x, 307, wd, 17 }), juce::Justification::centred);
    };
    box (262, 54, "LFO", kCyan);   arrow (316, 512, 315.5f, kCyan);
    box (512, 66, "VCO", kWhite);  arrow (578, 772, 315.5f, kWhite);
    box (772, 66, "VCF", kOrange); arrow (838, 908, 315.5f, kWhite);
    box (908, 66, "VCA", kOrange); arrow (1066, 974, 315.5f, kCyan);
    box (1066, 66, "EG", kCyan);
    box (1270, 74, "BREATH", kWhite); arrow (1270, 1132, 315.5f, kWhite);
}

void Xs01Editor::paint (juce::Graphics& g)
{
    const float s = (float) getWidth() / kW;
    g.drawImageAt (body, 0, 0);
    // marca
    g.setColour (kWhite);
    g.setFont (juce::Font (juce::FontOptions (34 * s, juce::Font::bold | juce::Font::italic)));
    g.drawText ("XS-01", S ({ 34, 8, 150, 40 }), juce::Justification::centredLeft);

    // LED de encendido
    const bool on = proc.powered();
    const auto led = S ({ 1340, 22, 12, 12 });
    if (on)
    {
        const auto halo = led.expanded (10 * s);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xaaff2a1a), led.getCentreX(), led.getCentreY(), juce::Colour (0x00ff2a1a), halo.getRight(), led.getCentreY(), true));
        g.fillEllipse (halo);
    }
    g.setColour (on ? juce::Colour (0xffff3b28) : juce::Colour (0xff4a1410));
    g.fillEllipse (led);
    if (on) { g.setColour (juce::Colours::white.withAlpha (0.8f)); g.fillEllipse (led.withSizeKeepingCentre (4 * s, 4 * s).translated (-1.5f * s, -1.5f * s)); }
    g.setColour (kWhite.withAlpha (0.8f));
    g.setFont (font (11 * s));
    g.drawText ("POWER", S ({ 1270, 20, 62, 16 }), juce::Justification::centredRight);

    // banda central: rack abierto, o altavoz y subtitulo
    if (rackOpen)
    {
        g.setColour (juce::Colour (0xff1b1c1e));
        g.fillRoundedRectangle (S ({ 200, 58, 1180, 50 }), 5 * s);
        g.setFont (font (14 * s));
        g.setColour (kCyan);
        g.drawText ("CHORUS BBD", S ({ 212, 74, 110, 18 }), juce::Justification::centredLeft);
        g.setColour (kOrange);
        g.drawText ("TAPE DELAY", S ({ 602, 74, 110, 18 }), juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (kWhite.withAlpha (0.75f));
        g.setFont (font (12.5f * s, false));
        g.drawText ("SINTETIZADOR ANALOGICO CON CONTROL DE SOPLIDO", S ({ 202, 72, 420, 18 }), juce::Justification::centredLeft);
        g.drawText ("XStudio Suite", S ({ 1240, 72, 142, 18 }), juce::Justification::centredRight);
        g.setColour (juce::Colours::black.withAlpha (0.55f));      // rejilla del altavoz
        for (int c = 0; c < 44; ++c) for (int r = 0; r < 4; ++r) g.fillRoundedRectangle (S ({ 700.0f + (float) c * 11.0f, 62.0f + (float) r * 11.0f, 7, 6 }), 2 * s);
    }

    // rotulos de los mandos
    g.setColour (kWhite);
    for (auto& f : faders)
    {
        if (f.rack && ! rackOpen) continue;
        g.setColour (groupColour (f.group));
        g.setFont (font (11 * s));
        if (f.rack) g.drawText (f.label, S ({ f.r.getRight() + 2, f.r.getY(), 58, 30 }), juce::Justification::centredLeft);
        else g.drawFittedText (f.label, S ({ f.r.getX() - 8, 282, f.r.getWidth() + 16, 16 }).toNearestInt(), juce::Justification::centred, 1);
    }
    for (auto& w : switches)
    {
        if (w.rack && ! rackOpen) continue;
        const bool panel = w.label.isNotEmpty();
        const bool state = w.b->getToggleState();
        auto col = [&] (bool active) { return kWhite.withAlpha (active ? 1.0f : 0.5f); };
        g.setFont (font (10 * s));
        if (panel)
        {
            const float cx = w.r.getCentreX();
            g.setColour (col (state));    g.drawText (w.top, S ({ cx - 22, w.r.getY() - 14, 44, 13 }), juce::Justification::centred);
            g.setColour (col (! state));  g.drawText (w.bottom, S ({ cx - 22, w.r.getBottom() + 1, 44, 13 }), juce::Justification::centred);
            g.setColour (kWhite);         g.setFont (font (11 * s));
            g.drawText (w.label, S ({ cx - 24, 282, 48, 16 }), juce::Justification::centred);
        }
        else
        {
            g.setColour (col (state));    g.drawText (w.top, S ({ w.r.getRight() + 4, w.r.getY(), 62, w.r.getHeight() / 2 }), juce::Justification::centredLeft);
            g.setColour (col (! state));  g.drawText (w.bottom, S ({ w.r.getRight() + 4, w.r.getCentreY(), 62, w.r.getHeight() / 2 }), juce::Justification::centredLeft);
        }
    }
    g.setColour (kWhite);
    g.setFont (font (11 * s));
    g.drawText ("PRESSURE", S ({ 1322, 282, 66, 16 }), juce::Justification::centred);
    g.drawText ("BEND", S ({ 26, 128, 50, 14 }), juce::Justification::centred);
    g.drawText ("MOD", S ({ 74, 128, 50, 14 }), juce::Justification::centred);
    // posiciones de FEET y WAVE junto a su mando
    static const char* feet[5] = { "32'", "16'", "8'", "4'", "WN" };
    for (int i = 0; i < 5; ++i)
    {
        for (auto& f : faders)
        {
            if (f.label != "FEET" && f.label != "WAVE") continue;
            const auto b = f.s->getBounds().toFloat();
            const float y = b.getY() + (float) f.s->getPositionOfValue (i);
            const bool sel = juce::roundToInt (f.s->getValue()) == i;
            const auto c = sel ? kOrange : kWhite.withAlpha (0.75f);
            g.setColour (c);
            if (f.label == "FEET") { g.setFont (font (10 * s)); g.drawText (feet[i], juce::Rectangle<float> (b.getRight() - 9 * s, y - 7 * s, 24 * s, 14 * s), juce::Justification::centredLeft); continue; }
            // dibujitos de las ondas, a la izquierda
            const float x0 = b.getX() - 9 * s, ww = 15 * s, hh = 9 * s, t = y - hh / 2;
            juce::Path p;
            if (i == 0) { p.startNewSubPath (x0, t + hh); p.lineTo (x0 + ww / 2, t); p.lineTo (x0 + ww, t + hh); }
            else if (i == 1) { p.startNewSubPath (x0, t + hh); p.lineTo (x0 + ww, t); p.lineTo (x0 + ww, t + hh); }
            else
            {
                const float d = i == 2 ? 0.5f : i == 3 ? 0.22f : 0.7f;
                p.startNewSubPath (x0, t + hh); p.lineTo (x0, t); p.lineTo (x0 + ww * d, t); p.lineTo (x0 + ww * d, t + hh); p.lineTo (x0 + ww, t + hh);
                if (i == 4) { p.startNewSubPath (x0 + ww * 0.4f, t); p.lineTo (x0 + ww * 0.4f, t + hh); }
            }
            g.strokePath (p, juce::PathStrokeType (1.4f * s));
        }
    }
    if (! on)
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (getLocalBounds());
    }
}

void Xs01Editor::releaseComputerKeys()
{
    for (int n : held) proc.keyboard.noteOff (1, n, 0.0f);
    held.clear();
}

bool Xs01Editor::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isAnyModifierKeyDown()) return false;
    const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (c == 'z' || c == 'x') { releaseComputerKeys(); octave = juce::jlimit (-2, 2, octave + (c == 'x' ? 1 : -1)); return true; }
    return c != 0 && juce::String ("awsedftgyhujkolp").containsChar (c);      // las notas las toca keyStateChanged
}

bool Xs01Editor::keyStateChanged (bool)
{
    static const char* row = "awsedftgyhujkolp";
    if (juce::ModifierKeys::currentModifiers.isCommandDown()) return false;
    bool used = false;
    for (int i = 0; row[i] != 0; ++i)
    {
        const int n = 48 + octave * 12 + i;
        const bool down = juce::KeyPress::isKeyCurrentlyDown (row[i]), was = held.count (n) > 0;
        if (down == was) continue;
        used = true;
        if (down) { held.insert (n); proc.keyboard.noteOn (1, n, 0.8f); }
        else { held.erase (n); proc.keyboard.noteOff (1, n, 0.0f); }
    }
    return used;
}

void Xs01Editor::timerCallback()
{
    keys->refresh();
    bendWheel->refresh();
    modWheel->refresh();
    if (! breath.isMouseButtonDown()) breath.setValue (proc.breath.load(), juce::dontSendNotification);
    bool dirty = false;
    if (shownPreset != proc.presetIndex()) { shownPreset = proc.presetIndex(); preset.setButtonText (proc.getProgramName (shownPreset)); }
    if (shownPower != proc.powered()) { shownPower = proc.powered(); dirty = true; }
    // los rotulos marcan la posicion de los interruptores, FEET y WAVE
    juce::String now;
    for (auto& w : switches) now << (w.b->getToggleState() ? '1' : '0');
    for (auto& f : faders) if (f.label == "FEET" || f.label == "WAVE") now << juce::roundToInt (f.s->getValue());
    if (now != shownState) { shownState = now; dirty = true; }
    if (dirty) repaint();
}

//==============================================================================
juce::AudioProcessorEditor* makeXs01Editor (Xs01Processor& proc)
{
    auto* photo = makeXs01Photo (proc); juce::AudioProcessorEditor* panel = photo; if (panel == nullptr) panel = new Xs01Editor (proc);      // con la foto del usuario si esta; si no, el panel dibujado
    auto* ed = new xstudio::BridgedEditor (proc, panel, photo != nullptr ? photo->aspect() : Xs01Editor::kW / Xs01Editor::kH, "XS-01", kOrange);
    auto& bar = ed->getBar();
    auto* p = &proc;
    bar.isOn = [p] { return p->powered(); };
    bar.setOn = [p, panel] (bool on) { p->setPowered (on); panel->repaint(); };
    bar.statusText = [p]() -> juce::String
    {
        if (! p->powered()) return "Apagada: pulsa el boton de encendido";
        if (p->apvts.getRawParameterValue ("brVca")->load() > 0.5f && p->breath.load() < 0.01f)
            return "BREATH > VCA encendido: no suena hasta que soples (CC 2, aftertouch o el mando PRESSURE)";
        return p->getProgramName (p->presetIndex());
    };
    xstudio::addCommonItems (bar, proc, proc.recorder, "XS-01", ".xs01");
    bar.add ({ "MIDI...", "Controladores MIDI. Perillas CC 70-77: corte, resonancia, EG, ataque, caida, sostenido, relajacion y velocidad del LFO",
        [] (juce::Component& b)
        {
            juce::AudioDeviceManager* dm = nullptr;
           #if JucePlugin_Build_Standalone && ! defined (XS01_EMBEDDED)
            if (auto* holder = juce::StandalonePluginHolder::getInstance()) dm = &holder->deviceManager;
           #endif
            xstudio::midiDevicesMenu (b, dm, "Dentro de XStudio o de un DAW, el MIDI lo reparte el anfitrion");
        }, {} });
    bar.refresh();
    return ed;
}
