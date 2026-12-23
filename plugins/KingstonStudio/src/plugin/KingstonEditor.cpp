#include "plugin/KingstonEditor.h"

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
    const char* const kColorNames[kNumColors] = { "CLEAN", "MPC60", "SP1200", "HR16", "DMX", "TR707" };
    const char* const kSteps[7] = { "OFF", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T" };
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

struct Rotary final : public Ctl
{
    String id, label; float start = 0; Colour ring;
    Rotary (KingstonEditor& e, String i, String l, Colour c = kAmber) : Ctl (e), id (std::move (i)), label (std::move (l)), ring (c) { setTooltip ("Arrastra arriba o abajo (Shift = fino). Doble clic: valor de fabrica. Clic derecho: aprender MIDI"); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat(); const bool lab = label.isNotEmpty();
        auto t = lab ? r.removeFromBottom (13) : RectF();
        const float d = juce::jmin (r.getWidth(), r.getHeight()) - 6, v = p.get (id); auto k = r.withSizeKeepingCentre (d, d); const auto c = k.getCentre();
        const float a0 = -2.4f, a = a0 + v * 4.8f, R = d * 0.5f;
        juce::Path arc; arc.addCentredArc (c.x, c.y, R + 1, R + 1, 0, a0, a, true); g.setColour (ring.withAlpha (0.85f)); g.strokePath (arc, juce::PathStrokeType (2.2f));
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillEllipse (k.reduced (2).translated (0, 2.5f));
        g.setGradientFill (juce::ColourGradient (Colour (0xff55575a), k.getX(), k.getY(), Colour (0xff131415), k.getRight(), k.getBottom(), false)); g.fillEllipse (k.reduced (2.5f));
        g.setGradientFill (juce::ColourGradient (Colour (0xff2b2d2f), c.x, k.getY(), Colour (0xff3d3f42), c.x, k.getBottom(), false)); g.fillEllipse (k.reduced (R * 0.3f));
        g.setColour (kCream); g.drawLine (c.x + std::sin (a) * R * 0.38f, c.y - std::cos (a) * R * 0.38f, c.x + std::sin (a) * R * 0.86f, c.y - std::cos (a) * R * 0.86f, juce::jmax (2.0f, R * 0.11f));
        if (lab) text (g, label, t, 10.5f, kCream);
    }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { learnMenu (id); return; } start = p.get (id); ed.touched (nameOf (id, p.patch()), valueOf (id, start, p.patch())); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) change (id, start - (float) e.getDistanceFromDragStartY() / (e.mods.isShiftDown() ? 900.0f : 170.0f)); }
    void mouseDoubleClick (const juce::MouseEvent&) override { change (id, neutral (id, p.patch())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { change (id, p.get (id) + w.deltaY * 0.12f); }
};

struct Fader final : public Ctl
{
    String id, label; Colour cap; int fmOp = -1; bool down = false;
    Fader (KingstonEditor& e, String i, String l, Colour c, int o = -1) : Ctl (e), id (std::move (i)), label (std::move (l)), cap (c), fmOp (o) { if (o < 0) setTooltip ("Doble clic: valor de fabrica. Clic derecho: aprender MIDI"); }
    float value() const { return fmOp >= 0 ? (float) p.patch().fm.op[(size_t) fmOp].level / 99.0f : p.get (id); }
    void put (float v)
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        if (fmOp < 0) { change (id, v); return; }
        const int o = fmOp, c = p.selected(), lv = juce::roundToInt (v * 99);
        if (p.patch().fm.op[(size_t) o].level != lv) p.edit ([=] (Project& q) { q.ch[(size_t) c].fm.op[(size_t) o].level = lv; }, "op" + String (o)); ed.op = o; ed.touched ("OPERADOR " + String (o + 1), "NIVEL " + String (lv));
    }
    RectF track() const { auto r = getLocalBounds().toFloat(); if (label.isNotEmpty()) r.removeFromBottom (14); return r.reduced (0, 10); }
    void paint (Graphics& g) override
    {
        auto t = track(); const float cx = t.getCentreX(), v = value(); const bool off = fmOp >= p.patch().fm.ops || (fmOp >= 0 && p.patch().engine != Engine::FM);
        g.setColour (kCream.withAlpha (0.25f)); for (int i = 0; i <= 10; ++i) { const float y = t.getBottom() - t.getHeight() * (float) i / 10, w = i % 5 == 0 ? 11.0f : 7.0f; g.fillRect (cx - w, y - 0.5f, w * 2, 1.0f); }
        g.setColour (Colour (0xff050505)); g.fillRoundedRectangle (cx - 2.5f, t.getY() - 5, 5, t.getHeight() + 10, 2);
        auto c = RectF (juce::jmin (getWidth() - 4.0f, 26.0f), 17).withCentre ({ cx, t.getBottom() - v * t.getHeight() });
        g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (c.translated (1, 3), 2);
        const auto k = off ? Colour (0xff55534e) : cap;
        g.setGradientFill (juce::ColourGradient (k.brighter (0.25f), 0, c.getY(), k.darker (0.7f), 0, c.getBottom(), false)); g.fillRoundedRectangle (c, 2);
        g.setColour (juce::Colours::white.withAlpha (0.8f)); g.fillRect (c.withSizeKeepingCentre (c.getWidth() - 4, 1.6f));
        if (label.isNotEmpty()) text (g, label, getLocalBounds().toFloat().removeFromBottom (13), 10.5f, off ? kDim.darker() : kCream);
    }
    void at (const juce::MouseEvent& e) { const auto t = track(); put ((t.getBottom() - e.position.y) / t.getHeight()); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) { if (fmOp < 0) learnMenu (id); else { ed.op = fmOp; ed.setPage (7); } return; } at (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) at (e); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (fmOp < 0) change (id, neutral (id, p.patch())); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { put (value() + w.deltaY * 0.12f); }
};

struct KeyCap final : public Ctl
{
    std::function<String()> label; Colour colour; std::function<bool()> lit; std::function<void (KeyCap&)> press, release; bool down = false, round = false; float size = 11.5f;
    KeyCap (KingstonEditor& e, std::function<String()> l, Colour c, std::function<bool()> on, std::function<void (KeyCap&)> click, String tip = {}, bool isRound = false)
        : Ctl (e), label (std::move (l)), colour (c), lit (std::move (on)), press (std::move (click)), round (isRound) { setTooltip (tip); }
    void paint (Graphics& g) override
    {
        const bool on = lit && lit(); auto r = getLocalBounds().toFloat().reduced (2); if (down) r.translate (0, 1);
        const float c = round ? r.getHeight() / 2 : 4.0f;
        if (round) r = r.withSizeKeepingCentre (r.getHeight(), r.getHeight());
        if (on) for (int i = 3; i > 0; --i) { g.setColour (colour.withAlpha (0.10f)); g.fillRoundedRectangle (r.expanded ((float) i * 1.3f), c + (float) i); }
        g.setColour (juce::Colours::black.withAlpha (0.6f)); g.fillRoundedRectangle (r.translated (0, 2), c);
        const auto base = on ? colour : Colour (0xff3a3835).interpolatedWith (colour, 0.17f);
        g.setGradientFill (juce::ColourGradient (base.brighter (on ? 0.35f : 0.12f), 0, r.getY(), base.darker (on ? 0.25f : 0.55f), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, c);
        g.setColour (juce::Colours::black.withAlpha (0.8f)); g.drawRoundedRectangle (r, c, 1.3f);
        g.setColour (juce::Colours::white.withAlpha (0.16f)); g.drawLine (r.getX() + c, r.getY() + 1.4f, r.getRight() - c, r.getY() + 1.4f, 1);
        g.setFont (font (size)); g.setColour (on ? Colour (0xff1c0f06) : kCream); g.drawFittedText (label(), r.reduced (3, 0).toNearestInt(), Justification::centred, 2, 0.7f);
    }
    void mouseDown (const juce::MouseEvent&) override { down = true; if (press) press (*this); repaint(); }
    void mouseUp (const juce::MouseEvent&) override { down = false; if (release) release (*this); repaint(); }
};

// rueda de datos
struct Dial final : public Ctl
{
    std::function<void (int)> turn; float angle = 0, last = 0; double acc = 0;
    Dial (KingstonEditor& e, std::function<void (int)> t) : Ctl (e), turn (std::move (t)) { setTooltip ("DATA DIAL: cambia el valor marcado en la pantalla (tambien con la rueda del raton)"); }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (5); const auto c = r.getCentre(); const float R = r.getWidth() / 2;
        g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillEllipse (r.expanded (3).translated (0, 3));
        g.setGradientFill (juce::ColourGradient (Colour (0xff6b6d70), r.getX(), r.getY(), Colour (0xff1a1b1c), r.getRight(), r.getBottom(), false)); g.fillEllipse (r);
        g.setColour (Colour (0xff101112)); for (int i = 0; i < 48; ++i) { const float a = angle + (float) i * juce::MathConstants<float>::twoPi / 48; g.drawLine (c.x + std::sin (a) * R * 0.88f, c.y - std::cos (a) * R * 0.88f, c.x + std::sin (a) * R, c.y - std::cos (a) * R, 1.6f); }
        g.setGradientFill (juce::ColourGradient (Colour (0xff2a2b2d), c.x, r.getY(), Colour (0xff4a4c4f), c.x, r.getBottom(), false)); g.fillEllipse (r.reduced (R * 0.16f));
        const juce::Point<float> f (c.x + std::sin (angle) * R * 0.5f, c.y - std::cos (angle) * R * 0.5f);
        g.setGradientFill (juce::ColourGradient (Colour (0xff101112), f.x, f.y - 12, Colour (0xff55575a), f.x, f.y + 12, false)); g.fillEllipse (RectF (R * 0.42f, R * 0.42f).withCentre (f));
    }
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
        g.setColour (Colour (0xff0b0c0c)); g.fillRoundedRectangle (r, 4); g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawRoundedRectangle (r.reduced (0.5f), 4, 1);
        text (g, "ALG " + String (v.algorithm + 1), r.reduced (5, 3).removeFromTop (12), 10.5f, on ? kAmber : kDim, Justification::centredLeft);
        std::array<std::vector<int>, 6> mods; std::array<int, 6> depth {}, user {}; user.fill (-1);
        for (auto& t : juce::StringArray::fromTokens (links (v.ops == 6, v.algorithm), ",", {})) { const int m = t[0] - '1', c = t[1] - '1'; mods[(size_t) c].push_back (m); if (user[(size_t) m] < 0) user[(size_t) m] = c; }
        for (int k = 0; k < 6; ++k) for (int o = 0; o < v.ops; ++o) if (user[(size_t) o] >= 0) depth[(size_t) o] = depth[(size_t) user[(size_t) o]] + 1;
        // columnas: cada operador hoja ocupa una
        std::array<float, 6> x {}; float col = 0;
        std::function<void (int)> place = [&] (int o) { std::vector<int> own; for (int m : mods[(size_t) o]) if (user[(size_t) m] == o) own.push_back (m); if (own.empty()) { x[(size_t) o] = col; col += 1; return; } float s = 0; for (int m : own) { place (m); s += x[(size_t) m]; } x[(size_t) o] = s / (float) own.size(); };
        for (int o = 0; o < v.ops; ++o) if (user[(size_t) o] < 0) place (o);
        auto a = r.reduced (8, 6).withTrimmedTop (12); const float cw = a.getWidth() / juce::jmax (4.0f, col), ch = a.getHeight() / 4, bw = juce::jmin (cw - 4, 20.0f), bh = juce::jmin (ch - 5, 15.0f);
        auto pos = [&] (int o) { return juce::Point<float> (a.getX() + (x[(size_t) o] + 0.5f + (juce::jmax (4.0f, col) - col) * 0.5f) * cw, a.getBottom() - ((float) depth[(size_t) o] + 0.5f) * ch); };
        g.setColour ((on ? kAmber : kDim).withAlpha (0.7f));
        for (int c = 0; c < v.ops; ++c) for (int m : mods[(size_t) c]) g.drawLine ({ pos (m), pos (c) }, 1.6f);
        for (int o = 0; o < v.ops; ++o)
        {
            auto b = RectF (bw, bh).withCentre (pos (o)); box[(size_t) o] = b; const bool s = o == ed.op;
            g.setColour (! on ? Colour (0xff3a3936) : user[(size_t) o] < 0 ? kRed.darker (0.2f) : Colour (0xff6d5a34)); g.fillRoundedRectangle (b, 2); if (s && on) { g.setColour (juce::Colours::white); g.drawRoundedRectangle (b, 2, 1.2f); }
            text (g, String (o + 1), b, 10.5f, juce::Colours::white);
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
        auto r = getLocalBounds().toFloat(); g.setColour (Colour (0xff050505)); g.fillRoundedRectangle (r, 5); auto w = r.reduced (5, 4);
        juce::ColourGradient c (Colour (0xff0a0a0b), 0, w.getY(), Colour (0xff0a0a0b), 0, w.getBottom(), false); c.addColour (0.5, Colour (0xff57595d)); g.setGradientFill (c); g.fillRoundedRectangle (w, 3);
        for (int i = -14; i <= 14; ++i) { const float a = (float) i * 0.16f + (pos() - 0.5f) * 1.9f; if (std::abs (a) > 1.45f) continue; const float y = w.getCentreY() - std::sin (a) * w.getHeight() * 0.5f; g.setColour (i == 0 ? kAmber : juce::Colours::black.withAlpha (0.6f)); g.fillRect (w.getX(), y, w.getWidth(), i == 0 ? 3.0f : 1.4f); }
    }
    void mouseDown (const juce::MouseEvent&) override { s0 = pos(); }
    void mouseDrag (const juce::MouseEvent& e) override { const float q = juce::jlimit (0.0f, 1.0f, s0 - (float) e.getDistanceFromDragStartY() / ((float) getHeight() * 0.8f)); v = spring ? q * 2 - 1 : q; repaint(); }
    void mouseUp (const juce::MouseEvent&) override { if (spring) v = 0.0f; repaint(); }
};

struct Vu final : public Ctl
{
    explicit Vu (KingstonEditor& e) : Ctl (e) {}
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat(); g.setColour (Colour (0xff050606)); g.fillRoundedRectangle (r, 3);
        for (int s = 0; s < 2; ++s)
        {
            const float db = juce::Decibels::gainToDecibels (s ? p.peakR.load() : p.peakL.load(), -60.0f);
            for (int i = 0; i < 14; ++i)
            {
                const float at = -39.0f + (float) i * 3; const auto c = i >= 13 ? kRed : i >= 10 ? kAmber : kGreen;
                auto b = RectF (r.getX() + 4 + (float) s * (r.getWidth() / 2 - 2), r.getBottom() - 5 - ((float) i + 1) * (r.getHeight() - 10) / 14, r.getWidth() / 2 - 6, (r.getHeight() - 10) / 14 - 2);
                g.setColour (db >= at ? c : c.withAlpha (0.13f)); g.fillRect (b);
            }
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
    int padAt (juce::Point<float> q) const { const int c = (int) (q.x / ((float) getWidth() / 4)), r = (int) (q.y / ((float) getHeight() / 4)); return c < 0 || c > 3 || r < 0 || r > 3 ? -1 : (3 - r) * 4 + c; }
    RectF area (int i) const { const float w = (float) getWidth() / 4, h = (float) getHeight() / 4; return RectF ((float) (i % 4) * w, (float) (3 - i / 4) * h, w, h).reduced (3.5f); }
    void paint (Graphics& g) override
    {
        const bool lv = p.levels != KingstonProcessor::Levels::Off;
        for (int i = 0; i < 16; ++i)
        {
            auto r = area (i); const float l = glow[(size_t) i]; const bool sel = lv || i == p.selected(); const auto& c = p.project().ch[(size_t) i];
            g.setColour (juce::Colours::black.withAlpha (0.7f)); g.fillRoundedRectangle (r.translated (0, 2.5f).expanded (1), 6);
            // luz lateral, roja o ambar como en la foto
            const auto led = i % 2 == 0 ? kRed : kAmber;
            if (l > 0.02f) { g.setColour (led.withAlpha (0.35f * l)); g.fillRoundedRectangle (r.expanded (3.5f), 8); }
            g.setGradientFill (juce::ColourGradient (Colour (0xff4a4b4d).interpolatedWith (led, l * 0.55f), r.getX(), r.getY(), Colour (0xff232425).interpolatedWith (led, l * 0.45f), r.getX(), r.getBottom(), false)); g.fillRoundedRectangle (r, 5);
            g.setColour (led.withAlpha (sel ? 1.0f : 0.25f + l * 0.75f)); g.fillRoundedRectangle (r.getX() + 2.5f, r.getY() + 9, 3.5f, r.getHeight() - 18, 1.5f);
            if (sel) { g.setColour (kCream.withAlpha (lv ? 0.35f : 0.85f)); g.drawRoundedRectangle (r.reduced (0.7f), 5, 1.5f); }
            text (g, String (i + 1), r.reduced (10, 5).removeFromTop (13), 11, kCream.withAlpha (0.75f), Justification::topLeft);
            if (c.mute) text (g, "M", r.reduced (7, 5).removeFromTop (13), 11, kRed, Justification::topRight);
            String s (c.name); if (p.levels == KingstonProcessor::Levels::Velocity) s = "VEL " + String ((i + 1) * 8 - 1); else if (lv) s = noteName (juce::jmin (127, p.patch().padNote + i));
            g.setFont (font (11.5f)); g.setColour (kCream); g.drawFittedText (s, r.reduced (8, 4).withTrimmedTop (18).toNearestInt(), Justification::centred, 2, 0.75f);
        }
    }
    void press (const juce::MouseEvent& e, bool drag)
    {
        const int i = padAt (e.position); if (i == held) return;
        if (held >= 0) p.padUp (held);
        held = i; if (i < 0) return;
        const float y = (e.position.y - area (i).getY()) / area (i).getHeight();
        p.padDown (i, drag ? 0.75f : juce::jlimit (0.35f, 1.0f, 0.4f + y * 0.65f));
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { const int i = padAt (e.position); if (i >= 0) { p.select (i); ed.showBrowser (1); } return; }
        press (e, false);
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
    RectF area (int i) const      // i = tecla desde la primera (Do)
    {
        static constexpr float off[12] = { 0, 0.62f, 1, 1.78f, 2, 3, 3.6f, 4, 4.7f, 5, 5.8f, 6 };
        const float w = (float) getWidth() / kWhites, x = ((float) (i / 12) * 7 + off[i % 12]) * w; return black (i) ? RectF (x, 0, w * 0.6f, (float) getHeight() * 0.62f) : RectF (x, 0, w, (float) getHeight());
    }
    void paint (Graphics& g) override
    {
        const int ch = p.selected(); std::array<bool, 128> on {}; for (int n = 0; n < 128; ++n) on[(size_t) n] = p.keyboard.isNoteOn (1, n);
        // tambien se ve lo que toca la secuencia en este canal
        if (p.playing()) { const auto& q = p.project().pats[(size_t) p.editPattern()]; const double t = p.tick(); for (auto& n : q.notes[(size_t) ch]) { const int a = swungTick (n.tick, p.project()); if (t >= a && t < a + juce::jmin (n.length, 48)) on[(size_t) n.note] = true; } }
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i <= 60; ++i)
            {
                if (black (i) != (pass == 1)) continue; auto r = area (i); const int n = first() + i; const bool d = n < 128 && on[(size_t) n];
                if (pass == 0)
                {
                    r = r.reduced (0.8f, 0); g.setGradientFill (juce::ColourGradient (d ? kAmber.brighter (0.5f) : Colour (0xfff6f1e4), 0, 0, d ? kAmber : Colour (0xffd6cfbd), 0, r.getHeight(), false)); g.fillRoundedRectangle (r.withTop (-4), 3);
                    if (i % 12 == 0) text (g, "C" + String (n / 12 - 1), r.removeFromBottom (20), 10.5f, Colour (0xff6d6657));
                }
                else
                {
                    g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRect (r.translated (2, 3));
                    g.setGradientFill (juce::ColourGradient (Colour (0xff0b0b0c), 0, 0, d ? kAmber.darker (0.3f) : Colour (0xff333437), 0, r.getHeight(), false)); g.fillRoundedRectangle (r.withTop (-4), 2);
                    g.setColour (juce::Colours::white.withAlpha (0.12f)); g.fillRect (r.reduced (3, 0).withTrimmedBottom (9).withTop (r.getBottom() - 12).withHeight (3));
                }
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
        const int a = ed.bar * kTicksBar + s * kTicks16, pt = p.editPattern(); const auto& v = pat().notes[(size_t) c]; const bool has = std::any_of (v.begin(), v.end(), [=] (const Note& n) { return n.tick >= a && n.tick < a + kTicks16; });
        if (mode == 0) mode = has ? 2 : 1;
        if (mode == 2 && has) p.edit ([=] (Project& q) { auto& n = q.pats[(size_t) pt].notes[(size_t) c]; n.erase (std::remove_if (n.begin(), n.end(), [=] (const Note& x) { return x.tick >= a && x.tick < a + kTicks16; }), n.end()); }, "pasos");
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
        if (index < 0) { index = p.insertNote (c, { snap (tickAt (e.position.x)), kTimingSteps[juce::jmax (3, p.timingStep())] - 2, juce::jlimit (0, 127, n), 100 }); mode = 4; }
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
        const auto& now = pat().notes[(size_t) c][(size_t) i]; if (now.tick != n.tick || now.note != n.note || now.length != n.length) p.edit ([=] (Project& q) { auto& v = q.pats[(size_t) pt].notes[(size_t) c]; if (i < (int) v.size()) v[(size_t) i] = n; }, "nota");
    }
    void mouseUp (const juce::MouseEvent&) override { if (mode == 5) p.keyUp (index); mode = 0; index = cell = -1; }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int d = w.deltaY > 0 ? 6 : -6, pt = p.editPattern(); int c = p.selected(), i = -1;
        if (ed.view == 1)
        {
            c = juce::jlimit (0, 15, (int) (e.position.y / ((float) getHeight() / 16))); const int a = ed.bar * kTicksBar + (int) ((e.position.x - kNames) / (((float) getWidth() - kNames) / 16)) * kTicks16;
            const auto& v = pat().notes[(size_t) c]; for (size_t k = 0; k < v.size(); ++k) if (v[k].tick >= a && v[k].tick < a + kTicks16) i = (int) k;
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
    explicit Mixer (KingstonEditor& e) : Ctl (e) { setTooltip ("Volumen, panorama (perilla de arriba), S = solo, M = mute. Doble clic: valor normal. Clic derecho: aprender MIDI"); }
    RectF strip (int i) const { const float w = (float) getWidth() / 8, h = (float) getHeight() / 2; return { (float) (i % 8) * w, (float) (i / 8) * h, w, h }; }
    static RectF pan (RectF s) { return RectF (22, 22).withCentre ({ s.getCentreX(), s.getY() + 27 }); }
    static RectF fader (RectF s) { return { s.getX() + 3, s.getY() + 44, s.getWidth() - 6, s.getHeight() - 82 }; }
    static RectF mute (RectF s) { return { s.getX() + 2, s.getBottom() - 34, s.getWidth() / 2 - 3, 18 }; }
    static RectF solo (RectF s) { return mute (s).withX (s.getCentreX() + 1); }
    void paint (Graphics& g) override
    {
        for (int i = 0; i < 16; ++i)
        {
            auto s = strip (i); const auto& c = p.project().ch[(size_t) i]; const bool sel = i == p.selected();
            g.setColour (sel ? Colour (0xff4a3a1c) : Colour (0x33000000)); g.fillRoundedRectangle (s.reduced (1.5f), 3);
            text (g, String (i + 1), s.withHeight (15).translated (0, 1), 11.5f, sel ? kAmber : kCream);
            auto k = pan (s); g.setColour (Colour (0xff17181a)); g.fillEllipse (k); g.setColour (kDim); g.drawEllipse (k.reduced (1), 1.4f);
            const float a = (c.pan - 0.5f) * 4.6f; g.setColour (kCream); g.drawLine (k.getCentreX(), k.getCentreY(), k.getCentreX() + std::sin (a) * 9, k.getCentreY() - std::cos (a) * 9, 2);
            auto f = fader (s); auto m = RectF (f.getRight() - 6, f.getY(), 5, f.getHeight()); const float x = f.getX() + (f.getWidth() - 8) / 2;
            g.setColour (Colour (0xff050505)); g.fillRoundedRectangle (x - 2, f.getY(), 4, f.getHeight(), 2); g.fillRect (m);
            const float db = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (p.meter (i), -48.0f) + 48) / 48); auto q = m.withTop (m.getBottom() - m.getHeight() * db);
            g.setColour (db > 0.94f ? kRed : db > 0.8f ? kAmber : kGreen); g.fillRect (q);
            auto cap = RectF (22, 14).withCentre ({ x, f.getBottom() - 7 - c.volume * (f.getHeight() - 14) });
            g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (cap.translated (0, 2.5f), 2); g.setGradientFill (juce::ColourGradient (Colour (0xffdcd6c6), 0, cap.getY(), Colour (0xff77736a), 0, cap.getBottom(), false)); g.fillRoundedRectangle (cap, 2); g.setColour (kRed.darker (0.2f)); g.fillRect (cap.withSizeKeepingCentre (20, 2));
            auto b = [&] (RectF z, const char* t, bool on, Colour col) { g.setColour (on ? col : Colour (0xff302f2d).interpolatedWith (col, 0.18f)); g.fillRoundedRectangle (z, 2.5f); text (g, t, z, 11, on ? juce::Colours::black : kCream); };
            b (mute (s), "M", c.mute, kRed); b (solo (s), "S", c.solo, kAmber);
            text (g, c.name, RectF (s.getX() + 1, s.getBottom() - 15, s.getWidth() - 2, 13), 9.0f, sel ? kAmber : kDim, Justification::centred, false);
        }
    }
    int ch = -1, what = 0; float v0 = 0;
    void mouseDown (const juce::MouseEvent& e) override
    {
        what = 0; for (int i = 0; i < 16; ++i) if (strip (i).contains (e.position)) ch = i;
        if (ch < 0) return; auto s = strip (ch); const int c = ch; const bool pop = e.mods.isPopupMenu();
        if (mute (s).expanded (1).contains (e.position)) { p.edit ([=] (Project& q) { q.ch[(size_t) c].mute = ! q.ch[(size_t) c].mute; }); return; }
        if (solo (s).expanded (1).contains (e.position)) { const bool only = e.mods.isShiftDown(); p.edit ([=] (Project& q) { const bool on = ! q.ch[(size_t) c].solo; if (only) for (auto& x : q.ch) x.solo = false; q.ch[(size_t) c].solo = on; }); return; }
        if (pan (s).expanded (4).contains (e.position)) what = 2; else if (fader (s).expanded (2, 8).contains (e.position)) what = 1;
        if (pop) { if (what) learnMenu (id()); what = 0; return; }
        p.select (c); if (what) { v0 = p.get (id()); if (what == 1 && std::abs (e.position.y - capY()) > 9) { change (id(), at (e)); v0 = p.get (id()); } }
    }
    String id() const { return (what == 2 ? "pan:" : "volume:") + String (ch + 1); }
    float capY() const { auto f = fader (strip (ch)); return f.getBottom() - 7 - p.project().ch[(size_t) ch].volume * (f.getHeight() - 14); }
    float at (const juce::MouseEvent& e) const { auto f = fader (strip (ch)); return (f.getBottom() - 7 - e.position.y) / (f.getHeight() - 14); }
    void mouseDrag (const juce::MouseEvent& e) override { if (what == 1) change (id(), v0 - (float) e.getDistanceFromDragStartY() / (fader (strip (ch)).getHeight() - 14)); else if (what == 2) change (id(), v0 - (float) e.getDistanceFromDragStartY() / 120); }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (what) change (id(), what == 2 ? 0.5f : 0.7f); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { for (int i = 0; i < 16; ++i) if (strip (i).contains (e.position)) { const auto k = (pan (strip (i)).expanded (4).contains (e.position) ? "pan:" : "volume:") + String (i + 1); change (k, p.get (k) + w.deltaY * 0.1f); } }
};

#include "KingstonLcd.h"
#include "KingstonBrowser.h"

//============================================================================== chasis
class KingstonEditor::Content final : public juce::Component
{
public:
    explicit Content (KingstonEditor& e) : ed (e) { setInterceptsMouseClicks (false, true); }
    KingstonEditor& ed;
    void paint (Graphics& g) override { g.drawImage (ed.chassis, getLocalBounds().toFloat()); }
};

static void panel (Graphics& g, RectF r, const String& title, float titleW = 0)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (r, 7);
    g.setColour (kCream.withAlpha (0.38f)); g.drawRoundedRectangle (r.reduced (0.8f), 7, 1.3f);
    if (title.isEmpty()) return;
    g.setFont (font (13.5f)); const float w = titleW > 0 ? titleW : (float) juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), title) + 18;
    auto t = RectF (r.getCentreX() - w / 2, r.getY() - 9, w, 18); g.setColour (Colour (0xff232425)); g.fillRoundedRectangle (t, 3); text (g, title, t, 13.5f, kCream);
}
static juce::Image makeChassis()
{
    const int k = 2; juce::Image im (juce::Image::RGB, 1600 * k, 900 * k, true); Graphics g (im); g.addTransform (juce::AffineTransform::scale ((float) k));
    // metal cepillado
    g.setGradientFill (juce::ColourGradient (Colour (0xff3b3d3f), 0, 0, Colour (0xff232425), 0, 900, false)); g.fillAll();
    juce::Random rnd (7);
    for (int y = 0; y < 900 * k; ++y) { g.setColour (juce::Colours::white.withAlpha (rnd.nextFloat() * 0.035f)); g.fillRect (0.0f, (float) y / k, 1600.0f, 0.5f); }
    for (int i = 0; i < 1800; ++i) { g.setColour ((rnd.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.05f)); g.fillRect (rnd.nextFloat() * 1600, rnd.nextFloat() * 900, 30 + rnd.nextFloat() * 160, 0.6f); }
    // costados de nogal
    for (int s = 0; s < 2; ++s)
    {
        const float x0 = s ? 1566.0f : 0.0f; auto w = RectF (x0, 0, 34, 900);
        g.setGradientFill (juce::ColourGradient (Colour (0xff2e1609), s ? 1600.0f : 0.0f, 0, Colour (0xff7a4320), s ? 1566.0f : 34.0f, 0, false)); g.fillRect (w);
        g.saveState(); g.reduceClipRegion (w.toNearestInt());
        for (int i = 0; i < 26; ++i)
        {
            juce::Path v; const float bx = x0 + rnd.nextFloat() * 34, amp = 1 + rnd.nextFloat() * 5, ph = rnd.nextFloat() * 6; v.startNewSubPath (bx, -5);
            for (int y = 0; y <= 900; y += 15) v.lineTo (bx + amp * std::sin ((float) y * 0.007f + ph) + amp * 0.4f * std::sin ((float) y * 0.021f + ph * 2), (float) y);
            g.setColour ((rnd.nextInt (3) ? Colour (0xff1c0b03) : Colour (0xffb37440)).withAlpha (0.12f + rnd.nextFloat() * 0.22f)); g.strokePath (v, juce::PathStrokeType (0.6f + rnd.nextFloat() * 1.8f));
        }
        g.restoreState(); g.setColour (juce::Colours::black.withAlpha (0.65f)); g.fillRect (s ? 1564.0f : 33.0f, 0.0f, 3.0f, 900.0f);
        for (float y : { 26.0f, 320.0f, 600.0f, 874.0f }) screw (g, x0 + 17, y, 7);
    }
    // rotulo
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultSansSerifFontName(), 40, juce::Font::bold)).withExtraKerningFactor (0.10f));
    g.setColour (juce::Colours::black.withAlpha (0.6f)); g.drawText ("KINGSTON 90s WORKSTATION", 402, 10, 800, 44, Justification::centred); g.setColour (kCream); g.drawText ("KINGSTON 90s WORKSTATION", 400, 7, 800, 44, Justification::centred);
    g.setColour (Colour (0xff313335)); for (int i = 0; i < 12; ++i) g.fillRect (504.0f + (float) i * 53, 12.0f, 2.4f, 36.0f);      // cortes de plantilla
    for (float x : { 60.0f, 1290.0f })
    {
        auto r = RectF (x, 14, 250, 32); g.setColour (Colour (0xff17181a)); g.fillRoundedRectangle (r, 3); g.setColour (kCream.withAlpha (0.5f)); g.drawRoundedRectangle (r, 3, 1.2f); screw (g, x + 10, 30, 4); screw (g, x + 240, 30, 4);
        text (g, x < 800 ? "REGGAE & DANCEHALL\nSOUND WORKSTATION" : "16 PISTAS  -  96 PPQN\nFM / ANALOG / PCM / SAMPLER", r.reduced (18, 1), 10.5f, kCream); g.setFont (font (10.5f));
    }
    panel (g, { 42, 72, 304, 570 }, "DRUM & SEQUENCER"); panel (g, { 354, 72, 240, 266 }, "FM ENGINE (DX / TX)"); panel (g, { 354, 352, 240, 290 }, "ANALOG CS / VCF");
    panel (g, { 602, 72, 480, 570 }, {}); panel (g, { 1090, 72, 148, 278 }, "FILTER ENV"); panel (g, { 1090, 364, 148, 278 }, "AMP ENV"); panel (g, { 1246, 72, 312, 392 }, "MIXER"); panel (g, { 1246, 478, 312, 164 }, "DUB FX");
    g.setColour (Colour (0xff141516)); g.fillRoundedRectangle (38, 650, 1524, 246, 6); g.setColour (kCream.withAlpha (0.2f)); g.drawRoundedRectangle (38, 650, 1524, 246, 6, 1);
    for (auto [x, y] : { std::pair (366.0f, 62.0f), { 1084.0f, 62.0f }, { 1242.0f, 62.0f }, { 348.0f, 646.0f }, { 1240.0f, 646.0f } }) screw (g, x, y, 5);
    return im;
}

//==============================================================================
template <typename T, typename... A> T* KingstonEditor::add (RectF r, A&&... a) { auto* c = new T (*this, std::forward<A> (a)...); controls.add (c); content->addAndMakeVisible (c); c->setBounds (r.toNearestInt()); return c; }

KingstonEditor::KingstonEditor (KingstonProcessor& q) : juce::AudioProcessorEditor (q), proc (q)
{
    static const auto shared = makeChassis(); chassis = shared;
    content = std::make_unique<Content> (*this); addAndMakeVisible (*content); content->setBounds (0, 0, (int) kW, (int) kH);
    build();
    setWantsKeyboardFocus (true);
    float s = 1; if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()) s = juce::jmin (1.25f, (float) d->userBounds.getWidth() * 0.97f / kW, ((float) d->userBounds.getHeight() * 0.9f - 62) / kH);
    setSize (juce::roundToInt (kW * juce::jmax (0.5f, s)), juce::roundToInt (kH * juce::jmax (0.5f, s)));
    startTimerHz (30);
    // pruebas: KINGSTON_TEST="riddim=3;page=1;view=2;browser=1;select=8;play" prepara la captura de BRIDGE_SNAPSHOT
    for (auto& t : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("KINGSTON_TEST", {}), ";", {}))
    {
        const int v = t.fromFirstOccurrenceOf ("=", false, false).getIntValue();
        if (t.startsWith ("riddim")) proc.loadRiddim (v); else if (t.startsWith ("page")) setPage (v); else if (t.startsWith ("view")) setView (v); else if (t.startsWith ("browser")) showBrowser (v); else if (t.startsWith ("select")) { proc.select (v); if (view == 2) grid->focus(); }
        else if (t == "play") proc.play(); else if (t == "take") { String m; proc.takeFromChannel (m); } else if (t.startsWith ("levels")) proc.levels = (KingstonProcessor::Levels) v;
    }
}
KingstonEditor::~KingstonEditor() { stopTimer(); browser.reset(); }
void KingstonEditor::paint (Graphics& g) { g.fillAll (Colour (0xff101112)); }
void KingstonEditor::resized() { const float s = juce::jmin ((float) getWidth() / kW, (float) getHeight() / kH); content->setTransform (juce::AffineTransform::scale (s)); }

void KingstonEditor::build()
{
    auto& p = proc; auto word = [] (const char* s) { return [s] { return String (s); }; }; using B = KeyCap; using P = KingstonProcessor;
    auto knob = [&] (float x, float y, float d, const char* id, const char* l, Colour c = kAmber) { return add<Rotary> (RectF (x, y, d, d + 13), String (id), String (l), c); };

    //--- pads y secuenciador
    pads = add<Pads> ({ 50, 90, 288, 288 });
    const float bx = 50, bw = 72;
    add<B> (RectF (bx, 384, bw, 32), word ("FULL\nLEVEL"), kAmber, [&p] { return p.fullLevel; }, [&p] (B&) { p.fullLevel = ! p.fullLevel; }, "Todos los golpes a fuerza 127");
    add<B> (RectF (bx + bw, 384, bw, 32), [&p]() -> String { return p.levels == P::Levels::Velocity ? "16 LEVELS\nFUERZA" : p.levels == P::Levels::Pitch ? "16 LEVELS\nTONO" : "16\nLEVELS"; }, kAmber, [&p] { return p.levels != P::Levels::Off; },
        [&p] (B&) { p.levels = p.levels == P::Levels::Off ? P::Levels::Velocity : p.levels == P::Levels::Velocity ? P::Levels::Pitch : P::Levels::Off; }, "Los 16 pads tocan el canal elegido: con 16 fuerzas o con 16 tonos");
    add<B> (RectF (bx + bw * 2, 384, bw, 32), word ("NOTE\nREPEAT"), kGreen, [&p] { return p.noteRepeat(); }, [&p] (B&) { p.setNoteRepeat (! p.noteRepeat()); }, "Mientras mantienes un pad o una tecla, el sonido se repite al valor de CORRECCION, con el swing");
    auto* er = add<B> (RectF (bx + bw * 3, 384, bw, 32), word ("ERASE"), kRed, [&p] { return p.erasing(); }, [&p] (B&) { p.setErase (! p.erasing()); }, "Con ERASE encendido manten un pad: sonando borra lo que pasa; parada borra todo el canal en esta secuencia"); juce::ignoreUnused (er);
    add<B> (RectF (bx, 418, bw, 32), [&p] { return "CORREC.\n" + String (kSteps[p.timingStep()]); }, kAmber, [] { return false; }, [&p] (B& b) { juce::PopupMenu m; for (int i = 0; i < 7; ++i) m.addItem (kSteps[i], true, i == p.timingStep(), [&p, i] { p.setTimingStep (i); }); m.addSeparator(); m.addItem ("Cuantizar ahora este canal", [&p] { p.quantiseChannel(); }); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b)); }, "Timing Correct: a que valor se ajusta lo que grabas (y la velocidad de NOTE REPEAT)");
    add<B> (RectF (bx + bw, 418, bw, 32), word ("METRO"), kAmber, [&p] { return p.metronome(); }, [&p] (B&) { p.setMetronome (! p.metronome()); }, "Metronomo (grabando suena siempre)");
    add<B> (RectF (bx + bw * 2, 418, bw, 32), word ("COUNT IN"), kAmber, [&p] { return p.countInEnabled; }, [&p] (B&) { p.countInEnabled = ! p.countInEnabled; }, "Un compas de cuenta antes de grabar");
    add<B> (RectF (bx + bw * 3, 418, bw / 2, 32), word ("<"), kAmber, [&p] { return p.canUndo(); }, [&p] (B&) { p.undo(); }, "Deshacer (Ctrl+Z)"); add<B> (RectF (bx + bw * 3.5f, 418, bw / 2, 32), word (">"), kAmber, [&p] { return p.canRedo(); }, [&p] (B&) { p.redo(); }, "Rehacer (Ctrl+Y)");
    add<B> (RectF (bx, 456, bw, 46), word ("REC"), kRed, [this, &p] { return p.recording() && (p.playing() || blink); }, [&p] (B&) { p.toggleRecord(); }, "Arma la grabacion. Despues PLAY. Se puede pulsar tambien con la secuencia sonando")->size = 15;
    add<B> (RectF (bx + bw, 456, bw, 46), word ("STOP"), kAmber, [&p] { return ! p.playing(); }, [&p] (B&) { p.stop(); }, "Para (barra espaciadora)")->size = 15;
    add<B> (RectF (bx + bw * 2, 456, bw, 46), word ("PLAY"), kGreen, [&p] { return p.playing(); }, [&p] (B&) { p.play(); }, "Toca (barra espaciadora)")->size = 15;
    add<B> (RectF (bx + bw * 3, 456, bw, 46), word ("TAP\nTEMPO"), kAmber, [] { return false; }, [&p] (B&) { p.tapTempo(); }, "Pulsa a tiempo para poner el tempo")->size = 13;
    auto* sir = add<B> (RectF (54, 516, 104, 104), word ("DUB\nSIREN"), kRed, [&p] { return p.siren.load(); }, [&p] (B&) { p.siren = true; }, "Sirena: suena mientras la mantienes pulsada", true); sir->release = [&p] (B&) { p.siren = false; }; sir->size = 16;
    knob (166, 520, 48, "fx.sirenPitch", "PITCH", kRed); knob (224, 520, 48, "fx.sirenRate", "RATE", kRed); knob (282, 520, 48, "fx.sirenDepth", "SWEEP", kRed);
    add<B> (RectF (166, 592, 164, 28), [&p] { return "ONDA: " + String (kSirenWaves[p.project().fx.sirenWave & 3]); }, kRed, [] { return false; }, [&p] (B&) { p.edit ([] (Project& q) { q.fx.sirenWave = (q.fx.sirenWave + 1) % 4; }); }, "Forma del barrido");

    //--- FM
    add<B> (RectF (362, 86, 224, 26), [&p] { return p.patch().engine == Engine::FM ? String (p.patch().fm.name) + "  v" : String ("ELEGIR PROGRAMA FM  v"); }, kRed, [&p] { return p.patch().engine == Engine::FM; }, [this] (B&) { showBrowser (3); }, "Programas FM y tus bancos .syx");
    static const Colour caps[6] = { kRed, Colour (0xffe0782a), kAmber, Colour (0xffd9cf45), kGreen, Colour (0xff4fb0d8) };
    for (int i = 0; i < 6; ++i) add<Fader> (RectF (362 + (float) i * 25, 116, 24, 134), String(), "OP" + String (i + 1), caps[i], i)->setTooltip ("Nivel del operador. Clic derecho: editarlo entero");
    add<Algorithm> ({ 514, 118, 74, 128 });
    knob (364, 260, 52, "k20", "BRILLO", kRed); knob (428, 260, 52, "k21", "FEEDBACK", kRed);
    add<B> (RectF (488, 262, 98, 28), [&p] { return String (p.patch().fm.ops) + " OPERADORES"; }, kRed, [] { return false; }, [&p] (B&) { const int c = p.selected(); p.edit ([c] (Project& q) { auto& v = q.ch[(size_t) c].fm; v.ops = v.ops == 6 ? 4 : 6; v.algorithm = juce::jmin (v.algorithm, v.ops == 6 ? 31 : 7); }); }, "4 operadores como un DX100 / TX81Z o 6 como un DX7");
    add<B> (RectF (488, 294, 98, 28), word ("EDITAR OPS"), kRed, [this] { return page == 7; }, [this] (B&) { setPage (7); }, "Todos los datos de cada operador en la pantalla");

    //--- analogico y filtro
    for (int i = 0; i < 5; ++i) add<B> (RectF (362 + (float) i * 45, 366, 44, 26), word (kWaves[i]), kAmber, [&p, i] { return p.patch().engine == Engine::Analog && (int) (p.patch().k[kX1] * 4 + 0.5f) == i; },
        [this, &p, i] (B&) { const int c = p.selected(); p.edit ([c, i] (Project& q) { auto& x = q.ch[(size_t) c]; if (x.engine != Engine::Analog) { x.engine = Engine::Analog; x.engineDefaults(); x.oneShot = false; } x.k[kX1] = (float) i / 4; }); touched ("ONDA", kWaves[i]); }, "Onda del oscilador analogico (pone el canal en ANALOG)");
    knob (366, 402, 96, "k0", "FILTER CUTOFF"); knob (478, 398, 50, "k1", "RESONANCE"); knob (536, 398, 50, "k2", "ENV AMOUNT");
    add<B> (RectF (474, 470, 114, 28), [&p] { return "FILTRO: " + String (kFilterNames[(int) p.patch().filter]); }, kAmber, [] { return false; }, [&p] (B& b) { juce::PopupMenu m; const int c = p.selected(); for (int i = 0; i < kNumFilters; ++i) m.addItem (kFilterNames[i], true, i == (int) p.patch().filter, [&p, c, i] { p.edit ([=] (Project& q) { q.ch[(size_t) c].filter = (Filter) i; }); }); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b)); }, "Tipo de filtro");
    knob (362, 526, 46, "k15", "LFO RATE", kGreen); knob (418, 526, 46, "k17", "LFO > VCF", kGreen); knob (474, 526, 46, "k16", "LFO > VCO", kGreen); knob (530, 526, 46, "k19", "DRIVE", kRed);
    add<B> (RectF (362, 596, 112, 30), [&p] { return "LFO: " + String (kLfoNames[(int) p.patch().lfoWave]); }, kGreen, [] { return false; }, [&p] (B&) { const int c = p.selected(); p.edit ([c] (Project& q) { auto& x = q.ch[(size_t) c]; x.lfoWave = (LfoWave) (((int) x.lfoWave + 1) % 4); }); }, "Onda del LFO");
    add<B> (RectF (476, 596, 112, 30), [&p]() -> String { return p.patch().mono ? "MONO" : "POLI 8"; }, kGreen, [&p] { return p.patch().mono; }, [&p] (B&) { const int c = p.selected(); p.edit ([c] (Project& q) { q.ch[(size_t) c].mono = ! q.ch[(size_t) c].mono; }); }, "Mono (con portamento) o polifonico");

    //--- pantalla, dial y teclas
    lcd = add<Lcd> ({ 612, 82, 460, 296 });
    add<Dial> ({ 614, 392, 122, 122 }, [this] (int n) { lcd->nudge (n); });
    static const char* const arrows[4] = { "<", "^", "v", ">" };
    const juce::Point<float> ap[4] = { { 614, 546 }, { 655, 520 }, { 655, 550 }, { 696, 546 } };
    for (int i = 0; i < 4; ++i) add<B> (RectF (ap[i].x, ap[i].y, 40, 28), word (arrows[i]), kAmber, [] { return false; }, [this, i] (B&) { lcd->move (i == 0 ? -1 : i == 3 ? 1 : i == 1 ? -4 : 4); }, "Cursor de la pantalla");
    for (int i = 0; i < 12; ++i)
    {
        static const char* const t[12] = { "7", "8", "9", "4", "5", "6", "1", "2", "3", "0", ".", "ENTER" };
        add<B> (RectF (748 + (float) (i % 3) * 42, 392 + (float) (i / 3) * 31, 41, 30), word (t[i]), kCream, [] { return false; }, [this, i] (B&) { lcd->type (t[i]); }, i == 11 ? "Acepta el numero escrito" : "Escribe un valor para el dato marcado")->size = i == 11 ? 10.0f : 14.0f;
    }
    auto engine = [&] (float x, float y, const char* l, Colour c, Engine e, int cat, const char* tip) { add<B> (RectF (x, y, 90, 34), word (l), c, [&p, e, l] { const auto& q = p.patch(); if (q.engine != e) return false; if (e != Engine::Rompler) return true; const bool old = String (q.source).startsWith ("U110") || String (q.source).startsWith ("PROTEUS"); return old == String (l).startsWith ("U110"); }, [this, cat] (B&) { showBrowser (cat); }, tip); };
    engine (884, 392, "FM DX/TX", kRed, Engine::FM, 3, "Sonidos FM"); engine (980, 392, "ANALOG CS", kAmber, Engine::Analog, 1, "Sonidos analogicos"); engine (884, 428, "M1 / D50", kAmber, Engine::Rompler, 2, "Sonidos PCM"); engine (980, 428, "U110 / PROTEUS", kAmber, Engine::Rompler, 2, "Sonidos PCM");
    add<B> (RectF (884, 466, 90, 50), word ("RIDDIMS"), kGreen, [this] { return browser != nullptr; }, [this] (B&) { showBrowser (0); }, "Los riddims de fabrica, listos para tocar")->size = 14;
    add<B> (RectF (980, 466, 90, 50), word ("SONIDOS"), kGreen, [] { return false; }, [this] (B&) { showBrowser (1); }, "Todos los presets, tus ROM y tu biblioteca")->size = 14;
    for (int i = 0; i < kNumColors; ++i) add<B> (RectF (614 + (float) i * 76, 602, 74, 30), word (kColorNames[i]), i == 0 ? kCream : kAmber, [&p, i] { return (int) p.patch().color == i; }, [&p, i] (B&) { const int c = p.selected(); p.edit ([=] (Project& q) { q.ch[(size_t) c].color = (Color) i; }); }, "SAMPLER COLOR: conversores y filtros de esa maquina en el canal elegido");
    add<B> (RectF (884, 522, 90, 34), word ("< CANAL"), kCream, [] { return false; }, [&p] (B&) { p.select ((p.selected() + 15) % 16); }); add<B> (RectF (980, 522, 90, 34), word ("CANAL >"), kCream, [] { return false; }, [&p] (B&) { p.select ((p.selected() + 1) % 16); });
    knob (756, 520, 46, "delaySend", "DELAY", kLcd); knob (816, 520, 46, "reverbSend", "REVERB", kLcd);

    //--- envolventes
    static const char* const adsr[4] = { "A", "D", "S", "R" }; const Colour ec[4] = { kRed, kAmber, kGreen, kRed };
    for (int i = 0; i < 4; ++i) { add<Fader> (RectF (1097 + (float) i * 34, 90, 32, 252), "k" + String (3 + i), String (adsr[i]), ec[i]); add<Fader> (RectF (1097 + (float) i * 34, 382, 32, 252), "k" + String (7 + i), String (adsr[i]), ec[i]); }

    //--- mezclador y dub
    mixer = add<Mixer> ({ 1252, 86, 300, 372 });
    add<B> (RectF (1254, 494, 62, 42), [&p] { return "DELAY\n" + String (kDivs[juce::jlimit (1, 8, p.project().fx.delayDiv)]); }, kAmber, [] { return false; }, [&p] (B& b) { juce::PopupMenu m; for (int i : { 1, 2, 3, 4, 6, 8 }) m.addItem (kDivs[i], true, i == p.project().fx.delayDiv, [&p, i] { p.edit ([i] (Project& q) { q.fx.delayDiv = i; }); }); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b)); }, "Tiempo del eco de cinta, a tempo");
    knob (1320, 490, 46, "fx.delayFeedback", "FEEDBACK"); knob (1374, 490, 46, "fx.springMix", "REVERB");
    add<B> (RectF (1254, 556, 80, 34), word ("DELAY\nTHROW"), kRed, [&p] { return p.delayThrow.load(); }, [&p] (B&) { p.delayThrow = ! p.delayThrow.load(); }, "Manda toda la mezcla al eco (pulsa otra vez para soltarlo)");
    add<B> (RectF (1338, 556, 82, 34), [&p] { return "REVERB\n" + String (kReverbs[p.project().fx.reverb]); }, kAmber, [] { return false; }, [&p] (B& b) { juce::PopupMenu m; for (int i = 0; i < 5; ++i) m.addItem (kReverbs[i], true, i == p.project().fx.reverb, [&p, i] { p.edit ([i] (Project& q) { q.fx.reverb = i; }); }); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&b)); }, "Tipo de reverb");
    add<B> (RectF (1254, 596, 166, 36), [&p] { const float e = p.exportProgress(); return e >= 0 ? "EXPORTANDO " + String (juce::roundToInt (e * 100)) + " %" : String ("EXPORT STEMS"); }, kAmber, [] { return true; }, [this] (B& b) { exportMenu (b); }, "Guarda cada canal en su WAV")->size = 14;
    add<Fader> (RectF (1430, 488, 50, 148), String ("fx.master"), String ("MASTER"), kRed); vu = add<Vu> ({ 1488, 492, 62, 140 });

    //--- franja inferior
    static const char* const views[3] = { "TECLADO", "PASOS", "PIANO ROLL" };
    for (int i = 0; i < 3; ++i) add<B> (RectF (212 + (float) i * 92, 654, 90, 26), word (views[i]), kLcd, [this, i] { return view == i; }, [this, i] (B&) { setView (i); }, i == 0 ? "Teclado de 5 octavas" : i == 1 ? "16 canales por 16 pasos" : "Notas del canal elegido");
    for (int i = 0; i < 8; ++i) add<B> (RectF (506 + (float) i * 78, 654, 76, 26), [&p, i] { return i < (int) p.project().pats.size() ? String (i + 1) + " " + String (p.project().pats[(size_t) i].name) : String ("-"); }, kGreen,
        [this, &p, i] { return i < (int) p.project().pats.size() && (i == p.editPattern() || (i == p.queued() && blink)); }, [&p, i] (B&) { if (i < (int) p.project().pats.size()) p.choosePattern (i); }, "Secuencias: sonando, la que eliges entra al acabar la actual");
    add<B> (RectF (1134, 654, 96, 26), word ("SECUENCIA..."), kGreen, [] { return false; }, [this] (B& b) { lcd->patternMenu (b); }, "Nueva, copiar, borrar, compases, nombre");
    add<B> (RectF (1232, 654, 84, 26), word ("CANCION"), kGreen, [&p] { return p.songMode(); }, [this, &p] (B&) { if (p.project().song.empty()) setPage (6); else p.setSongMode (! p.songMode()); }, "Toca las secuencias en el orden de la pagina CANCION");
    add<B> (RectF (1322, 654, 40, 26), word ("<"), kLcd, [] { return false; }, [this] (B&) { bar = juce::jmax (0, bar - 1); grid->repaint(); }, "Compas anterior"); add<B> (RectF (1364, 654, 118, 26), [this, &p] { bar = juce::jmin (bar, p.project().pats[(size_t) p.editPattern()].bars - 1); return "COMPAS " + String (bar + 1) + " / " + String (p.project().pats[(size_t) p.editPattern()].bars); }, kLcd, [] { return false; }, [] (B&) {}, "Compas que se ve en PASOS"); add<B> (RectF (1484, 654, 40, 26), word (">"), kLcd, [] { return false; }, [this] (B&) { ++bar; grid->repaint(); }, "Compas siguiente");
    add<B> (RectF (46, 656, 72, 28), word ("OCTAVE -"), kCream, [this] { return octave < 0; }, [this] (B&) { octave = juce::jmax (-3, octave - 1); keys->repaint(); }); add<B> (RectF (122, 656, 72, 28), word ("OCTAVE +"), kCream, [this] { return octave > 0; }, [this] (B&) { octave = juce::jmin (3, octave + 1); keys->repaint(); });
    add<Wheel> ({ 64, 694, 42, 172 }, proc.bend, true); add<Wheel> ({ 132, 694, 42, 172 }, proc.mod, false);
    keys = add<Keys> ({ 208, 684, 1348, 206 }); grid = add<Grid> ({ 208, 684, 1348, 206 }); grid->setVisible (false);
}

void KingstonEditor::setView (int v) { view = v; keys->setVisible (v == 0); grid->setVisible (v != 0); if (v == 2) grid->focus(); content->repaint(); }
void KingstonEditor::setPage (int i) { page = i; lcd->reset(); content->repaint(); }
void KingstonEditor::touched (const String& l, const String& v) { hint = l + ": " + v; hintUntil = juce::Time::getMillisecondCounter() + 2500; lcd->repaint(); }
void KingstonEditor::showBrowser (int c)
{
    if (browser != nullptr && browser->category() == c) { browser.reset(); return; }
    browser = std::make_unique<Browser> (*this, c); content->addAndMakeVisible (*browser); browser->setBounds (354, 66, 884, 580); browser->start();
}
void KingstonEditor::timerCallback()
{
    ++frame; const bool b = frame / 10 % 2 == 0; if (b != blink) { blink = b; if (proc.recording() || proc.queued() >= 0) content->repaint(); }
    pads->tick(); vu->repaint(); mixer->repaint();
    // estados que no pasan por el proyecto
    const auto st = (juce::uint32) ((proc.playing() ? 1 : 0) | (proc.recording() ? 2 : 0) | (proc.powered() ? 4 : 0) | (proc.siren.load() ? 8 : 0) | (proc.delayThrow.load() ? 16 : 0) | (int) proc.levels << 5 | (proc.fullLevel ? 128 : 0) | (proc.countInEnabled ? 256 : 0) | (proc.noteRepeat() ? 512 : 0) | (proc.erasing() ? 1024 : 0) | (proc.metronome() ? 2048 : 0) | (proc.queued() + 1) << 12 | proc.pattern() << 20) ^ (proc.exportProgress() >= 0 ? (juce::uint32) (proc.exportProgress() * 100) << 27 : 0);
    if (shownRev != proc.revision() || st != lastState) { shownRev = proc.revision(); lastState = st; content->repaint(); return; }
    if (proc.playing() || proc.samplerState() != KingstonProcessor::SamplerState::Idle || page == 5 || frame % 15 == 0) { lcd->repaint(); if (grid->isVisible()) grid->repaint(); }
    if (keys->isVisible() && (proc.playing() || frame % 3 == 0)) keys->repaint();
}

bool KingstonEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey) { if (proc.playing()) proc.stop(); else proc.play(); return true; }
    if (k == juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)) { proc.undo(); return true; }
    if (k == juce::KeyPress ('y', juce::ModifierKeys::commandModifier, 0)) { proc.redo(); return true; }
    if (k == juce::KeyPress::escapeKey && browser) { browser.reset(); return true; }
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
    xstudio::chooseFile ("Cargar en el canal " + String (proc.selected() + 1), proc.libraryFolder(), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg;*.snd;*.syx;*.mid;*.json;*.bin", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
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
    bar.add ({ "Cargar...", "WAV, MP3, AIFF, FLAC, .SND de MPC, .syx, .mid o un proyecto .json (tambien arrastrando el archivo a un pad)", [panel] (juce::Component&) { panel->loadDialog(); }, {} });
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
