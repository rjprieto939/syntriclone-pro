#include "ui/ClassicLookAndFeel.h"
#include "ui/InAppWindow.h"

namespace syntri
{
using namespace juce;

ClassicLookAndFeel::ClassicLookAndFeel()
{
    LookAndFeel_V4::ColourScheme scheme (
        theme::background,   // windowBackground
        theme::panel,        // widgetBackground
        theme::panel,        // menuBackground
        theme::bevelDark,    // outline
        theme::text,         // defaultText
        theme::panelLight,   // defaultFill
        Colours::white,      // highlightedText
        Colour (0xff3a6ea5), // highlightedFill
        theme::text);        // menuText
    setColourScheme (scheme);

    setColour (ResizableWindow::backgroundColourId, theme::background);
    setColour (DocumentWindow::textColourId, theme::text);
    setColour (TextButton::buttonColourId, theme::panel);
    setColour (TextButton::buttonOnColourId, Colour (0xff22303f));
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
    setColour (TextEditor::highlightColourId, Colour (0xff3a6ea5));
    setColour (TextEditor::outlineColourId, theme::bevelDark);
    setColour (ComboBox::backgroundColourId, theme::panel);
    setColour (ComboBox::textColourId, theme::text);
    setColour (ComboBox::outlineColourId, theme::bevelDark);
    setColour (ComboBox::arrowColourId, theme::text);
    setColour (PopupMenu::backgroundColourId, theme::panel);
    setColour (PopupMenu::textColourId, theme::text);
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff3a6ea5));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (ListBox::backgroundColourId, Colour (0xff1d232b));
    setColour (ListBox::textColourId, theme::text);
    setColour (ScrollBar::thumbColourId, theme::panelLight);
    setColour (ScrollBar::trackColourId, theme::bevelDark);
    setColour (GroupComponent::outlineColourId, theme::bevelLight);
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
    setColour (TooltipWindow::backgroundColourId, Colour (0xfffff8c8));
    setColour (TooltipWindow::textColourId, Colours::black);
    setColour (TooltipWindow::outlineColourId, Colours::black);
    setColour (CaretComponent::caretColourId, theme::wave);
}

void ClassicLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour& bg, bool highlighted, bool down)
{
    auto r = b.getLocalBounds();
    const bool on = b.getToggleState();
    auto base = on ? findColour (TextButton::buttonOnColourId) : bg;
    if (highlighted && ! down)
        base = base.brighter (0.12f);
    if (! b.isEnabled())
        base = base.withMultipliedSaturation (0.4f).darker (0.2f);

    g.setColour (base);
    g.fillRect (r);
    theme::drawBevel (g, r, down || on, 1);
}

void ClassicLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool)
{
    const int box = jmin (14, b.getHeight() - 4);
    Rectangle<int> tick (2, (b.getHeight() - box) / 2, box, box);
    g.setColour (theme::lcdBg);
    g.fillRect (tick);
    theme::drawBevel (g, tick, true, 1);
    if (b.getToggleState())
    {
        g.setColour (b.isEnabled() ? theme::wave : theme::textDim);
        g.fillRect (tick.reduced (3));
    }
    g.setColour (b.findColour (ToggleButton::textColourId).withAlpha (b.isEnabled() ? 1.0f : 0.5f));
    if (highlighted)
        g.setColour (Colours::white);
    g.setFont (theme::uiFont (13.0f));
    g.drawFittedText (b.getButtonText(), tick.getRight() + 6, 0, b.getWidth() - tick.getRight() - 6,
                      b.getHeight(), Justification::centredLeft, 1);
}

Font ClassicLookAndFeel::getTextButtonFont (TextButton&, int h)
{
    return theme::uiFont (jmin (14.0f, (float) h * 0.6f));
}

void ClassicLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float minPos,
                                           float maxPos, Slider::SliderStyle style, Slider& s)
{
    if (style == Slider::LinearBar || style == Slider::LinearBarVertical)
    {
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s);
        return;
    }

    const bool vertical = s.isVertical();
    Rectangle<int> track = vertical ? Rectangle<int> (x + w / 2 - 2, y, 4, h)
                                    : Rectangle<int> (x, y + h / 2 - 2, w, 4);
    g.setColour (theme::lcdBg);
    g.fillRect (track);
    theme::drawBevel (g, track, true, 1);

    Rectangle<int> thumb = vertical ? Rectangle<int> (x + w / 2 - 10, (int) pos - 5, 20, 10)
                                    : Rectangle<int> ((int) pos - 5, y + h / 2 - 10, 10, 20);
    g.setColour (theme::panelLight);
    g.fillRect (thumb);
    theme::drawBevel (g, thumb, false, 1);
    g.setColour (theme::wave.withAlpha (0.8f));
    if (vertical)
        g.fillRect (thumb.getX() + 3, thumb.getCentreY(), thumb.getWidth() - 6, 1);
    else
        g.fillRect (thumb.getCentreX(), thumb.getY() + 3, 1, thumb.getHeight() - 6);
}

void ClassicLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start,
                                           float end, Slider&)
{
    auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
    const auto centre = bounds.getCentre();
    const float angle = start + pos * (end - start);

    g.setColour (theme::bevelDark);
    g.fillEllipse (Rectangle<float> (radius * 2, radius * 2).withCentre (centre));
    g.setColour (theme::panelLight);
    g.fillEllipse (Rectangle<float> (radius * 2 - 4, radius * 2 - 4).withCentre (centre));

    Path arc;
    arc.addCentredArc (centre.x, centre.y, radius - 1, radius - 1, 0.0f, start, angle, true);
    g.setColour (theme::wave);
    g.strokePath (arc, PathStrokeType (2.0f));

    Path p;
    p.addRectangle (-1.5f, -radius + 4, 3.0f, radius * 0.55f);
    g.setColour (theme::text);
    g.fillPath (p, AffineTransform::rotation (angle).translated (centre));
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
    g.setColour (Colour (0xff1d232b));
    g.fillRect (x, y, w, h);
    if (thumbSize <= 0)
        return;
    Rectangle<int> t = vertical ? Rectangle<int> (x, thumbStart, w, thumbSize)
                                : Rectangle<int> (thumbStart, y, thumbSize, h);
    g.setColour (over ? theme::panelLight.brighter (0.1f) : theme::panelLight);
    g.fillRect (t);
    theme::drawBevel (g, t, false, 1);
}

void ClassicLookAndFeel::fillTextEditorBackground (Graphics& g, int w, int h, TextEditor& e)
{
    g.setColour (e.findColour (TextEditor::backgroundColourId));
    g.fillRect (0, 0, w, h);
}

void ClassicLookAndFeel::drawTextEditorOutline (Graphics& g, int w, int h, TextEditor&)
{
    theme::drawBevel (g, { 0, 0, w, h }, true, 1);
}

void ClassicLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    g.setColour (box.findColour (ComboBox::backgroundColourId));
    g.fillRect (0, 0, w, h);
    theme::drawBevel (g, { 0, 0, w, h }, true, 1);
    Rectangle<int> arrowZone (w - 18, 2, 16, h - 4);
    g.setColour (theme::panelLight);
    g.fillRect (arrowZone);
    theme::drawBevel (g, arrowZone, false, 1);
    Path p;
    const auto c = arrowZone.getCentre().toFloat();
    p.addTriangle (c.x - 4, c.y - 2, c.x + 4, c.y - 2, c.x, c.y + 3);
    g.setColour (theme::text);
    g.fillPath (p);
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
