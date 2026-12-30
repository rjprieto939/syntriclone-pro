// La DMX con la foto del usuario como panel
#pragma once
#include "../../../common/PhotoPanel.h"
#include "plugin/Xs81Processor.h"

inline xstudio::PhotoPanel* makeXs81Photo (Xs81Processor& proc)
{
    namespace K = xs81keys; using Q = xstudio::PhotoPanel; using KP = juce::KeyPress; const auto im = xstudio::MachineFiles::picture ("dmx"); if (! im.isValid()) return nullptr;
    auto* p = new Q (proc, im, { 0, 0, 1252, 800 }, 62); auto* m = &proc;
    auto key = [p, m] (Xs81Key k, Q::Rect r, const char* tip, int code = 0) -> Q::Key& { return p->key (r, [m, k] (bool d) { d ? m->keyDown (k) : m->keyUp (k); }, tip, code); };
    const float cx[8] = { 121, 204, 287, 370, 453, 536, 619, 702 }, ry[3] = { 548, 612, 677 }; const char* row[3] = { "QWERTYUI", "ASDFGHJK", "ZXCVBNM," }; auto drums = std::make_shared<std::vector<Q::Key*>>();
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 8; ++c) { auto& k = key (K::drum (r, c), Q::box (cx[c], ry[r], 50, 48), "", row[r][c]); drums->push_back (&k); const int at = r * 8 + c; k.lit = [m, at] { return m->marks.lit (at / 16, at % 16); }; k.led = juce::Colour (0xff27b7e8); k.tag = [m, at] { return m->marks.tag (at / 16, at % 16); }; }
    key (K::tempo, Q::box (792, 552, 49, 44), "TEMPO"); key (K::signature, Q::box (843, 552, 49, 44), "SIGNATURE"); key (K::quantize, Q::box (893, 552, 49, 44), "QUANTIZE"); key (K::play, Q::box (842, 644, 50, 48), "PLAY/STOP", KP::spaceKey);
    const Xs81Key a[4] = { K::swing, K::song, K::edit, K::step }, b[4] = { K::record, K::erase, K::copy, K::length }; Q::Key *erase = nullptr;
    for (int i = 0; i < 4; ++i) { const float x = 981 + (float) i * 50; key (a[i], Q::box (x, 612, 48, 46), ""); auto& k = key (b[i], Q::box (x, 677, 48, 46), i == 0 ? "RECORD" : "", i == 0 ? KP::returnKey : i == 1 ? KP::backspaceKey : 0); if (i == 1) erase = &k; if (i == 0) k.mode = Q::Key::UntilNext; }
    const int pad[4][3] = { { 7, 8, 9 }, { 4, 5, 6 }, { 1, 2, 3 }, { -1, 0, -2 } }; for (int r = 0; r < 4; ++r) for (int c = 0; c < 3; ++c) { const int d = pad[r][c]; key (d == -1 ? K::left : d == -2 ? K::right : K::digit (d), Q::box (1006 + (float) c * 50, 379 + (float) r * 48, 47, 45), "", d >= 0 ? '0' + d : d == -1 ? KP::leftKey : KP::rightKey); }
    static const int voice[9] = { 0, 1, 2, 3, 4, 7, 5, 6, -1 }; static const char* names[10] = { "BASS", "SNARE", "HI-HAT", "TOMS 1-3", "TOMS 4-6", "CYMBAL", "PERC 1", "PERC 2", "METRONOME", "VOLUME" };
    auto card = [p, m] (int v, Q::Rect at)
    {
        juce::PopupMenu q; q.addSectionHeader (juce::String (xs81::DmxMachine::voiceName (v)) + ": EPROM de sonido"); q.addItem ("Kit de fabrica", [m, v] { m->chooseCardRom (v, {}); }); q.addSeparator(); for (const auto& n : m->availableSounds()) q.addItem (n, true, m->cardRomName (v) == n, [m, v, n] { m->chooseCardRom (v, n); }); q.showMenuAsync (p->menuAt (at));
    };
    for (int i = 0; i < 10; ++i)
    {
        const float x = i == 9 ? 897.0f : 120 + (float) i * 83.2f; const auto cap = i == 9 ? Q::box (x, 387, 44, 44) : Q::box (x, 317, 44, 46);
        // el orden de los faders del procesador es el de las voces
        const int f = i; auto& s = p->slide (cap, i == 9 ? 318.0f : 317.0f, 450, [m, f] { return m->fader (f); }, [m, f] (float v) { m->setFader (f, v); }, names[i], i == 9 ? 9.0f : 0.0f, i == 9 ? -56 : 0, i == 9 ? 0 : 63); s.pad = 3;
        if (i < 8) { const int v = voice[i]; s.menu = [card, v, cap] { card (v, cap); }; auto& d = p->dial (x, p->stripY() + 24, 14, juce::String (names[i]) + " TUNE", [m, v] { return m->pitch (v); }, [m, v] (float q) { m->setPitch (v, q); }, juce::String (names[i]) + " TUNE (en la original, un tornillo en cada tarjeta)"); d.home = 0.5f; }
    }
    p->button ({ 960, p->stripY() + 12, 170, 30 }, "SONIDOS (EPROM)", [p, m] (bool d)
    {
        if (! d) return; juce::PopupMenu q; const auto s = m->availableSounds(); for (int v = 0; v < 8; ++v) { juce::PopupMenu u; u.addItem ("Kit de fabrica", [m, v] { m->chooseCardRom (v, {}); }); u.addSeparator(); for (const auto& n : s) u.addItem (n, true, m->cardRomName (v) == n, [m, v, n] { m->chooseCardRom (v, n); }); q.addSubMenu (juce::String (xs81::DmxMachine::voiceName (v)) + "   (" + m->cardRomName (v) + ")", u); } q.showMenuAsync (p->menuAt ({ 960, 800, 170, 42 }));
    }, "Cambia la EPROM de sonido de cada voz");
    p->screen ({ 948, 277, 212, 36 }, [m] { return m->panel().serial; }, [m] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff150304)); g.fillRect (r); const auto q = m->panel(); const float cw = r.getWidth() / 16.4f, h = r.getHeight() * 0.6f, y = r.getCentreY() - h / 2;
        // 16 caracteres de 16 segmentos, como los de la maquina
        for (int i = 0; i < 16; ++i)
        {
            const uint16_t seg = m->running() ? xs81::DmxMachine::segments (q.text[(size_t) i]) : 0; const float x = r.getX() + cw * (0.35f + (float) i), w = cw * 0.6f; auto P = [&] (float fx, float fy) { return juce::Point<float> (x + fx * w + (1 - fy) * w * 0.16f, y + fy * h); };
            const juce::Point<float> TL = P (0, 0), TM = P (0.5f, 0), TR = P (1, 0), ML = P (0, 0.5f), C = P (0.5f, 0.5f), MR = P (1, 0.5f), BL = P (0, 1), BM = P (0.5f, 1), BR = P (1, 1); const std::pair<juce::Point<float>, juce::Point<float>> l[16] = { { TL, TM }, { TM, TR }, { TR, MR }, { MR, BR }, { BM, BR }, { BL, BM }, { ML, BL }, { TL, ML }, { ML, C }, { C, MR }, { TM, C }, { C, BM }, { C, BL }, { TL, C }, { TR, C }, { C, BR } }; const float th = juce::jmax (1.2f, w * 0.13f);
            for (int s = 0; s < 16; ++s) { const bool on = seg >> s & 1; auto a = l[s].first, b = l[s].second; const auto d = (b - a) * 0.08f; a += d; b -= d; if (on) { g.setColour (juce::Colour (0x55ff2a1a)); g.drawLine ({ a, b }, th * 2.2f); } g.setColour (juce::Colour (on ? 0xffff3b26 : 0x1aff3b26)); g.drawLine ({ a, b }, th); }
        }
    });
    // ERASE con el raton: queda hundida y cada tecla de sonido que se toca queda sostenida borrando sus golpes
    p->onClick = [p, erase, drums] (Q::Key& k)
    {
        const bool drum = std::find (drums->begin(), drums->end(), &k) != drums->end(); if (&k == erase) { if (k.latched) { for (auto* q : *drums) p->release (*q); p->release (k); } else { k.latched = true; p->push (k); p->say ("ERASE: toca los sonidos a borrar (quedan hundidos). Otro clic en ERASE termina"); } return; }
        if (erase->latched) { if (drum) { if (k.down) p->release (k); else { k.latched = true; p->push (k); } } else { for (auto* q : *drums) p->release (*q); p->release (*erase); } }
    };
    p->warning = [m] { return m->running() ? juce::String() : m->status(); };
    p->ready(); return p;
}
