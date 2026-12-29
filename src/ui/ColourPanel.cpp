#include "ui/ColourPanel.h"
#include "ui/ClassicLookAndFeel.h"
#include "ui/InAppWindow.h"
#include "ui/UiPrefs.h"
#include "seq/Sequencer.h"

namespace syntri
{
using namespace juce;

namespace
{
    const uint32 swatches[] = { 0xffff4d57, 0xffff3d8b, 0xffff7ac0, 0xffff8a4a, 0xffffb03a, 0xffffe14d, 0xffa8e05f, 0xff3ee07a,
                                0xff2fd6b5, 0xff37d3f5, 0xff5b9bff, 0xff5b7cff, 0xffa259ff, 0xffc08bff, 0xffffffff, 0xff9aa6b8 };
    const int colourIds[] = { TextButton::buttonColourId, TextButton::buttonOnColourId, TextButton::textColourOffId, TextButton::textColourOnId, Label::textColourId, Label::backgroundColourId,
                              Label::outlineColourId, ListBox::backgroundColourId, ListBox::textColourId, TextEditor::backgroundColourId, TextEditor::textColourId, TextEditor::outlineColourId, Slider::textBoxTextColourId,
                              Slider::textBoxBackgroundColourId, Slider::textBoxOutlineColourId, ComboBox::backgroundColourId, ComboBox::textColourId, ComboBox::outlineColourId, ToggleButton::textColourId };
    std::vector<Colour> themeColours()
    {
        return { theme::background, theme::panel, theme::panelLight, theme::bevelLight, theme::bevelDark, theme::text, theme::textDim, theme::waveBg, theme::wave, theme::waveDim, theme::hot, theme::lcdText, theme::grid, theme::gridStrong };
    }
    // los controles que guardaron un color del tema anterior pasan al mismo color del tema nuevo
    void recolour (Component& c, const std::vector<Colour>& from, const std::vector<Colour>& to)
    {
        for (int id : colourIds)
            if (c.isColourSpecified (id))
                for (size_t i = 0; i < from.size(); ++i)
                    if (c.findColour (id).withAlpha (1.0f) == from[i]) { c.setColour (id, to[i].withAlpha (c.findColour (id).getFloatAlpha())); break; }
        for (auto* k : c.getChildren()) recolour (*k, from, to);
    }
    void loadSteps()
    {
        auto& p = UiPrefs::get();
        if (const auto v = p.getValue ("stepOn"); v.isNotEmpty()) theme::stepOn = Colour (v.getHexValue32());
        if (const auto v = p.getValue ("stepAccent"); v.isNotEmpty()) theme::stepAccent = Colour (v.getHexValue32());
        theme::notesByPitch = p.getBoolValue ("notesByPitch", false);
    }
}

void ColourPanel::load()
{
    theme::setSkin (UiPrefs::get().getIntValue ("skin", 0));
    loadSteps();
}

void ColourPanel::apply (int skin)
{
    const auto before = themeColours();
    theme::setSkin (skin);
    loadSteps();
    UiPrefs::set ("skin", theme::skin);
    if (auto* l = dynamic_cast<ClassicLookAndFeel*> (&LookAndFeel::getDefaultLookAndFeel())) l->applyTheme();
    const auto after = themeColours();
    for (int i = 0; i < TopLevelWindow::getNumTopLevelWindows(); ++i)
        if (auto* w = TopLevelWindow::getTopLevelWindow (i)) { recolour (*w, before, after); w->sendLookAndFeelChange(); w->repaint(); }
}

ColourPanel::ColourPanel (seq::SequencerEngine& e, String name) : engine (e), channel (std::move (name)) { setSize (300, 372); }

void ColourPanel::show (seq::SequencerEngine& e, const String& name, Component& button)
{
    auto* w = new InAppWindow ("COLORES", new ColourPanel (e, name), true, &button, false);
    if (auto* h = w->getParentComponent())
    {
        const auto b = h->getLocalArea (&button, button.getLocalBounds());
        w->setTopLeftPosition (jlimit (0, jmax (0, h->getWidth() - w->getWidth()), b.getRight() - w->getWidth()), jlimit (0, jmax (0, h->getHeight() - w->getHeight()), b.getBottom() + 4));
    }
}

Rectangle<int> ColourPanel::skinRect (int i) const { return { 12 + (i % 2) * 140, 30 + (i / 2) * 32, 136, 27 }; }
Rectangle<int> ColourPanel::targetRect (int i) const { return { 12 + i * 93, 154, 90, 30 }; }
Rectangle<int> ColourPanel::swatch (int i) const { return { 12 + (i % 8) * 35, 194 + (i / 8) * 32, 31, 27 }; }
Rectangle<int> ColourPanel::resetRect() const { return { 12, 262, 276, 25 }; }
Rectangle<int> ColourPanel::noteRect (int i) const { return { 12 + i * 140, 322, 136, 27 }; }

Colour ColourPanel::targetColour (int t) const
{
    if (t == 1) return theme::stepOn;
    if (t == 2) return theme::stepAccent;
    const int ch = engine.selectedChannel.load();
    const int pad = engine.sixteenLevelsPad.load() & 63;
    const auto c = ch == 0 ? engine.padColour[(size_t) pad] : engine.channelColour[(size_t) jlimit (0, seq::SequencerEngine::maxChannels - 1, ch)];
    return c != 0 ? Colour (c) : ch == 0 ? theme::palette (pad % 16) : theme::palette (ch - 1);
}

void ColourPanel::paint (Graphics& g)
{
    g.fillAll (theme::panel);
    auto title = [&] (const String& t, int y) { g.setColour (theme::textDim); g.setFont (theme::uiFont (12.0f)); g.drawText (t, 12, y, getWidth() - 24, 16, Justification::centredLeft, true); };
    title ("Tema de toda la aplicacion", 10);
    for (int i = 0; i < theme::numSkins; ++i)
    {
        const auto r = skinRect (i);
        const auto& s = theme::skins[i];
        theme::drawPill (g, r.toFloat(), i == theme::skin ? theme::wave : theme::bevelLight, i == theme::skin);
        g.setColour (Colour (s.bg)); g.fillRoundedRectangle ((float) r.getX() + 6, (float) r.getY() + 6, 37.0f, 15.0f, 4.0f);
        g.setColour (Colour (s.accent)); g.fillRoundedRectangle ((float) r.getX() + 9, (float) r.getY() + 9, 14.0f, 9.0f, 2.5f);
        g.setColour (Colour (s.hot)); g.fillRoundedRectangle ((float) r.getX() + 26, (float) r.getY() + 9, 14.0f, 9.0f, 2.5f);
        g.setColour (theme::text); g.setFont (theme::uiFont (12.0f, i == theme::skin)); g.drawText (s.name, r.withTrimmedLeft (50), Justification::centredLeft);
    }
    title ("Elige que pintar y despues el color", 134);
    const String names[] = { engine.selectedChannel.load() == 0 ? "PAD" : "CANAL", "PASOS", "ACENTOS" };
    for (int i = 0; i < 3; ++i)
    {
        const auto r = targetRect (i);
        theme::drawPill (g, r.toFloat(), i == target ? theme::wave : theme::bevelLight, i == target);
        g.setColour (targetColour (i)); g.fillRoundedRectangle ((float) r.getX() + 7, (float) r.getY() + 8, 14.0f, 14.0f, 3.5f);
        g.setColour (theme::text); g.setFont (theme::uiFont (11.0f, true)); g.drawText (names[i], r.withTrimmedLeft (26), Justification::centredLeft);
    }
    for (int i = 0; i < 16; ++i)
    {
        g.setColour (Colour (swatches[i])); g.fillRoundedRectangle (swatch (i).toFloat(), 5.0f);
        if (targetColour (target) == Colour (swatches[i])) { g.setColour (Colours::white); g.drawRoundedRectangle (swatch (i).toFloat().expanded (1.0f), 6.0f, 2.0f); }
    }
    theme::drawPill (g, resetRect().toFloat(), theme::bevelLight, false);
    g.setColour (theme::text); g.setFont (theme::uiFont (11.5f));
    g.drawText (target == 0 ? "Automatico:  " + channel : String ("El color del tema"), resetRect().reduced (8, 0), Justification::centred, true);
    title ("Notas del mini piano roll", 300);
    const char* nm[] = { "Color del canal", "Por altura" };
    for (int i = 0; i < 2; ++i)
    {
        const bool on = theme::notesByPitch == (i == 1);
        theme::drawPill (g, noteRect (i).toFloat(), on ? theme::wave : theme::bevelLight, on);
        g.setColour (theme::text); g.setFont (theme::uiFont (12.0f)); g.drawText (nm[i], noteRect (i), Justification::centred);
    }
}

void ColourPanel::mouseDown (const MouseEvent& e)
{
    const auto p = e.getPosition();
    auto setTarget = [this] (uint32 c) {
        if (target == 0)
        {
            const int ch = engine.selectedChannel.load();
            if (ch == 0) engine.padColour[(size_t) (engine.sixteenLevelsPad.load() & 63)] = c;
            else engine.channelColour[(size_t) jlimit (0, seq::SequencerEngine::maxChannels - 1, ch)] = c;
        }
        else
        {
            UiPrefs::set (target == 1 ? "stepOn" : "stepAccent", c == 0 ? String() : Colour (c).toString());
            (target == 1 ? theme::stepOn : theme::stepAccent) = c != 0 ? Colour (c) : target == 1 ? theme::wave : theme::hot;
        }
    };
    for (int i = 0; i < theme::numSkins; ++i) if (skinRect (i).contains (p)) { apply (i); return; }
    for (int i = 0; i < 3; ++i) if (targetRect (i).contains (p)) target = i;
    for (int i = 0; i < 16; ++i) if (swatch (i).contains (p)) setTarget (swatches[i]);
    if (resetRect().contains (p)) setTarget (0);
    for (int i = 0; i < 2; ++i) if (noteRect (i).contains (p)) { theme::notesByPitch = i == 1; UiPrefs::set ("notesByPitch", i == 1); }
    if (auto* t = getTopLevelComponent()) t->repaint();
}
}
