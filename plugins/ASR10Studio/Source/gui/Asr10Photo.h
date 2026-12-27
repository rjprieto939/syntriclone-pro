#pragma once
// El ASR-10 con la foto del usuario como panel: manda al sistema original los mismos codigos que el panel dibujado.
#include "../../../common/PhotoPanel.h"
#include "gui/Asr10Host.h"
#include "gui/Asr10Panel.h"

namespace asr10
{
// el panel con foto necesita un procesador; el ASR-10 no lo es, asi que lleva uno vacio
struct Asr10Stub final : public juce::AudioProcessor
{
    void prepareToPlay (double, int) override {} void releaseResources() override {} void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {} using AudioProcessor::processBlock; juce::AudioProcessorEditor* createEditor() override { return nullptr; } bool hasEditor() const override { return false; } const juce::String getName() const override { return "ASR-10"; } bool acceptsMidi() const override { return false; } bool producesMidi() const override { return false; } double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; } int getCurrentProgram() override { return 0; } void setCurrentProgram (int) override {} const juce::String getProgramName (int) override { return {}; } void changeProgramName (int, const juce::String&) override {} void getStateInformation (juce::MemoryBlock&) override {} void setStateInformation (const void*, int) override {}
};
inline std::unique_ptr<xstudio::PhotoPanel> makeAsr10Photo (Asr10Host& host, Asr10Panel& panel, juce::AudioProcessor& stub)
{
    using Q = xstudio::PhotoPanel; using KP = juce::KeyPress; const auto im = xstudio::MachineFiles::picture ("asr10"); if (! im.isValid()) return nullptr;
    auto p = std::make_unique<Q> (stub, im, juce::Rectangle<int> { 35, 96, 1274, 565 }, 52.0f); auto* q = p.get(); auto* h = &host; auto* a = &panel;
    auto key = [q, h] (Q::Rect r, int code, const char* tip, int pc = 0) -> Q::Key& { return q->key (r, [h, code] (bool d) { h->button (code, d); }, tip, pc); }; auto small = [] (float x, float y) { return Q::box (x, y, 19, 14); };
    key (small (366, 249), 0x1b, "SYSTEM - MIDI"); key (small (366, 280), 0x06, "COMMAND"); key (small (366, 313), 0x05, "EDIT"); key (small (404, 242), 0x0f, "INSTRUMENT"); key (small (404, 269), 0x09, "EFFECTS"); key (small (404, 296), 0x1a, "LOAD"); key (small (404, 323), 0x15, "SEQ - SONG");
    const int code[10] = { 0x0c, 0x0d, 0x12, 0x13, 0x18, 0x19, 0x1e, 0x1f, 0x24, 0x25 }; static const char* page[10] = { "0  TRACK", "1  ENV 1", "2  ENV 2", "3  ENV 3", "4  PITCH", "5  FILTER", "6  AMP", "7  LFO", "8  WAVE", "9  LAYER" }; const float x3[3] = { 444, 464, 484 }, y3[3] = { 290, 265, 239 };
    for (int d = 1; d <= 9; ++d) key (small (x3[(d - 1) % 3], y3[(d - 1) / 3]), code[d], page[d], '0' + d); key (small (463, 322), code[0], page[0], '0');
    key (small (583, 247), 0x0a, "", KP::upKey); key (small (583, 284), 0x0b, "", KP::downKey); key (small (564, 266), 0x10, "", KP::leftKey); key (small (602, 266), 0x11, "", KP::rightKey); key (small (563, 328), 0x21, "CANCEL / NO", KP::escapeKey); key (small (602, 328), 0x23, "ENTER / YES", KP::returnKey);
    const int track[8] = { 0x02, 0x08, 0x0e, 0x14, 0x04, 0x22, 0x1c, 0x16 }; auto on = [h, a] (int i) { const uint8_t v = h->panel().lights()[(size_t) i]; return h->isPoweredOn() && (v == 1 || (v == 2 && a->blinking())); };
    for (int i = 0; i < 8; ++i) { const float x = 662 + (float) i * 19.85f; auto& k = key (Q::box (x, 327, 19, 14), track[i], "INSTRUMENT / SEQUENCE TRACK"); k.lit = [on, i] { return on (8 + i); }; k.padName = [i] { return "XS-10  -  instrumento " + juce::String (i + 1); }; k.drop = [h, i, q] (const juce::File& f) { h->soundToInstrument (i, f); q->say ("Sampleando " + f.getFileName() + "..."); }; k.led = juce::Colour (0xffffd23a); q->light (x, 314, 3, juce::Colour (0xffff3a24), [on, i] { return on (i); }, true); }
    for (int i = 0; i < 2; ++i) { const float x = 861 + (float) i * 20; q->key (Q::box (x, 327, 19, 14), [h, i] (bool d) { h->audioTrackButton (i, d); }, i == 0 ? "AUDIO TRACK A" : "AUDIO TRACK B"); q->light (x, 314, 3, juce::Colour (0xffff3a24), [h, i] { return h->machine().audioTrackLed (i * 2) || h->machine().audioTrackLed (i * 2 + 1); }); }
    auto& rec = key (small (920, 328), 0x03, "RECORD: queda pulsado; pulsa PLAY para grabar", 'R'); rec.mode = Q::Key::UntilNext; key (small (940, 328), 0x17, "STOP / CONTINUE"); key (small (960, 328), 0x1d, "PLAY", KP::spaceKey);
    key (small (920, 257), 0x07, "FX SELECT / FX BYPASS"); key (small (959, 257), 0x20, "SAMPLE / SOURCE SELECT");
    for (int i = 0; i < 2; ++i) q->key (Q::box (91 + (float) i * 20, 508, 19, 12), [h, i] (bool d) { h->patchSelect (i, d); }, "PATCH SELECT");
    q->slide (Q::box (309, 258, 23, 15), 256, 322, [a] { return a->control (0); }, [a] (float v) { a->setControl (0, v); }, "VOLUME", 0, 0, 30); q->slide (Q::box (521, 260, 23, 15), 256, 322, [a] { return a->control (1); }, [a] (float v) { a->setControl (1, v); }, "DATA ENTRY", 0, 0, 30);
    q->wheel ({ 104, 536, 22, 88 }, true, [a] (float v) { a->setControl (2, v); }); q->wheel ({ 148, 536, 22, 88 }, false, [a] (float v) { a->setControl (3, v); });
    q->screen ({ 634, 235, 195, 45 }, [h, a] { return (uint32_t) h->panel().changes() * 4 + (h->isPoweredOn() ? 2u : 0u) + (a->blinking() ? 1u : 0u); }, [a] (juce::Graphics& g, juce::Rectangle<float> r) { a->paintVfd (g, r); });
    q->piano (204, 1257, 463, 583, 648, 36, 36, [h] (int n, float v) { h->key (n, juce::jlimit (1, 127, juce::roundToInt (v * 127))); }, [h] (int n) { h->key (n, 0); });
    q->title ({ 590, 121, 204, 17 }, [h] { return h->isRunning() ? "ASR-10   " + juce::String (h->panel().screenText()).upToFirstOccurrenceOf ("\n", false, false).trim() : juce::String ("Apagado"); }, [q] { q->say ("Carga sonidos con LOAD (discos y CD en la barra Studio Bridge)"); });
    const float y = q->stripY() + 11; float x = 70; for (auto [t, c] : { std::pair { "POWER", -1 }, { "SAMPLE", 0x20 }, { "FX SELECT", 0x07 }, { "EFFECTS", 0x09 }, { "SEQ - SONG", 0x15 }, { "SYSTEM - MIDI", 0x1b }, { "LOAD", 0x1a }, { "COMMAND", 0x06 }, { "EDIT", 0x05 }, { "INSTRUMENT", 0x0f }, { "STOP / CONT", 0x17 }, { "PLAY", 0x1d } }) { const int cc = c; auto& k = q->button ({ x, y, 92, 30 }, t, [h, cc] (bool d) { if (cc >= 0) h->button (cc, d); else if (d) h->togglePower(); }); if (cc < 0) k.lit = [h] { return h->isPoweredOn(); }; x += 98; }
    q->hear = [h] (std::vector<float> d, double r) { h->listen (std::move (d), r); }; q->padStatus = [h] { return h->news(); };
    q->ready(); return p;
}
}
