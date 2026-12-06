#include "ui/rtconsole/RtWidgets.h"

namespace syntri::rtui
{
using namespace juce;

namespace
{
    Font makeFont (const String& name, float px, bool bold)
    {
        return Font (FontOptions (name, px, bold ? Font::bold : Font::plain));
    }
    bool hasFont (const String& name)
    {
        static StringArray names = Font::findAllTypefaceNames();
        return names.contains (name, true);
    }
    const float kTaper[9][2] = { { 10, 1 }, { 5, 0.9f }, { 0, 0.78f }, { -5, 0.66f }, { -10, 0.55f }, { -20, 0.38f }, { -30, 0.25f }, { -40, 0.15f }, { -60, 0 } };
    ColourGradient vgrad (Rectangle<float> r, const std::vector<std::pair<float, uint32>>& stops)
    {
        ColourGradient g (Colour (stops.front().second), r.getX(), r.getY(), Colour (stops.back().second), r.getX(), r.getBottom(), false);
        for (auto& s : stops) g.addColour (s.first, Colour (s.second));
        return g;
    }
}

Font uiFont (float px, bool bold) { return makeFont (hasFont ("Segoe UI") ? "Segoe UI" : Font::getDefaultSansSerifFontName(), px, bold); }
Font monoFont (float px, bool bold) { return makeFont (hasFont ("Consolas") ? "Consolas" : Font::getDefaultMonospacedFontName(), px, bold); }
Font scribFont (float px)
{
    for (auto n : { "Segoe Print", "Bradley Hand", "Comic Sans MS" })
        if (hasFont (n)) return makeFont (n, px, true);
    return makeFont (Font::getDefaultSansSerifFontName(), px, true).italicised();
}

String fmtDb (float v) { return (v > 0 ? "+" : "") + String (v, 1); }
String fmtHz (float v) { return v >= 1000 ? String (v / 1000.0f, v >= 2000 ? 1 : 2) + "k" : String (roundToInt (v)); }
String fmtPan (float v) { return std::abs (v) < 0.02f ? String ("C") : v < 0 ? "L" + String (roundToInt (-v * 100)) : "R" + String (roundToInt (v * 100)); }

float dbToPos (float db)
{
    db = jlimit (-60.0f, 10.0f, db);
    for (int i = 0; i < 8; ++i)
    {
        const float d0 = kTaper[i][0], p0 = kTaper[i][1], d1 = kTaper[i + 1][0], p1 = kTaper[i + 1][1];
        if (db <= d0 && db >= d1) return p1 + (p0 - p1) * ((db - d1) / (d0 - d1));
    }
    return 0;
}

float posToDb (float p)
{
    p = jlimit (0.0f, 1.0f, p);
    for (int i = 0; i < 8; ++i)
    {
        const float d0 = kTaper[i][0], p0 = kTaper[i][1], d1 = kTaper[i + 1][0], p1 = kTaper[i + 1][1];
        if (p <= p0 && p >= p1) return d1 + (d0 - d1) * ((p - p1) / (p0 - p1 > 0 ? p0 - p1 : 1));
    }
    return -60;
}

void drawSpacedText (Graphics& g, const String& t, Rectangle<float> r, Font f, float spacing, Justification j)
{
    g.setFont (f);
    if (spacing <= 0) { g.drawText (t, r, j, false); return; }
    GlyphArrangement ga;
    float w = 0;
    for (auto ch : t) w += GlyphArrangement::getStringWidth (f, String::charToString (ch)) + spacing;
    w -= spacing;
    float x = j.testFlags (Justification::horizontallyCentred) ? r.getCentreX() - w / 2 : j.testFlags (Justification::right) ? r.getRight() - w : r.getX();
    for (auto ch : t)
    {
        const auto s = String::charToString (ch);
        g.drawText (s, Rectangle<float> (x, r.getY(), 40, r.getHeight()), Justification::centredLeft, false);
        x += GlyphArrangement::getStringWidth (f, s) + spacing;
    }
}

// ============================================================================================ perilla
Knob::Knob (Spec s, float value, std::function<void (float)> onChange) : spec (std::move (s)), changed (std::move (onChange))
{
    n = toN (value);
    if (spec.tip.isNotEmpty()) setTooltip (spec.tip);
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

float Knob::toN (float v) const
{
    if (spec.log) return (float) (std::log (jmax (1e-9f, v) / spec.min) / std::log (spec.max / spec.min));
    return (v - spec.min) / (spec.max - spec.min);
}

float Knob::fromN (float nn) const
{
    nn = jlimit (0.0f, 1.0f, nn);
    return spec.log ? spec.min * std::pow (spec.max / spec.min, nn) : spec.min + nn * (spec.max - spec.min);
}

void Knob::setValue (float v, bool notify) { n = jlimit (0.0f, 1.0f, toN (v)); repaint(); if (notify && changed) changed (fromN (n)); }
float Knob::getValue() const { return fromN (n); }
void Knob::setN (float nn) { n = jlimit (0.0f, 1.0f, nn); repaint(); if (changed) changed (fromN (n)); }

void Knob::mouseDown (const MouseEvent& e) { y0 = e.getScreenY(); n0 = n; if (onDragStart) onDragStart(); }
void Knob::mouseDrag (const MouseEvent& e) { setN (n0 + (float) (y0 - e.getScreenY()) * (e.mods.isShiftDown() ? 0.0012f : 0.006f)); }
void Knob::mouseUp (const MouseEvent&) { if (onDragEnd) onDragEnd(); }
void Knob::mouseDoubleClick (const MouseEvent&) { setN (toN (spec.def)); }
void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (w.deltaY == 0) return;
    setN (n + (w.deltaY > 0 ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.005f : 0.03f));
}

void Knob::paint (Graphics& g)
{
    const float cx = getWidth() * 0.5f;
    g.setColour (Colour (0xffe9e4d2));
    drawSpacedText (g, spec.label, { 0, 0, (float) getWidth(), 9 }, uiFont (7.5f), 0.5f, Justification::centred);
    const float size = 30, r = size / 2, ox = cx - r, oy = 8;
    for (int i = 0; i <= 10; ++i)
    {
        const float a = degreesToRadians (-135.0f + i * 27.0f);
        const bool big = i == 0 || i == 10 || (spec.center && i == 5);
        const float r1 = r - 0.5f, r2 = r - (big ? 4.5f : 3.0f);
        g.setColour (Colour (0xffd8d3c2));
        g.drawLine (ox + r + std::sin (a) * r1, oy + r - std::cos (a) * r1, ox + r + std::sin (a) * r2, oy + r - std::cos (a) * r2, big ? 1.4f : 0.8f);
    }
    g.setColour (Colour (0xff0d0d0e));
    g.fillEllipse (ox + 4.5f, oy + 4.5f, size - 9, size - 9);
    g.setColour (Colours::black);
    g.drawEllipse (ox + 4.5f, oy + 4.5f, size - 9, size - 9, 1.0f);
    g.setColour (Colour (0xff1b1b1d));
    g.fillEllipse (ox + 6.5f, oy + 6.5f, size - 13, size - 13);
    g.setColour (spec.color);
    g.fillEllipse (ox + 9, oy + 9, size - 18, size - 18);
    {
        Graphics::ScopedSaveState ss (g);
        g.addTransform (AffineTransform::rotation (degreesToRadians (-135.0f + n * 270.0f), ox + r, oy + r));
        g.setColour (Colour (0xfff4f1e6));
        g.fillRoundedRectangle (ox + r - 1, oy + 4.5f, 2, r - 6, 1);
    }
    g.setColour (isMouseOver() ? Colours::white : Colour (0xffb9b39f));
    g.setFont (monoFont (8.5f));
    const auto txt = spec.fmt ? spec.fmt (fromN (n)) : String (fromN (n), 2);
    g.drawText (txt, Rectangle<float> (0, oy + size, (float) getWidth(), 10), Justification::centred, false);
}

// ============================================================================================ interruptor
Switch::Switch (String t, String st, bool o, std::function<bool()> c, float f) : text (std::move (t)), style (std::move (st)), on (o), font (f), click (std::move (c)) {}

void Switch::mouseDown (const MouseEvent&)
{
    if (! enabled) return;
    down = true; repaint();
    if (onPress) onPress();
}

void Switch::mouseUp (const MouseEvent& e)
{
    if (! enabled) return;
    down = false; repaint();
    if (onRelease) onRelease();
    if (click && getLocalBounds().contains (e.getPosition())) { on = click(); repaint(); }
}

void Switch::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().translated (0, down ? 1.0f : 0.0f);
    std::vector<std::pair<float, uint32>> grad = { { 0.0f, 0xff4a4b51 }, { 1.0f, 0xff2a2b2f } };
    Colour txt (0xffe9e4d2), glow = Colours::transparentBlack, hi (0xff66686f);
    if (on)
    {
        if (style == "mute") { grad = { { 0.0f, 0xffff6a5c }, { 1.0f, 0xffc2271d } }; txt = Colours::white; glow = Colour (0xaaff3b30); hi = Colour (0xffff9d94); }
        else if (style == "solo") { grad = { { 0.0f, 0xffffe66b }, { 1.0f, 0xffd4b000 } }; txt = Colour (0xff2a2300); glow = Colour (0xaaffd400); hi = Colour (0xfffff3b0); }
        else if (style == "pfl") { grad = { { 0.0f, 0xffffb347 }, { 1.0f, 0xffd26f00 } }; txt = Colour (0xff2a1300); glow = Colour (0xaaff9d1a); hi = Colour (0xffffd9a0); }
        else if (style == "pad") { grad = { { 0.0f, 0xffe9e4d2 }, { 1.0f, 0xffb9b39f } }; txt = Colour (0xff1b1b1b); }
        else if (style == "lit" || style == "bus") { grad = { { 0.0f, 0xff6ee08c }, { 1.0f, 0xff1f9a45 } }; txt = Colour (0xff062712); glow = Colour (0x9933d06c); hi = Colour (0xffb2f5c6); }
        else if (style == "pad2") { grad = { { 0.0f, 0xffff7a4d }, { 1.0f, 0xffc8452f } }; txt = Colours::white; glow = Colour (0xccff5a2c); }
    }
    if (! glow.isTransparent())
    {
        DropShadow ds (glow, 9, {});
        Path p; p.addRoundedRectangle (r, 2);
        ds.drawForPath (g, p);
    }
    g.setGradientFill (vgrad (r, grad));
    g.fillRoundedRectangle (r, 2);
    g.setColour (hi.withAlpha (on ? 0.9f : 1.0f));
    g.drawHorizontalLine ((int) r.getY() + 1, r.getX() + 1.5f, r.getRight() - 1.5f);
    g.setColour (Colour (0xff070708));
    g.drawRoundedRectangle (r.reduced (0.5f), 2, 1);
    g.setColour (txt.withAlpha (enabled ? 1.0f : 0.45f));
    g.setFont (uiFont (font));
    g.drawText (text, r, Justification::centred, false);
}

// ============================================================================================ selector
Select::Select (StringArray it, StringArray vals, String current, std::function<void (const String&)> onChange, bool w)
    : items (std::move (it)), values (std::move (vals)), cur (std::move (current)), wide (w), changed (std::move (onChange)) {}

void Select::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const bool on = lit ? lit (cur) : (cur != "0" && cur.isNotEmpty() && cur != values[0]);
    if (on) { DropShadow (Colour (0x66ff9d1a), 5, {}).drawForRectangle (g, getLocalBounds()); }
    g.setColour (Colour (0xff0c0c0d)); g.fillRoundedRectangle (r, 2);
    g.setColour (Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 2, 1);
    const int idx = jmax (0, values.indexOf (cur));
    g.setColour (on ? Colour (0xffffb347) : Colour (0xff8f8b7e));
    g.setFont (monoFont (8, true));
    auto tr = r.reduced (wide ? 4.0f : 1.0f, 0);
    g.drawText (items[idx], tr.withTrimmedRight (8), wide ? Justification::centredLeft : Justification::centred, true);
    Path arrow; const float ax = r.getRight() - 6, ay = r.getCentreY();
    arrow.addTriangle (ax - 3, ay - 1.5f, ax + 3, ay - 1.5f, ax, ay + 2);
    g.setColour (Colour (0xff8f8b7e)); g.fillPath (arrow);
}

void Select::mouseDown (const MouseEvent&)
{
    PopupMenu m;
    for (int i = 0; i < items.size(); ++i) m.addItem (i + 1, items[i], true, values[i] == cur);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [sp = SafePointer<Select> (this)] (int r) {
        if (sp == nullptr || r <= 0) return;
        sp->cur = sp->values[r - 1];
        sp->repaint();
        if (sp->changed) sp->changed (sp->cur);
    });
}

// ============================================================================================ fader
Fader::Fader (float d, Colour l, std::function<void (float)> onChange, Colour c) : db (d), line (l), cap (c), changed (std::move (onChange))
{
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

float Fader::posFromY (int y) const { return (float) (getHeight() - 10 - y) / (float) jmax (1, getHeight() - 20); }

void Fader::paint (Graphics& g)
{
    const float h = (float) getHeight();
    // ranura
    g.setColour (Colour (0xff4a4b50)); g.fillRoundedRectangle (11, 9, 6, h - 18, 2);
    g.setColour (Colours::black); g.fillRoundedRectangle (12, 10, 4, h - 20, 2);
    // tapa
    const float yC = h - (10 + (h - 20) * dbToPos (db));
    Rectangle<float> c (0, yC - 15, 28, 30);
    DropShadow (Colour (0xdd000000), 6, { 0, 4 }).drawForRectangle (g, c.toNearestInt());
    if (redCap)
        g.setGradientFill (vgrad (c, { { 0.0f, 0xffffffff }, { 0.45f, 0xffd9d9d9 }, { 0.5f, 0xffc8452f }, { 0.55f, 0xffd9d9d9 }, { 1.0f, 0xffffffff } }));
    else
        g.setGradientFill (vgrad (c, { { 0.0f, 0xfff4f1e6 }, { 0.3f, 0xffd8d3c2 }, { 0.48f, 0xffbdb7a4 }, { 0.52f, 0xff8e8979 }, { 0.7f, 0xffd8d3c2 }, { 1.0f, 0xffefebdd } }));
    g.fillRoundedRectangle (c, 2);
    g.setColour (Colour (0xff3a382f)); g.drawRoundedRectangle (c.reduced (0.5f), 2, 1);
    g.setColour (line); g.fillRect (c.getX() + 2, c.getY() + 14, c.getWidth() - 4, 2.0f);
}

void Fader::mouseDown (const MouseEvent& e)
{
    const float h = (float) getHeight();
    const float yC = h - (10 + (h - 20) * dbToPos (db));
    onCap = std::abs (e.y - yC) <= 15;
    startY = e.getScreenY();
    startPos = onCap ? dbToPos (db) : posFromY (e.y);
    if (onDragStart) onDragStart();
    if (! onCap) { db = posToDb (startPos); repaint(); if (changed) changed (db); }
}

void Fader::mouseDrag (const MouseEvent& e)
{
    db = posToDb (startPos + (float) (startY - e.getScreenY()) / (float) jmax (1, getHeight() - 20) * (e.mods.isShiftDown() ? 0.25f : 1.0f));
    repaint(); if (changed) changed (db);
}

void Fader::mouseUp (const MouseEvent&) { if (onDragEnd) onDragEnd(); }
void Fader::mouseDoubleClick (const MouseEvent&) { db = 0; repaint(); if (changed) changed (0); }
void Fader::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    if (w.deltaY == 0) return;
    db = jlimit (-60.0f, 10.0f, db + (w.deltaY > 0 ? 0.5f : -0.5f));
    repaint(); if (changed) changed (db);
}

void Scale::paint (Graphics& g)
{
    const float h = (float) getHeight();
    for (int d : { 10, 5, 0, -5, -10, -20, -30, -40, -60 })
    {
        const float y = h - (10 + (h - 20) * dbToPos ((float) d));
        const String t = d > 0 ? "+" + String (d) : d == -60 ? String (CharPointer_UTF8 ("\xe2\x88\x9e")) : String (d);
        g.setColour (d == 0 ? Colours::white : Colour (0xffb9b39f));
        g.setFont (monoFont (8, d == 0));
        g.drawText (t, Rectangle<float> (0, y - 5, (float) getWidth(), 10), Justification::centredRight, false);
    }
}

// ============================================================================================ LED
void Led::push (float pk)
{
    level = jmax (pk, level * 0.88f);
    hold = pk >= hold ? pk : hold * 0.992f;
    auto toN = [] (float v) { return jlimit (0.0f, 1.0f, (20.0f * std::log10 (jmax (v, 1e-6f)) + 48.0f) / 54.0f); };
    const int key = roundToInt (toN (level) * 24) * 100 + roundToInt (toN (hold) * 24);
    if (key != lastKey) { lastKey = key; repaint(); }
}

void Led::paint (Graphics& g)
{
    const float h = (float) getHeight(), w = (float) getWidth(), sh = h / 24;
    g.setColour (Colour (0xff3a3b40)); g.drawRect (getLocalBounds().toFloat().expanded (0.5f), 1.0f);
    g.setColour (Colour (0xff070708)); g.fillRect (getLocalBounds());
    auto toN = [] (float v) { return jlimit (0.0f, 1.0f, (20.0f * std::log10 (jmax (v, 1e-6f)) + 48.0f) / 54.0f); };
    const float nn = toN (level), hn = toN (hold);
    for (int i = 0; i < 24; ++i)
    {
        const float f = (float) (i + 1) / 24, y = h - (i + 1) * sh;
        const Colour base = f > 0.9f ? Colour (255, 50, 40) : f > 0.75f ? Colour (255, 176, 30) : Colour (70, 230, 90);
        const bool on = f <= nn + 1e-6f || (hn > 0.02f && std::abs (f - hn) < 0.5f / 24);
        g.setColour (on ? base : base.withAlpha (0.1f));
        g.fillRect (1.0f, y + 1.5f, w - 2, sh - 3);
    }
}

// ============================================================================================ VU
void Vu::push (float rms, float peak, float peakOn)
{
    const float target = 20.0f * std::log10 (jmax (rms, 1e-6f)) + 18.0f;
    const float old = vu;
    vu += (target - vu) * 0.12f;
    const bool pl = peak > peakOn;
    if (std::abs (old - vu) > 0.05f || pl != peakLit) { peakLit = pl; repaint(); }
}

void Vu::paint (Graphics& g)
{
    const float W = 118, H = 78;
    Rectangle<float> box (3, 3, W, H);
    DropShadow (Colour (0x30ffb547), 16, {}).drawForRectangle (g, box.toNearestInt());
    g.setColour (Colour (0xff57585d)); g.fillRoundedRectangle (box.expanded (3), 4);
    g.setColour (Colour (0xff050505)); g.fillRoundedRectangle (box.expanded (2), 4);
    if (face.isNull())
    {
        // esfera a 236 x 156 (como el lienzo de Retracker)
        const int w = 236, h = 156;
        face = Image (Image::ARGB, w, h, true);
        Graphics f (face);
        ColourGradient grad (Colour (0xffffe9b0), w / 2.0f, h * 0.9f, Colour (0xffd9b66a), w / 2.0f + w * 0.75f, h * 0.6f, true);
        f.setGradientFill (grad); f.fillRect (0, 0, w, h);
        const float cx = w / 2.0f, cy = h * 1.12f, R = h * 0.92f;
        auto ang = [] (float v) { return degreesToRadians (-48.0f + (jlimit (-20.0f, 3.0f, v) + 20.0f) / 23.0f * 96.0f); };
        Path a1; a1.addCentredArc (cx, cy, R, R, 0, ang (-20), ang (0), true);
        f.setColour (Colour (0xff2b2418)); f.strokePath (a1, PathStrokeType (2.4f));
        Path a2; a2.addCentredArc (cx, cy, R - 3, R - 3, 0, ang (0), ang (3), true);
        f.setColour (Colour (0xffb8261a)); f.strokePath (a2, PathStrokeType (7.0f));
        f.setFont (Font (FontOptions ("Arial", 15.0f, Font::bold)));
        for (int v : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
        {
            const float a = ang ((float) v);
            const Colour col = v >= 0 ? Colour (0xffb8261a) : Colour (0xff2b2418);
            f.setColour (col);
            f.drawLine (cx + std::sin (a) * R, cy - std::cos (a) * R, cx + std::sin (a) * (R - 11), cy - std::cos (a) * (R - 11), 2.0f);
            if (v == -20 || v == -10 || v == -7 || v == -5 || v == -3 || v == 0 || v == 3)
            {
                const float tx = cx + std::sin (a) * (R - 26), ty = cy - std::cos (a) * (R - 26) + 5;
                f.drawText (v > 0 ? "+" + String (v) : String (v), Rectangle<float> (tx - 20, ty - 13, 40, 16), Justification::centred, false);
            }
        }
        f.setColour (Colour (0xff2b2418));
        f.setFont (Font (FontOptions ("Georgia", 22.0f, Font::bold)));
        f.drawText ("VU", Rectangle<float> (cx - 30, h * 0.74f - 18, 60, 22), Justification::centred, false);
    }
    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (box.toNearestInt());
        g.drawImage (face, box);
        g.addTransform (AffineTransform::translation (3, 3));
        const float sc = W / 236.0f, cx = 118 * sc, cy = 156 * 1.12f * sc, R = 156 * 0.92f * sc;
        const float a = degreesToRadians (-48.0f + (jlimit (-20.0f, 3.0f, vu) + 20.0f) / 23.0f * 96.0f);
        g.setColour (Colour (0xff111111));
        g.drawLine (cx, cy, cx + std::sin (a) * (R + 3), cy - std::cos (a) * (R + 3), 1.2f);
        Path hub; hub.addCentredArc (cx, H + 1, 11, 11, 0, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, true);
        g.setColour (Colour (0xff1a1612)); g.fillPath (hub);
    }
}

void Dot::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().withSizeKeepingCentre (7, 7);
    Colour c;
    if (kind == ol) c = state ? Colour (0xffff3b30) : Colour (0xff3b0f0c);
    else if (kind == pfl) c = state ? Colour (0xffff9d1a) : Colour (0xff3b240a);
    else c = state == 1 ? Colour (0xff3dff6a) : state == 2 ? Colour (0xffff3b30) : Colour (0xff2a1414);
    if (state) { Path p; p.addEllipse (r); DropShadow (c.withAlpha (0.8f), 6, {}).drawForPath (g, p); }
    g.setColour (c); g.fillEllipse (r);
    g.setColour (Colours::black.withAlpha (0.5f)); g.drawEllipse (r, 0.6f);
}

void Sect::paint (Graphics& g)
{
    g.setColour (Colour (0xff0f0f11)); g.fillRect (0, 0, getWidth(), 1);
    g.setColour (Colour (0xff3f4046)); g.fillRect (0, 1, getWidth(), 1);
    g.setColour (Colour (0xffd9d4c3));
    const auto f = uiFont (8);
    if (textRight > 0)
    {
        float w = 0; for (auto ch : text) w += GlyphArrangement::getStringWidth (f, String::charToString (ch)) + 1.2f;
        drawSpacedText (g, text, { (float) textRight - w, 2, w + 2, 11 }, f, 1.2f, Justification::centredLeft);
    }
    else
        drawSpacedText (g, text, { 0, 2, (float) getWidth(), 11 }, f, 1.2f, Justification::centred);
}

void Scribble::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    DropShadow (Colour (0xaa000000), 2, { 0, 1 }).drawForRectangle (g, getLocalBounds());
    g.setColour (Colour (0xfff2eedf)); g.fillRect (r);
    g.setColour (color); g.fillRect (r.withHeight (3));
    g.setColour (Colour (0xff151515));
    if (monoStyle) drawSpacedText (g, text, r.withTrimmedTop (3), monoFont (10.5f, true), 1, Justification::centred);
    else { g.setFont (scribFont (10.5f)); g.drawFittedText (text, r.withTrimmedTop (3).toNearestInt().reduced (2, 0), Justification::centred, 1, 0.8f); }
}

void InsertSlots::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff3f4046)); g.fillRoundedRectangle (r.translated (0, 1), 3);
    g.setColour (Colour (0xff0c0c0d)); g.fillRoundedRectangle (r, 3);
    g.setColour (hover ? Colour (0xffc8452f) : Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 3, 1);
    g.setFont (monoFont (8.5f));
    float y = 2;
    for (int i = 0; i < 2; ++i)
    {
        const auto ln = i < (int) lines.size() ? lines[(size_t) i] : Line { String (CharPointer_UTF8 ("\xe2\x80\x94 vac\xc3\xad" "o \xe2\x80\x94")), 0 };
        g.setColour (ln.state == 1 ? Colour (0xff7dffb0) : ln.state == 2 ? Colour (0xff8f8b7e) : Colour (0xff55574f));
        Rectangle<float> lr (5, y, r.getWidth() - 8, 12);
        g.drawText (ln.text, lr, Justification::centredLeft, true);
        if (ln.state == 2) g.drawHorizontalLine ((int) (y + 6), lr.getX(), lr.getX() + jmin (lr.getWidth(), GlyphArrangement::getStringWidth (g.getCurrentFont(), ln.text)));
        y += 14;
    }
    if (more.isNotEmpty()) { g.setColour (Colour (0xffb9b39f)); g.drawText (more, Rectangle<float> (5, y, r.getWidth() - 8, 12), Justification::centredLeft, true); }
}

void DbBox::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0a0a0b)); g.fillRoundedRectangle (r, 2);
    g.setColour (Colour (0xff3a3b40)); g.drawRoundedRectangle (r.reduced (0.5f), 2, 1);
    g.setColour (Colour (0xffe9e4d2)); g.setFont (monoFont (9.5f));
    g.drawText (text, r, Justification::centred, false);
}

void NumPlate::paint (Graphics& g)
{
    g.setColour (bg); g.fillRoundedRectangle (getLocalBounds().toFloat(), 2);
    g.setColour (fg);
    drawSpacedText (g, text, getLocalBounds().toFloat(), monoFont (11, true), spacing, Justification::centred);
}

void Label2::paint (Graphics& g)
{
    g.setColour (colour);
    drawSpacedText (g, text, getLocalBounds().toFloat(), font, spacing, Justification::centred);
}
}
