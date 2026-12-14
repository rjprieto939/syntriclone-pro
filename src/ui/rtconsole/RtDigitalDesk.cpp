#include "ui/rtconsole/RtDigitalDesk.h"

namespace syntri::rtui
{
using namespace juce;

int DigitalDesk::selected = 0;

namespace
{
    const Colour knobBlue (0xff4f9bff);

    /** Tecla de la mesa digital (gris; SELECT azul, SOLO / funciones amarillas, MUTE roja al encenderse). */
    class DKey : public Component, public SettableTooltipClient
    {
    public:
        DKey (String t, String k, bool o, std::function<bool (const MouseEvent&)> f) : text (std::move (t)), kind (std::move (k)), on (o), click (std::move (f)) {}
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            Colour a (0xffe7e9ec), b (0xffb4b8be), tx (0xff1b1f26);
            if (kind == "ghost") { a = Colour (0xff5a6070); b = Colour (0xff3d424d); tx = Colour (0xffe6ecf5); }
            else if (kind == "sel") { a = on ? Colour (0xff9be3ff) : Colour (0xffd6dade); b = on ? Colour (0xff2fa4ea) : Colour (0xff9fa4ab); if (on) tx = Colour (0xff021a33); }
            else if (on && (kind == "solo" || kind == "fn")) { a = Colour (0xfffff38a); b = Colour (0xfff0c419); }
            else if (on && kind == "mute") { a = Colour (0xffff8a7a); b = Colour (0xffe0281b); tx = Colours::white; }
            if (on && kind != "ghost")
            {
                const Colour glow = kind == "sel" ? Colour (0xff4fc3ff) : kind == "mute" ? Colour (0xffff3b30) : Colour (0xffffd23f);
                g.setColour (glow.withAlpha (0.35f)); g.fillRoundedRectangle (r.expanded (2.0f), 4.0f);
            }
            g.setGradientFill (ColourGradient::vertical (a, r.getY(), b, r.getBottom()));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour (Colour (0xff111111)); g.drawRoundedRectangle (r, 3.0f, 1.0f);
            g.setColour (Colours::white.withAlpha (0.5f)); g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 2, r.getRight() - 2);
            g.setColour (tx);
            g.setFont (uiFont (8.5f, true));
            g.drawFittedText (text, getLocalBounds().reduced (2, 0), Justification::centred, 1);
        }
        void mouseUp (const MouseEvent& e) override
        {
            if (kind == "ghost" || ! getLocalBounds().contains (e.getPosition()) || ! click) return;
            on = click (e);
            repaint();
        }
        String text, kind; bool on; std::function<bool (const MouseEvent&)> click;
    };

    /** Barra vertical de reduccion de ganancia (se llena desde arriba). */
    class GrBar : public Component
    {
    public:
        explicit GrBar (bool big) : big (big) {}
        void set (float v) { v = jlimit (0.0f, 1.0f, v); if (std::abs (v - level) > 0.01f) { level = v; repaint(); } }
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (big ? Colour (0xff08162e) : Colour (0xff0b0d10)); g.fillRoundedRectangle (r, big ? 2.0f : 0.0f);
            if (level > 0)
            {
                auto f = r.reduced (big ? 1.0f : 0.0f).withHeight (r.getHeight() * level);
                if (big) g.setGradientFill (ColourGradient::vertical (Colour (0xffffd23f), f.getY(), Colour (0xffff3b30), r.getBottom()));
                else g.setColour (Colour (0xffffb020));
                g.fillRect (f);
            }
        }
        bool big; float level = 0;
    };

    /** Pantalla del control master: canal seleccionado y curva del EQ. */
    class Lcd : public Component
    {
    public:
        Lcd (ConsoleModel& m) : model (m) {}
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (Colour (0xff0a1a2e)); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (Colour (0xff000000)); g.drawRoundedRectangle (r, 3.0f, 1.0f);
            const int sel = DigitalDesk::selected;
            if (! isPositiveAndBelow (sel, (int) model.ch.size())) return;
            const auto& c = model.ch[(size_t) sel];
            const auto& s = c.s;
            auto on = [] (bool b) { return b ? String ("ON ") : String ("off"); };
            g.setColour (Colour (0xff8fd3ff));
            g.setFont (monoFont (9.5f, true));
            g.drawText ("CH " + String (sel + 1) + String (CharPointer_UTF8 (" \xc2\xb7 ")) + c.name, 8, 4, getWidth() - 16, 13, Justification::centredLeft);
            g.setFont (monoFont (9.0f));
            g.drawText ("GATE " + on (s.gate) + " " + String (roundToInt (s.gThr)) + "dB  COMP " + on (s.cOn) + " " + String (s.cRatio, 1) + ":1", 8, 17, getWidth() - 16, 12, Justification::centredLeft);
            g.drawText ("LIMIT " + on (s.lOn) + "  EQ " + on (s.dEq) + "  HPF " + (s.hpf > 19 ? String (roundToInt (s.hpf)) + "Hz" : String ("off")), 8, 29, getWidth() - 16, 12, Justification::centredLeft);
            // curva del EQ (fat channel)
            auto cv = Rectangle<float> (6, 44, r.getWidth() - 12, r.getHeight() - 50);
            g.setColour (Colour (0xff1d3a60));
            for (double f : { 100.0, 1000.0, 10000.0 }) { const float x = cv.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * cv.getWidth(); g.drawVerticalLine ((int) x, cv.getY(), cv.getBottom()); }
            g.drawHorizontalLine ((int) cv.getCentreY(), cv.getX(), cv.getRight());
            const double sr = 48000;
            std::vector<dsp::IIR::Coefficients<double>::Ptr> fl;
            if (s.dEq)
                for (int i = 0; i < 4; ++i)
                {
                    const auto& b = s.eqB[i];
                    const double gn = Decibels::decibelsToGain ((double) b.g);
                    if (b.sh && i == 0) fl.push_back (dsp::IIR::Coefficients<double>::makeLowShelf (sr, b.f, jmax (0.3, (double) b.q), gn));
                    else if (b.sh && i == 3) fl.push_back (dsp::IIR::Coefficients<double>::makeHighShelf (sr, b.f, jmax (0.3, (double) b.q), gn));
                    else fl.push_back (dsp::IIR::Coefficients<double>::makePeakFilter (sr, b.f, jmax (0.3, (double) b.q), gn));
                }
            if (s.hpf > 19) fl.push_back (dsp::IIR::Coefficients<double>::makeHighPass (sr, s.hpf, 0.707));
            Path p;
            for (int k = 0; k < 120; ++k)
            {
                const double f = 20.0 * std::pow (1000.0, k / 119.0);
                double db = 0;
                for (auto& c2 : fl) db += Decibels::gainToDecibels (c2->getMagnitudeForFrequency (f, sr), -60.0);
                const float x = cv.getX() + k / 119.0f * cv.getWidth();
                const float y = cv.getCentreY() - (float) jlimit (-18.0, 18.0, db) / 18.0f * (cv.getHeight() / 2 - 3);
                if (k == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (Colour (0xff8fd3ff));
            g.strokePath (p, PathStrokeType (1.6f));
        }
        ConsoleModel& model;
    };

    /** Rotulo de seccion del fat channel (titulo blanco sobre placa azul). */
    class FatSect : public Component
    {
    public:
        explicit FatSect (String t, bool band = false) : title (std::move (t)), band (band) {}
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            if (band)
            {
                g.setColour (Colour (0xff11408f)); g.fillRoundedRectangle (r, 3.0f);
                g.setColour (Colour (0xffcfe4ff)); g.setFont (uiFont (8.5f, true));
                g.drawText (title, getLocalBounds().withHeight (12), Justification::centred);
                return;
            }
            g.setGradientFill (ColourGradient::vertical (Colour (0xff1d58b8), 0, Colour (0xff1546a0), r.getBottom()));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (Colour (0xff0d3270)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
            const int tw = GlyphArrangement::getStringWidth (uiFont (10.0f, true), title) + 32;
            auto t = Rectangle<float> ((r.getWidth() - tw) / 2, -1, (float) tw, 14);
            g.setGradientFill (ColourGradient::vertical (Colours::white, t.getY(), Colour (0xffd9e3f2), t.getBottom()));
            g.fillRoundedRectangle (t, 2.0f);
            g.setColour (Colour (0xff0b2a5e)); g.setFont (uiFont (10.0f, true));
            g.drawText (title, t, Justification::centred);
        }
        String title; bool band;
    };

    class SelBox : public Component
    {
    public:
        SelBox (int n, String nm) : num (n), name (std::move (nm)) {}
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setGradientFill (ColourGradient::vertical (Colour (0xff1d58b8), 0, Colour (0xff1546a0), r.getBottom()));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (Colour (0xff0d3270)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
            g.setColour (Colours::white); g.setFont (uiFont (9.0f, true));
            g.drawText ("Selected Channel", 0, 4, getWidth(), 12, Justification::centred);
            auto d = Rectangle<float> (r.getCentreX() - 30, 18, 60, 32);
            g.setColour (Colour (0xff1a0303)); g.fillRoundedRectangle (d, 3.0f);
            g.setColour (Colour (0xffff3b30)); g.setFont (monoFont (28.0f, true));
            g.drawText (String (num).paddedLeft ('0', 2), d, Justification::centred);
            g.setColour (Colour (0xffcfe4ff)); g.setFont (uiFont (9.0f, true));
            g.drawFittedText (name, 4, 52, getWidth() - 8, 12, Justification::centred, 1);
        }
        int num; String name;
    };

    class DbPlate : public Component
    {
    public:
        void set (float db) { const auto t = db <= -59.9f ? String (CharPointer_UTF8 ("-\xe2\x88\x9e")) : fmtDb (db); if (t != text) { text = t; repaint(); } }
        void paint (Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (Colour (0xfff2f4f7)); g.fillRoundedRectangle (r, 2.0f);
            g.setColour (Colour (0xff8b93a0)); g.drawRoundedRectangle (r.reduced (0.5f), 2.0f, 1.0f);
            g.setColour (Colour (0xff1b1f26)); g.setFont (monoFont (9.0f, true));
            g.drawText (text, getLocalBounds(), Justification::centred);
        }
        String text;
    };

    class NameTag : public Component
    {
    public:
        NameTag (String t, Colour c, bool num = false) : text (std::move (t)), colour (c), number (num) {}
        void paint (Graphics& g) override
        {
            if (number)
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (Colour (0xff15171a)); g.fillRoundedRectangle (r, 2.0f);
                g.setColour (colour); g.fillRect (r.removeFromBottom (3));
                g.setColour (Colours::white); g.setFont (monoFont (11.0f, true));
                g.drawText (text, getLocalBounds().withTrimmedBottom (3), Justification::centred);
                return;
            }
            g.setColour (colour); g.fillRect (0, 0, getWidth(), 2);
            g.setColour (Colour (0xffe9eef6)); g.setFont (uiFont (9.0f, true));
            g.drawFittedText (text, getLocalBounds().withTrimmedTop (3).reduced (2, 0), Justification::centred, 1);
        }
        String text; Colour colour; bool number;
    };

    Knob::Spec spec (const String& label, float mn, float mx, float def, std::function<String (float)> fmt, bool log = false, bool center = false, Colour c = knobBlue)
    {
        Knob::Spec s; s.label = label; s.min = mn; s.max = mx; s.def = def; s.fmt = std::move (fmt); s.log = log; s.center = center; s.color = c;
        return s;
    }
    String fmtMs (float v) { return v >= 1000 ? String (v / 1000, 1) + "s" : v < 10 ? String (v, 1) : String (roundToInt (v)); }
}

// ============================================================================
DigitalDesk::DigitalDesk (rtc::Console& c, ConsoleModel& m, Hooks h) : console (c), model (m), hooks (std::move (h))
{
    build();
}

Component* DigitalDesk::key (const String& text, const String& kind, bool on, std::function<bool (const MouseEvent&)> click, const String& tip, int x, int y, int w, int h)
{
    auto* k = add (new DKey (text, kind, on, std::move (click)), x, y, w, h);
    k->setTooltip (tip);
    return k;
}

void DigitalDesk::build()
{
    items.clear();
    chLeds.clear(); grBars.clear();
    nch = (int) model.ch.size();
    if (! isPositiveAndBelow (selected, nch)) selected = 0;
    leftW = cw * jmax (14, nch);
    const int x0 = pad, yIn = 10, yAux = yIn + hIn, yFat = yAux + hAux, ySel = yFat + hFat, ySolo = ySel + hKey, yMute = ySolo + hKey, yFad = yMute + hKey, yNum = yFad + hFad;
    auto rebuildAsync = [this] { MessageManager::callAsync ([sp = SafePointer<DigitalDesk> (this)] { if (sp != nullptr) { sp->build(); sp->repaint(); } }); };
    for (int idx = 0; idx < nch; ++idx)
    {
        auto& C = model.ch[(size_t) idx];
        auto& s = C.s;
        const int x = x0 + idx * cw;
        auto ch = [this, idx] { if (hooks.channelChanged) hooks.channelChanged (idx); if (lcd) lcd->repaint(); };
        // entrada: numero, GAIN y PAN, medidor y reduccion
        add (new NameTag (String (idx + 1), C.colour, true), x + 10, yIn + 4, 30, 17);
        add (new Knob (spec ("GAIN", -20, 20, 0, fmtDb, false, true), s.trim, [&s, ch] (float v) { s.trim = v; ch(); }), x + 4, yIn + 24, 40, 48);
        add (new Knob (spec ("PAN", -1, 1, 0, fmtPan, false, true), s.pan, [&s, ch] (float v) { s.pan = v; ch(); }), x + 4, yIn + 76, 40, 48);
        chLeds.push_back (add (new Led(), x + cw - 13, yIn + 22, 5, 108));
        grBars.push_back (add (new GrBar (false), x + cw - 6, yIn + 22, 3, 108));
        // envios
        auto* rv = add (new Knob (spec ("REV", 0, 10, 0, [] (float v) { return String (v, 1); }), s.efx, [&s, ch] (float v) { s.efx = v; ch(); }), x + 1, yAux + 12, 40, 48);
        auto* ec = add (new Knob (spec ("ECHO", 0, 10, 0, [] (float v) { return String (v, 1); }), s.fb, [&s, ch] (float v) { s.fb = v; ch(); }), x + 27, yAux + 12, 40, 48);
        rv->setTransform (AffineTransform::scale (0.86f, 0.86f, (float) x + 1, (float) yAux + 12));
        ec->setTransform (AffineTransform::scale (0.86f, 0.86f, (float) x + 27, (float) yAux + 12));
        // teclas
        key (String (idx + 1), "sel", idx == selected, [this, idx, rebuildAsync] (const MouseEvent&) { selected = idx; rebuildAsync(); return true; }, "Seleccionar " + C.name + " (fat channel)", x + 3, ySel + 4, cw - 6, 22);
        key ("SOLO", "solo", s.solo, [this, &s, ch, rebuildAsync] (const MouseEvent& e) {
            if (e.mods.isAltDown())
            {
                for (int k = 0; k < (int) model.ch.size(); ++k) { model.ch[(size_t) k].s.solo = false; if (hooks.channelChanged) hooks.channelChanged (k); }
                rebuildAsync();
                return false;
            }
            s.solo = ! s.solo; ch(); return s.solo; }, "Solo (Alt+clic quita todos)", x + 3, ySolo + 4, cw - 6, 22);
        key ("MUTE", "mute", s.mute, [&s, ch] (const MouseEvent&) { s.mute = ! s.mute; ch(); return s.mute; }, "Silenciar", x + 3, yMute + 4, cw - 6, 22);
        // fader plateado
        auto* db = add (new DbPlate(), x + 11, yFad + hFad - 26, 40, 14);
        db->set (s.vol);
        add (new Fader (s.vol, C.colour, [&s, ch, db] (float v) { s.vol = v; db->set (v); ch(); }, Colour (0xffeceef1)), x + 17, yFad + 8, 28, hFad - 40);
        add (new NameTag (C.name, C.colour), x, yNum, cw, hNum);
    }
    buildFat (x0, yFat + 4, leftW);
    buildRight (x0 + leftW + 10);
    setSize (x0 + leftW + 10 + 300 + pad, yNum + hNum + 12);
}

void DigitalDesk::buildFat (int x, int y, int w)
{
    if (! isPositiveAndBelow (selected, nch)) return;
    auto& C = model.ch[(size_t) selected];
    auto& s = C.s;
    auto ch = [this] { if (hooks.channelChanged) hooks.channelChanged (selected); if (lcd) lcd->repaint(); };
    auto rebuildAsync = [this] { MessageManager::callAsync ([sp = SafePointer<DigitalDesk> (this)] { if (sp != nullptr) { sp->build(); sp->repaint(); } }); };
    int sx = x + 8;
    const int top = y + 6;
    auto meterBox = [&] (const String& lbl, int mx) {
        auto* b = add (new GrBar (true), mx, top + 18, 9, 54);
        add (new Label2 (lbl, monoFont (7.5f, true), Colour (0xffe8f1ff)), mx - 6, top + 74, 24, 9);
        return b; };
    // GATE
    add (new FatSect ("Gate"), sx, top, 4 * 40 + 26, 86);
    add (new Knob (spec ("THRESH", -80, 0, -45, [] (float v) { return String (roundToInt (v)); }), s.gThr, [&s, ch] (float v) { s.gThr = v; ch(); }), sx + 4, top + 16, 40, 48);
    add (new Knob (spec ("ATTACK", 0.05f, 20, 0.3f, fmtMs, true), s.gAtt, [&s, ch] (float v) { s.gAtt = v; ch(); }), sx + 44, top + 16, 40, 48);
    add (new Knob (spec ("RELEASE", 5, 2000, 150, fmtMs, true), s.gRel, [&s, ch] (float v) { s.gRel = v; ch(); }), sx + 84, top + 16, 40, 48);
    add (new Knob (spec ("RANGE", -80, 0, -60, [] (float v) { return v <= -79.5f ? String (CharPointer_UTF8 ("\xe2\x88\x92\xe2\x88\x9e")) : String (roundToInt (v)); }), s.gRng, [&s, ch] (float v) { s.gRng = v; ch(); }), sx + 124, top + 16, 40, 48);
    ggr = meterBox ("GATE", sx + 170);
    sx += 4 * 40 + 26 + 6;
    // COMPRESSOR
    add (new FatSect ("Compressor"), sx, top, 5 * 40 + 26, 86);
    add (new Knob (spec ("THRESH", -50, 0, -18, [] (float v) { return String (roundToInt (v)); }), s.cThr, [&s, ch] (float v) { s.cThr = v; ch(); }), sx + 4, top + 16, 40, 48);
    add (new Knob (spec ("RATIO", 1, 20, 3, [] (float v) { return String (v, 1); }, true), s.cRatio, [&s, ch] (float v) { s.cRatio = v; ch(); }), sx + 44, top + 16, 40, 48);
    add (new Knob (spec ("ATTACK", 0.2f, 150, 10, fmtMs, true), s.cAtt, [&s, ch] (float v) { s.cAtt = v; ch(); }), sx + 84, top + 16, 40, 48);
    add (new Knob (spec ("RELEASE", 20, 2000, 120, fmtMs, true), s.cRel, [&s, ch] (float v) { s.cRel = v; ch(); }), sx + 124, top + 16, 40, 48);
    add (new Knob (spec ("GAIN", 0, 24, 0, [] (float v) { return String (v, 1); }), s.cMk, [&s, ch] (float v) { s.cMk = v; ch(); }), sx + 164, top + 16, 40, 48);
    cgr = meterBox ("GR", sx + 210);
    sx += 5 * 40 + 26 + 6;
    // LIMIT
    add (new FatSect ("Limit"), sx, top, 70, 86);
    add (new Knob (spec ("THRESH", -24, 0, -1, [] (float v) { return String (v, 1); }), s.lThr, [&s, ch] (float v) { s.lThr = v; ch(); }), sx + 4, top + 16, 40, 48);
    lgr = meterBox ("LIM", sx + 52);
    sx += 76;
    // canal seleccionado (7 segmentos)
    add (new SelBox (selected + 1, C.name), sx, top, 120, 70);
    // EQUALIZER (4 bandas + HPF)
    const int ey = top + 92;
    add (new FatSect ("Equalizer"), x + 8, ey, jmin (w - 16, 40 + 4 * 130 + 30), 88);
    add (new Knob (spec ("HPF", 19, 500, 19, [] (float v) { return v < 20 ? String ("OFF") : fmtHz (v); }, true), jmax (19.0f, s.hpf), [&s, ch] (float v) { s.hpf = v < 20 ? 0 : v; ch(); }), x + 14, ey + 24, 40, 48);
    const char* names[] = { "LOW", "LOW MID", "HIGH MID", "HIGH" };
    const float ranges[4][2] = { { 30, 600 }, { 80, 3000 }, { 500, 10000 }, { 1500, 18000 } };
    for (int i = 0; i < 4; ++i)
    {
        auto& b = s.eqB[i];
        const int bx = x + 62 + i * 130;
        add (new FatSect (names[i], true), bx, ey + 16, 124, 66);
        add (new Knob (spec ("FREQ", ranges[i][0], ranges[i][1], b.f, fmtHz, true), b.f, [&b, ch] (float v) { b.f = v; ch(); }), bx + 2, ey + 30, 40, 48);
        add (new Knob (spec ("GAIN", -15, 15, 0, fmtDb, false, true), b.g, [&b, ch] (float v) { b.g = v; ch(); }), bx + 42, ey + 30, 40, 48);
        add (new Knob (spec ("Q", 0.3f, 8, b.q, [] (float v) { return String (v, 1); }, true), b.q, [&b, ch] (float v) { b.q = v; ch(); }), bx + 82, ey + 30, 40, 48);
    }
    // fila de teclas de funcion (amarillas al activarse)
    const int ky = y + hFat - 34;
    int kx = x + 8;
    auto fn = [&] (const String& t, bool& flag, const String& tip) {
        key (t, "fn", flag, [&flag, ch] (const MouseEvent&) { flag = ! flag; ch(); return flag; }, tip, kx, ky, 58, 22); kx += 63; };
    fn ("GATE", s.gate, "Puerta de ruido");
    fn ("COMP", s.cOn, "Compresor");
    fn ("AUTO", s.cAuto, CharPointer_UTF8 ("Ganancia autom\xc3\xa1tica del compresor"));
    fn ("LIMIT", s.lOn, "Limitador");
    fn ("EQ", s.dEq, CharPointer_UTF8 ("Ecualizador param\xc3\xa9trico"));
    fn ("LOW SHELF", s.eqB[0].sh, "Banda LOW: estante (on) o campana (off)");
    fn ("HIGH SHELF", s.eqB[3].sh, "Banda HIGH: estante (on) o campana (off)");
    static rtc::ChannelSettings clip; static bool hasClip = false;
    const int rx = x + w - 3 * 63 - 8;
    key ("COPY", "plain", false, [&s] (const MouseEvent&) { clip = s; hasClip = true; return false; }, "Copiar el fat channel", rx, ky, 58, 22);
    key ("PASTE", "plain", false, [&s, ch, rebuildAsync] (const MouseEvent&) {
        if (! hasClip) return false;
        s.hpf = clip.hpf; s.dEq = clip.dEq; for (int i = 0; i < 4; ++i) s.eqB[i] = clip.eqB[i];
        s.gate = clip.gate; s.gThr = clip.gThr; s.gRng = clip.gRng; s.gRel = clip.gRel; s.gAtt = clip.gAtt; s.gHold = clip.gHold;
        s.cOn = clip.cOn; s.cThr = clip.cThr; s.cRatio = clip.cRatio; s.cAtt = clip.cAtt; s.cRel = clip.cRel; s.cMk = clip.cMk; s.cAuto = clip.cAuto;
        s.lOn = clip.lOn; s.lThr = clip.lThr;
        ch(); rebuildAsync(); return false; }, "Pegar el fat channel copiado", rx + 63, ky, 58, 22);
    key ("RESET", "plain", false, [&s, ch, rebuildAsync] (const MouseEvent&) {
        const rtc::ChannelSettings d;
        s.hpf = 0; s.dEq = false; for (int i = 0; i < 4; ++i) s.eqB[i] = d.eqB[i]; s.gate = false; s.cOn = false; s.lOn = false; s.cAuto = false;
        ch(); rebuildAsync(); return false; }, "Fat channel plano", rx + 126, ky, 58, 22);
}

void DigitalDesk::buildRight (int x)
{
    auto& ms = model.m;
    const int yIn = 10, yFat = yIn + hIn + hAux, ySel = yFat + hFat, ySolo = ySel + hKey, yMute = ySolo + hKey, yFad = yMute + hKey, yNum = yFad + hFad;
    auto mc = [this] { if (hooks.masterChanged) hooks.masterChanged(); };
    // puente: marca y medidores SUB 1-4 / MAIN
    for (int i = 0; i < 4; ++i)
    {
        subLeds[i] = add (new Led(), x + 20 + i * 26, yIn + 70, 7, 96);
        add (new Label2 ("SUB" + String (i + 1), monoFont (8, true), Colour (0xffcfd6e4)), x + 12 + i * 26, yIn + 170, 26, 10);
    }
    mainL = add (new Led(), x + 250, yIn + 70, 7, 96);
    mainR = add (new Led(), x + 260, yIn + 70, 7, 96);
    add (new Label2 ("MAIN", monoFont (8, true), Colour (0xffcfd6e4)), x + 244, yIn + 170, 30, 10);
    // control master con pantalla
    const int my = yFat;
    lcd = add (new Lcd (model), x + 8, my + 22, 284, 108);
    add (new Knob (spec ("FX A REV", -40, 6, 0, [] (float v) { return v <= -39.5f ? String ("OFF") : fmtDb (v); }), ms.ret1, [&ms, mc] (float v) { ms.ret1 = v; mc(); }), x + 20, my + 132, 40, 48);
    add (new Knob (spec ("FX B DLY", -40, 6, -6, [] (float v) { return v <= -39.5f ? String ("OFF") : fmtDb (v); }), ms.ret2, [&ms, mc] (float v) { ms.ret2 = v; mc(); }), x + 80, my + 132, 40, 48);
    add (new Knob (spec ("ANALOG", 0, 100, 30, [] (float v) { return v < 1 ? String ("OFF") : String (roundToInt (v)); }), ms.analog, [&ms, mc] (float v) { ms.analog = v; mc(); }), x + 140, my + 132, 40, 48);
    add (new Select ({ String (CharPointer_UTF8 ("M\xc3\xa1quina: Directo")), String (CharPointer_UTF8 ("M\xc3\xa1quina: Digital 20 bits")), String (CharPointer_UTF8 ("M\xc3\xa1quina: Cinta 15 ips")),
                       String (CharPointer_UTF8 ("M\xc3\xa1quina: Cinta 7,5 ips")), String (CharPointer_UTF8 ("M\xc3\xa1quina: Casete")) },
                     { "none", "digital20", "reel15", "reel75", "cassette" }, ms.machine, [&ms, mc] (const String& v) { ms.machine = v; mc(); }, true), x + 190, my + 146, 100, 15);
    key ("MASTER INS", "plain", false, [this] (const MouseEvent&) { if (hooks.openMasterInserts) hooks.openMasterInserts(); return false; }, CharPointer_UTF8 ("Inserts del m\xc3\xa1ster"), x + 8, my + 196, 88, 22);
    key ("DUB FX", "plain", false, [this] (const MouseEvent&) { if (hooks.openDub) hooks.openDub(); return false; }, "Rack de efectos dub", x + 102, my + 196, 88, 22);
    key (CharPointer_UTF8 ("ANAL\xc3\x93GICA"), "plain", false, [this] (const MouseEvent&) { if (hooks.toAnalog) hooks.toAnalog(); return false; }, CharPointer_UTF8 ("Volver a la mesa anal\xc3\xb3gica"), x + 196, my + 196, 92, 22);
    // SUB 1-4 y MAIN alineados con las filas de la izquierda
    for (int i = 0; i < 4; ++i)
    {
        auto& G = ms.groups[(size_t) i];
        const int gx = x + i * 57;
        key ("SUB " + String (i + 1), "ghost", false, nullptr, {}, gx, ySel + 4, 54, 22);
        key ("PAN", "plain", false, [&G, i, mc] (const MouseEvent&) { G.pan = G.pan == 0 ? (i % 2 ? 1.0f : -1.0f) : 0.0f; mc(); return false; }, "Paneo del sub: lateral (L/R) o centro", gx, ySolo + 4, 54, 22);
        key ("MUTE", "mute", G.mute, [&G, mc] (const MouseEvent&) { G.mute = ! G.mute; mc(); return G.mute; }, "Silenciar el sub", gx, yMute + 4, 54, 22);
        auto* db = add (new DbPlate(), gx + 7, yFad + hFad - 26, 40, 14);
        db->set (G.vol);
        add (new Fader (G.vol, Colour (0xff2f6fd1), [&G, mc, db] (float v) { G.vol = v; db->set (v); mc(); }, Colour (0xff6fa3ef)), gx + 13, yFad + 8, 28, hFad - 40);
        add (new NameTag ("SUB " + String (i + 1), Colour (0xff2f6fd1)), gx, yNum, 57, hNum);
    }
    const int mx = x + 4 * 57 + 2;
    key ("MAIN", "ghost", false, nullptr, {}, mx, ySel + 4, 56, 22);
    auto* db = add (new DbPlate(), mx + 9, yFad + hFad - 26, 40, 14);
    db->set (ms.vol);
    add (new Fader (ms.vol, Colour (0xffc8452f), [&ms, mc, db] (float v) { ms.vol = v; db->set (v); mc(); }, Colour (0xffe8d0cc)), mx + 15, yFad + 8, 28, hFad - 40);
    add (new NameTag ("MAIN", Colour (0xffc8452f)), mx, yNum, 62, hNum);
}

void DigitalDesk::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    // chasis gris oscuro
    ColourGradient ch (Colour (0xff0c0d0f), 0, 0, Colour (0xff0c0d0f), r.getWidth(), 0, false);
    ch.addColour (14.0 / r.getWidth(), Colour (0xff2b2e33));
    ch.addColour (0.5, Colour (0xff31353b));
    ch.addColour (1.0 - 14.0 / r.getWidth(), Colour (0xff2b2e33));
    g.setGradientFill (ch);
    g.fillRoundedRectangle (r, 10.0f);
    const int x0 = pad, yIn = 10, yAux = yIn + hIn, yFat = yAux + hAux, ySel = yFat + hFat, yFad = ySel + 3 * hKey;
    const float lw = (float) leftW;
    // entrada
    g.setGradientFill (ColourGradient::vertical (Colour (0xff3c4047), (float) yIn, Colour (0xff2f3338), (float) yAux));
    g.fillRoundedRectangle ((float) x0, (float) yIn, lw, (float) hIn + 6, 6.0f);
    g.setColour (Colour (0xff2a2d32)); g.fillRect ((float) x0, (float) yAux, lw, (float) hAux);
    g.setColour (Colour (0xff1a1c1f)); g.drawHorizontalLine (yAux, (float) x0, (float) x0 + lw);
    g.setColour (Colour (0xff23262b));
    for (int i = 1; i <= nch; ++i) g.drawVerticalLine (x0 + i * cw - 1, (float) yIn, (float) yFat);
    // banda azul del fat channel
    {
        auto band = Rectangle<float> ((float) x0, (float) yFat + 2, lw, (float) hFat - 4);
        ColourGradient bg (Colour (0xff2b6fd6), 0, band.getY(), Colour (0xff143f8a), 0, band.getBottom(), false);
        bg.addColour (0.6, Colour (0xff1a4fa8));
        g.setGradientFill (bg);
        g.fillRoundedRectangle (band, 4.0f);
        g.setColour (Colour (0xff0f3478)); g.fillRect (band.withTop (band.getBottom() - 40));
        g.setColour (Colour (0xff0a2552)); g.drawHorizontalLine ((int) band.getBottom() - 40, band.getX(), band.getRight());
    }
    // teclas
    g.setColour (Colour (0xff2a2d32)); g.fillRect ((float) x0, (float) ySel, lw, (float) hKey * 3);
    // lecho de faders plateado
    {
        auto bed = Rectangle<float> ((float) x0, (float) yFad, lw, (float) hFad);
        ColourGradient bg (Colour (0xffdfe2e6), 0, bed.getY(), Colour (0xffaeb3ba), 0, bed.getBottom(), false);
        bg.addColour (0.7, Colour (0xffc4c8ce));
        g.setGradientFill (bg); g.fillRoundedRectangle (bed, 6.0f);
        auto rb = Rectangle<float> ((float) x0 + lw + 10, (float) yFad, 300, (float) hFad);
        ColourGradient bb (Colour (0xffb8c6dc), 0, rb.getY(), Colour (0xff8ea2c2), 0, rb.getBottom(), false);
        bb.addColour (0.7, Colour (0xff9db0cd));
        g.setGradientFill (bb); g.fillRoundedRectangle (rb, 6.0f);
        g.setColour (Colour (0xff2a2d32)); g.fillRect (rb.getX(), (float) ySel, 300.0f, (float) hKey * 3);
    }
    // columna derecha: puente y control master
    const float rx = (float) x0 + lw + 10;
    {
        auto br = Rectangle<float> (rx, (float) yIn, 300, (float) (hIn + hAux));
        g.setGradientFill (ColourGradient::vertical (Colour (0xff25282d), br.getY(), Colour (0xff1a1c20), br.getBottom()));
        g.fillRoundedRectangle (br, 6.0f);
        g.setColour (Colours::black); g.drawRoundedRectangle (br, 6.0f, 1.0f);
        g.setColour (Colours::white); g.setFont (uiFont (15.0f, true));
        drawSpacedText (g, "RETRACKER", { rx + 8, (float) yIn + 8, 140, 18 }, uiFont (15.0f, true), 3, Justification::centredLeft);
        g.setColour (Colour (0xff4fa3ff));
        g.setFont (uiFont (12.0f, true)); g.drawText ("RT-16D", (int) rx + 150, yIn + 8, 80, 18, Justification::centredLeft);
        g.setColour (Colour (0xff9aa4b2));
        drawSpacedText (g, "Digital Mixing Console", { rx + 8, (float) yIn + 28, 280, 12 }, uiFont (9.0f, true), 1, Justification::centredLeft);
        g.setColour (Colour (0xff0b0c0e)); g.fillRoundedRectangle (rx + 8, (float) yIn + 46, 284, 156, 4.0f);
        auto mr = Rectangle<float> (rx, (float) yFat, 300, (float) hFat);
        g.setGradientFill (ColourGradient::vertical (Colour (0xff34383f), mr.getY(), Colour (0xff24272c), mr.getBottom()));
        g.fillRoundedRectangle (mr, 6.0f);
        g.setColour (Colours::black); g.drawRoundedRectangle (mr, 6.0f, 1.0f);
        g.setColour (Colours::white); g.setFont (uiFont (9.5f, true));
        g.drawText ("Digital Effects | Master Control", (int) rx + 8, yFat + 5, 284, 14, Justification::centredLeft);
    }
}

void DigitalDesk::tick (bool playing)
{
    for (int i = 0; i < (int) chLeds.size(); ++i)
    {
        chLeds[(size_t) i]->push (console.chPost[i].takePeak());
        if (auto* gb = dynamic_cast<GrBar*> (grBars[(size_t) i])) gb->set (-jmin (console.fatGr (i), console.fatLim (i)) / 20.0f);
    }
    for (int g = 0; g < 4; ++g) if (subLeds[g] != nullptr) subLeds[g]->push (console.groups[g].takePeak());
    if (mainL) mainL->push (console.masterL.takePeak());
    if (mainR) mainR->push (console.masterR.takePeak());
    if (auto* c = dynamic_cast<GrBar*> (cgr)) c->set (-console.fatGr (selected) / 20.0f);
    if (auto* l = dynamic_cast<GrBar*> (lgr)) l->set (-console.fatLim (selected) / 12.0f);
    if (auto* gg = dynamic_cast<GrBar*> (ggr))
        gg->set (playing && isPositiveAndBelow (selected, nch) && model.ch[(size_t) selected].s.gate && console.gateOpen[selected].load() ? 1.0f : 0.0f);
}
}
