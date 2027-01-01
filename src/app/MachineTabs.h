// Pestanas de MAQUINAS DE ESTUDIO (XS-10, XS-12 Turbo, MPC3000)
#pragma once
#include "app/MainComponent.h"

namespace syntri
{
using namespace juce;
struct MainComponent::MachineTabs : public Component
{
    std::function<void (int)> onPick;
    TextButton full { "PANTALLA COMPLETA" }, lens { "LUPA" }, midi { "ESTUDIO MIDI" }, riddims { "RIDDIMS" };
    void studio (bool on) { midi.setButtonText (on ? (riddims.isVisible() ? "ESTUDIO: SI" : "ESTUDIO MIDI  (encendido)") : "ESTUDIO MIDI"); midi.setColour (TextButton::buttonColourId, Colour (on ? 0xff9c6a1e : 0xff4a3c1c)); }
    MachineTabs() { riddims.setColour (TextButton::buttonColourId, Colour (0xff1f6b52)); riddims.setWantsKeyboardFocus (false); riddims.setTooltip ("Los riddims de la Kingston en el secuenciador de esta maquina, con sus sonidos y muestras"); addChildComponent (riddims); full.setColour (TextButton::buttonColourId, Colour (0xff2f5d3a)); full.setTooltip ("La maquina ocupa todo el monitor. ESC para salir"); full.setWantsKeyboardFocus (false); addAndMakeVisible (full); lens.setColour (TextButton::buttonColourId, Colour (0xff2a2d33)); lens.setTooltip ("Lupa que sigue al raton (F8). Ctrl y rueda: aumento"); lens.setWantsKeyboardFocus (false); addAndMakeVisible (lens); studio (false); midi.setTooltip ("Todas las maquinas encendidas a la vez y conectadas por MIDI a un secuenciador"); midi.setWantsKeyboardFocus (false); addAndMakeVisible (midi); }
    void resized() override { full.setBounds (12, getHeight() / 2 + 6, 134, 22); lens.setBounds (149, getHeight() / 2 + 6, 46, 22); midi.setBounds (12, 5, riddims.isVisible() ? 108 : 183, getHeight() / 2 - 3); riddims.setBounds (123, 5, 72, getHeight() / 2 - 3); }
    void showRiddims (bool on) { if (riddims.isVisible() != on) { riddims.setVisible (on); resized(); } }
    int active = 0, hover = -1;
    static constexpr int n = 21, rowOf = 11;
    const char* names[n] = { "XS-10", "XS-12 TURBO", "MPC3000", "XS-81", "XS-50", "XS-01", "KINGSTON 90s", "M1", "TR-707", "HR-16", "MPC60", "PROTEUS", "U-110", "DX100", "PLANET PHATT", "TRITON", "EMULATOR III", "EMULATOR II", "MPC HYBRID", "B-16", "CONSOLA 1604" };
    const char* subs[n] = { "SAMPLER ASR-10", "CAJA DE RITMOS SP-12", "X3000 - SISTEMA 3.11", "CAJA DE RITMOS DMX (1981)", "SINTE LINEAL D-50 (1987)", "SINTE ANALOGICO CS01 (1982)", "WORKSTATION DANCEHALL", "WORKSTATION (1988)", "CAJA DE RITMOS (1985)", "CAJA DE RITMOS (1987)", "SAMPLER Y SECUENCIADOR (1988)", "MODULO PROTEUS/1 (1989)", "MODULO PCM (1988)", "SINTE FM (1985)", "MODULO HIP-HOP (1997)", "WORKSTATION/SAMPLER (1999)", "SAMPLER 16 BITS (1987)", "SAMPLER 8 BITS (1984)", "60 + 3000 + 2000XL + SP-1200", "CINTA DE 16 PISTAS (1984)", "MESA DE 16 CANALES" };
    const juce::uint32 cols[n] = { 0xffcfa968, 0xff27b7e8, 0xffe04a3a, 0xff3f86d8, 0xff6f9ad6, 0xfff0893a, 0xff43c8bd, 0xff7bc043, 0xffe0662f, 0xffa9b4c2, 0xffc9463f, 0xffd9b234, 0xff4d8fe0, 0xff2fb3a0, 0xffb54ae0, 0xff9fb7d8, 0xffb08ad8, 0xff6fb4ff, 0xfff4b062, 0xffd9803f, 0xff52c234 };
    Rectangle<int> tab (int i) const
    {
        auto r = getLocalBounds().reduced (4, 4);
        r.removeFromLeft (196);
        const int w = jmin (206, r.getWidth() / rowOf), h = r.getHeight() / 2;   // dos filas de once: caben aunque la ventana sea estrecha
        return r.withWidth (w - 6).withHeight (h - 3).translated ((i % rowOf) * w, (i / rowOf) * h);
    }
    void paint (Graphics& g) override
    {
        g.fillAll (theme::background);
        g.setColour (Colour (0xffcfa968));
        g.setFont (FontOptions (15.0f, Font::bold));
        for (int i = 0; i < n; ++i)
        {
            auto r = tab (i).toFloat();
            const auto c = Colour (cols[i]);
            g.setColour (i == active ? c.withAlpha (0.22f) : (hover == i ? theme::panelLight : theme::panel));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (i == active ? c : c.withAlpha (0.35f));
            g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, i == active ? 2.0f : 1.0f);
            g.setColour (i == active ? Colours::white : theme::text);
            auto txt = r.reduced (10, 2);
            g.setFont (FontOptions (13.5f, Font::bold));
            g.setFont (FontOptions (r.getWidth() > 150 ? 13.5f : 12.5f, Font::bold)); g.drawText (names[i], txt.removeFromTop (txt.getHeight() * 0.56f), Justification::centredLeft);
            g.setColour (c.withAlpha (i == active ? 1.0f : 0.7f));
            g.setFont (FontOptions (9.0f, Font::bold));
            g.drawFittedText (subs[i], txt.toNearestInt().expanded (4, 0), Justification::centredLeft, 1, 0.7f);
            g.setColour (theme::textDim);
            g.setFont (FontOptions (9.5f));
            if (i < 7 && r.getWidth() > 150) g.drawText (i == 6 ? String ("Ctrl+May+0") : "Ctrl+" + String ((5 + i) % 10), r.reduced (10, 3), Justification::topRight);
        }
    }
    int hit (Point<int> p) const { for (int i = 0; i < n; ++i) if (tab (i).contains (p)) return i; return -1; }
    void mouseMove (const MouseEvent& e) override { const int h = hit (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
    void mouseExit (const MouseEvent&) override { hover = -1; repaint(); }
    void mouseUp (const MouseEvent& e) override { const int h = hit (e.getPosition()); if (h >= 0 && onPick) onPick (h); }
};

}
