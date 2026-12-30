// El secuenciador de la TR-707 con todos sus sonidos a la vista: escribe en la misma memoria de patrones de la maquina (interna o cartucho), asi que lo que se marca aqui lo toca su propio sistema.
#pragma once
#include "RomProcessors.h"
#include "Tr707Rhythms.h"

inline juce::PopupMenu tr707Presets (Tr707Processor& p)
{
    juce::PopupMenu q, k; auto* d = &p; const auto names = Tr707Processor::kits(); for (int i = 0; i < names.size(); ++i) k.addItem (names[i], true, d->kitNow == i, [d, i] { d->kit (i); }); q.addSubMenu ("SONIDO (kits)", k); q.addSectionHeader ("Ritmos: entran en el patron elegido y ponen su tempo");
    for (int g = 0; g < 4; ++g) { juce::PopupMenu u; for (int i = 0; i < 16; ++i) { const int n = g * 16 + i; u.addItem (juce::String (i + 1) + "  " + tr707::kRhythms[n].name + "   " + juce::String (tr707::kRhythms[n].bpm), [d, n] { d->rhythm (n, d->patternNow(), d->bankNow()); d->setTempo (tr707::kRhythms[n].bpm); }); } q.addSubMenu (tr707::kGroups[g], u); }
    q.addSeparator(); q.addItem ("Poner los 64 en los grupos A-D (borra lo que haya)", [d] { d->demoPatterns (true); }); return q;
}
inline juce::PopupMenu tr707Cartridge (Tr707Processor& p, xstudio::PhotoPanel* panel, std::function<void (const juce::String&)> tell = {})
{
    juce::PopupMenu q; auto* d = &p; juce::Component::SafePointer<xstudio::PhotoPanel> safe (panel); auto say = [safe, tell] (const juce::String& s) { if (safe != nullptr) safe->say (s); if (tell) tell (s); }; static const char* const n[3] = { "Memoria interna (banco 1)", "Cartucho, banco 2 (grupos E-H)", "Cartucho, banco 3" };
    q.addSectionHeader ("Tocar y escribir en"); for (int b = 0; b < 3; ++b) q.addItem (n[b], true, d->bankNow() == b, [d, b, say] { d->bank (b); say (juce::String ("Cambiando a: ") + n[b]); });
    q.addSectionHeader ("Copiar"); for (int b = 1; b < 3; ++b) { q.addItem ("Guardar la memoria en el banco " + juce::String (b + 1), [d, b, say] { say (d->copyBank (0, b)); }); q.addItem ("Cargar el banco " + juce::String (b + 1) + " en la memoria", [d, b, say] { say (d->copyBank (b, 0)); }); }
    q.addSectionHeader ("Archivos"); const auto dir = xstudio::bridgeFolder ("TR-707"); using C = juce::FileBrowserComponent;
    q.addItem ("Meter otro cartucho (.m64c, .bin)...", [d, dir, say] { xstudio::chooseFile ("Cartucho M-64C", dir, "*.m64c;*.bin;*.rom;*.ram", C::openMode | C::canSelectFiles, [d, say] (const juce::File& f) { say (d->openCartridge (f)); }); });
    q.addItem ("Guardar este cartucho en un archivo...", [d, dir, say] { xstudio::chooseFile ("Guardar el cartucho", dir.getChildFile ("Cartucho " + xstudio::stamp() + ".m64c"), "*.m64c", C::saveMode | C::canSelectFiles | C::warnAboutOverwriting, [d, say] (const juce::File& f) { say (d->saveCartridge (f.withFileExtension ("m64c")) ? "Cartucho guardado" : "No se pudo guardar el cartucho"); }); });
    q.addItem ("Poner los 64 ritmos de muestra en el banco 2 (borra lo que haya)", [d, say] { for (int g = 0; g < 4; ++g) d->factory (1, g, true); say ("Los 64 ritmos estan en el cartucho, grupos E a H"); }); return q;
}
class Tr707Grid final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
    using T = rom90::Tr707Machine; Tr707Processor& d; static constexpr int rows = 16; std::array<uint8_t, 0x1000> seen {}, clip {}; bool hasClip = false; int lastStep = -1, lastPattern = -1, lastState = -1, sound = 1; bool paintOn = true; int paintRow = -1;
    struct B { const char* t; int w; }; static constexpr B kTop[11] = { { "PLAY", 56 }, { "GRABAR", 64 }, { "PASOS -", 58 }, { "PASOS +", 58 }, { "ESCALA", 58 }, { "LIMPIAR", 60 }, { "COPIAR", 58 }, { "PEGAR", 54 }, { "RITMOS Y KITS", 100 }, { "CARTUCHO", 74 }, { "CERRAR", 58 } };
public:
    explicit Tr707Grid (Tr707Processor& p) : d (p) { setOpaque (true); setWantsKeyboardFocus (false); }
    void visibilityChanged() override { if (isVisible()) startTimerHz (30); else stopTimer(); }
    int steps() const { return (d.bankMemory (d.bankNow())[0xe40 + (size_t) d.patternNow()] & 15) + 1; }
    juce::Rectangle<int> top (int i) const { const float k = (float) getWidth() / 760.0f; float x = 6; for (int n = 0; n < i; ++n) x += (float) (kTop[n].w + 4) * k; return juce::Rectangle<float> (x, 5, (float) kTop[i].w * k, (float) headH() - 7).toNearestInt(); }
    int headH() const { return juce::jmax (22, getHeight() / 13); } int rowTop() const { return headH() * 2 + 2; } float rowH() const { return (float) (getHeight() - rowTop() - 4) / rows; } int nameW() const { return getWidth() / 7; } float cellW() const { return (float) (getWidth() - nameW() - 8) / 16; }
    juce::Rectangle<int> group (int g) const { const int w = getWidth() / 24; return { 6 + g * (w + 3), headH() + 1, w, headH() - 3 }; } juce::Rectangle<int> number (int n) const { const int x = group (3).getRight() + 14, w = (getWidth() - x - 6) / 16; return { x + n * w, headH() + 1, w - 3, headH() - 3 }; }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff17191c)); const auto* q = d.bankMemory (d.bankNow()); const int p = d.patternNow(), len = steps(), now = playing(); const juce::Colour orange (0xffe0633e), cyan (0xff27b7e8); g.setFont (juce::FontOptions (juce::jmin (13.0f, (float) headH() * 0.5f), juce::Font::bold));
        auto box = [&] (juce::Rectangle<int> r, const juce::String& t, bool on, juce::Colour c) { g.setColour (on ? c : juce::Colour (0xff34383d)); g.fillRoundedRectangle (r.toFloat(), 3); g.setColour (juce::Colours::white.withAlpha (on ? 1.0f : 0.85f)); g.drawFittedText (t, r.reduced (2, 0), juce::Justification::centred, 1, 0.6f); };
        for (int i = 0; i < 11; ++i) box (top (i), i == 0 && d.m.running() ? "STOP" : kTop[i].t, (i == 0 && d.m.running()) || (i == 1 && d.m.legend (6)), i == 1 ? juce::Colour (0xffc02a36) : juce::Colour (0xff1f9a52));
        for (int i = 0; i < 4; ++i) box (group (i), juce::String::charToString ((juce::juce_wchar) ((d.bankNow() == 1 ? 'E' : 'A') + i)), p / 16 == i, orange); for (int i = 0; i < 16; ++i) box (number (i), juce::String (i + 1), p % 16 == i, orange);
        const float h = rowH(), w = cellW(); g.setFont (juce::FontOptions (juce::jmin (13.0f, h * 0.72f), juce::Font::bold));
        for (int r = 0; r < rows; ++r)
        {
            const float y = (float) rowTop() + (float) r * h; const bool lit = tr707::kSounds[r].key >= 0 && d.marks.lit (0, tr707::kSounds[r].key); g.setColour (lit ? cyan : r == sound ? orange.withAlpha (0.75f) : juce::Colour (0xff2a2e33)); g.fillRoundedRectangle (4, y + 1, (float) nameW() - 6, h - 2, 3); g.setColour (juce::Colours::white); g.drawFittedText (tr707::kSounds[r].name, 10, (int) y, nameW() - 14, (int) h, juce::Justification::centredLeft, 1, 0.6f);
            for (int s = 0; s < 16; ++s) { const auto c = tr707::cell (p, s, r); const bool on = (q[c.at] & c.bit) != 0; const juce::Rectangle<float> b ((float) nameW() + 4 + (float) s * w, y + 1, w - 2, h - 2); auto col = on ? (r == 0 ? juce::Colour (0xffffc83a) : orange) : juce::Colour (s / 4 % 2 == 0 ? 0xff3a3f45 : 0xff2c3035); if (s >= len) col = col.withMultipliedAlpha (0.3f); g.setColour (s == now ? col.brighter (0.6f) : col); g.fillRoundedRectangle (b, 2.5f); if (s == now) { g.setColour (cyan); g.drawRoundedRectangle (b, 2.5f, 1.2f); } }
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 11; ++i) if (top (i).contains (e.getPosition())) { command (i); return; } for (int i = 0; i < 4; ++i) if (group (i).contains (e.getPosition())) { d.pattern (i * 16 + d.patternNow() % 16); return; } for (int i = 0; i < 16; ++i) if (number (i).contains (e.getPosition())) { d.pattern (d.patternNow() / 16 * 16 + i); return; }
        const int r = (int) (((float) e.y - (float) rowTop()) / rowH()); if (e.y < rowTop() || r >= rows) return; sound = r; if (e.x < nameW()) { d.pick (tr707::kSounds[r].key); repaint(); return; } const int s = (int) (((float) e.x - (float) nameW() - 4) / cellW()); if (s < 0 || s > 15) return;
        const auto c = tr707::cell (d.patternNow(), s, r); paintOn = (d.bankMemory (d.bankNow())[c.at] & c.bit) == 0; paintRow = r; put (s, r); if (paintOn && ! d.m.running()) d.pick (tr707::kSounds[r].key);
    }
    void mouseDrag (const juce::MouseEvent& e) override { const int s = (int) (((float) e.x - (float) nameW() - 4) / cellW()); if (paintRow >= 0 && s >= 0 && s < 16 && e.x > nameW()) put (s, paintRow); } void mouseUp (const juce::MouseEvent&) override { paintRow = -1; }
private:
    int playing() const { if (! d.m.running()) return -1; for (int i = 0; i < 16; ++i) if (d.m.led (i / 4, i % 4)) return i; return -1; }
    void put (int s, int r) { const auto c = tr707::cell (d.patternNow(), s, r); { const juce::ScopedLock l (d.lock); auto& b = d.bankMemory (d.bankNow())[c.at]; b = paintOn ? (uint8_t) (b | c.bit) : (uint8_t) (b & ~c.bit); } repaint(); }
    void command (int i)
    {
        const int p = d.patternNow(); auto* q = d.bankMemory (d.bankNow());
        switch (i)
        {
            case 0: d.transport (! d.m.running()); break; case 1: d.mode (d.m.legend (6) ? Tr707Processor::Playing : Tr707Processor::TapWrite, true); break;
            case 2: case 3: { const juce::ScopedLock l (d.lock); auto& b = q[0xe40 + (size_t) p]; b = (uint8_t) ((b & 0xf0) | juce::jlimit (0, 15, (b & 15) + (i == 2 ? -1 : 1))); break; } case 4: { const juce::ScopedLock l (d.lock); auto& b = q[0xe40 + (size_t) p]; b = (uint8_t) ((b & 0xcf) | (((b >> 4 & 3) + 1) & 3) << 4); break; }
            case 5: { const juce::ScopedLock l (d.lock); for (int s = 0; s < 16; ++s) for (int r = 0; r < rows; ++r) { const auto c = tr707::cell (p, s, r); q[c.at] &= (uint8_t) ~c.bit; } break; }
            case 6: { for (int s = 0; s < 16; ++s) for (int r = 0; r < rows; ++r) { const auto c = tr707::cell (p, s, r); clip[(size_t) (r * 16 + s)] = (q[c.at] & c.bit) != 0; } clip[0x200] = q[0xe40 + (size_t) p]; hasClip = true; break; }
            case 7: if (hasClip) { const juce::ScopedLock l (d.lock); for (int s = 0; s < 16; ++s) for (int r = 0; r < rows; ++r) { const auto c = tr707::cell (p, s, r); q[c.at] = clip[(size_t) (r * 16 + s)] ? (uint8_t) (q[c.at] | c.bit) : (uint8_t) (q[c.at] & ~c.bit); } q[0xe40 + (size_t) p] = clip[0x200]; } break;
            case 8: tr707Presets (d).showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (top (i)))); break; case 9: tr707Cartridge (d, findParentComponentOfClass<xstudio::PhotoPanel>()).showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (top (i)))); break; default: d.setPanel (1); break;
        }
        repaint();
    }
    void timerCallback() override
    {
        const int s = playing(), p = d.patternNow() + 64 * d.bankNow(); int st = d.m.running() ? 1 : 0; st |= d.m.legend (6) ? 2 : 0; for (int i = 0; i < 16; ++i) st = st * 2 + (d.marks.lit (0, i) ? 1 : 0); const auto* q = d.bankMemory (d.bankNow()); const bool changed = ! std::equal (seen.begin(), seen.end(), q); if (changed) std::copy (q, q + 0x1000, seen.begin()); if (changed || s != lastStep || p != lastPattern || st != lastState) { lastStep = s; lastPattern = p; lastState = st; repaint(); }
    }
};
