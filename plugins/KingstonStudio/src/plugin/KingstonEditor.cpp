#include "plugin/KingstonEditor.h"
#include "plugin/KingstonSkin.h"
#include "plugin/Kits.h"
#include "../../../common/PadLibrary.h"
#include "KingstonData.h"

#if JucePlugin_Build_Standalone && ! defined (KINGSTON_EMBEDDED)
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif
#include <cmath>

using namespace kingston;
using juce::Colour; using juce::Graphics; using juce::Rectangle; using juce::String; using juce::Justification;
using RectF = Rectangle<float>;

namespace
{
    const Colour kCream (0xffe9dcbf), kRed (0xffff4534), kAmber (0xffffa52a), kGreen (0xff45e06a), kLcd (0xff43c8bd), kInk (0xff06302f), kDim (0xffa39b88);
    juce::Font font (float h, bool bold = true) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
    juce::Font face (float h) { static const auto t = juce::Typeface::createSystemTypefaceFor (KingstonData::RobotoCondensedSemiBold_ttf, KingstonData::RobotoCondensedSemiBold_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
    juce::Font lcdFont (float h) { static const auto t = juce::Typeface::createSystemTypefaceFor (KingstonData::ShareTechMonoRegular_ttf, KingstonData::ShareTechMonoRegular_ttfSize); return juce::Font (juce::FontOptions (t).withHeight (h)); }
    // piezas sueltas de la foto; (x, y) = centro en unidades del panel. Todo lo de la foto se mide a 3x
    constexpr float S3 = 1.0f / 3.0f; constexpr float PX (float x) { return (x - 42) * S3; } constexpr float PY (float y) { return (y - 186) * S3; }
    const juce::Image& pieces() { static const auto i = juce::ImageCache::getFromMemory (KingstonData::kingston_piezas_png, KingstonData::kingston_piezas_pngSize); return i; }
    void piece (Graphics& g, const kingston_skin::Piece& p, float x, float y, float alpha = 1)
    { g.setOpacity (alpha); g.setImageResamplingQuality (Graphics::highResamplingQuality); g.drawImageTransformed (pieces().getClippedImage ({ p.x, p.y, p.w, p.h }), juce::AffineTransform::scale (S3).translated (x - (float) p.w * S3 / 2, y - (float) p.h * S3 / 2)); g.setOpacity (1); }
    // una pieza estirada sin deformar sus esquinas
    void slice9 (Graphics& g, const kingston_skin::Piece& p, RectF r, int c = 16)
    {
        const float k = (float) c * S3; g.setImageResamplingQuality (Graphics::mediumResamplingQuality); g.setOpacity (1);
        const int sx[4] = { 0, c, p.w - c, p.w }, sy[4] = { 0, c, p.h - c, p.h }; const float dx[4] = { r.getX(), r.getX() + k, r.getRight() - k, r.getRight() }, dy[4] = { r.getY(), r.getY() + k, r.getBottom() - k, r.getBottom() };
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) g.drawImage (pieces().getClippedImage ({ p.x + sx[i], p.y + sy[j], sx[i + 1] - sx[i], sy[j + 1] - sy[j] }), RectF (dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j]), juce::RectanglePlacement (juce::RectanglePlacement::stretchToFit));
    }
    juce::Font mono (float h, bool bold = true) { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, bold ? juce::Font::bold : juce::Font::plain)); }
    void text (Graphics& g, const String& s, RectF r, float h, Colour c, Justification j = Justification::centred, bool bold = true)
    { g.setColour (c); g.setFont (font (h, bold)); g.drawFittedText (s, r.toNearestInt(), j, 1, 0.7f); }

    // nombres de los mandos y su valor legible
    const char* const kKnobNames[kNumKnobs] = { "CORTE", "RESONANCIA", "ENV > FILTRO", "ATAQUE FILTRO", "CAIDA FILTRO", "SOSTEN FILTRO", "RELAJ. FILTRO", "ATAQUE", "CAIDA", "SOSTENIDO", "RELAJACION",
        "AFINACION", "FINO", "PORTAMENTO", "VELOCIDAD", "LFO RATE", "LFO > TONO", "LFO > FILTRO", "LFO > VOLUMEN", "SATURACION", "X1", "X2", "X3", "RUIDO" };
    const char* const kWaves[5] = { "TRI", "SAW", "SQR", "PUL", "PWM" };
    const char* const kFilterNames[kNumFilters] = { "LP 24 dB", "LP 12 dB", "PASABANDA", "PASAALTOS", "NOTCH" };
    const char* const kLfoNames[4] = { "TRIANGULO", "CUADRADA", "SIERRA", "AZAR" };
    const char* const kInserts[7] = { "NINGUNO", "CHORUS", "FLANGER", "PHASER", "TREMOLO", "AUTOPAN", "DIMENSION" };
    const char* const kReverbs[5] = { "MUELLES", "HALL", "ROOM", "PLATE", "GATE" };
    const char* const kColorNames[kNumColors] = { "CLEAN", "MPC60", "SP1200", "HR16", "DMX", "TR707", "ASR10" };
    const char* const kSteps[kNumSteps] = { "OFF", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/4", "1/4T", "1/64", "1/64T" };
    const char* const kDivs[9] = { "", "1/16", "1/8", "1/8 PUNT.", "1/4", "5/16", "1/4 PUNT.", "7/16", "1/2" };
    const char* const kSirenWaves[4] = { "TRIANGULO", "CUADRADA", "SUBE", "BAJA" };
    String noteName (int n) { return juce::MidiMessage::getMidiNoteName (n, true, true, 4); }
    String pct (float v) { return String (juce::roundToInt (v * 100)); }
    String secs (float v) { const float s = 0.001f + 6 * v * v * v; return s < 1 ? String (juce::roundToInt (s * 1000)) + " ms" : String (s, 1) + " s"; }
    String hertz (float h) { return h < 10 ? String (h, 2) + " Hz" : h < 1000 ? String (juce::roundToInt (h)) + " Hz" : String (h / 1000, 1) + " kHz"; }
    String xName (Engine e, int x)
    {
        static const char* const t[3][3] = { { "BRILLO FM", "+FEEDBACK", "DESAFINA x2" }, { "ONDA", "ANCHO PULSO", "SUB -1 OCT" }, { "AFINA CAPA 2", "NIVEL CAPA 2", "INICIO" } };
        return t[(int) e][x];
    }
    String nameOf (const String& id, const Patch& p)
    {
        if (id.startsWithChar ('k')) { const int k = id.substring (1).getIntValue(); return k >= kX1 && k <= kX3 ? xName (p.engine, k - kX1) : String (kKnobNames[juce::jlimit (0, kNumKnobs - 1, k)]); }
        static const std::map<String, String> t { { "volume", "VOLUMEN" }, { "pan", "PANORAMA" }, { "delaySend", "ENVIO DELAY" }, { "reverbSend", "ENVIO REVERB" }, { "clock", "RELOJ SAMPLER" }, { "insRate", "RATE" }, { "insDepth", "DEPTH" }, { "insMix", "MIX" },
            { "eqLow", "GRAVES" }, { "eqMid", "MEDIOS" }, { "eqHigh", "AGUDOS" }, { "fx.delayFeedback", "FEEDBACK" }, { "fx.delayTone", "TONO DELAY" }, { "fx.delayMix", "NIVEL DELAY" }, { "fx.springDecay", "COLA REVERB" }, { "fx.springTone", "TONO REVERB" },
            { "fx.springMix", "NIVEL REVERB" }, { "fx.consoleHp", "CONSOLA HP" }, { "fx.drive", "CONSOLA DRIVE" }, { "fx.limiter", "LIMITADOR" }, { "fx.master", "MASTER" }, { "fx.sirenPitch", "TONO SIRENA" }, { "fx.sirenRate", "RATE SIRENA" }, { "fx.sirenDepth", "BARRIDO" }, { "fx.sirenLevel", "NIVEL SIRENA" } };
        const auto it = t.find (id.upToFirstOccurrenceOf (":", false, false)); return it == t.end() ? id : it->second;
    }
    String valueOf (const String& id, float v, const Patch& p)
    {
        if (id.startsWithChar ('k'))
            switch (id.substring (1).getIntValue())
            {
                case kCutoff: return hertz (25 * std::pow (760.0f, v));
                case kFAttack: case kFDecay: case kFRelease: case kAttack: case kDecay: case kRelease: return secs (v);
                case kTune: { const float s = (v - 0.5f) * 48; return (s >= 0 ? "+" : "") + String (s, 1) + " st"; }
                case kFine: { const int c = juce::roundToInt ((v - 0.5f) * 200); return (c >= 0 ? "+" : "") + String (c) + " c"; }
                case kLfoRate: return hertz (0.05f * std::pow (500.0f, v));
                case kX1: if (p.engine == Engine::Analog) return kWaves[juce::jmin (4, (int) (v * 4 + 0.5f))];
                          if (p.engine == Engine::Rompler) { const float s = (v - 0.5f) * 24; return (s >= 0 ? "+" : "") + String (s, 1) + " st"; } break;
                default: break;
            }
        const auto n = id.upToFirstOccurrenceOf (":", false, false);
        if (n == "pan") { const int x = juce::roundToInt ((v - 0.5f) * 200); return x == 0 ? String ("C") : (x < 0 ? "L" : "R") + String (std::abs (x)); }
        if (n == "clock") { const float s = (v - 0.5f) * 24; return (s >= 0 ? "+" : "") + String (s, 1) + " st"; }
        if (n.startsWith ("eq")) { const float d = (v - 0.5f) * 30; return (d >= 0 ? "+" : "") + String (d, 1) + " dB"; }
        return pct (v);
    }
    float neutral (const String& id, const Patch& p)
    {
        const auto n = id.upToFirstOccurrenceOf (":", false, false); Project d; d.ch[0].engine = p.engine; d.ch[0].engineDefaults();
        const auto* f = KingstonProcessor::param (d, 0, n); return f ? *f : 0.5f;
    }
    void screw (Graphics& g, float x, float y, float r = 6)
    {
        g.setGradientFill (juce::ColourGradient (Colour (0xff8a8c8e), x - r, y - r, Colour (0xff2c2d2f), x + r, y + r, false)); g.fillEllipse (x - r, y - r, r * 2, r * 2);
        g.setColour (Colour (0xff121314)); const float a = x * 0.7f + y; g.drawLine (x - r * 0.7f * std::cos (a), y - r * 0.7f * std::sin (a), x + r * 0.7f * std::cos (a), y + r * 0.7f * std::sin (a), 1.8f);
    }
}

//============================================================================== base de los mandos
namespace kingston_ui      // con nombre: en XStudio conviven los paneles de todas las maquinas
{
struct Ctl : public juce::Component, public juce::SettableTooltipClient
{
    KingstonEditor& ed; KingstonProcessor& p;
    explicit Ctl (KingstonEditor& e) : ed (e), p (e.proc) { setWantsKeyboardFocus (false); }
    void learnMenu (const String& id)
    {
        juce::PopupMenu m; String cc; for (auto& [n, i] : p.ccMap) if (i == id) cc = " (ahora CC " + String (n) + ")";
        m.addItem ("Aprender MIDI: mueve una perilla del controlador" + cc, [this, id] { p.learn (id); ed.say ("Mueve ahora la perilla o el fader de tu controlador..."); });
        if (cc.isNotEmpty()) m.addItem ("Quitar el control MIDI", [this, id] { for (auto it = p.ccMap.begin(); it != p.ccMap.end();) if (it->second == id) it = p.ccMap.erase (it); else ++it; });
        m.addItem ("Valor de fabrica", [this, id] { p.set (id, neutral (id, p.patch())); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }
    void change (const String& id, float v) { p.set (id, v); ed.touched (nameOf (id, p.patch()), valueOf (id, p.get (id), p.patch())); }
};

// perilla de la foto: el metal no gira (su brillo tampoco lo haria), gira la aguja
struct Rotary : public Ctl
{
    String id; float r0, r1, thick; float start = 0; juce::Point<float> c;
    Rotary (KingstonEditor& e, String i, juce::Point<float> centre, float in, float out, float w) : Ctl (e), id (std::move (i)), r0 (in), r1 (out), thick (w), c (centre) { setTooltip ("Arrastra arriba o abajo (Mayus = fino). Doble clic: valor de fabrica. Clic derecho: aprender MIDI"); }
    virtual float value() const { return p.get (id); }
    virtual void put (float v) { change (id, v); }
    void paint (Graphics& g) override
    {
        const float a = -2.45f + value() * 4.9f, s = std::sin (a), k = -std::cos (a);
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.drawLine (c.x + s * r0 + 0.6f, c.y + k * r0 + 0.8f, c.x + s * r1 + 0.6f, c.y + k * r1 + 0.8f, thick + 0.8f); g.setColour (Colour (0xfff4efe2)); g.drawLine (c.x + s * r0, c.y + k * r0, c.x + s * r1, c.y + k * r1, thick);
    }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { if (id.isNotEmpty()) learnMenu (id); return; } start = value(); put (start); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) put (juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 900.0f : 170.0f))); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (id.isNotEmpty()) change (id, neutral (id, p.patch())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { put (juce::jlimit (0.0f, 1.0f, value() + w.deltaY * 0.12f)); }
};
struct DelayTime final : public Rotary
{
    using Rotary::Rotary;
    float value() const override { return (float) (p.project().fx.delayDiv - 1) / 7; }
    void put (float v) override { const int d = 1 + juce::roundToInt (juce::jlimit (0.0f, 1.0f, v) * 7); if (d != p.project().fx.delayDiv) p.edit ([d] (Project& q) { q.fx.delayDiv = d; }, "div"); ed.touched ("ECO", kDivs[d]); }
};
struct Selector final : public Rotary      // algoritmo: gira la pieza entera
{
    using Rotary::Rotary;
    int count() const { return p.patch().fm.ops == 6 ? 32 : 8; }
    float value() const override { return (float) p.patch().fm.algorithm / (float) (count() - 1); }
    void put (float v) override { const int n = juce::roundToInt (juce::jlimit (0.0f, 1.0f, v) * (float) (count() - 1)), ch = p.selected(); if (n != p.patch().fm.algorithm) p.edit ([=] (Project& q) { q.ch[(size_t) ch].fm.algorithm = n; }, "alg"); ed.touched ("ALGORITMO", String (n + 1)); }
    void paint (Graphics& g) override
    {
        const auto& k = kingston_skin::selector; g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImageTransformed (pieces().getClippedImage ({ k.x, k.y, k.w, k.h }), juce::AffineTransform::translation (-(float) k.w / 2, -(float) k.h / 2).scaled (S3).rotated (-2.2f + value() * 4.4f + 0.42f).translated (c.x, c.y));
    }
};

struct Fader final : public Ctl
{
    String id; kingston_skin::Piece cap; int fmOp = -1; float y0, y1, grab = 0;     // y0 = arriba (1), y1 = abajo (0), dentro del componente
    Fader (KingstonEditor& e, String i, const kingston_skin::Piece& k, float top, float bottom, int o = -1) : Ctl (e), id (std::move (i)), cap (k), fmOp (o), y0 (top), y1 (bottom) { if (o < 0) setTooltip ("Doble clic: valor de fabrica. Clic derecho: aprender MIDI"); else setTooltip ("Nivel del operador " + String (o + 1) + ". Clic derecho: editarlo entero"); }
    float value() const { return fmOp >= 0 ? (float) p.patch().fm.op[(size_t) fmOp].level / 99.0f : p.get (id); }
    float capY() const { return y1 - value() * (y1 - y0); }
    void put (float v)
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        if (fmOp < 0) { change (id, v); return; }
        const int o = fmOp, c = p.selected(), lv = juce::roundToInt (v * 99);
        if (p.patch().fm.op[(size_t) o].level != lv) p.edit ([=] (Project& q) { q.ch[(size_t) c].fm.op[(size_t) o].level = lv; }, "op" + String (o));
        ed.op = o; ed.touched ("OPERADOR " + String (o + 1), "NIVEL " + String (lv));
    }
    void paint (Graphics& g) override
    {
        const float x = (float) getWidth() / 2, y = capY(), w = (float) cap.w * S3, h = (float) cap.h * S3; const bool off = fmOp >= p.patch().fm.ops || (fmOp >= 0 && p.patch().engine != Engine::FM);
        for (int i = 0; i < 4; ++i) { g.setColour (juce::Colours::black.withAlpha (0.13f)); g.fillRoundedRectangle (x - w / 2 + 1 + (float) i * 0.4f, y - h / 2 + 2, w + (float) i * 0.9f, h + (float) i * 1.1f, 3); }
        piece (g, cap, x, y, off ? 0.55f : 1.0f);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (fmOp < 0) learnMenu (id); else { ed.op = fmOp; ed.setPage (7); } return; }
        grab = std::abs (e.position.y - capY()) < (float) cap.h * S3 / 2 ? e.position.y - capY() : 0; mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) put ((y1 - (e.position.y - grab)) / (y1 - y0)); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (fmOp < 0) change (id, neutral (id, p.patch())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { put (value() + w.deltaY * 0.12f); }
};

// boton de la foto: la luz es la pieza encendida
struct Lamp final : public Ctl
{
    const kingston_skin::Piece* on; std::function<bool()> lit; std::function<void (Lamp&)> press, release; bool down = false, over = false;
    Lamp (KingstonEditor& e, const kingston_skin::Piece* k, std::function<bool()> l, std::function<void (Lamp&)> click, String tip) : Ctl (e), on (k), lit (std::move (l)), press (std::move (click)) { setTooltip (tip); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat(); if (on && ((lit && lit()) || (down && ! lit))) piece (g, *on, r.getCentreX(), r.getCentreY());
        if (down) { g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillRoundedRectangle (r.reduced (on ? r.getWidth() * 0.17f : 1), 3); } else if (over) { g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (r.reduced (on ? r.getWidth() * 0.17f : 1), 3); }
    }
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { down = true; if (press) press (*this); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { down = false; if (release) release (*this); repaint(); }
};
// tecla de la franja de abajo: la misma tecla negra del teclado numerico de la foto
struct KeyCap final : public Ctl
{
    std::function<String()> label; std::function<bool()> lit; std::function<void (KeyCap&)> press; bool down = false, over = false;
    KeyCap (KingstonEditor& e, std::function<String()> l, std::function<bool()> on, std::function<void (KeyCap&)> click, String tip = {}) : Ctl (e), label (std::move (l)), lit (std::move (on)), press (std::move (click)) { setTooltip (tip); }
    void paint (Graphics& g) override
    {
        const bool on = lit && lit(); auto r = getLocalBounds().toFloat(); if (on) { g.setColour (kAmber.withAlpha (0.16f)); g.fillRoundedRectangle (r, 6); }
        r = r.reduced (1.5f).translated (0, down ? 0.8f : 0); slice9 (g, on ? kingston_skin::keyLit : kingston_skin::key, r); if (over && ! on) { g.setColour (juce::Colours::white.withAlpha (0.07f)); g.fillRoundedRectangle (r.reduced (1.5f), 4); }
        g.setFont (face (13)); g.setColour (on ? Colour (0xff3a200a) : Colour (0xffdcd5c4)); g.drawFittedText (label(), r.reduced (4, 0).toNearestInt(), Justification::centred, 1, 0.65f);
    }
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { down = true; if (press) press (*this); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { down = false; repaint(); }
};
// interruptor deslizante de la foto
struct Slide final : public Ctl
{
    std::vector<float> stops; std::function<int()> now; std::function<void (int)> put; float x;
    Slide (KingstonEditor& e, float cx, std::vector<float> ys, std::function<int()> n, std::function<void (int)> f, String tip) : Ctl (e), stops (std::move (ys)), now (std::move (n)), put (std::move (f)), x (cx) { setTooltip (tip); }
    void paint (Graphics& g) override { const int i = now(); if (i >= 0) piece (g, kingston_skin::thumb, x, stops[(size_t) juce::jmin (i, (int) stops.size() - 1)]); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { put (-1); return; } int b = 0; for (int i = 1; i < (int) stops.size(); ++i) if (std::abs (e.position.y - stops[(size_t) i]) < std::abs (e.position.y - stops[(size_t) b])) b = i; put (b); }
};

// rueda de datos: gira el hoyuelo
struct Dial final : public Ctl
{
    std::function<void (int)> turn; float angle = 0, last = 0; double acc = 0;
    Dial (KingstonEditor& e, std::function<void (int)> t) : Ctl (e), turn (std::move (t)) { setTooltip ("DATA DIAL: cambia el valor marcado en la pantalla (tambien con la rueda del raton)"); }
    void paint (Graphics& g) override { const auto c = getLocalBounds().toFloat().getCentre(); piece (g, kingston_skin::dimple, c.x + std::sin (angle) * 15.5f, c.y - std::cos (angle) * 15.5f); }
    float where (const juce::MouseEvent& e) const { const auto d = e.position - getLocalBounds().toFloat().getCentre(); return std::atan2 (d.x, -d.y); }
    void go (float d) { angle += d; acc += d / 0.22; const int n = (int) acc; if (n != 0) { acc -= n; turn (n); } repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { last = where (e); acc = 0; }
    void mouseDrag (const juce::MouseEvent& e) override { const float a = where (e); float d = a - last; if (d > 3.14f) d -= 6.283f; if (d < -3.14f) d += 6.283f; last = a; go (d); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { go (w.deltaY > 0 ? 0.23f : -0.23f); }
};

// algoritmo FM: dibujo de operadores, y clic para cambiarlo
struct Algorithm final : public Ctl
{
    explicit Algorithm (KingstonEditor& e) : Ctl (e) { setTooltip ("Algoritmo FM: arrastra o usa la rueda para cambiarlo. Clic en un operador para editarlo en la pagina FM"); }
    int from = 0; std::array<RectF, 6> box {};
    // que operadores modulan a cada uno (los mismos algoritmos que usa el motor, en forma de texto)
    static const char* links (bool six, int a)
    {
        static const char* const s[32] = { "21,43,54,65", "21,43,54,65", "21,32,54,65", "21,32,54,65", "21,43,65", "21,43,65", "21,43,53,65", "21,43,53,65", "21,43,53,65", "21,32,54,64", "21,32,54,64", "21,43,53,63", "21,43,53,63",
            "21,43,54,64", "21,43,54,64", "21,31,51,43,65", "21,31,51,43,65", "21,31,41,54,65", "21,32,64,65", "31,32,54,64", "31,32,64,65", "21,63,64,65", "32,64,65", "63,64,65", "64,65", "32,54,64", "32,54,64", "21,43,54", "43,65", "43,54", "65", "" };
        static const char* const f[8] = { "21,32,43", "21,32,42", "21,41,32", "21,31,43", "21,43", "41,42,43", "43", "" };
        return six ? s[a & 31] : f[a & 7];
    }
    void paint (Graphics& g) override
    {
        const auto& v = p.patch().fm; const bool on = p.patch().engine == Engine::FM; auto r = getLocalBounds().toFloat();
        const auto line = kCream.withAlpha (on ? 0.85f : 0.35f);
        std::array<std::vector<int>, 6> mods; std::array<int, 6> depth {}, user {}; user.fill (-1);
        for (auto& t : juce::StringArray::fromTokens (links (v.ops == 6, v.algorithm), ",", {})) { const int m = t[0] - '1', c = t[1] - '1'; mods[(size_t) c].push_back (m); if (user[(size_t) m] < 0) user[(size_t) m] = c; }
        for (int k = 0; k < 6; ++k) for (int o = 0; o < v.ops; ++o) if (user[(size_t) o] >= 0) depth[(size_t) o] = depth[(size_t) user[(size_t) o]] + 1;
        // columnas: cada operador hoja ocupa una
        std::array<float, 6> x {}; float col = 0;
        std::function<void (int)> place = [&] (int o) { std::vector<int> own; for (int m : mods[(size_t) o]) if (user[(size_t) m] == o) own.push_back (m); if (own.empty()) { x[(size_t) o] = col; col += 1; return; } float s = 0; for (int m : own) { place (m); s += x[(size_t) m]; } x[(size_t) o] = s / (float) own.size(); };
        for (int o = 0; o < v.ops; ++o) if (user[(size_t) o] < 0) place (o);
        auto a = r.reduced (4, 2); const float cw = a.getWidth() / juce::jmax (4.0f, col), ch = a.getHeight() / 4, bw = juce::jmin (cw - 5, 15.0f), bh = juce::jmin (ch - 3.5f, 9.0f);
        auto pos = [&] (int o) { return juce::Point<float> (a.getX() + (x[(size_t) o] + 0.5f + (juce::jmax (4.0f, col) - col) * 0.5f) * cw, a.getBottom() - ((float) depth[(size_t) o] + 0.5f) * ch); };
        g.setColour (line); for (int c = 0; c < v.ops; ++c) for (int m : mods[(size_t) c]) g.drawLine ({ pos (m), pos (c) }, 0.9f);
        for (int o = 0; o < v.ops; ++o)
        {
            auto b = RectF (bw, bh).withCentre (pos (o)); box[(size_t) o] = b; const bool s = o == ed.op && on;
            g.setColour (s ? kAmber : Colour (0xff3a3b3c)); g.fillRoundedRectangle (b, 1.2f); g.setColour (user[(size_t) o] < 0 && on ? kAmber : line); g.drawRoundedRectangle (b, 1.2f, 0.8f);
            g.setFont (face (8.5f)); g.setColour (s ? Colour (0xff231405) : line); g.drawText (String (o + 1), b, Justification::centred, false);
        }
    }
    void put (int a) { const int c = p.selected(), n = p.patch().fm.ops == 6 ? 32 : 8; a = juce::jlimit (0, n - 1, a); if (a != p.patch().fm.algorithm) p.edit ([=] (Project& q) { q.ch[(size_t) c].fm.algorithm = a; }, "alg"); ed.touched ("ALGORITMO", String (a + 1)); }
    void mouseDown (const juce::MouseEvent& e) override { from = p.patch().fm.algorithm; for (int o = 0; o < p.patch().fm.ops; ++o) if (box[(size_t) o].contains (e.position)) { ed.op = o; ed.setPage (7); } }
    void mouseDrag (const juce::MouseEvent& e) override { if (std::abs (e.getDistanceFromDragStartY()) > 5) put (from - e.getDistanceFromDragStartY() / 10); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { put (p.patch().fm.algorithm + (w.deltaY > 0 ? 1 : -1)); }
};

struct Wheel final : public Ctl
{
    std::atomic<float>& v; bool spring; float s0 = 0;
    Wheel (KingstonEditor& e, std::atomic<float>& value, bool back) : Ctl (e), v (value), spring (back) { setTooltip (back ? "Pitch bend: 2 semitonos arriba y abajo" : "Modulacion: vibrato en el canal elegido"); }
    float pos() const { return spring ? v.load() * 0.5f + 0.5f : v.load(); }
    void paint (Graphics& g) override
    {
        // la textura de la foto corre arriba y abajo; las sombras de los extremos se quedan
        const auto& k = spring ? kingston_skin::wheelP : kingston_skin::wheelM; auto r = getLocalBounds().toFloat(); const float d = (spring ? v.load() : v.load()) * -13.0f; if (std::abs (d) < 0.05f) return;
        g.saveState(); g.reduceClipRegion (r.reduced (0.5f, 2).toNearestInt()); const auto im = pieces().getClippedImage ({ k.x, k.y, k.w, k.h }); g.setImageResamplingQuality (Graphics::mediumResamplingQuality);
        for (int i = -1; i <= 1; ++i) g.drawImageTransformed (im, i == 0 ? juce::AffineTransform::scale (S3).translated (0, d) : juce::AffineTransform::scale (S3, -S3).translated (0, d + (i < 0 ? 0.0f : 2 * r.getHeight())));
        juce::ColourGradient s (juce::Colours::black.withAlpha (0.75f), 0, 0, juce::Colours::black.withAlpha (0.8f), 0, r.getHeight(), false); s.addColour (0.18, juce::Colours::transparentBlack); s.addColour (0.8, juce::Colours::transparentBlack); g.setGradientFill (s); g.fillRect (r); g.restoreState();
    }
    void mouseDown (const juce::MouseEvent&) override { s0 = pos(); }
    void mouseDrag (const juce::MouseEvent& e) override { const float q = juce::jlimit (0.0f, 1.0f, s0 - (float) e.getDistanceFromDragStartY() / ((float) getHeight() * 0.8f)); v = spring ? q * 2 - 1 : q; repaint(); }
    void mouseUp (const juce::MouseEvent&) override { if (spring) v = 0.0f; repaint(); }
};

struct Throw final : public Ctl
{
    explicit Throw (KingstonEditor& e) : Ctl (e) { setTooltip ("DELAY THROW: manda toda la mezcla al eco. Otro clic lo suelta"); }
    void paint (Graphics& g) override { if (! p.delayThrow.load()) return; auto r = getLocalBounds().toFloat(); piece (g, kingston_skin::throwOn, r.getCentreX(), r.getCentreY()); }
    void mouseDown (const juce::MouseEvent&) override { p.delayThrow = ! p.delayThrow.load(); repaint(); }
};
struct Vu final : public Ctl
{
    explicit Vu (KingstonEditor& e) : Ctl (e) { setInterceptsMouseClicks (false, false); }
    void paint (Graphics& g) override
    {
        for (int s = 0; s < 2; ++s)
        {
            const float db = juce::Decibels::gainToDecibels (s ? p.peakR.load() : p.peakL.load(), -60.0f);
            for (int i = 0; i < 13; ++i) if (db >= -36.0f + (float) i * 3) piece (g, i < 9 ? kingston_skin::ledG : i < 11 ? kingston_skin::ledA : kingston_skin::ledR, s ? 30.33f : 7.0f, (float) getHeight() - 4 - (float) i * 20.5f * S3);
        }
    }
};

}
using namespace kingston_ui;

//============================================================================== 16 pads
class KingstonEditor::Pads final : public Ctl
{
public:
    explicit Pads (KingstonEditor& e) : Ctl (e) { glow.fill (0); seen.fill (0); setTooltip ("Cada pad es un canal. Mas abajo = mas fuerte. Clic derecho: sonido del pad. Suelta aqui un WAV o MP3 para cargarlo"); }
    static RectF area (int i) { static constexpr float x[4] = { 281, 437, 594, 751 }, y[4] = { 573, 734, 894, 1055 }; return RectF ((x[i % 4] - 281) * S3, (y[3 - i / 4] - 573) * S3, 41.0f, 40.5f); }
    int padAt (juce::Point<float> q) const { for (int i = 0; i < 16; ++i) if (area (i).expanded (4.5f, 6).contains (q)) return i; return -1; }
    void paint (Graphics& g) override
    {
        const bool lv = p.levels != KingstonProcessor::Levels::Off; static const juce::uint32 tint[16] = { 0xffffc23a, 0xffffc23a, 0xffff3b2a, 0xffff4a24, 0xffff3a2c, 0xffff3a2c, 0xffff3a2c, 0xffff7a30, 0xffff8a2c, 0xffffb545, 0xffffb545, 0xffffb545, 0xffff4a30, 0xffff3a35, 0xffff5a30, 0xffffb52e };
        for (int i = 0; i < 16; ++i)
        {
            auto r = area (i); const float l = glow[(size_t) i]; const Colour c (tint[i]); const bool sel = ! lv && i == p.selected(); const auto& ch = p.project().ch[(size_t) i];
            if (l > 0.02f || sel)
            {
                const float k = juce::jmax (l, sel ? 0.55f : 0.0f);      // el canto derecho e inferior, como en la foto
                for (int h = 5; h > 0; --h) { g.setColour (c.withAlpha (0.055f * k)); g.fillRoundedRectangle (r.expanded ((float) h * 1.5f).translated (2, 2), 5); }
                g.setColour (c.withAlpha (0.9f * k)); g.fillRoundedRectangle (r.getRight() - 0.6f, r.getY() + 1.5f, 2.4f, r.getHeight(), 1); g.fillRoundedRectangle (r.getX() + 1.5f, r.getBottom() - 0.6f, r.getWidth(), 2.2f, 1);
                if (l > 0.02f) { juce::ColourGradient q (c.withAlpha (0.42f * l), r.getRight(), r.getBottom(), c.withAlpha (0.06f * l), r.getX(), r.getY(), true); g.setGradientFill (q); g.fillRoundedRectangle (r.reduced (0.6f), 2.5f); }
            }
            String s (ch.name); if (p.levels == KingstonProcessor::Levels::Velocity) s = "VEL " + String ((i + 1) * 8 - 1); else if (lv) s = noteName (juce::jmin (127, p.patch().padNote + i));
            g.setFont (face (9.5f)); g.setColour (ch.mute ? kRed.withAlpha (0.8f) : Colour (0xffe9e2d2).withAlpha (0.62f + 0.38f * juce::jmax (l, sel ? 1.0f : 0.0f))); g.drawFittedText (s, r.reduced (3, 4).toNearestInt(), Justification::centred, 2, 0.75f);
        }
    }
    void press (const juce::MouseEvent& e, bool drag)
    {
        const int i = padAt (e.position); if (i == held) return;
        if (held >= 0) p.padUp (held);
        held = i; if (i < 0) return;
        const float y = juce::jlimit (0.0f, 1.0f, (e.position.y - area (i).getY()) / area (i).getHeight());
        p.padDown (i, drag ? 0.75f : juce::jlimit (0.35f, 1.0f, 0.4f + y * 0.65f));
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { const int i = padAt (e.position); if (i >= 0) { p.select (i); ed.showBrowser (1); } return; }
        press (e, false); const int i = padAt (e.position); if (i < 0) return;
        xstudio::PadTarget t; t.owner = &ed; t.title = "KINGSTON  -  pad " + String (i + 1) + ": " + String (p.project().ch[(size_t) i].name); auto* q = &p; auto* w = &ed;
        t.put = [q, w, i] (const juce::File& f) { String m; q->loadFile (f, i, m); w->say (m); q->padDown (i, 0.85f); juce::Timer::callAfterDelay (250, [s = juce::Component::SafePointer<KingstonEditor> (w), i] { if (s) s->proc.padUp (i); }); }; t.listen = [q] (std::vector<float> d, double r) { q->recorder.listen (std::move (d), r); }; xstudio::PadLibraryWindow::clicked (std::move (t));
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (held >= 0) press (e, true); }
    void mouseUp (const juce::MouseEvent&) override { if (held >= 0) p.padUp (held); held = -1; }
    void tick()
    {
        bool any = false;
        for (size_t i = 0; i < 16; ++i)
        {
            const int h = p.hits[i].load(); const float was = glow[i];
            if (h != seen[i]) { seen[i] = h; glow[i] = 1; } else glow[i] = glow[i] < 0.03f ? 0 : glow[i] * 0.8f;
            any = any || glow[i] != was;
        }
        if (any) repaint();
    }
private:
    std::array<float, 16> glow; std::array<int, 16> seen; int held = -1;
};

//============================================================================== teclado de 5 octavas
class KingstonEditor::Keys final : public Ctl
{
public:
    explicit Keys (KingstonEditor& e) : Ctl (e) { setTooltip ("Toca el canal elegido. Tambien con las teclas A W S E D F... del ordenador"); }
    static bool black (int n) { return ((1 << (n % 12)) & 0x54a) != 0; }
    int first() const { return 36 + ed.octave * 12; }
    static constexpr int kWhites = 36;
    RectF area (int i) const      // i = tecla desde la primera (Do), sobre las teclas de la foto
    {
        static constexpr float off[12] = { 0, 0.98f, 1, 2.12f, 2, 3, 3.86f, 4, 5.0f, 5, 6.16f, 6 }; const float w = (float) getWidth() / kWhites, o = (float) (i / 12) * 7;
        return black (i) ? RectF ((o + off[i % 12] - 0.31f) * w, 0, w * 0.62f, 116) : RectF ((o + off[i % 12]) * w, 0, w, (float) getHeight());
    }
    void paint (Graphics& g) override
    {
        const int ch = p.selected(); std::array<bool, 128> on {}; for (int n = 0; n < 128; ++n) on[(size_t) n] = p.keyboard.isNoteOn (1, n);
        if (p.playing()) { const auto& q = p.project().pats[(size_t) p.editPattern()]; const double t = p.tick(); for (auto& n : q.notes[(size_t) ch]) { const int a = swungTick (n.tick, p.project()); if (t >= a && t < a + juce::jmin (n.length, 48)) on[(size_t) n.note] = true; } }
        for (int i = 0; i <= 60; ++i)
        {
            const int n = first() + i; if (i % 12 == 0) { g.setFont (face (9)); g.setColour (Colour (0xff8c8576)); g.drawText ("C" + String (n / 12 - 1), area (i).removeFromBottom (15), Justification::centred, false); }
            if (n < 0 || n > 127 || ! on[(size_t) n]) continue; auto r = area (i);
            if (black (i)) { g.setGradientFill (juce::ColourGradient (kAmber.withAlpha (0.10f), 0, 0, kAmber.withAlpha (0.55f), 0, r.getHeight(), false)); g.fillRoundedRectangle (r.reduced (1.5f, 0), 2); continue; }
            // tecla hundida: sombra a los lados y luz calida, sin pisar las negras
            g.saveState(); for (int k = 0; k <= 60; ++k) if (black (k)) g.excludeClipRegion (area (k).toNearestInt());
            r = r.reduced (0.8f, 0); g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.32f), 0, 0, kAmber.withAlpha (0.30f), 0, r.getHeight(), false)); g.fillRect (r); g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), r.getX(), 0, juce::Colours::transparentBlack, r.getX() + 5, 0, false)); g.fillRect (r); g.restoreState();
        }
    }
    int keyAt (juce::Point<float> q) const { for (int pass = 1; pass >= 0; --pass) for (int i = 0; i <= 60; ++i) if (black (i) == (pass == 1) && area (i).contains (q)) return first() + i; return -1; }
    void go (const juce::MouseEvent& e) { const int n = keyAt (e.position); if (n == held) return; if (held >= 0) p.keyUp (held); held = n; if (n >= 0 && n < 128) p.keyDown (n, juce::jlimit (0.4f, 1.0f, 0.45f + 0.55f * e.position.y / (float) getHeight())); repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { go (e); }
    void mouseDrag (const juce::MouseEvent& e) override { go (e); }
    void mouseUp (const juce::MouseEvent&) override { if (held >= 0) p.keyUp (held); held = -1; repaint(); }
private:
    int held = -1;
};

//============================================================================== pasos y piano roll
class KingstonEditor::Grid final : public Ctl
{
public:
    explicit Grid (KingstonEditor& e) : Ctl (e) {}
    static constexpr float kNames = 150;
    const Pattern& pat() const { return p.project().pats[(size_t) p.editPattern()]; }
    int bars() const { return pat().bars; }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat(); g.setColour (Colour (0xff101213)); g.fillRect (r);
        if (ed.view == 1) steps (g); else roll (g);
        if (p.playing() && ! p.counting())
        {
            const double t = p.tick(); const double a = ed.view == 1 ? ed.bar * kTicksBar : 0, len = ed.view == 1 ? kTicksBar : pat().length();
            if (t >= a && t < a + len) { g.setColour (kRed); g.fillRect (kNames + (float) ((t - a) / len) * (r.getWidth() - kNames), 0.0f, 2.0f, r.getHeight()); }
        }
    }
    void steps (Graphics& g)
    {
        const float rh = (float) getHeight() / 16, sw = ((float) getWidth() - kNames) / 16; setTooltip ("Clic: pon o quita un golpe. Arrastra: pinta. Rueda del raton: fuerza. El compas se elige arriba");
        for (int c = 0; c < 16; ++c)
        {
            const float y = (float) c * rh; const auto& ch = p.project().ch[(size_t) c];
            g.setColour (c == p.selected() ? Colour (0xff4a3a1c) : Colour (0xff1c1e1f)); g.fillRect (0.0f, y, kNames - 2, rh - 1);
            text (g, String (c + 1) + "  " + String (ch.name), RectF (6, y, kNames - 10, rh - 1), 11, ch.mute ? kDim.darker() : kCream, Justification::centredLeft);
            for (int s = 0; s < 16; ++s) { g.setColour (s / 4 % 2 == 0 ? Colour (0xff2b2e30) : Colour (0xff232527)); g.fillRect (kNames + (float) s * sw, y, sw - 1.5f, rh - 1); }
            for (auto& n : pat().notes[(size_t) c])
            {
                const int t = n.tick - ed.bar * kTicksBar; if (t < 0 || t >= kTicksBar) continue; const float x = kNames + (float) t / kTicks16 * sw;
                const auto col = c < 8 ? (c % 2 == 0 ? kRed : kAmber) : c < 10 ? kGreen : kLcd;
                g.setColour (col.withAlpha (0.3f + 0.7f * (float) n.vel / 127)); g.fillRoundedRectangle (x + 1, y + 1, juce::jmax (6.0f, juce::jmin ((float) n.length / kTicks16 * sw, (float) getWidth() - x) - 3), rh - 3, 2);
            }
        }
    }
    int top = 84; static constexpr int kRows = 30;
    float rowH() const { return (float) getHeight() / kRows; }
    void focus() { const auto& v = pat().notes[(size_t) p.selected()]; if (v.empty()) { top = p.patch().padNote + kRows / 2; return; } int lo = 127, hi = 0; for (auto& n : v) { lo = juce::jmin (lo, n.note); hi = juce::jmax (hi, n.note); } top = juce::jlimit (kRows - 1, 127, (lo + hi) / 2 + kRows / 2); }
    void roll (Graphics& g)
    {
        setTooltip ("Clic: nota nueva. Arrastra una nota para moverla y su final para alargarla. Clic derecho: borrar. Rueda: subir y bajar; sobre una nota, su fuerza");
        const float h = rowH(), w = (float) getWidth() - kNames; const int len = pat().length();
        for (int i = 0; i < kRows; ++i)
        {
            const int n = top - i; const bool b = Keys::black (n); g.setColour (b ? Colour (0xff1d1f21) : Colour (0xff282b2d)); g.fillRect (kNames, (float) i * h, w, h - 0.6f);
            g.setColour (b ? Colour (0xff141415) : Colour (0xffe9e2d0)); g.fillRect (kNames - 46, (float) i * h, 44.0f, h - 0.6f);
            if (n % 12 == 0) text (g, noteName (n), RectF (kNames - 46, (float) i * h - 2, 42, h + 3), 9.5f, Colour (0xff333333), Justification::centredRight);
        }
        for (int s = 0; s <= bars() * 16; ++s) { if (s % 4 != 0 && bars() > 4) continue; g.setColour (juce::Colours::white.withAlpha (s % 16 == 0 ? 0.4f : s % 4 == 0 ? 0.15f : 0.05f)); g.fillRect (kNames + (float) s / (float) (bars() * 16) * w, 0.0f, 1.0f, (float) getHeight()); }
        for (auto& n : pat().notes[(size_t) p.selected()]) { auto r = box (n, len); g.setColour (kLcd.withAlpha (0.35f + 0.65f * (float) n.vel / 127)); g.fillRoundedRectangle (r, 2); g.setColour (juce::Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (r, 2, 0.8f); }
        text (g, "CANAL " + String (p.selected() + 1), RectF (4, 4, 98, 16), 12, kAmber, Justification::centredLeft); text (g, p.patch().name, RectF (4, 22, 98, 16), 11, kCream, Justification::centredLeft);
        text (g, "Correccion: " + String (kSteps[p.timingStep()]), RectF (4, 42, 98, 14), 10, kDim, Justification::centredLeft, false);
    }
    RectF box (const Note& n, int len) const { const float w = (float) getWidth() - kNames; return { kNames + (float) n.tick / (float) len * w, (float) (top - n.note) * rowH(), juce::jmax (4.0f, (float) n.length / (float) len * w - 1), rowH() - 1 }; }
    int hit (juce::Point<float> q) const { const auto& v = pat().notes[(size_t) p.selected()]; for (int i = (int) v.size(); --i >= 0;) if (box (v[(size_t) i], pat().length()).expanded (1, 0).contains (q)) return i; return -1; }
    int tickAt (float x) const { return (int) ((x - kNames) / ((float) getWidth() - kNames) * (float) pat().length()); }
    int snap (int t) const { const int s = kTimingSteps[p.timingStep()]; return t / s * s; }

    int mode = 0, index = -1, cell = -1, grabTick = 0; Note orig;      // 1 pinta, 2 borra, 3 mueve, 4 alarga
    void stepAt (const juce::MouseEvent& e)
    {
        const int c = (int) (e.position.y / ((float) getHeight() / 16)), s = (int) ((e.position.x - kNames) / (((float) getWidth() - kNames) / 16));
        if (c < 0 || c > 15 || s < 0 || s > 15 || c * 16 + s == cell) return; cell = c * 16 + s;
        const int a = ed.bar * kTicksBar + s * kTicks16, pt = p.editPattern(); const auto& v = pat().notes[(size_t) c]; const bool has = std::any_of (v.begin(), v.end(), [=] (const Note& n) { return n.tick >= a - 4 && n.tick < a + kTicks16 - 4; });
        if (mode == 0) mode = has ? 2 : 1;
        if (mode == 2 && has) p.edit ([=] (Project& q) { auto& n = q.pats[(size_t) pt].notes[(size_t) c]; n.erase (std::remove_if (n.begin(), n.end(), [=] (const Note& x) { return x.tick >= a - 4 && x.tick < a + kTicks16 - 4; }), n.end()); }, "pasos");
        if (mode == 1 && ! has) p.edit ([=] (Project& q) { q.pats[(size_t) pt].notes[(size_t) c].push_back ({ a, kTicks16 - 4, q.ch[(size_t) c].padNote, 100 }); }, "pasos");
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        mode = 0; cell = -1;
        if (ed.view == 1) { if (e.position.x < kNames) { p.select ((int) (e.position.y / ((float) getHeight() / 16))); return; } stepAt (e); return; }
        const int c = p.selected(), pt = p.editPattern(), n = top - (int) (e.position.y / rowH());
        if (e.position.x < kNames) { p.keyDown (n, 0.8f); index = n; mode = 5; return; }
        index = hit (e.position);
        if (e.mods.isPopupMenu()) { if (index >= 0) { const int i = index; p.edit ([=] (Project& q) { auto& v = q.pats[(size_t) pt].notes[(size_t) c]; v.erase (v.begin() + i); }); } index = -1; return; }
        if (index < 0) { index = p.insertNote (c, { snap (tickAt (e.position.x)), kTimingSteps[(p.timingStep() == 0 ? 3 : p.timingStep())] - 2, juce::jlimit (0, 127, n), 100 }); mode = 4; }
        else mode = e.position.x > box (pat().notes[(size_t) c][(size_t) index], pat().length()).getRight() - 6 ? 4 : 3;
        orig = pat().notes[(size_t) c][(size_t) index]; grabTick = tickAt (e.position.x) - orig.tick;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (ed.view == 1) { if (e.position.x >= kNames) stepAt (e); return; }
        if (index < 0 || mode < 3 || mode == 5) return;
        const int c = p.selected(), pt = p.editPattern(), i = index; Note n = orig; const int st = kTimingSteps[p.timingStep()];
        if (mode == 3) { n.tick = juce::jlimit (0, pat().length() - 1, snap (tickAt (e.position.x) - grabTick + st / 2)); n.note = juce::jlimit (0, 127, top - (int) (e.position.y / rowH())); }
        else if (e.mouseWasDraggedSinceMouseDown()) n.length = juce::jmax (6, juce::jmax (1, (tickAt (e.position.x) - n.tick + st - 1) / st) * st - 2);
        n.raw = -1; const auto& now = pat().notes[(size_t) c][(size_t) i]; if (now.tick != n.tick || now.note != n.note || now.length != n.length) p.edit ([=] (Project& q) { auto& v = q.pats[(size_t) pt].notes[(size_t) c]; if (i < (int) v.size()) v[(size_t) i] = n; }, "nota");
    }
    void mouseUp (const juce::MouseEvent&) override { if (mode == 5) p.keyUp (index); mode = 0; index = cell = -1; }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int d = w.deltaY > 0 ? 6 : -6, pt = p.editPattern(); int c = p.selected(), i = -1;
        if (ed.view == 1)
        {
            c = juce::jlimit (0, 15, (int) (e.position.y / ((float) getHeight() / 16))); const int a = ed.bar * kTicksBar + (int) ((e.position.x - kNames) / (((float) getWidth() - kNames) / 16)) * kTicks16;
            const auto& v = pat().notes[(size_t) c]; for (size_t k = 0; k < v.size(); ++k) if (v[k].tick >= a - 4 && v[k].tick < a + kTicks16 - 4) i = (int) k;
        }
        else i = hit (e.position);
        if (i >= 0) { p.edit ([=] (Project& q) { auto& n = q.pats[(size_t) pt].notes[(size_t) c][(size_t) i]; n.vel = juce::jlimit (1, 127, n.vel + d); }, "vel"); ed.touched ("FUERZA", String (pat().notes[(size_t) c][(size_t) i].vel)); }
        else if (ed.view == 2) { top = juce::jlimit (kRows - 1, 127, top + (w.deltaY > 0 ? 2 : -2)); repaint(); }
    }
};

//============================================================================== mezclador de 16 canales
class KingstonEditor::Mixer final : public Ctl
{
public:
    explicit Mixer (KingstonEditor& e) : Ctl (e) { setTooltip ("Volumen de cada pista. Rojo = mute, ambar = solo (los de arriba son 1-8, los de abajo 9-16). Mayus + arrastrar: panorama. Clic en el numero: elegir canal. Clic derecho: aprender MIDI"); }
    static constexpr float X0 = 2930, Y0 = 520;                    // esquina, en pixeles de la foto
    static float cx (int i) { static constexpr float x[8] = { 2969, 3035, 3102, 3168, 3234, 3300, 3367, 3433 }; return (x[i % 8] - X0) * S3; }
    static float top (int i) { return ((i < 8 ? 632.0f : 1092.0f) - Y0) * S3; } static float bottom (int i) { return ((i < 8 ? 820.0f : 1286.0f) - Y0) * S3; }
    static RectF mute (int i) { return RectF (17, 10.5f).withCentre ({ cx (i), ((i < 8 ? 882.0f : 992.0f) - Y0) * S3 }); } static RectF solo (int i) { return RectF (17, 10.5f).withCentre ({ cx (i), ((i < 8 ? 920.0f : 1030.0f) - Y0) * S3 }); }
    static RectF number (int i) { return RectF (20, 14).withCentre ({ cx (i), ((i < 8 ? 575.0f : 1342.0f) - Y0) * S3 }); }
    static RectF lane (int i) { return { cx (i) - 11, top (i) - 10, 22, bottom (i) - top (i) + 20 }; }
    float capY (int i) const { return bottom (i) - p.project().ch[(size_t) i].volume * (bottom (i) - top (i)); }
    void paint (Graphics& g) override
    {
        for (int i = 0; i < 16; ++i)
        {
            const auto& c = p.project().ch[(size_t) i]; const float x = cx (i), y = capY (i);
            if (i == p.selected()) { g.setColour (kAmber); g.drawRoundedRectangle (number (i), 3, 1.2f); }
            // nivel: luz dentro de la ranura
            const float db = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (p.meter (i), -45.0f) + 45) / 45); if (db > 0) { const float h = (bottom (i) - top (i) + 8) * db; g.setColour ((db > 0.93f ? kRed : db > 0.78f ? kAmber : kGreen).withAlpha (0.85f)); g.fillRoundedRectangle (x - 0.9f, bottom (i) + 4 - h, 1.8f, h, 0.9f); }
            for (int k = 0; k < 4; ++k) { g.setColour (juce::Colours::black.withAlpha (0.13f)); g.fillRoundedRectangle (x - 7 + (float) k * 0.4f, y - 10, 14 + (float) k * 0.9f, 22 + (float) k * 1.1f, 3); } piece (g, kingston_skin::capMix, x, y);
            if (c.mute) { g.setColour (kRed.withAlpha (0.18f)); g.fillRoundedRectangle (mute (i).expanded (3), 4); piece (g, kingston_skin::muteOn, mute (i).getCentreX(), mute (i).getCentreY()); }
            if (c.solo) { g.setColour (kAmber.withAlpha (0.18f)); g.fillRoundedRectangle (solo (i).expanded (3), 4); piece (g, kingston_skin::soloOn, solo (i).getCentreX(), solo (i).getCentreY()); }
            g.setFont (face (7.8f)); g.setColour (c.mute ? Colour (0xff3a0c08) : kCream.withAlpha (0.75f)); g.drawText ("MUTE", mute (i), Justification::centred, false); g.setColour (c.solo ? Colour (0xff3a200a) : kCream.withAlpha (0.75f)); g.drawText ("SOLO", solo (i), Justification::centred, false);
        }
    }
    int ch = -1, what = 0; float v0 = 0;
    String id() const { return (what == 2 ? "pan:" : "volume:") + String (ch + 1); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        what = 0; ch = -1;
        for (int i = 0; i < 16; ++i)
        {
            const int c = i;
            if (mute (i).expanded (2, 1).contains (e.position)) { p.edit ([=] (Project& q) { q.ch[(size_t) c].mute = ! q.ch[(size_t) c].mute; }); return; }
            if (solo (i).expanded (2, 1).contains (e.position)) { const bool only = e.mods.isShiftDown(); p.edit ([=] (Project& q) { const bool on = ! q.ch[(size_t) c].solo; if (only) for (auto& x : q.ch) x.solo = false; q.ch[(size_t) c].solo = on; }); return; }
            if (number (i).contains (e.position)) { p.select (i); return; }
            if (lane (i).contains (e.position)) { ch = i; what = e.mods.isShiftDown() ? 2 : 1; }
        }
        if (ch < 0) return; if (e.mods.isPopupMenu()) { learnMenu (id()); what = 0; return; }
        p.select (ch); if (what == 1 && std::abs (e.position.y - capY (ch)) > 13) change (id(), (bottom (ch) - e.position.y) / (bottom (ch) - top (ch))); v0 = p.get (id());
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (what == 1) change (id(), v0 - (float) e.getDistanceFromDragStartY() / (bottom (ch) - top (ch))); else if (what == 2) change (id(), v0 + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 120); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (what) change (id(), what == 2 ? 0.5f : 0.7f); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { for (int i = 0; i < 16; ++i) if (lane (i).contains (e.position)) { const auto k = (e.mods.isShiftDown() ? "pan:" : "volume:") + String (i + 1); change (k, p.get (k) + (w.deltaY + w.deltaX) * 0.1f); } }
};

//============================================================================== la pantalla de la foto
static String soundTitle (const std::string& source)      // "AKAI/3039 HOUSEDR/~HOUC PX01 SA@1.2;0|..." -> "AKAI HOUC PX01 SA +1"
{
    const String s (source); if (! s.startsWith ("AKAI/")) return s; const auto first = s.upToFirstOccurrenceOf ("|", false, false).upToFirstOccurrenceOf ("@", false, false).fromLastOccurrenceOf ("/", false, false).trimCharactersAtStart ("~"); int more = 0; for (auto c : s) more += c == '|'; return "AKAI " + first + (more ? " +" + String (more) : String());
}
class KingstonEditor::Glass final : public Ctl
{
public:
    explicit Glass (KingstonEditor& e) : Ctl (e) { setTooltip ("Clic: ampliar la pantalla con todas sus paginas. Clic en RIDDIM: elegir otro. Rueda sobre TEMPO o SWING: cambiarlos"); }
    static float line (int i) { return 12.0f + (float) i * 13.3f; }
    void paint (Graphics& g) override
    {
        if (! p.powered()) { g.setColour (juce::Colours::black.withAlpha (0.82f)); g.fillRect (getLocalBounds()); return; }
        const auto& P = p.project(); const auto& c = p.patch(); const Colour ink (0xff0c3f3c); const int t = (int) p.tick(); const bool now = juce::Time::getMillisecondCounter() < ed.hintUntil;
        const String bank = c.engine == Engine::FM ? "FM " + String (c.fm.name) : c.engine == Engine::Analog ? String ("ANALOG CS") : soundTitle (c.source);
        const String s[6] = { "RIDDIM: " + String (P.name), "TEMPO: " + String (P.bpm, 1) + " BPM", "SWING: " + String (juce::roundToInt (nearestSwing (P.clock, P.swing))) + "%", p.counting() ? String ("SEQ: CUENTA...") : p.playing() ? "SEQ: " + String (t / kTicksBar + 1).paddedLeft ('0', 3) + "." + String (t % kTicksBar / kPpq + 1) + "." + String (t % kPpq).paddedLeft ('0', 2) : "SEQ: " + String (clocks()[(size_t) P.clock].ppq) + " PPQN",
            "CH " + String (p.selected() + 1).paddedLeft ('0', 2) + ": " + String (c.name), p.learning().isNotEmpty() ? String ("MIDI: MUEVE UNA PERILLA") : now ? ed.hint : "BANK: " + bank };
        g.setFont (lcdFont (12.6f));
        for (int i = 0; i < 6; ++i)
        {
            auto r = RectF (9, line (i) - 7, i == 0 ? 208.0f : i == 5 && now ? 208.0f : 112.0f, 14); const auto u = s[i].toUpperCase();
            g.setColour (ink.withAlpha (0.16f)); g.drawFittedText (u, r.translated (0.7f, 0.7f).toNearestInt(), Justification::centredLeft, 1, 0.75f); g.setColour (ink); g.drawFittedText (u, r.toNearestInt(), Justification::centredLeft, 1, 0.75f);
        }
        // onda de lo que suena y niveles de los 16 canales, donde los tiene la foto
        auto w = RectF (129, 22, 86, 27); g.setColour (ink); g.fillRect (w.getX(), w.getY(), 0.8f, w.getHeight()); for (float x = w.getX(); x < w.getRight(); x += 3) g.fillRect (x, w.getBottom(), 1.7f, 0.7f);
        const int head = p.scopeAt.load(); for (int i = 0; i < 42; ++i) { const float v = juce::jlimit (-1.0f, 1.0f, p.scope[(size_t) ((head + i * 3) & 127)].load() * 1.6f), h = std::abs (v) * 12; g.fillRect (w.getX() + 2 + (float) i * 2, w.getCentreY() - (v > 0 ? h : 0), 1.4f, juce::jmax (0.7f, h)); }
        auto b = RectF (129, 56, 86, 27); g.drawRect (b, 0.9f); g.fillRect (b.getX(), b.getBottom() - 6, b.getWidth(), 0.7f);
        for (int i = 0; i < 16; ++i) { const float x = b.getX() + 3 + (float) i * 5.1f, db = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (p.meter (i), -42.0f) + 42) / 42); for (int k = 0; k < juce::roundToInt (db * 8); ++k) g.fillRect (x, b.getBottom() - 8.6f - (float) k * 2.2f, 3.7f, 1.6f); g.setOpacity (P.ch[(size_t) i].mute ? 0.25f : 1.0f); g.fillRect (x + (i == p.selected() ? 0.0f : 1.0f), b.getBottom() - 4, i == p.selected() ? 3.7f : 1.7f, 2.2f); g.setOpacity (1); }
    }
    void mouseDown (const juce::MouseEvent& e) override { if (e.position.y < line (0) + 7) ed.showBrowser (0); else ed.setPage (ed.page); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int d = w.deltaY > 0 ? 1 : -1, i = juce::jlimit (0, 5, (int) ((e.position.y - 5) / 13.3f));
        if (i == 1) p.edit ([d] (Project& q) { q.bpm = juce::jlimit (40.0, 250.0, std::round (q.bpm * 2 + d) / 2); }, "bpm"); else if (i == 2) p.setSwing (d); else if (i == 4) p.select ((p.selected() + 16 - d) % 16);
    }
};

#include "KingstonLcd.h"
#include "KingstonBrowser.h"
#include "KingstonTracks.h"

//============================================================================== chasis
class KingstonEditor::Content final : public juce::Component
{
public:
    explicit Content (KingstonEditor& e) : ed (e) { setInterceptsMouseClicks (false, true); }
    KingstonEditor& ed;
    void paint (Graphics& g) override
    {
        // la foto ya reducida al tamano exacto de la ventana: nitida y sin coste al repintar
        const auto k = g.getInternalContext().getPhysicalPixelScaleFactor(); const int w = juce::roundToInt ((float) getWidth() * k), h = juce::roundToInt ((float) getHeight() * k);
        if (ed.chassis.getWidth() != w || ed.chassis.getHeight() != h) { static const auto full = juce::ImageCache::getFromMemory (KingstonData::kingston_panel_jpg, KingstonData::kingston_panel_jpgSize); ed.chassis = shrink (full, w, h); }
        g.drawImage (ed.chassis, getLocalBounds().toFloat());
    }
    // reduccion por areas (promedio), en dos pasos
    static juce::Image shrink (const juce::Image& src, int w, int h)
    {
        w = juce::jlimit (8, src.getWidth(), w); h = juce::jlimit (8, src.getHeight(), h); juce::Image out (juce::Image::RGB, w, h, false); const juce::Image::BitmapData a (src, juce::Image::BitmapData::readOnly); juce::Image::BitmapData b (out, juce::Image::BitmapData::writeOnly);
        const double sx = (double) src.getWidth() / w, sy = (double) src.getHeight() / h; std::vector<float> row ((size_t) w * 3);
        for (int y = 0; y < h; ++y)
        {
            std::fill (row.begin(), row.end(), 0.0f); const double y0 = y * sy, y1 = juce::jmin ((double) src.getHeight(), y0 + sy); float tot = 0;
            for (int q = (int) y0; q < y1; ++q) { const float fy = (float) (juce::jmin (y1, q + 1.0) - juce::jmax (y0, (double) q)); tot += fy;
                for (int x = 0; x < w; ++x) { const double x0 = x * sx, x1 = juce::jmin ((double) src.getWidth(), x0 + sx); for (int r = (int) x0; r < x1; ++r) { const float f = fy * (float) (juce::jmin (x1, r + 1.0) - juce::jmax (x0, (double) r)); const auto* s = a.getPixelPointer (r, q); for (int c = 0; c < 3; ++c) row[(size_t) x * 3 + (size_t) c] += f * s[c]; } } }
            for (int x = 0; x < w; ++x) { auto* d = b.getPixelPointer (x, y); for (int c = 0; c < 3; ++c) d[c] = (juce::uint8) juce::jlimit (0, 255, juce::roundToInt (row[(size_t) x * 3 + (size_t) c] / (tot * (float) sx))); }
        }
        return out;
    }
};

//==============================================================================
template <typename T, typename... A> T* KingstonEditor::add (RectF r, A&&... a) { auto* c = new T (*this, std::forward<A> (a)...); controls.add (c); content->addAndMakeVisible (c); c->setBounds (r.toNearestInt()); return c; }

KingstonEditor::KingstonEditor (KingstonProcessor& q) : juce::AudioProcessorEditor (q), proc (q)
{
    content = std::make_unique<Content> (*this); addAndMakeVisible (*content); content->setBounds (0, 0, (int) kW, (int) kH);
    build();
    setWantsKeyboardFocus (true);
    float s = 1; if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) s = juce::jmin (1.6f, (float) d->userBounds.getWidth() * 0.96f / kW, ((float) d->userBounds.getHeight() * 0.9f - 62) / kH);
    setSize (juce::roundToInt (kW * juce::jmax (0.5f, s)), juce::roundToInt (kH * juce::jmax (0.5f, s)));
    startTimerHz (30);
    // pruebas: KINGSTON_TEST="riddim=3;page=1;view=2;browser=1;select=8;play" prepara la captura de BRIDGE_SNAPSHOT
    for (auto& t : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("KINGSTON_TEST", {}), ";", {}))
    {
        const int v = t.fromFirstOccurrenceOf ("=", false, false).getIntValue();
        if (t.startsWith ("riddim")) proc.loadRiddim (v); else if (t.startsWith ("page")) setPage (v); else if (t.startsWith ("view")) setView (v); else if (t.startsWith ("browser")) showBrowser (v); else if (t.startsWith ("select")) { proc.select (v); if (view == 2) grid->focus(); }
        else if (t == "play") proc.play(); else if (t.startsWith ("live")) openMachine (v); else if (t == "take") { String m; proc.takeFromChannel (m); } else if (t == "noteon") { proc.keyDown (60, 0.9f); proc.keyDown (64, 0.9f); proc.keyDown (66, 0.9f); } else if (t.startsWith ("levels")) proc.levels = (KingstonProcessor::Levels) v;
    }
}
KingstonEditor::~KingstonEditor() { stopTimer(); proc.machineShown = -1; browser.reset(); room.reset(); }

//============================================================================== una maquina en vivo a pantalla completa
class KingstonEditor::Room final : public juce::Component, private juce::Timer
{
public:
    Room (KingstonEditor& e, int m) : ed (e), machine (m), inside (e.proc.rack.view (m))
    {
        if (inside) addAndMakeVisible (*inside);
        auto& p = ed.proc; back.setButtonText ("VOLVER A LA KINGSTON"); back.onClick = [q = juce::Component::SafePointer<KingstonEditor> (&e)] { juce::MessageManager::callAsync ([q] { if (q) q->closeMachine(); }); };
        sync.setButtonText ("SIGUE EL PLAY Y EL TEMPO"); sync.setClickingTogglesState (true); sync.setToggleState (p.rack.sync, juce::dontSendNotification); sync.onClick = [this, &p] { p.rack.sync = sync.getToggleState(); };
        off.setButtonText ("APAGAR"); off.onClick = [q = juce::Component::SafePointer<KingstonEditor> (&e), m] { juce::MessageManager::callAsync ([q, m] { if (q) { q->closeMachine(); q->proc.edit ([m] (Project& z) { for (auto& c : z.ch) if (LiveRack::route (c.source) >= 0 && LiveRack::route (c.source) / 16 == m) { c.source = "DMX/Kick"; c.name = "Canal libre"; } }); q->proc.rack.stop (m); } }); };
        for (auto* b : { &back, &sync, &off }) { b->setWantsKeyboardFocus (false); b->setColour (juce::TextButton::buttonColourId, Colour (0xff2c2e31)); b->setColour (juce::TextButton::buttonOnColourId, Colour (0xff1f6b65)); addAndMakeVisible (b); } startTimerHz (2);
    }
    ~Room() override { stopTimer(); inside.reset(); }
    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff121314)); static const char* const how[LiveRack::Count] = { "Para que siga el tempo: EDIT + SEQ/SONG, CLOCK SOURCE=MIDI", "Para que siga el tempo: SYNC, elige MIDI", "Sus 24 instrumentos responden a las notas de los pads y del teclado", "Elige patch en su panel y tocala con el teclado o el secuenciador", "Mueve sus controles: es el sintetizador entero", "Para que siga el tempo, pon su reloj en MIDI", "Elige una de sus 192 voces y tocala", "Sigue sola el PLAY y el reloj; sus 16 sonidos responden a los pads", "Sigue sola el PLAY y el reloj; sus 16 pads responden a los de la Kingston", "Elige una de sus 192 memorias y tocala", "Elige uno de sus 64 patches y tocalo; en los Multi-Set, cada canal MIDI es un instrumento", "Sigue sola el PLAY y el tempo. SONIDOS DEL RIDDIM pone los de este riddim en sus pads", "Elige programa o combinacion y tocala; en COMBI y SEQ, cada canal MIDI es una parte", "Elige preset y tocala; en MULTI, cada canal MIDI es un instrumento", "Elige programa o combinacion y tocala; en SEQ, cada canal MIDI es una pista. RIDDIMS la llena", "Carga un banco de tus discos y toca; en MULTI, cada canal MIDI es un preset. RIDDIMS la llena", "Carga un disco y toca sus sonidos. RIDDIMS la llena" };
        int ch = 0; for (int i = kChannels; --i >= 0;) if (const int r = LiveRack::route (ed.proc.project().ch[(size_t) i].source); r >= 0 && r / 16 == machine) ch = i + 1;
        g.setFont (face (15)); g.setColour (kCream); g.drawFittedText (String (LiveRack::name (machine)) + " en vivo   -   " + (ch ? "canal " + String (ch) + " de la Kingston: volumen, mute, solo, eco y reverb" : String ("sin canal: no suena")) + "   -   " + how[machine], 10, 0, getWidth() - 480, 36, Justification::centredLeft, 1, 0.6f);
    }
    void resized() override
    {
        tries = 0; auto r = getLocalBounds(); auto t = r.removeFromTop (36).reduced (4, 5); back.setBounds (t.removeFromRight (180)); t.removeFromRight (5); off.setBounds (t.removeFromRight (76)); t.removeFromRight (5); sync.setBounds (t.removeFromRight (200));
        if (inside == nullptr) return; auto* ae = dynamic_cast<juce::AudioProcessorEditor*> (inside.get());
        if (ae != nullptr && ae->getWidth() > 0) { if (natural.isEmpty()) natural = ae->getLocalBounds(); const float k = juce::jmin ((float) r.getWidth() / (float) natural.getWidth(), (float) r.getHeight() / (float) natural.getHeight()); wanted = juce::Rectangle<int> (juce::roundToInt ((float) natural.getWidth() * k), juce::roundToInt ((float) natural.getHeight() * k)).withCentre (r.getCentre()); ae->setTransform ({}); ae->setBounds (wanted); }
        else inside->setBounds (r);
    }
private:
    // un plugin (la MPC3000) recupera su tamano propio al mostrarse: se le vuelve a dar el de la ventana
    void timerCallback() override { repaint (0, 0, getWidth(), 36); if (inside && ! wanted.isEmpty() && std::abs (inside->getHeight() - wanted.getHeight()) > 2 && tries < 6) { ++tries; inside->setBounds (wanted); } }
    KingstonEditor& ed; int machine; std::unique_ptr<juce::Component> inside; juce::Rectangle<int> natural, wanted; int tries = 0; juce::TextButton back, sync, off;
};
void KingstonEditor::openMachine (int m) { closeMachine(); proc.useMachine (m, proc.selected()); room = std::make_unique<Room> (*this, m); machineOpen = m; proc.machineShown = m; addAndMakeVisible (*room); room->setBounds (getLocalBounds()); }
void KingstonEditor::closeMachine() { room.reset(); machineOpen = -1; proc.machineShown = -1; grabKeyboardFocus(); }
void KingstonEditor::paint (Graphics& g) { g.fillAll (Colour (0xff1a1a1b)); }
void KingstonEditor::resized() { const float s = juce::jmin ((float) getWidth() / kW, (float) getHeight() / kH); content->setTransform (juce::AffineTransform::scale (s)); if (room) room->setBounds (getLocalBounds()); }

void KingstonEditor::build()
{
    auto& p = proc; using P = KingstonProcessor; namespace sk = kingston_skin;
    auto at = [] (float x, float y, float w, float h) { return RectF (w, h).withCentre ({ PX (x), PY (y) }); };        // centro en la foto, tamano en unidades
    // perilla: centro de la foto, radio de agarre, aguja de r0 a r1
    auto knob = [&] (float x, float y, float r, const char* id, float r0, float r1, float w = 1.5f) { return add<Rotary> (at (x, y, r * 2, r * 2), String (id), juce::Point<float> (r, r), r0, r1, w); };
    auto lamp = [&] (float x, float y, float w, float h, const sk::Piece* k, std::function<bool()> lit, std::function<void (Lamp&)> f, const char* tip) { return add<Lamp> (at (x, y, w, h), k, std::move (lit), std::move (f), String (tip)); };
    auto never = [] { return false; };

    //--- DRUM & SEQUENCER
    pads = add<Pads> ({ PX (281), PY (573), 206, 205 });
    lamp (315, 1302, 33, 33, &sk::play, [&p] { return p.playing(); }, [&p] (Lamp&) { p.play(); }, "PLAY (barra espaciadora)");
    lamp (406, 1302, 28, 28, &sk::stop, nullptr, [&p] (Lamp&) { p.stop(); }, "STOP (barra espaciadora)");
    lamp (498, 1302, 33, 33, &sk::rec, [this, &p] { return p.recording() && (p.playing() || blink); }, [&p] (Lamp&) { p.toggleRecord(); }, "REC: arma la grabacion; luego PLAY. Tambien se puede pulsar sonando");
    lamp (590, 1302, 28, 28, &sk::tap, nullptr, [&p] (Lamp&) { p.tapTempo(); }, "TAP TEMPO: pulsa a tiempo");
    lamp (709, 1299, 44, 44, &sk::siren, [&p] { return p.siren.load(); }, [&p] (Lamp&) { p.siren = true; }, "DUB SIREN: suena mientras la mantienes")->release = [&p] (Lamp&) { p.siren = false; };
    knob (834, 1298, 15, "fx.sirenPitch", 2, 10.5f);

    //--- FM ENGINE
    static constexpr float fx[6] = { 1008, 1068, 1128, 1187, 1247, 1306 };
    for (int i = 0; i < 6; ++i) add<Fader> (RectF (PX (fx[i]) - 10, PY (590), 20, 50), String(), sk::capOp, 13.0f, 38.0f, i);
    add<Algorithm> ({ PX (985), PY (772), 124, 47 });
    add<Selector> (at (1452, 652, 40, 40), String(), juce::Point<float> (20, 20), 0.0f, 0.0f, 0.0f)->setTooltip ("ALGORITHM: arrastra para elegir el algoritmo FM");
    knob (1452, 829, 17, "k21", 2, 11);

    //--- ANALOG CS01 / VCF
    add<Slide> (RectF (PX (985), PY (1050), 62, 36), PX (1008) - PX (985), std::vector<float> { 6.7f, 17, 27.3f }, [&p] { if (p.patch().engine != Engine::Analog) return -1; const int w = (int) (p.patch().k[kX1] * 4 + 0.5f); return w <= 1 ? 0 : w == 2 ? 1 : 2; },
        [this, &p] (int i)
        {
            // repetir en SAW da triangulo, y en PULSE, pulso con PWM
            const auto& q = p.patch(); const int was = q.engine == Engine::Analog ? (int) (q.k[kX1] * 4 + 0.5f) : -1; int w = i < 0 ? 1 : i + 1; if (w == 1 && was == 1) w = 0; if (w == 3 && was == 3) w = 4; const int c = p.selected();
            p.edit ([c, w] (Project& z) { auto& x = z.ch[(size_t) c]; if (x.engine != Engine::Analog) { x.engine = Engine::Analog; x.engineDefaults(); x.oneShot = false; } x.k[kX1] = (float) w / 4; }); touched ("ONDA", kWaves[w]);
        }, "Onda analogica (pone el canal en ANALOG). Otro clic en SAW: triangulo. Otro clic en PULSE: PWM");
    knob (1267, 1095, 25, "k0", 8, 19, 2.2f); knob (1452, 1098, 17, "k1", 2, 11); knob (1070, 1274, 17, "k15", 2, 11); knob (1270, 1274, 17, "k17", 2, 11); knob (1452, 1276, 17, "k2", 2, 11);

    //--- centro
    glass = add<Glass> ({ PX (1680), PY (583), 224, 90.7f });
    add<Dial> (at (1737, 1066, 68, 68), [this] (int n) { openLcd(); lcd->nudge (n); });
    static const char* const digits[10] = { "7", "8", "9", "4", "5", "6", "1", "2", "3", "0" };
    for (int i = 0; i < 10; ++i) { const float x = i == 9 ? 2043.0f : 1960.0f + (float) (i % 3) * 83.0f, y = i == 9 ? 1247.0f : 1018.0f + (float) (i / 3) * 76.5f; const char* d = digits[i]; lamp (x, y, 23, 18, nullptr, never, [this, d] (Lamp&) { openLcd(); lcd->type (d); }, "Escribe el valor del dato marcado y acepta con CURSOR"); }
    struct A { float x, y; int d; }; for (auto a : { A { 2237, 1094, -1 }, { 2390, 1094, 1 }, { 2314, 1018, -4 }, { 2314, 1171, 4 } }) lamp (a.x, a.y, 23, 18, nullptr, never, [this, a] (Lamp&) { openLcd(); lcd->move (a.d); }, "Mueve la marca en la pantalla");
    lamp (1645, 1309, 32, 25, &sk::engRed, [&p] { return p.patch().engine == Engine::FM; }, [this] (Lamp&) { showBrowser (3); }, "FM DX / TX: programas FM y los 192 del DX100 de tu ROM");
    lamp (1735, 1309, 32, 25, &sk::engAmber, [&p] { return p.patch().engine == Engine::Analog; }, [this] (Lamp&) { showBrowser (1); }, "ANALOG CS01: sonidos analogicos y todos los presets");
    lamp (1826, 1309, 27, 20, &sk::engGrey, [&p] { return p.patch().engine == Engine::Rompler; }, [this] (Lamp&) { showBrowser (2); }, "M1, D50, U110, PROTEUS: los presets de tus maquinas");
    lamp (1960, 1309, 24, 18, &sk::engGrey, nullptr, [this] (Lamp&) { openLcd(); lcd->type ("ENTER"); }, "CURSOR: acepta el numero escrito o cambia el dato marcado");
    lamp (2127, 1309, 24, 18, &sk::engGrey, nullptr, [this] (Lamp&) { setView ((view + 1) % 4); }, "LAYOUT: teclado, pasos, piano roll o pistas");
    add<Slide> (RectF (PX (2245), PY (1256), 58, 40), PX (2271) - PX (2245), std::vector<float> { 4.8f, 13.4f, 21.8f, 30.4f }, [&p] { const auto c = p.patch().color; return c == Color::Clean ? 0 : c == Color::MPC60 ? 1 : c == Color::SP1200 ? 2 : 3; },
        [this, &p] (int i)
        {
            const int c = p.selected(); auto set = [this, &p, c] (Color k) { p.edit ([=] (Project& q) { q.ch[(size_t) c].color = k; }); touched ("SAMPLER COLOR", kColorNames[(int) k]); };
            if (i >= 0) { const Color t[4] = { Color::Clean, Color::MPC60, Color::SP1200, Color::HR16 }; set (t[i]); return; }
            juce::PopupMenu m; for (int k = 0; k < kNumColors; ++k) m.addItem (kColorNames[k], true, (int) p.patch().color == k, [set, k] { set ((Color) k); }); m.showMenuAsync (juce::PopupMenu::Options());
        }, "SAMPLER COLOR del canal elegido. Clic derecho: tambien DMX, TR707 y ASR10");

    //--- envolventes
    static constexpr float ex[4] = { 2556, 2641, 2727, 2812 }; const sk::Piece *cf[4] = { &sk::capF0, &sk::capF1, &sk::capF2, &sk::capF3 }, *ca[4] = { &sk::capA0, &sk::capA1, &sk::capA2, &sk::capA3 };
    for (int i = 0; i < 4; ++i) { add<Fader> (RectF (PX (ex[i]) - 14, PY (590), 28, 100), "k" + String (3 + i), *cf[i], 15.0f, 81.0f); add<Fader> (RectF (PX (ex[i]) - 14, PY (1040), 28, 100), "k" + String (7 + i), *ca[i], 15.5f, 81.5f); }

    //--- MIXER y DUB FX
    mixer = add<Mixer> ({ PX (Mixer::X0), PY (Mixer::Y0), 180, 282 });
    add<DelayTime> (at (3583, 642, 34, 34), String(), juce::Point<float> (17, 17), 1.5f, 8.5f, 1.5f)->setTooltip ("TIME: tiempo del eco, a tempo"); knob (3720, 642, 17, "fx.delayFeedback", 1.5f, 8.5f); knob (3585, 799, 17, "fx.springMix", 1.5f, 8.5f);
    add<Throw> (at (3705, 800, 32, 34));
    lamp (3640, 972, 64, 20, nullptr, never, [this] (Lamp& b) { exportMenu (b); }, "EXPORT STEMS: guarda cada canal en su WAV");
    add<Fader> (RectF (PX (3567) - 16, PY (1050), 32, 100), String ("fx.master"), sk::capMaster, 17.0f, 79.0f); vu = add<Vu> ({ PX (3662) - 7, PY (1311) + 4 - 88, 38, 88 });

    //--- teclado, ruedas y octava
    lamp (301, 1569, 24, 15, nullptr, never, [this] (Lamp&) { octave = juce::jmax (-3, octave - 1); touched ("OCTAVA", String (octave)); keys->repaint(); }, "Una octava abajo"); lamp (434, 1569, 24, 15, nullptr, never, [this] (Lamp&) { octave = juce::jmin (3, octave + 1); touched ("OCTAVA", String (octave)); keys->repaint(); }, "Una octava arriba");
    add<Wheel> ({ PX (264), PY (1662), 62 * S3, 214 * S3 }, proc.bend, true); add<Wheel> ({ PX (400), PY (1662), 60 * S3, 214 * S3 }, proc.mod, false);
    keys = add<Keys> ({ PX (555), PY (1466), 1071.7f, 176.7f }); grid = add<Grid> ({ PX (555), PY (1466), 1071.7f, 176.7f }); grid->setVisible (false);
    tracks = add<Tracks> ({ PX (555), PY (1466) - 172, 1071.7f, 176.7f + 172 }); tracks->setVisible (false);

    //--- franja bajo el instrumento: lo que la foto no tiene
    float x = 34; const float y1 = 633, y2 = 662; auto word = [] (const char* s) { return [s] { return String (s); }; };
    auto key = [&] (float y, float w, std::function<String()> l, std::function<bool()> lit, std::function<void (KeyCap&)> f, const char* tip) { auto* k = add<KeyCap> (RectF (x, y, w, 27), std::move (l), std::move (lit), std::move (f), String (tip)); x += w; return k; };
    key (y1, 82, word ("RIDDIMS"), [this] { return browserIs (0); }, [this] (KeyCap&) { showBrowser (0); }, "Elegir riddim"); key (y1, 82, word ("SONIDOS"), [this] { return browserIs (1); }, [this] (KeyCap&) { showBrowser (1); }, "Presets por tipo"); key (y1, 86, word ("MAQUINAS"), [this] { return browserIs (2); }, [this] (KeyCap&) { showBrowser (2); }, "Presets originales de tus maquinas"); key (y1, 100, word ("MI BIBLIOTECA"), [this] { return browserIs (4); }, [this] (KeyCap&) { showBrowser (4); }, "Tus muestras");
    key (y1, 82, word ("PANTALLA"), [this] { return lcdOpen; }, [this] (KeyCap&) { if (lcdOpen) closeLcd(); else openLcd(); }, "Ampliar la pantalla: sonido, efectos, sampler, cancion..."); x += 10;
    key (y1, 82, word ("FULL LEVEL"), [&p] { return p.fullLevel; }, [&p] (KeyCap&) { p.fullLevel = ! p.fullLevel; }, "Todos los golpes a fuerza 127");
    key (y1, 112, [&p]() -> String { return p.levels == P::Levels::Velocity ? "16 LEVELS: FUERZA" : p.levels == P::Levels::Pitch ? "16 LEVELS: TONO" : "16 LEVELS"; }, [&p] { return p.levels != P::Levels::Off; }, [&p] (KeyCap&) { p.levels = p.levels == P::Levels::Off ? P::Levels::Velocity : p.levels == P::Levels::Velocity ? P::Levels::Pitch : P::Levels::Off; }, "Los 16 pads tocan el canal elegido con 16 fuerzas o 16 tonos");
    key (y1, 94, word ("NOTE REPEAT"), [&p] { return p.noteRepeat(); }, [&p] (KeyCap&) { p.setNoteRepeat (! p.noteRepeat()); }, "Mientras mantienes un pad o tecla, se repite al valor de CORRECCION, con swing"); key (y1, 70, word ("ERASE"), [&p] { return p.erasing(); }, [&p] (KeyCap&) { p.setErase (! p.erasing()); }, "Con ERASE encendido manten un pad: sonando borra lo que pasa; parada borra todo el canal"); x += 10;
    key (y1, 126, [&p] { return "CORRECCION " + String (kSteps[p.timingStep()]); }, never, [&p] (KeyCap& b) { juce::PopupMenu m; m.addSectionHeader (String (clocks()[(size_t) p.project().clock].name) + ": " + clocks()[(size_t) p.project().clock].about); for (int i : clocks()[(size_t) p.project().clock].steps) m.addItem (kSteps[i], true, i == p.timingStep(), [&p, i] { p.correctRiddim (i); }); { juce::PopupMenu c; for (int k = 0; k < (int) clocks().size(); ++k) c.addItem (String (clocks()[(size_t) k].name) + "   " + clocks()[(size_t) k].about, true, k == p.project().clock, [&p, k] { p.edit ([k] (Project& q) { q.clock = k; }); }); m.addSubMenu ("Secuenciador de...", c); } m.addSeparator(); m.addItem ("Cuantizar ahora este canal", [&p] { p.quantiseChannel(); }); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b)); }, "Timing Correct: ajusta las notas del riddim y lo que grabes a ese valor. OFF las devuelve a su sitio");
    key (y1, 62, word ("METRO"), [&p] { return p.metronome(); }, [&p] (KeyCap&) { p.setMetronome (! p.metronome()); }, "Metronomo (grabando suena siempre)"); key (y1, 76, word ("COUNT IN"), [&p] { return p.countInEnabled; }, [&p] (KeyCap&) { p.countInEnabled = ! p.countInEnabled; }, "Un compas de cuenta antes de grabar"); x += 10;
    key (y1, 78, word ("DESHACER"), never, [&p] (KeyCap&) { p.undo(); }, "Ctrl+Z"); key (y1, 74, word ("REHACER"), never, [&p] (KeyCap&) { p.redo(); }, "Ctrl+Y");
    x = 34; static const char* const views[4] = { "TECLADO", "PASOS", "PIANO ROLL", "PISTAS" }; for (int i = 0; i < 4; ++i) key (y2, i == 2 ? 82.0f : i == 1 ? 54.0f : i == 0 ? 70.0f : 60.0f, word (views[i]), [this, i] { return view == i; }, [this, i] (KeyCap&) { setView (i); }, i == 0 ? "Teclado de 5 octavas" : i == 1 ? "16 canales por 16 pasos" : i == 2 ? "Notas del canal elegido" : "Graba cada pista de cada secuencia, como en la MPC, con los sonidos de la Kingston o con cualquier maquina"); x += 10;
    for (int i = 0; i < 8; ++i) key (y2, 76, [&p, i] { return i < (int) p.project().pats.size() ? String (i + 1) + " " + String (p.project().pats[(size_t) i].name) : String ("-"); }, [this, &p, i] { return i < (int) p.project().pats.size() && (i == p.editPattern() || (i == p.queued() && blink)); }, [&p, i] (KeyCap&) { if (i < (int) p.project().pats.size()) p.choosePattern (i); }, "Secuencias: sonando, la que eliges entra al acabar la actual");
    key (y2, 104, word ("SECUENCIA..."), never, [this] (KeyCap& b) { lcd->patternMenu (b); }, "Nueva, copiar, borrar, duracion, tono, nombre"); key (y2, 80, word ("CANCION"), [&p] { return p.songMode(); }, [this, &p] (KeyCap&) { if (p.project().song.empty()) setPage (6); else p.setSongMode (! p.songMode()); }, "Toca las secuencias en el orden de la pagina CANCION"); x += 10;
    key (y2, 30, word ("<"), never, [this] (KeyCap&) { bar = juce::jmax (0, bar - 1); content->repaint(); }, "Compas anterior"); key (y2, 104, [this, &p] { bar = juce::jmin (bar, p.project().pats[(size_t) p.editPattern()].bars - 1); return "COMPAS " + String (bar + 1) + " / " + String (p.project().pats[(size_t) p.editPattern()].bars); }, never, nullptr, "Compas que se ve en PASOS"); key (y2, 30, word (">"), never, [this] (KeyCap&) { ++bar; content->repaint(); }, "Compas siguiente");

    //--- pantalla ampliada
    lcd = add<Lcd> ({ PX (2016) - 253, PY (720) - 150, 506, 325 }); lcd->setVisible (false);
    shut = add<KeyCap> (RectF (PX (2016) + 253 - 74, PY (720) + 177, 74, 25), word ("CERRAR"), never, [this] (KeyCap&) { closeLcd(); }, String ("Esc")); shut->setVisible (false);
}
bool KingstonEditor::browserIs (int c) const { return browser != nullptr && browser->category() == c; }
void KingstonEditor::openLcd() { if (lcdOpen) return; lcdOpen = true; lcd->setVisible (true); lcd->toFront (false); shut->setVisible (true); shut->toFront (false); if (browser) browser->toFront (false); content->repaint(); }
void KingstonEditor::closeLcd() { lcdOpen = false; lcd->setVisible (false); shut->setVisible (false); content->repaint(); }

void KingstonEditor::setView (int v) { view = v; keys->setVisible (v == 0); grid->setVisible (v == 1 || v == 2); tracks->setVisible (v == 3); if (v == 3) tracks->toFront (false); if (v == 2) grid->focus(); content->repaint(); }
void KingstonEditor::setPage (int i) { page = i; openLcd(); lcd->reset(); content->repaint(); }
void KingstonEditor::touched (const String& l, const String& v) { hint = l + ": " + v; hintUntil = juce::Time::getMillisecondCounter() + 2500; lcd->repaint(); glass->repaint(); }
void KingstonEditor::showBrowser (int c)
{
    if (browser != nullptr && browser->category() == c) { browser.reset(); return; }
    browser = std::make_unique<Browser> (*this, c); content->addAndMakeVisible (*browser); browser->setBounds (216, 24, 884, 590); browser->start();
}
void KingstonEditor::timerCallback()
{
    if (browser) browser->sync();
    ++frame; const bool b = frame / 10 % 2 == 0; if (b != blink) { blink = b; if (proc.recording() || proc.queued() >= 0) content->repaint(); }
    pads->tick(); vu->repaint(); mixer->repaint(); glass->repaint();
    // estados que no pasan por el proyecto
    const auto st = (juce::uint32) ((proc.playing() ? 1 : 0) | (proc.recording() ? 2 : 0) | (proc.powered() ? 4 : 0) | (proc.siren.load() ? 8 : 0) | (proc.delayThrow.load() ? 16 : 0) | (int) proc.levels << 5 | (proc.fullLevel ? 128 : 0) | (proc.countInEnabled ? 256 : 0) | (proc.noteRepeat() ? 512 : 0) | (proc.erasing() ? 1024 : 0) | (proc.metronome() ? 2048 : 0) | (proc.queued() + 1) << 12 | proc.pattern() << 20) ^ (proc.exportProgress() >= 0 ? (juce::uint32) (proc.exportProgress() * 100) << 27 : 0);
    if (shownRev != proc.revision() || st != lastState) { shownRev = proc.revision(); lastState = st; content->repaint(); return; }
    if (proc.playing() || proc.samplerState() != KingstonProcessor::SamplerState::Idle || page == 5 || frame % 15 == 0) { lcd->repaint(); if (grid->isVisible()) grid->repaint(); if (tracks->isVisible()) tracks->repaint(); }
    if (keys->isVisible() && (proc.playing() || frame % 3 == 0)) keys->repaint();
}

bool KingstonEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey) { if (proc.playing()) proc.stop(); else proc.play(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { proc.undo(); return true; }
    if (k == juce::KeyPress ('y', juce::ModifierKeys::commandModifier, 0)) { proc.redo(); return true; }
    if (k == juce::KeyPress::escapeKey && browser) { browser.reset(); content->repaint(); return true; }
    if (k == juce::KeyPress::escapeKey && lcdOpen) { closeLcd(); return true; }
    return String ("awsedftgyhujkolp").containsChar ((juce::juce_wchar) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode())) && ! k.getModifiers().isCommandDown();
}
bool KingstonEditor::keyStateChanged (bool)
{
    static const char* const row = "awsedftgyhujkolp"; if (juce::ModifierKeys::currentModifiers.isCommandDown()) return false;
    bool used = false;
    for (int i = 0; row[i] != 0; ++i)
    {
        const bool down = juce::KeyPress::isKeyCurrentlyDown (row[i]); const int code = i;
        if (down == (heldKeys.count (code) > 0)) continue; used = true; const int n = (proc.patch().mono && proc.selected() >= 8 && proc.selected() < 10 ? 36 : 60) + octave * 12 + i;
        if (down) { heldKeys.insert (code); proc.keyDown (n, 0.8f); } else { heldKeys.erase (code); for (int o = 0; o < 128; ++o) if (o % 12 == n % 12 && proc.keyboard.isNoteOn (1, o)) proc.keyUp (o); }
    }
    return used;
}
void KingstonEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    const auto q = pads->getLocalPoint (this, juce::Point<int> (x, y)).toFloat(); int c = pads->getLocalBounds().toFloat().contains (q) ? pads->padAt (q) : proc.selected(); String msg;
    for (auto& f : files) { proc.loadFile (juce::File (f), juce::jlimit (0, 15, c), msg); if (KingstonProcessor::isAudio (juce::File (f)) && c < 15) ++c; }
    say (msg);
}
void KingstonEditor::loadDialog()
{
    xstudio::chooseFile ("Cargar en el canal " + String (proc.selected() + 1), proc.libraryFolder(), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg;*.snd;*.sf2;*.syx;*.mid;*.json;*.bin", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe = juce::Component::SafePointer<KingstonEditor> (this)] (const juce::File& f) { if (safe) { String m; safe->proc.loadFile (f, safe->proc.selected(), m); safe->say (m); } });
}
void KingstonEditor::exportMenu (juce::Component& t)
{
    juce::PopupMenu m; auto& p = proc;
    auto go = [this, &p] (bool song, int bits, double rate) { KingstonProcessor::StemJob j; j.song = song; j.bits = bits; j.rate = rate; j.folder = xstudio::bridgeFolder ("Kingston").getChildFile ("Stems").getChildFile (juce::File::createLegalFileName (String (p.project().name)) + " " + xstudio::stamp()); say (p.exportStems (j) ? "Exportando pistas a " + j.folder.getFullPathName() : "Ya hay una exportacion en marcha"); };
    for (int s = 0; s < 2; ++s)
    {
        if (s == 1 && p.project().song.empty()) continue;
        juce::PopupMenu q; for (auto [b, r] : { std::pair (24, 48000.0), { 24, 44100.0 }, { 16, 44100.0 }, { 16, 48000.0 } }) q.addItem (String (b) + " bits / " + String (r / 1000, 1) + " kHz", [go, s, b = b, r = r] { go (s == 1, b, r); });
        m.addSubMenu (s ? "Pistas WAV: la cancion entera" : "Pistas WAV: esta secuencia", q);
    }
    m.addSeparator();
    m.addItem ("MIDI (.mid) con las 16 pistas...", [this, &p] { xstudio::chooseFile ("Exportar MIDI", xstudio::bridgeFolder ("Kingston").getChildFile (juce::File::createLegalFileName (String (p.project().name)) + ".mid"), "*.mid", juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this, &p] (const juce::File& f) { String s; p.exportMidi (f.withFileExtension ("mid"), s); say (s); }); });
    juce::PopupMenu mq; static const char* const maq[3] = { "ASR-10 (WAV para hacer su disco)", "SP-12 / SP-1200 (12 bits; a los pads si esta encendida en vivo)", "MPC60 / MPC3000 (.SND y WAV)" };
    for (int i = 0; i < 3; ++i) mq.addItem (maq[i], [this, i] { String s; const auto d = proc.exportMachine (i, s); say (s); d.revealToUser(); }); m.addSeparator(); m.addSubMenu ("Pasar los 16 sonidos a...", mq);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&t));
}

//============================================================================== Studio Bridge
juce::AudioProcessorEditor* makeKingstonEditor (KingstonProcessor& proc)
{
    auto* panel = new KingstonEditor (proc);
    auto* ed = new xstudio::BridgedEditor (proc, panel, KingstonEditor::kW / KingstonEditor::kH, "KINGSTON", kLcd);
    auto& bar = ed->getBar(); auto* b = &bar; auto* p = &proc;
    panel->say = [b] (String s) { b->say (s); }; proc.onMessage = [safe = juce::Component::SafePointer<xstudio::StudioBridgeBar> (b)] (String s) { if (safe) safe->say (s); };
    bar.isOn = [p] { return p->powered(); }; bar.setOn = [p, panel] (bool on) { p->setPowered (on); panel->repaint(); };
    bar.statusText = [p]() -> String { if (! p->powered()) return "Apagada: pulsa el boton de encendido"; return String (p->project().name) + (p->project().style.empty() ? String() : "  -  " + String (p->project().style)) + "  -  " + p->romStatus(); };
    bar.add ({ "Cargar...", "WAV, MP3, AIFF, FLAC, .SND de MPC, .syx, .mid o un proyecto .json (tambien arrastrando el archivo a un pad)", [panel, p] (juce::Component& c)
    {
        juce::PopupMenu m; m.addItem ("Un archivo...", [panel] { panel->loadDialog(); }); m.addSeparator(); m.addSectionHeader ("Recrear una cancion con tus sonidos y las maquinas");
        if (p->recreating()) m.addItem ("Parar", [p] { p->stopRecreating(); }); else for (int a = 0; a < 2; ++a) m.addItem (a ? "De una carpeta con sus pistas (_drums, _bass, _other)..." : "De un audio entero (se separa solo)...", [panel, p, a] { const auto flags = juce::FileBrowserComponent::openMode | (a ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles); xstudio::chooseFile (a ? "Carpeta con las pistas" : "La cancion", juce::File::getSpecialLocation (juce::File::userMusicDirectory), a ? "*" : "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg", flags, [panel, p] (const juce::File& f) { juce::String s; const auto out = f.getChildFile ("out"); p->recreate (out.isDirectory() ? out : f, s); panel->say (s); }); });
        m.addItem ("Abrir la carpeta de canciones recreadas", p->recreatedFolder().isDirectory(), false, [p] { p->recreatedFolder().revealToUser(); }); m.addSeparator(); m.addSectionHeader ("Hacer un riddim desde una grabacion tuya");
        const auto songs = KingstonProcessor::recordFolders(); int shown = 0;
        for (auto& f : songs) { if (++shown > 14) break; const auto w = f.findChildFiles (juce::File::findFiles, false, "*_drums.wav"); m.addItem (w[0].getFileNameWithoutExtension().upToLastOccurrenceOf ("_", false, false), [panel, p, f] { juce::String s; p->loadRecord (f, s); panel->say (s); }); }
        m.addItem (songs.isEmpty() ? "Carpeta con las pistas (_drums, _bass, _other)..." : "Otra carpeta con las pistas...", [panel, p] { xstudio::chooseFile ("Carpeta con las pistas", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [panel, p] (const juce::File& f) { juce::String s; const auto out = f.getChildFile ("out"); p->loadRecord (out.isDirectory() ? out : f, s); panel->say (s); }); });
        m.addSeparator(); m.addSectionHeader ("Cancion separada en pistas (carpeta de Retracker u otra)");
       #if JUCE_WINDOWS
        const auto local = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
       #else
        const auto local = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #endif
        const auto jobs = local.getChildFile ("Retracker").getChildFile ("jobs");
        for (int a = 0; a < 2; ++a) m.addItem (a ? "Con su audio: cada pista en un canal..." : "Con los sonidos de la Kingston (sus .mid)...", [panel, p, jobs, a] { xstudio::chooseFile ("Carpeta con las pistas", jobs.isDirectory() ? jobs : juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [panel, p, a] (const juce::File& f) { juce::String s; const auto out = f.getChildFile ("out"); p->loadSong (out.isDirectory() ? out : f, a != 0, s); panel->say (s); }); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&c));
    }, {} });
    xstudio::addCommonItems (bar, proc, proc.recorder, "Kingston", ".json");
    bar.add ({ "Exportar...", "Pistas separadas en WAV, o MIDI", [panel] (juce::Component& c) { panel->exportMenu (c); }, [p] { return p->exportProgress() >= 0; } });
    bar.add ({ "ROMs...", "Carpeta de ROM, bancos .syx y biblioteca de muestras", [p, b] (juce::Component& c)
    {
        juce::PopupMenu m; m.addItem (-1, p->romStatus(), false); m.addItem (-1, "ROMs: " + p->romFolder().getFullPathName(), false); m.addItem (-1, "Biblioteca: " + p->libraryFolder().getFullPathName(), false); m.addSeparator();
        m.addItem ("Abrir la carpeta ROMs", [p] { p->romFolder().revealToUser(); }); m.addItem ("Volver a leer las ROM", [p, b] { p->rescan(); b->say ("Leyendo ROMs..."); });
        m.addItem ("Elegir otra carpeta ROMs...", [p] { xstudio::chooseFile ("Carpeta ROMs (con M1, D50, U110, DMX...)", p->romFolder(), "*", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [p] (const juce::File& f) { p->setRomFolder (f); }); });
        m.addItem ("Elegir mi biblioteca de sonidos...", [p] { xstudio::chooseFile ("Tu carpeta de muestras", p->libraryFolder(), "*", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [p] (const juce::File& f) { p->setLibraryFolder (f); }); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&c));
    }, {} });
    bar.add ({ "En vivo...", "ASR-10, SP-12, DMX, D-50, CS01, MPC60, MPC3000, TRITON, EMULATOR y las demas dentro de la Kingston, todas a la vez, con su sistema, su panel y su secuenciador", [p, panel] (juce::Component& c)
    {
        juce::PopupMenu m; m.addSectionHeader ("Maquinas con su sistema original");
        for (int i = 0; i < LiveRack::Count; ++i) m.addItem (String (LiveRack::name (i)) + (p->rack.on (i) ? "   (" + p->rack.status (i) + ")" : String ("   - encender en el canal ") + String (p->selected() + 1)), true, p->rack.on (i), [panel, i] { panel->openMachine (i); });
        m.addSeparator(); m.addItem ("Siguen el PLAY, el STOP y el tempo de la Kingston", true, p->rack.sync, [p] { p->rack.sync = ! p->rack.sync.load(); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&c));
    }, [p] { for (int i = 0; i < LiveRack::Count; ++i) if (p->rack.on (i)) return true; return false; } });
    bar.add ({ "MIDI...", "Controladores MIDI y como se reparten", [p] (juce::Component& c)
    {
        juce::AudioDeviceManager* dm = nullptr;
       #if JucePlugin_Build_Standalone && ! defined (KINGSTON_EMBEDDED)
        if (auto* h = juce::StandalonePluginHolder::getInstance()) dm = &h->deviceManager;
       #endif
        juce::PopupMenu m; const auto devs = dm ? juce::MidiInput::getAvailableDevices() : juce::Array<juce::MidiDeviceInfo>();
        if (dm == nullptr) m.addItem (-1, "Aqui el MIDI lo reparte el programa anfitrion", false); else if (devs.isEmpty()) m.addItem (-1, "Ningun controlador conectado", false);
        for (auto& d : devs) m.addItem (d.name, true, dm->isMidiInputDeviceEnabled (d.identifier), [dm, d] { dm->setMidiInputDeviceEnabled (d.identifier, ! dm->isMidiInputDeviceEnabled (d.identifier)); });
        m.addSeparator(); m.addItem ("Cada canal MIDI toca su pista (1-16)", true, p->multiChannelMidi, [p] { p->multiChannelMidi = ! p->multiChannelMidi; }); m.addItem ("Perillas como de fabrica (CC 70-77)", [p] { p->resetCcMap(); });
        m.addItem (-1, "Pads: canal 10, notas 36-51. Clic derecho en un mando: aprender MIDI", false); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&c));
    }, {} });
    bar.refresh(); return ed;
}
