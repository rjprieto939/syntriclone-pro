#include "ui/ClassicLookAndFeel.h"
#include "ui/InAppWindow.h"

namespace syntri
{
using namespace juce;

ClassicLookAndFeel::ClassicLookAndFeel() { applyTheme(); }

void ClassicLookAndFeel::applyTheme()
{
    LookAndFeel_V4::ColourScheme scheme (
        theme::background,   // windowBackground
        theme::panel,        // widgetBackground
        theme::panel,        // menuBackground
        theme::bevelDark,    // outline
        theme::text,         // defaultText
        theme::panelLight,   // defaultFill
        Colours::white,      // highlightedText
        theme::panel.interpolatedWith (theme::wave, 0.45f), // highlightedFill
        theme::text);        // menuText
    setColourScheme (scheme);

    setColour (ResizableWindow::backgroundColourId, theme::background);
    setColour (DocumentWindow::textColourId, theme::text);
    setColour (TextButton::buttonColourId, theme::panel);
    setColour (TextButton::buttonOnColourId, theme::panel.interpolatedWith (theme::wave, 0.25f));
    setColour (TextButton::textColourOffId, theme::text);
    setColour (TextButton::textColourOnId, theme::wave);
    setColour (Label::textColourId, theme::text);
    setColour (Slider::thumbColourId, theme::panelLight);
    setColour (Slider::trackColourId, theme::waveDim);
    setColour (Slider::backgroundColourId, theme::bevelDark);
    setColour (Slider::textBoxTextColourId, theme::lcdText);
    setColour (Slider::textBoxBackgroundColourId, theme::lcdBg);
    setColour (Slider::textBoxOutlineColourId, theme::bevelDark);
    setColour (Slider::rotarySliderFillColourId, theme::wave);
    setColour (Slider::rotarySliderOutlineColourId, theme::bevelDark);
    setColour (TextEditor::backgroundColourId, theme::lcdBg);
    setColour (TextEditor::textColourId, theme::lcdText);
    setColour (TextEditor::highlightColourId, theme::panel.interpolatedWith (theme::wave, 0.45f));
    setColour (TextEditor::outlineColourId, theme::bevelDark);
    setColour (ComboBox::backgroundColourId, theme::panel);
    setColour (ComboBox::textColourId, theme::text);
    setColour (ComboBox::outlineColourId, theme::bevelDark);
    setColour (ComboBox::arrowColourId, theme::text);
    setColour (PopupMenu::backgroundColourId, theme::panel);
    setColour (PopupMenu::textColourId, theme::text);
    setColour (PopupMenu::highlightedBackgroundColourId, theme::panel.interpolatedWith (theme::wave, 0.45f));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (ListBox::backgroundColourId, theme::waveBg);
    setColour (ListBox::textColourId, theme::text);
    setColour (ScrollBar::thumbColourId, theme::panelLight);
    setColour (ScrollBar::trackColourId, theme::bevelDark);
    setColour (GroupComponent::outlineColourId, theme::bevelLight);
    setColour (PopupMenu::headerTextColourId, theme::wave);
    setColour (GroupComponent::textColourId, theme::text);
    setColour (ToggleButton::textColourId, theme::text);
    setColour (ToggleButton::tickColourId, theme::wave);
    setColour (ToggleButton::tickDisabledColourId, theme::textDim);
    setColour (AlertWindow::backgroundColourId, theme::background);
    setColour (AlertWindow::textColourId, theme::text);
    setColour (AlertWindow::outlineColourId, theme::bevelLight);
    setColour (TableHeaderComponent::backgroundColourId, theme::panel);
    setColour (TableHeaderComponent::textColourId, theme::text);
    setColour (TableHeaderComponent::outlineColourId, theme::bevelDark);
    setColour (TableHeaderComponent::highlightColourId, theme::panelLight);
    setColour (ProgressBar::backgroundColourId, theme::lcdBg);
    setColour (ProgressBar::foregroundColourId, theme::waveDim);
    setColour (TooltipWindow::backgroundColourId, theme::panelLight);
    setColour (TooltipWindow::textColourId, theme::text);
    setColour (TooltipWindow::outlineColourId, theme::wave);
    setColour (CaretComponent::caretColourId, theme::wave);
}

// Un boton con color propio (REC, GENERAR...) lleva ese color en el borde y en el texto; los demas, los del tema.
static Colour edgeOf (Button& b, bool on)
{
    const bool own = b.isColourSpecified (on ? TextButton::buttonOnColourId : TextButton::buttonColourId) || b.isColourSpecified (TextButton::buttonColourId);
    if (own)
    {
        const auto c = b.findColour (on && b.isColourSpecified (TextButton::buttonOnColourId) ? TextButton::buttonOnColourId : TextButton::buttonColourId);
        const bool neutral = c == theme::panel || c == theme::panelLight || c == theme::background;
        if (! neutral && c.getSaturation() > 0.25f) return c.withSaturation (jlimit (0.0f, 0.78f, c.getSaturation())).withBrightness (0.95f).withAlpha (1.0f);
    }
    return on ? theme::wave : theme::bevelLight;
}

void ClassicLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool highlighted, bool down)
{
    Graphics::ScopedSaveState ss (g);
    if (! b.isEnabled()) g.setOpacity (0.55f);
    theme::drawPill (g, b.getLocalBounds().toFloat(), edgeOf (b, b.getToggleState()).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f), b.getToggleState(), highlighted, down);
}

void ClassicLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    const auto edge = edgeOf (b, on);
    auto c = edge != theme::bevelLight ? edge.interpolatedWith (Colours::white, 0.45f) : theme::text;
    if (b.isColourSpecified (on ? TextButton::textColourOnId : TextButton::textColourOffId)) c = b.findColour (on ? TextButton::textColourOnId : TextButton::textColourOffId);
    g.setColour (c.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const int m = jmin (6, b.getWidth() / 10);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (m, 1), Justification::centred, b.getHeight() > 40 ? 2 : 1, 0.6f);
}

void ClassicLookAndFeel::positionComboBoxText (ComboBox& b, Label& l) { l.setBounds (4, 1, b.getWidth() - 20, b.getHeight() - 2); l.setFont (theme::uiFont (jmin (13.0f, (float) b.getHeight() * 0.62f))); }

void ClassicLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (theme::panel);
    g.setColour (theme::wave.withAlpha (0.55f)); g.drawRect (0, 0, w, h);
}

void ClassicLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    const int box = jmin (15, b.getHeight() - 4);
    const auto tick = Rectangle<int> (2, (b.getHeight() - box) / 2, box, box).toFloat();
    const bool on = b.getToggleState();
    g.setColour (theme::lcdBg); g.fillRoundedRectangle (tick, 3.5f);
    g.setColour (on ? theme::wave : theme::bevelLight); g.drawRoundedRectangle (tick.reduced (0.5f), 3.5f, 1.0f);
    if (on) { g.setColour (b.isEnabled() ? theme::wave : theme::textDim); g.fillRoundedRectangle (tick.reduced (3.5f), 2.0f); }
    g.setColour (highlighted ? Colours::white : b.findColour (ToggleButton::textColourId).withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.setFont (theme::uiFont (13.0f));
    g.drawFittedText (b.getButtonText(), (int) tick.getRight() + 6, 0, b.getWidth() - (int) tick.getRight() - 6, b.getHeight(), Justification::centredLeft, 1);
}

Font ClassicLookAndFeel::getTextButtonFont (TextButton&, int h)
{
    return theme::uiFont (jmin (12.5f, (float) h * 0.6f));
}

void ClassicLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float minPos,
                                           float maxPos, Slider::SliderStyle style, Slider& s)
{
    if (style == Slider::LinearBar || style == Slider::LinearBarVertical)
    {
        const auto r = Rectangle<int> (x, y, w, h).toFloat();
        g.setColour (theme::lcdBg); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (theme::wave.withAlpha (0.35f));
        if (style == Slider::LinearBar) g.fillRoundedRectangle (r.withWidth (jmax (0.0f, pos - (float) x)), 5.0f);
        else g.fillRoundedRectangle (r.withTop (pos), 5.0f);
        g.setColour (theme::wave.withAlpha (0.7f)); g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        return;
    }
    if (s.isTwoValue() || s.isThreeValue()) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s); return; }

    const float k = s.isEnabled() ? 1.0f : 0.4f;
    if (s.isVertical())
    {
        const float cx = (float) x + (float) w * 0.5f;
        g.setColour (theme::lcdBg); g.fillRoundedRectangle (cx - 2.5f, (float) y, 5.0f, (float) h, 2.5f);
        g.setGradientFill (ColourGradient::vertical (theme::hot.withAlpha (k), (float) y, theme::wave.withAlpha (k), (float) (y + h)));
        g.fillRoundedRectangle (cx - 1.5f, pos, 3.0f, (float) (y + h) - pos, 1.5f);
        if (s.getProperties().contains ("metal"))
        {
            // fader de consola: tapa metalica con la linea del color del canal
            const auto col = s.isColourSpecified (Slider::trackColourId) ? s.findColour (Slider::trackColourId) : theme::wave;
            g.setColour (theme::lcdBg); g.fillRoundedRectangle (cx - 2.5f, (float) y, 5.0f, (float) h, 2.5f);
            g.setColour (col); g.fillRoundedRectangle (cx - 1.5f, pos, 3.0f, (float) (y + h) - pos, 1.5f);
            const auto cap = Rectangle<float> (jmin (24.0f, (float) w), 34.0f).withCentre ({ cx, pos });
            g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (cap.translated (0, 2.5f), 4.0f);
            ColourGradient m = ColourGradient::vertical (Colour (0xffe4e9ee), cap.getY(), Colour (0xff8b949e), cap.getBottom());
            m.addColour (0.45, Colour (0xffa9b2bc)); m.addColour (0.5, Colour (0xff59626c)); m.addColour (0.56, Colour (0xffd4dae0));
            g.setGradientFill (m); g.fillRoundedRectangle (cap, 4.0f);
            g.setColour (Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (cap.reduced (0.5f), 4.0f, 1.0f);
            g.setColour (col); g.fillRect (cap.getX() + 2, pos - 1.0f, cap.getWidth() - 4, 2.0f);
            return;
        }
        const auto t = Rectangle<float> (jmin (28.0f, (float) w - 2.0f), 13.0f).withCentre ({ cx, pos });
        theme::drawPill (g, t, s.isColourSpecified (Slider::trackColourId) ? theme::hot : theme::wave, false);
        g.setColour (theme::text.withAlpha (0.8f)); g.fillRect (t.withSizeKeepingCentre (t.getWidth() - 10.0f, 1.0f));
        return;
    }
    const float cy = (float) y + (float) h * 0.5f, rad = jmin (6.5f, (float) h * 0.42f);
    g.setColour (theme::lcdBg); g.fillRoundedRectangle ((float) x, cy - 2.5f, (float) w, 5.0f, 2.5f);
    g.setColour (theme::bevelLight.withAlpha (0.5f)); g.drawRoundedRectangle ((float) x, cy - 2.5f, (float) w, 5.0f, 2.5f, 0.6f);
    g.setGradientFill (ColourGradient::horizontal (theme::wave.withAlpha (k), (float) x, theme::hot.withAlpha (k), (float) (x + w)));
    g.fillRoundedRectangle ((float) x, cy - 1.75f, jmax (0.0f, pos - (float) x), 3.5f, 1.75f);
    g.setColour (theme::background); g.fillEllipse (pos - rad, cy - rad, rad * 2, rad * 2);
    g.setColour (theme::wave.interpolatedWith (Colours::white, 0.35f).withAlpha (k)); g.drawEllipse (pos - rad + 0.6f, cy - rad + 0.6f, rad * 2 - 1.2f, rad * 2 - 1.2f, 1.2f);
    g.setColour (theme::wave.withAlpha (k)); g.fillEllipse (pos - rad + 2.4f, cy - rad + 2.4f, rad * 2 - 4.8f, rad * 2 - 4.8f);
}

void ClassicLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start,
                                           float end, Slider& s)
{
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f, ar = radius - 1.5f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    // las perillas de paneo (y todo lo que va de - a +) se llenan desde el centro
    const bool bipolar = s.getMinimum() < 0.0 && std::abs (s.getMinimum() + s.getMaximum()) < 1.0e-6;
    const float from = bipolar ? (start + end) * 0.5f : start;
    Path back, arc;
    back.addCentredArc (c.x, c.y, ar, ar, 0.0f, start, end, true);
    g.setColour (theme::lcdBg); g.strokePath (back, PathStrokeType (2.8f));
    arc.addCentredArc (c.x, c.y, ar, ar, 0.0f, jmin (from, angle), jmax (from, angle), true);
    const auto ring = s.isColourSpecified (Slider::rotarySliderFillColourId) ? s.findColour (Slider::rotarySliderFillColourId) : theme::wave;
    g.setColour (ring.withAlpha (s.isEnabled() ? 1.0f : 0.35f)); g.strokePath (arc, PathStrokeType (2.4f));
    const float br = radius - 4.0f;
    g.setGradientFill (ColourGradient::vertical (theme::panelLight.brighter (0.12f), c.y - br, theme::panel, c.y + br));
    g.fillEllipse (c.x - br, c.y - br, br * 2, br * 2);
    g.setColour (theme::text);
    g.drawLine (c.x + std::sin (angle) * br * 0.25f, c.y - std::cos (angle) * br * 0.25f, c.x + std::sin (angle) * br * 0.9f, c.y - std::cos (angle) * br * 0.9f, 1.8f);
}

void ClassicLookAndFeel::drawMenuBarBackground (Graphics& g, int w, int h, bool, MenuBarComponent&)
{
    g.setColour (theme::panel);
    g.fillRect (0, 0, w, h);
    g.setColour (theme::bevelDark);
    g.fillRect (0, h - 1, w, 1);
}

Font ClassicLookAndFeel::getMenuBarFont (MenuBarComponent&, int, const String&) { return theme::uiFont (14.0f); }
Font ClassicLookAndFeel::getPopupMenuFont() { return theme::uiFont (14.0f); }
int ClassicLookAndFeel::getSliderThumbRadius (Slider& s) { return s.getProperties().contains ("metal") ? 17 : s.isVertical() ? 8 : 7; }
Font ClassicLookAndFeel::getLabelFont (Label& l) { return l.getFont(); }

void ClassicLookAndFeel::drawGroupComponentOutline (Graphics& g, int w, int h, const String& text,
                                                    const Justification&, GroupComponent&)
{
    const auto f = theme::uiFont (13.0f);
    const int textW = text.isEmpty() ? 0 : GlyphArrangement::getStringWidthInt (f, text) + 8;
    const int top = 7;
    Rectangle<int> r (0, top, w, h - top);
    g.setColour (theme::bevelDark);
    g.drawRect (r.translated (0, 0).withTrimmedRight (1).withTrimmedBottom (1));
    g.setColour (theme::bevelLight);
    g.drawRect (r.translated (1, 1).withTrimmedRight (1).withTrimmedBottom (1));
    if (textW > 0)
    {
        g.setColour (findColour (ResizableWindow::backgroundColourId));
        g.fillRect (8, 0, textW, 15);
        g.setColour (theme::text);
        g.setFont (f);
        g.drawText (text, 12, 0, textW, 15, Justification::centredLeft);
    }
}

void ClassicLookAndFeel::drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int w, int h, bool vertical,
                                        int thumbStart, int thumbSize, bool over, bool)
{
    g.setColour (theme::waveBg); g.fillRect (x, y, w, h);
    if (thumbSize <= 0)
        return;
    const auto t = (vertical ? Rectangle<int> (x, thumbStart, w, thumbSize) : Rectangle<int> (thumbStart, y, thumbSize, h)).toFloat().reduced (3.0f);
    g.setColour (over ? theme::wave.withAlpha (0.8f) : theme::bevelLight);
    g.fillRoundedRectangle (t, jmin (t.getWidth(), t.getHeight()) * 0.5f);
}

void ClassicLookAndFeel::fillTextEditorBackground (Graphics& g, int w, int h, TextEditor& e)
{
    g.setColour (e.findColour (TextEditor::backgroundColourId));
    g.fillRect (0, 0, w, h);
}

void ClassicLookAndFeel::drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& e)
{
    g.setColour (e.hasKeyboardFocus (true) ? theme::wave : theme::bevelLight);
    g.drawRect (0, 0, w, h);
}

void ClassicLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    const auto r = Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
    const float k = box.isEnabled() ? 1.0f : 0.45f;
    g.setColour (theme::lcdBg.interpolatedWith (theme::panel, 0.35f)); g.fillRoundedRectangle (r, jmin (5.0f, h * 0.25f));
    g.setColour ((box.isMouseOver (true) ? theme::wave : theme::bevelLight).withMultipliedAlpha (k)); g.drawRoundedRectangle (r, jmin (5.0f, h * 0.25f), 1.0f);
    Path p;
    const Point<float> c ((float) w - 11.0f, (float) h * 0.5f);
    p.addTriangle (c.x - 3.5f, c.y - 1.8f, c.x + 3.5f, c.y - 1.8f, c.x, c.y + 2.6f);
    g.setColour (theme::textDim.withMultipliedAlpha (k)); g.fillPath (p);
}

AlertWindow* ClassicLookAndFeel::createAlertWindow (const String& title, const String& message, const String& b1, const String& b2,
                                                    const String& b3, MessageBoxIconType icon, int numButtons, Component* assoc)
{
    auto* aw = LookAndFeel_V4::createAlertWindow (title, message, b1, b2, b3, icon, numButtons, assoc);
    InAppAlert::embed (aw);
    if (auto* p = aw->getParentComponent()) aw->setCentrePosition (p->getLocalBounds().getCentre());
    return aw;
}
}
