#pragma once
#include <JuceHeader.h>

/** Aspecto de equipo real para sintes, cajas de ritmos y mezcladoras: mandos con faldon moleteado
    y tapa metalica, faders con ranura, escala serigrafiada y tapa cromada con estrias, pulsadores con
    LED, pantallas LCD/VFD/LED con brillo, paneles con textura (metal cepillado, pintura, plastico),
    laterales de madera, tornillos y serigrafias. Cada maquina usa su propia "piel" (colores y estilo). */
namespace syntri::hw
{
    enum class KnobStyle { blackSkirt, silverCap, colouredCap, chickenHead, smallBlack };
    enum class DisplayType { lcdGreen, lcdAmber, vfdBlue, ledRed, lcdGrey, lcdBlue };
    enum class PanelFinish { brushedMetal, paint, plastic, darkMetal };
    enum class Cheeks { wood, metal, none };

    struct Skin
    {
        juce::String brand, model, subtitle;   // logo serigrafiado
        juce::Colour panel { 0xff2a2a2c }, panel2 { 0xff1b1b1d }, silk { 0xffe9e5da }, accent { 0xffe0a030 }, sectionLine { 0xff8a8a8a };
        juce::Colour knobCap { 0xffd8d8d8 }, led { 0xffff3b2f }, faderCap { 0xffd0d0d0 };
        KnobStyle knob = KnobStyle::blackSkirt;
        DisplayType display = DisplayType::lcdGreen;
        PanelFinish finish = PanelFinish::paint;
        Cheeks cheeks = Cheeks::wood;
        bool stripe = false;                    // franja de color bajo el logo
    };

    /** Piel para un tipo de instrumento nativo ("bass303", "fm4", "ws", "la", "cs01", "dm808"...). */
    Skin skinFor (const juce::String& typeId);

    // ---- dibujo de piezas (para usarlas en paint de cualquier panel)
    void drawPanel (juce::Graphics&, juce::Rectangle<int>, const Skin&);
    void drawCheek (juce::Graphics&, juce::Rectangle<int>, Cheeks, const Skin&);
    void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius = 5.0f);
    void drawSection (juce::Graphics&, juce::Rectangle<int>, const juce::String& title, const Skin&);
    void drawDisplay (juce::Graphics&, juce::Rectangle<int>, DisplayType, const juce::String& line1, const juce::String& line2 = {});
    void drawLogo (juce::Graphics&, juce::Rectangle<int>, const Skin&);
    void drawLedMeter (juce::Graphics&, juce::Rectangle<int>, float level, float hold, bool vertical = true);
    juce::Colour displayBack (DisplayType);
    juce::Colour displayInk (DisplayType);

    /** LookAndFeel que dibuja mandos, faders, botones y desplegables como hardware segun la piel. */
    class Look : public juce::LookAndFeel_V4
    {
    public:
        explicit Look (Skin s = {});
        Skin skin;
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
        int getSliderThumbRadius (juce::Slider&) override { return 10; }
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
        void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
        juce::Font getComboBoxFont (juce::ComboBox&) override;
        void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
        juce::Label* createSliderTextBox (juce::Slider&) override;
    };

    /** Marca un boton como interruptor con LED (se dibuja con el LED encima). */
    inline void makeLedSwitch (juce::Button& b) { b.getProperties().set ("hwLed", true); b.setClickingTogglesState (true); }
}
