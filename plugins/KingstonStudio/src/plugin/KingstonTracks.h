// Pantalla PISTAS: la secuencia elegida con sus 16 pistas, como en una MPC. Se elige secuencia y pista y se graba (REC borra la pista y empieza de cero; OVERDUB anade).
// Cada pista puede ser un sonido de la Kingston, una maquina en vivo o una salida MIDI. La incluye KingstonEditor.cpp
class KingstonEditor::Tracks final : public Ctl
{
public:
    explicit Tracks (KingstonEditor& e) : Ctl (e) { setTooltip ("Clic en una pista: la elige para tocarla y grabarla. Clic derecho: borrar, copiar, poner una maquina..."); }
    static constexpr float kHead = 34, kNames = 326;
    float rowH() const { return ((float) getHeight() - kHead) / 16; }
    const Pattern& pat() const { return p.project().pats[(size_t) p.editPattern()]; }
    struct B { RectF r; String t; Colour c; bool on; std::function<void()> f; };
    std::vector<B> buttons() const
    {
        std::vector<B> v; float x = 6; auto& q = p; auto add = [&] (float w, const String& t, juce::uint32 c, bool on, std::function<void()> f) { v.push_back ({ { x, 5, w, 24 }, t, Colour (c), on, std::move (f) }); x += w + 4; };
        const int i = p.editPattern(), n = (int) p.project().pats.size(); auto* self = const_cast<Tracks*> (this); const bool rec = p.recording();
        add (26, "<", 0xff3a3d40, false, [&q, i] { if (i > 0) q.choosePattern (i - 1); }); add (212, "SEC " + String (i + 1) + "/" + String (n) + "  " + String (pat().name) + "  (" + String (pat().bars) + (pat().bars == 1 ? " compas)" : " compases)"), 0xff17504c, false, [self] { self->ed.lcd->patternMenu (*self); }); add (26, ">", 0xff3a3d40, false, [&q, i, n] { if (i + 1 < n) q.choosePattern (i + 1); });
        add (96, "+ NUEVA", 0xff3a3d40, false, [&q] { q.edit ([] (Project& z) { Pattern t; t.name = "Sec " + std::to_string (z.pats.size() + 1); t.bars = z.pats.empty() ? 4 : z.pats.back().bars; z.pats.push_back (t); }); q.choosePattern ((int) q.project().pats.size() - 1); }); x += 10;
        add (104, "GRABAR PISTA", 0xffb3261e, rec && q.replacing, [&q] { q.record (true); }); add (88, "OVERDUB", 0xff8a3a2a, rec && ! q.replacing, [&q] { q.record (false); }); add (66, "PARAR", 0xff3a3d40, false, [&q] { q.stop(); }); add (66, "TOCAR", 0xff2f7d3a, p.playing(), [&q] { q.play(); }); x += 10;
        add (178, p.onlyTrack.load() ? "GRABA: SOLO ESTA PISTA" : "GRABA: CADA PAD EN LA SUYA", 0xff4a3c1c, p.onlyTrack.load(), [&q] { q.onlyTrack = ! q.onlyTrack.load(); }); add (128, "CORRECCION " + String (kSteps[p.timingStep()]), 0xff3a3d40, false, [&q, self] { juce::PopupMenu m; for (int k : clocks()[(size_t) q.project().clock].steps) m.addItem (kSteps[k], true, k == q.timingStep(), [&q, k] { q.setTimingStep (k); }); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (self)); });
        return v;
    }
    String kind (const Patch& c) const { const int r = c.engine == Engine::Rompler ? LiveRack::route (c.source) : -1; if (LiveRack::goesOut (r)) return "MIDI OUT " + String (r % 16 + 1); if (r >= 0) return String (LiveRack::name (r / 16)) + " EN VIVO"; return c.engine == Engine::FM ? "FM" : c.engine == Engine::Analog ? "ANALOGICO" : String (c.source).upToFirstOccurrenceOf ("/", false, false); }
    void paint (Graphics& g) override
    {
        const float w = (float) getWidth(), h = rowH(); g.setColour (Colour (0xff101213)); g.fillAll(); for (auto& b : buttons()) { g.setColour (b.on ? b.c.brighter (0.35f) : b.c.withMultipliedBrightness (0.8f)); g.fillRoundedRectangle (b.r, 3); if (b.on) { g.setColour (kCream); g.drawRoundedRectangle (b.r, 3, 1.2f); } text (g, b.t, b.r.reduced (4, 0), 11.5f, kCream); }
        const int len = pat().length(); const float tw = w - kNames - 4; bool solo = false; for (auto& c : p.project().ch) solo = solo || c.solo;
        for (int i = 0; i < 16; ++i)
        {
            const auto& c = p.project().ch[(size_t) i]; const float y = kHead + (float) i * h; const bool sel = i == p.selected(), off = c.mute || (solo && ! c.solo); g.setColour (sel ? Colour (0xff5a4419) : Colour (i % 2 ? 0xff1b1d1f : 0xff202325)); g.fillRect (0.0f, y, w, h - 1);
            if (sel) { g.setColour (p.recording() ? (ed.blink ? kRed : kRed.darker (0.6f)) : kAmber); g.fillEllipse (6, y + h / 2 - 4, 8, 8); } text (g, String (i + 1), RectF (16, y, 22, h - 1), 12, kDim); text (g, c.name, RectF (42, y, 126, h - 1), 12, off ? kDim.darker (0.4f) : kCream, Justification::centredLeft); text (g, kind (c), RectF (170, y, 98, h - 1), 10, kLcd.withAlpha (off ? 0.4f : 0.9f), Justification::centredLeft, false);
            for (int k = 0; k < 2; ++k) { const bool on = k ? c.solo : c.mute; const auto r = RectF (272 + (float) k * 24, y + 2, 21, h - 5); g.setColour (on ? (k ? kGreen : kRed) : Colour (0xff34373a)); g.fillRoundedRectangle (r, 2); text (g, k ? "S" : "M", r, 10.5f, on ? Colours_black : kDim); }
            const auto& v = pat().notes[(size_t) i]; if (v.empty()) continue; int lo = 127, hi = 0; for (auto& n : v) { lo = juce::jmin (lo, n.note); hi = juce::jmax (hi, n.note); } const int span = juce::jmax (1, hi - lo); const auto col = off ? kDim.darker (0.5f) : i < 8 ? kAmber : kLcd;
            for (auto& n : v) { const float nh = hi == lo ? h - 7 : 3.0f, ny = hi == lo ? y + 3 : y + 2 + (h - 8) * (float) (hi - n.note) / (float) span; g.setColour (col.withAlpha (0.35f + 0.65f * (float) n.vel / 127)); g.fillRect (kNames + (float) n.tick / (float) len * tw, ny, juce::jmax (2.0f, (float) n.length / (float) len * tw - 1), nh); }
        }
        for (int s = 0; s <= pat().bars * 4; ++s) { if (s % 4 != 0 && pat().bars > 8) continue; g.setColour (juce::Colours::white.withAlpha (s % 4 == 0 ? 0.35f : 0.08f)); g.fillRect (kNames + (float) s / (float) (pat().bars * 4) * tw, kHead, 1.0f, 16 * h); }
        if (p.playing() && ! p.counting()) { g.setColour (p.recording() ? kRed : kCream); g.fillRect (kNames + (float) (p.tick() / len) * tw, kHead, 2.0f, 16 * h); } g.setColour (Colour (0xff43c8bd).withAlpha (0.6f)); g.drawRect (getLocalBounds(), 1);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.position.y < kHead) { for (auto& b : buttons()) if (b.r.contains (e.position)) { b.f(); break; } repaint(); return; }
        const int i = juce::jlimit (0, 15, (int) ((e.position.y - kHead) / rowH())); if (e.mods.isPopupMenu()) { p.select (i); menu (i); repaint(); return; }
        const float x = e.position.x; if (x >= 272 && x < 320) { const bool s = x >= 296; p.edit ([i, s] (Project& q) { auto& c = q.ch[(size_t) i]; (s ? c.solo : c.mute) = ! (s ? c.solo : c.mute); }); return; } p.select (i); repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override { if (e.position.y > kHead && e.position.x > kNames) ed.setView (2); }
    void menu (int i)
    {
        juce::PopupMenu m, live, out, to; const int pt = p.editPattern(); auto& q = p; m.addSectionHeader ("Pista " + String (i + 1) + ": " + String (p.project().ch[(size_t) i].name)); m.addItem ("Grabar desde cero", [&q] { q.record (true); }); m.addItem ("Grabar encima (OVERDUB)", [&q] { q.record (false); }); m.addSeparator();
        for (int k = 0; k < LiveRack::Count; ++k) live.addItem (LiveRack::name (k), true, p.rack.on (k), [this, k, i] { p.select (i); p.useMachine (k, i); for (int c = 0; c < 16; ++c) if (LiveRack::route (p.project().ch[(size_t) c].source) / 16 == k && LiveRack::route (p.project().ch[(size_t) c].source) >= 0) p.select (c); ed.say (String (LiveRack::name (k)) + " en la pista " + String (p.selected() + 1) + ": tocala y graba"); });
        for (int c = 1; c <= 16; ++c) out.addItem ("Canal " + String (c), [&q, i, c] { Patch z; z.name = "MIDI OUT " + std::to_string (c); z.source = LiveRack::outSource (c).toStdString(); q.loadPreset (z, i); });
        m.addSubMenu ("Poner una maquina en esta pista", live); m.addSubMenu ("Mandar esta pista por MIDI OUT", out); m.addItem ("Elegir otro sonido...", [this] { ed.showBrowser (1); }); m.addSeparator();
        for (int k = 0; k < (int) p.project().pats.size(); ++k) if (k != pt) to.addItem (String (k + 1) + "  " + String (p.project().pats[(size_t) k].name), [&q, k, pt, i] { q.edit ([=] (Project& z) { auto v = z.pats[(size_t) pt].notes[(size_t) i]; const int a = z.pats[(size_t) pt].length(), b = z.pats[(size_t) k].length(); auto& d = z.pats[(size_t) k].notes[(size_t) i]; d.clear(); for (int at = 0; at < b; at += a) for (auto n : v) { n.tick += at; if (n.tick < b) d.push_back (n); } }); });
        m.addSubMenu ("Copiar la pista a otra secuencia", to, to.getNumItems() > 0); m.addItem ("Borrar la pista en esta secuencia", [&q] { q.clearChannel(); }); m.addItem ("Ver sus notas (PIANO ROLL)", [this] { ed.setView (2); }); m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
    }
private:
    const Colour Colours_black { 0xff101010 };
};
