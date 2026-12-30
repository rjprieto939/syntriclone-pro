// La SP-12 con la foto del usuario como panel
#pragma once
#include "../../../common/PhotoPanel.h"
#include "gui/LcdFont5x7.h"
#include "plugin/Sp12Processor.h"

inline xstudio::PhotoPanel* makeSp12Photo (Sp12Processor& proc)
{
    using namespace sp12keys; using Q = xstudio::PhotoPanel; const auto im = xstudio::MachineFiles::picture ("sp12"); if (! im.isValid()) return nullptr;
    auto* p = new Q (proc, im, { 53, 35, 1008, 823 }, 112); auto* m = &proc; using KP = juce::KeyPress;
    auto key = [p, m] (Sp12Key k, float x, float y, float s, const char* tip, int code = 0) -> Q::Key& { auto& b = p->key (Q::box (x, y, s, s), [m, k] (bool d) { d ? m->keyDown (k) : m->keyUp (k); }, tip, code); return b; };
    key (setup, 181, 233, 26, "SET-UP"); key (cassette, 349, 233, 26, "CASSETTE/DISK"); key (sp12keys::sync, 526, 233, 26, "SYNC"); key (sample, 612, 233, 26, "SAMPLE");
    key (songSeg, 181, 389, 26, "SONG / SEGMENT"); const Sp12Key pr[8] = { trigger, repeat, subsong, sp12keys::end, insert, del, tempoChange, mixChange }; const float px[8] = { 280, 340, 400, 459, 518, 578, 638, 698 };
    Q::Key* erase = nullptr; for (int i = 0; i < 8; ++i) { auto& k = key (pr[i], px[i], 389, 26, "", i == 5 ? 'E' : 0); if (i == 5) erase = &k; }
    key (performance, 181, 543, 26, "TUNE/DECAY, MIX, MULTI MODE"); key (sp12keys::select, 181, 683, 26, "SELECT: banco de los 8 pads");
    static const char pc[] = "ASDFGHJK"; auto pads8 = std::make_shared<std::vector<Q::Key*>>();
    for (int i = 0; i < 8; ++i)
    {
        auto& k = key (pads[i], px[i], 683, 40, "", pc[i]); pads8->push_back (&k); k.lit = [m, i] { return m->marks.lit (0, i); }; k.led = juce::Colour (0xff27b7e8); k.tag = [m, i] { return m->marks.tag (0, i); }; k.drop = [p, m, i] (const juce::File& f) { p->say (m->dropSample (i, f)); }; k.padName = [m, i] { return "XS-12  -  banco " + juce::String::charToString (juce::juce_wchar ('A' + m->currentBank())) + ", pad " + juce::String (i + 1); };
        k.menu = [p, m, i, x = px[i]] { juce::PopupMenu q; q.addSectionHeader ("Pad " + juce::String (i + 1)); q.addItem ("Cargar WAV/MP3 en este pad...", [p, m, i] { xstudio::chooseFile ("Sonido para el pad " + juce::String (i + 1), juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [p, m, i] (const juce::File& f) { p->say (m->dropSample (i, f)); }); }); q.addItem ("Volver al sonido de fabrica", m->importedName (i).isNotEmpty(), false, [m, i] { m->restorePad (i); }); q.showMenuAsync (p->menuAt (Q::box (x, 683, 40, 40))); };
        auto v = std::make_shared<float> (200.0f / 255.0f); m->setSlider (i, *v); p->slide (Q::box (px[i], 603, 38, 20), 487, 603, [m, i, v] { if (const float f = m->photoFader[(size_t) i].exchange (-1.0f); f >= 0) *v = f; return *v; }, [m, i, v] (float f) { *v = f; m->setSlider (i, f); }, "Canal " + juce::String (i + 1), 0, 0, -27).pad = 1;
    }
    key (tempo, 796, 322, 26, "TEMPO"); key (left, 841, 322, 26, "", KP::leftKey); key (right, 886, 322, 26, "", KP::rightKey); key (enter, 931, 322, 26, "ENTER", KP::returnKey);
    const float kx[3] = { 824, 864, 904 }, ky[3] = { 463, 503, 543 }; for (int d = 1; d <= 9; ++d) key (digits[d], kx[(d - 1) % 3], ky[(d - 1) / 3], 26, "", '0' + d); key (digits[0], 864, 583, 26, "", '0');
    key (tap, 812, 682, 40, "TAP/REPEAT", 'T'); key (run, 872, 682, 40, "RUN/STOP", KP::spaceKey); auto& rec = key (record, 932, 683, 28, "RECORD/EDIT: queda hundida hasta la siguiente tecla", 'R'); rec.mode = Q::Key::UntilNext;
    p->turn (698, 232, 16, 0.0f, [m] { return m->inputGain.load(); }, [m] (float v) { m->inputGain = v; }, "GAIN"); p->turn (825, 389, 17, 0.0f, [m] { return m->mixVolume.load(); }, [m] (float v) { m->mixVolume = v; }, "MIX VOLUME"); p->turn (904, 389, 17, 0.64f, [m] { return m->metronomeVolume.load(); }, [m] (float v) { m->metronomeVolume = v; }, "METRONOME VOLUME");
    struct L { int port, bit; float x, y; juce::uint32 c; bool lit; }; const L leds[] = { { 0x8c, 7, 181, 209, 0xffff4030, false }, { 0x8c, 6, 349, 209, 0xffff4030, false }, { 0x8c, 5, 526, 209, 0xffff4030, false }, { 0x8c, 4, 613, 209, 0xffff3020, true }, { 0x8c, 2, 206, 368, 0xffff4030, false }, { 0x8c, 1, 206, 412, 0xffff4030, false }, { 0x8c, 0, 206, 521, 0xffff4030, false }, { 0x90, 7, 206, 543, 0xffff4030, false }, { 0x90, 6, 206, 566, 0xffff4030, false }, { 0x90, 5, 206, 650, 0xffff4030, false }, { 0x90, 4, 206, 667, 0xffff4030, false }, { 0x90, 3, 206, 697, 0xffff4030, false }, { 0x90, 2, 206, 715, 0xffff4030, false }, { 0x90, 1, 871, 650, 0xff30e070, true }, { 0x90, 0, 932, 650, 0xffff3020, false } };
    for (const auto& l : leds) p->light (l.x, l.y, 4, juce::Colour (l.c), [m, l] { const auto q = m->panel(); return m->running() && ! ((l.port == 0x8c ? q.led8c : q.led90) >> l.bit & 1); }, l.lit);
    p->screen ({ 797, 209, 136, 49 }, [m] { const auto q = m->panel(); return q.serial * 2 + (q.displayOn ? 1u : 0u); }, [m] (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const auto q = m->panel(); g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb4cf2e), 0, r.getY(), juce::Colour (0xff93b01c), 0, r.getBottom(), false)); g.fillRect (r); if (! q.displayOn && m->running()) return;
        Q::dots (g, r.reduced (r.getWidth() * 0.045f, r.getHeight() * 0.14f), 16, 2, juce::Colour (0xff20280a), juce::Colour (0x0c000000), [&] (int x, int y, int l) { const uint8_t c = q.ddram[(size_t) ((y ? 0x40 : 0) + x)]; return c < 8 ? (uint8_t) (q.cgram[(size_t) (c * 8 + l)] & 31) : c >= 32 && c < 127 && l < 7 ? sp12::kFont5x7[c - 32][l] : (uint8_t) 0; });
    });
    p->bigScreen ({ 257, p->stripY() + 10, 600, 92 });
    // ERASE con el raton: grabando queda hundida, y cada pad que se toca queda sostenido borrando sus golpes
    auto recording = [m] { return m->running() && ! (m->panel().led90 & 1); };
    p->onClick = [p, erase, pads8, recording] (Q::Key& k)
    {
        const bool pad = std::find (pads8->begin(), pads8->end(), &k) != pads8->end();
        if (&k == erase) { if (k.latched) { for (auto* q : *pads8) p->release (*q); p->release (k); } else if (recording()) { k.latched = true; p->push (k); p->say ("ERASE: toca los pads a borrar (quedan hundidos). Otro clic en ERASE o STOP termina"); } return; }
        if (erase->latched) { if (pad) { if (k.down) p->release (k); else { k.latched = true; p->push (k); } } else { for (auto* q : *pads8) p->release (*q); p->release (*erase); } }
    };
    p->tick = [p, m, erase, pads8, recording, was = false]() mutable { m->pollCapture(); const bool r = recording(); if (was && ! r && erase->latched) { for (auto* q : *pads8) p->release (*q); p->release (*erase); } was = r; };
    p->warning = [m] { return m->running() ? juce::String() : m->status(); };
    p->hear = [m] (std::vector<float> x, double r) { m->recorder.listen (std::move (x), r); }; p->ready(); return p;
}
