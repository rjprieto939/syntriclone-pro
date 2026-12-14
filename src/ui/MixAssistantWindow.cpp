#include "ui/MixAssistantWindow.h"
#include "ui/Theme.h"

namespace syntri
{
using namespace juce;

MixAssistantComponent::MixAssistantComponent (Hooks h) : hooks (std::move (h))
{
    model.w = this;
    list.setModel (&model);
    list.setRowHeight (46);
    list.setColour (ListBox::backgroundColourId, Colour (0xff10141a));
    addAndMakeVisible (list);
    for (auto* t : { &volPan, &eq, &comp, &master })
    {
        t->setToggleState (true, dontSendNotification);
        t->setColour (ToggleButton::textColourId, theme::text);
        addAndMakeVisible (*t);
    }
    analyseBtn.setColour (TextButton::buttonColourId, Colour (0xff23506e));
    applyBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    analyseBtn.onClick = [this] { runAnalysis(); };
    applyBtn.onClick = [this] {
        if (sugs.empty() || ! hooks.apply) return;
        hooks.apply (sugs, volPan.getToggleState(), eq.getToggleState(), comp.getToggleState(), master.getToggleState());
        status.setText ("Mezcla aplicada. Escucha y ajusta a tu gusto; DESHACER lo deja todo como estaba.", dontSendNotification);
        undoBtn.setEnabled (true);
    };
    undoBtn.onClick = [this] {
        if (hooks.undo && hooks.undo()) status.setText ("Deshecho: volumen, paneo y efectos como estaban antes.", dontSendNotification);
        undoBtn.setEnabled (false);
    };
    for (auto* b : { &analyseBtn, &applyBtn, &undoBtn }) addAndMakeVisible (*b);
    applyBtn.setEnabled (false);
    undoBtn.setEnabled (false);
    status.setColour (Label::textColourId, theme::textDim);
    status.setText ("Escucha cada canal y propone volumen, paneo, EQ y compresion segun su papel (bombo, bajo, caja, acordes, voz...).", dontSendNotification);
    addAndMakeVisible (status);
    setSize (900, 560);
}

void MixAssistantComponent::runAnalysis()
{
    if (! hooks.analyse) return;
    status.setText ("Escuchando cada canal...", dontSendNotification);
    MouseCursor::showWaitCursor();
    sugs = hooks.analyse();
    MouseCursor::hideWaitCursor();
    list.updateContent();
    list.repaint();
    int changes = 0;
    for (auto& s : sugs) if (! s.a.silent) ++changes;
    status.setText (sugs.empty() ? String ("No hay canales con notas para analizar.")
                                 : String (changes) + " canales analizados. Revisa la propuesta y pulsa APLICAR.", dontSendNotification);
    applyBtn.setEnabled (! sugs.empty());
}

void MixAssistantComponent::Model::paintListBoxItem (int row, Graphics& g, int width, int height, bool sel)
{
    if (! isPositiveAndBelow (row, (int) w->sugs.size())) return;
    const auto& s = w->sugs[(size_t) row];
    g.fillAll (sel ? Colour (0xff1d2a33) : (row % 2 ? Colour (0xff12171d) : Colour (0xff10141a)));
    g.setColour (theme::text);
    g.setFont (theme::uiFont (13.0f, true));
    g.drawText (String (s.channel) + "  " + s.name, 8, 4, 230, 18, Justification::centredLeft, true);
    g.setColour (Colour (0xffff9a3c));
    g.setFont (theme::uiFont (11.0f));
    g.drawText (s.role.toUpperCase(), 8, 24, 110, 16, Justification::centredLeft);
    g.setColour (theme::textDim);
    if (! s.a.silent)
        g.drawText (String (s.a.rmsDb, 1) + " dB RMS  pico " + String (s.a.peakDb, 1), 110, 24, 140, 16, Justification::centredLeft);
    // volumen antes -> despues
    const float dDb = Decibels::gainToDecibels (s.volTo, -60.0f) - Decibels::gainToDecibels (s.volFrom, -60.0f);
    g.setColour (std::abs (dDb) < 0.5f ? theme::textDim : dDb > 0 ? Colour (0xff3fdc6a) : Colour (0xffffd23a));
    g.setFont (theme::uiFont (13.0f, true));
    g.drawText (s.a.silent ? String ("-") : (dDb >= 0 ? "+" : "") + String (dDb, 1) + " dB", 250, 4, 80, 18, Justification::centredLeft);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (11.0f));
    auto panTxt = [] (float p) { return std::abs (p) < 0.02f ? String ("C") : (p < 0 ? "L" : "R") + String ((int) std::round (std::abs (p) * 100)); };
    g.drawText ("pan " + panTxt (s.panFrom) + " > " + panTxt (s.panTo), 250, 24, 90, 16, Justification::centredLeft);
    g.setColour (theme::text);
    g.setFont (theme::uiFont (12.0f));
    g.drawFittedText (s.notes.joinIntoString ("  -  "), 345, 2, width - 350, height - 4, Justification::centredLeft, 2);
}

void MixAssistantComponent::paint (Graphics& g) { g.fillAll (theme::background); }

void MixAssistantComponent::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto top = r.removeFromTop (32);
    analyseBtn.setBounds (top.removeFromLeft (190));
    top.removeFromLeft (10);
    volPan.setBounds (top.removeFromLeft (140));
    eq.setBounds (top.removeFromLeft (60));
    comp.setBounds (top.removeFromLeft (110));
    master.setBounds (top.removeFromLeft (190));
    auto bottom = r.removeFromBottom (34);
    undoBtn.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (8);
    applyBtn.setBounds (bottom.removeFromRight (140));
    status.setBounds (bottom);
    r.removeFromTop (8); r.removeFromBottom (8);
    list.setBounds (r);
}
}
