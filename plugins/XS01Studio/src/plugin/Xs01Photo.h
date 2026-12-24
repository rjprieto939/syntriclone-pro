// El CS01 II con la foto del usuario como panel; en la franja, las funciones que la foto no tiene
#pragma once
#include "../../../common/PhotoPanel.h"
#include "plugin/Xs01Processor.h"

inline xstudio::PhotoPanel* makeXs01Photo (Xs01Processor& proc)
{
    using Q = xstudio::PhotoPanel; const auto im = xstudio::MachineFiles::picture ("cs01"); if (! im.isValid()) return nullptr;
    auto* p = new Q (proc, im, { 45, 113, 1255, 531 }, 78); auto* m = &proc;
    auto get = [m] (const char* id) { auto* q = m->apvts.getParameter (id); return [q] { return q->getValue(); }; }; auto set = [m] (const char* id) { auto* q = m->apvts.getParameter (id); return [q] (float v) { q->setValueNotifyingHost (v); }; };
    struct F { const char* id; float x; const char* tip; bool middle; }; const F fs[] = { { "lfoSpeed", 331, "LFO SPEED", false }, { "gliss", 400.5f, "MOD GLIDE", false }, { "tune", 443.5f, "PITCH", true }, { "feet", 486.5f, "FEET", true }, { "wave", 529, "WAVE", true }, { "pwmSpeed", 572, "PWM SPEED", false }, { "cutoff", 641, "CUTOFF FREQ", false }, { "reso", 684, "RESONANCE", false }, { "vcfEg", 726, "VCF EG DEPTH", false }, { "vcaEg", 795, "VCA EG DEPTH", false }, { "attack", 865, "ATTACK", false }, { "decay", 908, "DECAY", false }, { "sustain", 951, "SUSTAIN", false }, { "release", 994.5f, "RELEASE", false } };
    for (const auto& f : fs)
    {
        const bool steps = juce::String (f.id) == "feet" || juce::String (f.id) == "wave"; auto g = get (f.id); auto s = set (f.id); auto* par = m->apvts.getParameter (f.id); const auto cap = Q::box (f.x, f.middle ? 314.6f : 341.5f, 14, 44);
        // FEET y WAVE van al reves: arriba el primero (32', triangulo). El hueco que deja el mando se copia de la parte vacia de la ranura
        auto& w = steps ? p->slide (cap, 288, 342, [g] { return 1 - g(); }, [s] (float v) { s (1 - (float) juce::roundToInt (v * 4) / 4.0f); }, f.tip, 0) : p->slide (cap, 288, 342, g, s, f.tip, 0); w.pad = 1.5f; w.dx = f.middle ? juce::roundToInt (331 - f.x) : 0; w.dy = f.middle ? -16 : -43;
        w.home = steps ? 1 - par->getDefaultValue() : par->getDefaultValue();
    }
    p->turn (126, 501, 22, 0.0f, get ("brVcf"), [s = set ("brVcf")] (float v) { s (v > 0.5f ? 1.0f : 0.0f); }, "BREATH > VCF").home = 0; p->turn (126, 580, 22, 0.0f, get ("brVca"), [s = set ("brVca")] (float v) { s (v > 0.5f ? 1.0f : 0.0f); }, "BREATH > VCA").home = 0;
    p->turn (233, 538, 36, 0.0f, get ("volume"), set ("volume"), "MASTER VOLUME").home = 0.8f;
    p->wheel ({ 122, 240, 58, 78 }, true, [m] (float v) { m->bend = v * 2 - 1; }); p->wheel ({ 198, 240, 58, 78 }, false, [m] (float v) { m->mod = v; });
    // EG / GATE: con GATE el volumen va recto mientras se pulsa la tecla
    auto gate = std::make_shared<float> (-1.0f); p->key ({ 148, 360, 70, 20 }, [gate, g = get ("vcaEg"), s = set ("vcaEg")] (bool d) { if (! d) return; if (*gate < 0) { *gate = juce::jmax (0.2f, g()); s (0); } else { s (*gate); *gate = -1; } }, "EG / GATE");
    p->screen ({ 160, 363, 56, 14 }, [g = get ("vcaEg")] { return g() < 0.01f ? 1u : 0u; }, [im, g = get ("vcaEg")] (juce::Graphics& c, juce::Rectangle<float> r) { if (g() >= 0.01f) return; const float k = r.getWidth() / 56; c.drawImage (im, (int) r.getX(), (int) r.getY(), (int) (30 * k), (int) r.getHeight(), 192, 363, 24, 14); c.drawImage (im, (int) (r.getRight() - 26 * k), (int) r.getY(), (int) (26 * k), (int) r.getHeight(), 166, 363, 26, 14); });
    p->piano (304, 1210, 405, 540, 629, 41, 19, [m] (int n, float v) { m->keyboard.noteOn (1, n, v); }, [m] (int n) { m->keyboard.noteOff (1, n, 0); }, [m] (int n) { return m->keyboard.isNoteOnForChannels (0xffff, n); });
    p->title ({ 571, 143, 246, 17 }, [m] { return m->getProgramName (m->presetIndex()); }, [p, m] { juce::PopupMenu q; for (int b = 0; b < 2; ++b) { juce::PopupMenu u; for (int i = 0; i < xs01::kBankSize; ++i) { const int n = b * xs01::kBankSize + i; u.addItem (xs01::presets()[(size_t) n].name, true, n == m->presetIndex(), [m, n] { m->loadPreset (n); }); } q.addSubMenu (juce::String ("Banco ") + xs01::bankName (b), u); } q.showMenuAsync (p->menuAt ({ 571, 143, 246, 17 })); });
    const float y = p->stripY(); float x = 80; for (auto [id, t] : { std::pair { "lfoPitch", "LFO > VCO" }, { "lfoVcf", "LFO > VCF" }, { "chorusMix", "CHORUS" }, { "delayTime", "ECO TIEMPO" }, { "delayFb", "ECO REPES" }, { "delayMix", "ECO MIX" } }) { p->dial (x, y + 28, 15, t, get (id), set (id)).home = m->apvts.getParameter (id)->getDefaultValue(); x += 82; }
    p->dial (x, y + 28, 15, "SOPLIDO", [m] { return m->breath.load(); }, [m] (float v) { m->breath = v; }, "Presion del soplido (MIDI CC 2 o aftertouch)").home = 0; x += 56;
    for (auto [id, t] : { std::pair { "glissOn", "GLIDE" }, { "modDest", "RUEDA A VCF" }, { "mode", "POLY 4" }, { "prio", "PRIOR. BAJA" }, { "slope", "24 dB" }, { "speaker", "ALTAVOZ" }, { "chorus", "CHORUS" }, { "delay", "ECO" } }) { auto g = get (id); auto s = set (id); p->button ({ x, y + 20, 72, 30 }, t, [g, s] (bool d) { if (d) s (g() > 0.5f ? 0.0f : 1.0f); }, m->apvts.getParameter (id)->getName (40)).lit = [g] { return g() > 0.5f; }; x += 78; }
    auto oct = std::make_shared<int> (0); p->computerKey = [m, oct] (int c, bool d) { if (d && (c == 'Z' || c == 'X')) { *oct = juce::jlimit (-2, 2, *oct + (c == 'X' ? 1 : -1)); return true; } const int i = juce::String ("AWSEDFTGYHUJKOLP").indexOfChar (c); if (i < 0) return false; const int n = 48 + *oct * 12 + i; if (d) m->keyboard.noteOn (1, n, 0.8f); else m->keyboard.noteOff (1, n, 0); return true; };
    p->warning = [m] { return m->powered() ? juce::String() : juce::String ("Apagada: pulsa el boton de encendido"); };
    p->ready(); return p;
}
