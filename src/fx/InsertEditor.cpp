// Editor con aspecto de equipo real para los inserts nativos: frontal de rack (orejas con tornillos,
// panel con acabado segun el tipo de efecto, serigrafia con el modelo), mandos de verdad, interruptores
// con LED para las opciones de dos estados, selectores para las listas y medidores de entrada / salida.
#include "fx/NativeInsertBase.h"
#include "ui/HardwareLook.h"

namespace syntri::fx
{
using namespace juce;

namespace
{
    hw::Skin skinForCategory (const String& category, const String& id, const String& name)
    {
        hw::Skin s;
        s.brand = "XSTUDIO  -  RACK FX";
        s.model = name.upToFirstOccurrenceOf ("(", false, false).trim().toUpperCase();
        s.subtitle = name.fromFirstOccurrenceOf ("(", false, false).upToLastOccurrenceOf (")", false, false);
        s.cheeks = hw::Cheeks::none;
        if (category == "Dinamica")
        {
            // compresores: negro mate con acento ambar (estilo de estudio clasico)
            s.panel = Colour (0xff232426); s.panel2 = Colour (0xff141516); s.silk = Colour (0xffe9e3d2); s.accent = Colour (0xffffb347);
            s.knob = id == "opto3a" ? hw::KnobStyle::chickenHead : hw::KnobStyle::blackSkirt; s.finish = hw::PanelFinish::darkMetal;
            if (id == "opto3a") { s.panel = Colour (0xff9fa6ad); s.panel2 = Colour (0xff7f868d); s.silk = Colour (0xff15181c); s.accent = Colour (0xffd8462b); s.finish = hw::PanelFinish::brushedMetal; }
        }
        else if (category == "Ecualizador")
        {
            // EQ: azul gris con tapas de colores
            s.panel = Colour (0xff3c4a5c); s.panel2 = Colour (0xff27313d); s.silk = Colour (0xffeef2f7); s.accent = Colour (0xff6fc3ff);
            s.knob = hw::KnobStyle::colouredCap; s.knobCap = Colour (0xff6fa8dc); s.finish = hw::PanelFinish::paint;
        }
        else if (category == "Espacio")
        {
            // reverb / delay: azul noche con pantalla
            s.panel = Colour (0xff1b2433); s.panel2 = Colour (0xff101722); s.silk = Colour (0xffd8e4f5); s.accent = Colour (0xff4fd1ff);
            s.knob = hw::KnobStyle::silverCap; s.finish = hw::PanelFinish::darkMetal;
        }
        else if (category == "Modulacion")
        {
            s.panel = Colour (0xff3b2a4d); s.panel2 = Colour (0xff251a31); s.silk = Colour (0xffefe6fa); s.accent = Colour (0xffc792ea);
            s.knob = hw::KnobStyle::silverCap; s.finish = hw::PanelFinish::paint;
        }
        else if (category == "Filtro")
        {
            s.panel = Colour (0xffd36b2a); s.panel2 = Colour (0xffa94f19); s.silk = Colour (0xff1c140e); s.accent = Colour (0xff1c140e);
            s.knob = hw::KnobStyle::blackSkirt; s.finish = hw::PanelFinish::paint;
        }
        else
        {
            // saturacion, cinta, previo, lo-fi: crema vintage
            s.panel = Colour (0xffd8cdb4); s.panel2 = Colour (0xffbfb294); s.silk = Colour (0xff2a1f14); s.accent = Colour (0xffb5482a);
            s.knob = hw::KnobStyle::chickenHead; s.finish = hw::PanelFinish::paint;
        }
        return s;
    }
}

/** Frontal de rack para un insert nativo. */
class HardwareInsertEditor : public AudioProcessorEditor, private Timer
{
public:
    explicit HardwareInsertEditor (NativeInsert& p) : AudioProcessorEditor (p), proc (p)
    {
        skin = skinForCategory (p.getCategory(), p.getInsertId(), p.getName());
        look = std::make_unique<hw::Look> (skin);
        setLookAndFeel (look.get());
        for (auto* ap : p.getParameters())
        {
            auto* hp = dynamic_cast<NParam*> (ap);
            if (hp == nullptr) continue;
            Ctl c; c.p = hp;
            const auto choices = hp->getAllValueStrings();
            if (choices.size() == 2 && (choices[0].containsIgnoreCase ("off") || choices[0].containsIgnoreCase ("no") || choices[1].containsIgnoreCase ("on")))
            {
                c.button = std::make_unique<TextButton> (hp->getName (24).toUpperCase());
                hw::makeLedSwitch (*c.button);
                c.button->setToggleState (hp->getValue() > 0.5f, dontSendNotification);
                c.button->onClick = [hp, b = c.button.get()] { hp->setValueNotifyingHost (b->getToggleState() ? 1.0f : 0.0f); };
                addAndMakeVisible (*c.button);
            }
            else if (choices.size() > 1)
            {
                c.combo = std::make_unique<ComboBox>();
                c.combo->addItemList (choices, 1);
                c.combo->setSelectedItemIndex (roundToInt (hp->getValue() * (choices.size() - 1)), dontSendNotification);
                c.combo->onChange = [hp, cb = c.combo.get(), n = choices.size()] { hp->setValueNotifyingHost ((float) cb->getSelectedItemIndex() / (float) jmax (1, n - 1)); };
                addAndMakeVisible (*c.combo);
            }
            else
            {
                c.slider = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
                c.slider->setRange (0.0, 1.0, 0.0);
                c.slider->setValue (hp->getValue(), dontSendNotification);
                c.slider->setDoubleClickReturnValue (true, hp->getDefaultValue());
                c.slider->textFromValueFunction = [hp] (double v) { const auto u = hp->getLabel(); return hp->getText ((float) v, 16) + (u.isNotEmpty() ? " " + u : String()); };
                c.slider->valueFromTextFunction = [hp] (const String& t) { return (double) hp->getValueForText (t); };
                c.slider->onValueChange = [hp, s = c.slider.get()] { hp->setValueNotifyingHost ((float) s->getValue()); };
                c.slider->onDragStart = [hp] { hp->beginChangeGesture(); };
                c.slider->onDragEnd = [hp] { hp->endChangeGesture(); };
                c.slider->setTextBoxStyle (Slider::TextBoxBelow, false, 74, 16);
                c.slider->updateText();
                addAndMakeVisible (*c.slider);
            }
            c.label = hp->getName (40);
            ctls.push_back (std::move (c));
        }
        int knobs = 0, others = 0;
        for (auto& c : ctls) (c.slider ? knobs : others)++;
        cols = jlimit (3, 7, (int) std::ceil (std::sqrt ((double) knobs * 1.8)));
        knobRows = (knobs + cols - 1) / cols;
        otherRows = (others + 3) / 4;
        setSize (jmax (520, 2 * ear + 30 + cols * cellW + meterW), top + knobRows * cellH + otherRows * 44 + 48);
        startTimerHz (30);
    }
    ~HardwareInsertEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds();
        // orejas del rack con tornillos
        g.setGradientFill (ColourGradient::horizontal (Colour (0xff4a4d52), 0, Colour (0xff2b2d31), (float) ear));
        g.fillRect (r.removeFromLeft (ear));
        g.setGradientFill (ColourGradient::horizontal (Colour (0xff2b2d31), (float) getWidth() - ear, Colour (0xff4a4d52), (float) getWidth()));
        g.fillRect (r.removeFromRight (ear));
        for (float y : { 22.0f, (float) getHeight() - 22.0f })
        {
            hw::drawScrew (g, { ear * 0.5f, y }, 5.5f);
            hw::drawScrew (g, { getWidth() - ear * 0.5f, y }, 5.5f);
        }
        hw::drawPanel (g, r, skin);
        // serigrafia: modelo, subtitulo y marca
        hw::drawLogo (g, r.withHeight (top - 14).reduced (16, 8).withTrimmedRight (110), skin);
        // LED de encendido
        auto led = Rectangle<float> ((float) r.getRight() - 30, 18, 10, 10);
        g.setColour (skin.accent.withAlpha (0.35f)); g.fillEllipse (led.expanded (4));
        g.setColour (skin.accent); g.fillEllipse (led);
        g.setColour (skin.silk.withAlpha (0.7f)); g.setFont (FontOptions (9.0f, Font::bold));
        g.drawText ("POWER", (int) led.getX() - 60, (int) led.getY() - 1, 54, 12, Justification::centredRight);
        g.setColour (skin.sectionLine.withAlpha (0.5f));
        g.drawHorizontalLine (top - 8, (float) r.getX() + 12, (float) r.getRight() - 12);
        // rotulos de los mandos
        g.setFont (FontOptions (9.5f, Font::bold));
        for (auto& c : ctls)
        {
            if (c.slider == nullptr && c.combo == nullptr) continue;
            const auto b = c.slider != nullptr ? c.slider->getBounds() : c.combo->getBounds();
            g.setColour (skin.silk);
            // "Graves: frecuencia" -> dos lineas cortas
            auto txt = c.label.toUpperCase().replace (": ", "\n");
            g.drawFittedText (txt, b.getX() - 6, b.getY() - 26, b.getWidth() + 12, 24, Justification::centredBottom, 2, 0.8f);
        }
        // medidores de entrada y salida
        auto m = meterArea();
        g.setColour (skin.silk); g.setFont (FontOptions (9.0f, Font::bold));
        g.drawText ("IN", m.getX(), m.getY() - 14, 18, 12, Justification::centred);
        g.drawText ("OUT", m.getX() + 20, m.getY() - 14, 24, 12, Justification::centred);
        auto toN = [] (float v) { return jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 63.0f); };
        hw::drawLedMeter (g, { m.getX() + 3, m.getY(), 12, m.getHeight() }, toN (inLvl), toN (inHold));
        hw::drawLedMeter (g, { m.getX() + 25, m.getY(), 12, m.getHeight() }, toN (outLvl), toN (outHold));
    }

    void resized() override
    {
        int k = 0, o = 0;
        const int x0 = ear + 16;
        for (auto& c : ctls)
        {
            if (c.slider != nullptr)
            {
                const int row = k / cols, col = k % cols;
                c.slider->setBounds (x0 + col * cellW + (cellW - 74) / 2, top + 24 + row * cellH, 74, cellH - 28);
                ++k;
            }
            else
            {
                const int row = o / 4, col = o % 4;
                const int w = (getWidth() - 2 * ear - 32 - meterW) / 4;
                auto b = Rectangle<int> (x0 + col * w, top + knobRows * cellH + 30 + row * 44, w - 10, 24);
                if (c.button) c.button->setBounds (b);
                if (c.combo) c.combo->setBounds (b);
                ++o;
            }
        }
    }

private:
    struct Ctl
    {
        NParam* p = nullptr;
        String label;
        std::unique_ptr<Slider> slider;
        std::unique_ptr<TextButton> button;
        std::unique_ptr<ComboBox> combo;
    };
    NativeInsert& proc;
    hw::Skin skin;
    std::unique_ptr<hw::Look> look;
    std::vector<Ctl> ctls;
    int cols = 4, knobRows = 1, otherRows = 0;
    static constexpr int ear = 26, top = 78, cellW = 86, cellH = 112, meterW = 64;
    float inLvl = 0, outLvl = 0, inHold = 0, outHold = 0;

    Rectangle<int> meterArea() const { return { getWidth() - ear - meterW + 8, top + 14, 44, jmax (60, getHeight() - top - 48) }; }

    void timerCallback() override
    {
        // la automatizacion y los presets mueven los mandos
        for (auto& c : ctls)
        {
            const float v = c.p->getValue();
            if (c.slider && ! c.slider->isMouseButtonDown() && std::abs (c.slider->getValue() - v) > 1e-5) c.slider->setValue (v, dontSendNotification);
            if (c.button && c.button->getToggleState() != (v > 0.5f)) c.button->setToggleState (v > 0.5f, dontSendNotification);
            if (c.combo)
            {
                const int n = c.combo->getNumItems(), idx = roundToInt (v * jmax (1, n - 1));
                if (c.combo->getSelectedItemIndex() != idx) c.combo->setSelectedItemIndex (idx, dontSendNotification);
            }
        }
        const float i = proc.inPeak.exchange (0.0f), o = proc.outPeak.exchange (0.0f);
        inLvl = jmax (i, inLvl * 0.85f); outLvl = jmax (o, outLvl * 0.85f);
        inHold = i >= inHold ? i : inHold * 0.985f; outHold = o >= outHold ? o : outHold * 0.985f;
        repaint (meterArea().expanded (4, 18));
    }
};

AudioProcessorEditor* NativeInsert::createEditor() { return new HardwareInsertEditor (*this); }
}
