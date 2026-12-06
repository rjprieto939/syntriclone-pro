#pragma once
#include <JuceHeader.h>
#include <functional>

/* Controles de la consola analogica RETRACKER, dibujados igual que en Retracker v1.3.0
   (perillas con faldon y tapa de color, interruptores iluminados, faders de recorrido largo con
   escala serigrafiada, medidores LED de 24 segmentos y VU de aguja con esfera ambar). */
namespace syntri::rtui
{
    juce::Font uiFont (float px, bool bold = true);         // "Segoe UI"
    juce::Font monoFont (float px, bool bold = false);      // "Consolas"
    juce::Font scribFont (float px);                        // "Segoe Print" (rotulador)
    juce::String fmtDb (float v);
    juce::String fmtHz (float v);
    juce::String fmtPan (float v);
    float dbToPos (float db);
    float posToDb (float p);

    /** Perilla: arrastrar arriba/abajo (Mayus = fino), rueda, doble clic = valor por defecto. */
    class Knob : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        struct Spec
        {
            juce::String label; float min = 0, max = 1, def = 0; bool log = false, center = false;
            juce::Colour color { 0xffc9ccd2 }; std::function<juce::String (float)> fmt; juce::String tip;
        };
        Knob (Spec, float value, std::function<void (float)> onChange);
        void setValue (float v, bool notify = false);
        float getValue() const;
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        static constexpr int W = 40, H = 48;
        std::function<void()> onDragStart, onDragEnd;
    private:
        Spec spec; float n = 0, n0 = 0; int y0 = 0;
        std::function<void (float)> changed;
        float toN (float v) const; float fromN (float v) const;
        void setN (float nn);
    };

    /** Interruptor (sw): estilos "pad", "lit", "bus", "mute", "solo", "pfl", "plain". */
    class Switch : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Switch (juce::String text, juce::String style, bool on, std::function<bool()> onClick, float fontPx = 8.5f);
        void setOn (bool b) { if (b != on) { on = b; repaint(); } }
        bool isOn() const { return on; }
        void setText (const juce::String& t) { text = t; repaint(); }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        std::function<void()> onPress, onRelease;   // para botones que se mantienen (CORTAR ECO, throws)
        bool enabled = true;
    private:
        juce::String text, style; bool on = false, down = false; float font;
        std::function<bool()> click;
    };

    /** Selector pequeno (csel) con menu emergente. */
    class Select : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Select (juce::StringArray items, juce::StringArray values, juce::String current, std::function<void (const juce::String&)> onChange, bool wide = false);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void setLit (std::function<bool (const juce::String&)> f) { lit = std::move (f); repaint(); }
    private:
        juce::StringArray items, values; juce::String cur; bool wide;
        std::function<void (const juce::String&)> changed;
        std::function<bool (const juce::String&)> lit;
    };

    /** Fader de recorrido largo (escala de Retracker: +10 ... -60). */
    class Fader : public juce::Component
    {
    public:
        Fader (float db, juce::Colour line, std::function<void (float)> onChange, juce::Colour cap = juce::Colour (0xfff4f1e6));
        void setDb (float d) { db = d; repaint(); }
        float getDb() const { return db; }
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        std::function<void()> onDragStart, onDragEnd;
        bool redCap = false;
    private:
        float db; juce::Colour line, cap; bool onCap = false; float startPos = 0; int startY = 0;
        std::function<void (float)> changed;
        float posFromY (int y) const;
    };

    class Scale : public juce::Component
    {
    public:
        void paint (juce::Graphics&) override;
    };

    /** Medidor LED de 24 segmentos con retencion del pico. */
    class Led : public juce::Component
    {
    public:
        void push (float peak);     // llamado desde el temporizador de la interfaz
        void paint (juce::Graphics&) override;
    private:
        float level = 0, hold = 0; int lastKey = -1;
    };

    /** VU de aguja (0 VU = -18 dBFS RMS) con esfera retroiluminada. */
    class Vu : public juce::Component
    {
    public:
        void push (float rms, float peak, float peakOn = 0.7f);
        void paint (juce::Graphics&) override;
        bool peakLit = false;
    private:
        float vu = -40; juce::Image face;
    };

    /** Led redondo (OL, puerta, PFL). */
    class Dot : public juce::Component
    {
    public:
        enum Kind { ol, gate, pfl } kind;
        explicit Dot (Kind k) : kind (k) {}
        int state = 0;   // 0 apagado, 1 encendido (gate: 1 abierta, 2 cerrada)
        void set (int s) { if (s != state) { state = s; repaint(); } }
        void paint (juce::Graphics&) override;
    };

    /** Rotulo de seccion (sect) con linea en relieve. */
    class Sect : public juce::Component
    {
    public:
        explicit Sect (juce::String t) : text (std::move (t)) {}
        void paint (juce::Graphics&) override;
        juce::String text;
        int textRight = 0;   // a la derecha del texto se colocan el boton IN / led
    };

    /** Tira de cinta (scribble strip) con el nombre del canal. */
    class Scribble : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Scribble (juce::String t, juce::Colour c, bool mono) : text (std::move (t)), color (c), monoStyle (mono) {}
        void paint (juce::Graphics&) override;
        juce::String text; juce::Colour color; bool monoStyle;
    };

    /** Casillas de inserts (2 lineas + "mas"). */
    class InsertSlots : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        struct Line { juce::String text; int state; };   // 0 vacio, 1 activo, 2 bypass
        std::vector<Line> lines; juce::String more;
        std::function<void()> onClick;
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
        void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
        void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    private:
        bool hover = false;
    };

    /** Valor del fader (fdb). */
    class DbBox : public juce::Component
    {
    public:
        juce::String text;
        void paint (juce::Graphics&) override;
    };

    /** Numero de canal (num) / placa. */
    class NumPlate : public juce::Component
    {
    public:
        NumPlate (juce::String t, juce::Colour bg, juce::Colour fg, float spacing = 0) : text (std::move (t)), bg (bg), fg (fg), spacing (spacing) {}
        void paint (juce::Graphics&) override;
        juce::String text; juce::Colour bg, fg; float spacing;
    };

    class Label2 : public juce::Component
    {
    public:
        Label2 (juce::String t, juce::Font f, juce::Colour c, float spacing = 0) : text (std::move (t)), font (f), colour (c), spacing (spacing) {}
        void paint (juce::Graphics& g) override;
        juce::String text; juce::Font font; juce::Colour colour; float spacing;
    };

    void drawSpacedText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Font, float spacing, juce::Justification);
}
