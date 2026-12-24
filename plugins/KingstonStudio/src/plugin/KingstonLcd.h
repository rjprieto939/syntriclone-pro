// Pantalla LCD de la Kingston: 8 paginas de datos editables con el raton, el dial, el cursor o las teclas numericas.
// (se incluye desde KingstonEditor.cpp)
#pragma once

class KingstonEditor::Lcd final : public Ctl
{
public:
    explicit Lcd (KingstonEditor& e) : Ctl (e) {}
    // la pagina esta dibujada a 460 x 296 y se amplia al tamano del componente
    static constexpr float LW = 460, LH = 296; float zoom() const { return (float) Component::getWidth() / LW; } int getWidth() const { return (int) LW; } int getHeight() const { return (int) LH; } RectF page() const { return { 0, 0, LW, LH }; }
    struct Cell
    {
        String label, value; std::function<void (int)> turn; std::function<void (double)> enter; std::function<void()> click; int span = 1; bool lit = false; RectF r;
    };
    void reset() { cur = 0; typed = {}; repaint(); }
    void nudge (int n) { build(); if (cur < (int) cells.size() && cells[(size_t) cur].turn) cells[(size_t) cur].turn (n); repaint(); }
    void move (int d) { build(); typed = {}; int c = cur + d; if (c < 0 || c >= (int) cells.size()) c = cur + (d > 0 ? 1 : -1); cur = juce::jlimit (0, juce::jmax (0, (int) cells.size() - 1), c); repaint(); }
    void type (const String& k)
    {
        build(); if (cur >= (int) cells.size()) return;
        if (k != "ENTER") { if (typed.length() < 7) typed << k; repaint(); return; }
        auto& c = cells[(size_t) cur]; if (typed.isNotEmpty() && c.enter) c.enter (typed.getDoubleValue()); else if (c.click) c.click(); typed = {}; repaint();
    }
    void patternMenu (juce::Component& target)
    {
        juce::PopupMenu m; const int i = p.editPattern(); const auto& P = p.project();
        m.addSectionHeader ("Secuencia " + String (i + 1) + ": " + String (P.pats[(size_t) i].name));
        m.addItem ("Nueva secuencia vacia", [this] { p.edit ([] (Project& q) { Pattern n; n.name = "Sec " + std::to_string (q.pats.size() + 1); q.pats.push_back (n); }); p.choosePattern ((int) p.project().pats.size() - 1); });
        m.addItem ("Duplicar", [this, i] { p.edit ([i] (Project& q) { auto n = q.pats[(size_t) i]; n.name = n.name.substr (0, 14) + " 2"; q.pats.push_back (n); }); p.choosePattern ((int) p.project().pats.size() - 1); });
        juce::PopupMenu b; for (int n : { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32 }) b.addItem (String (n) + (n == 1 ? " compas" : " compases"), true, P.pats[(size_t) i].bars == n, [this, i, n] { setBars (i, n); }); m.addSubMenu ("Duracion", b);
        m.addItem ("Doblar (copia el contenido detras)", P.pats[(size_t) i].bars <= 32, false, [this, i] { p.edit ([i] (Project& q) { auto& t = q.pats[(size_t) i]; const int len = t.length(); for (auto& v : t.notes) { const auto n = v.size(); for (size_t k = 0; k < n; ++k) { auto x = v[k]; x.tick += len; v.push_back (x); } } t.bars *= 2; }); });
        m.addItem ("Cambiar nombre...", [this, i] { rename ("Nombre de la secuencia", p.project().pats[(size_t) i].name, [i] (Project& q, const std::string& s) { q.pats[(size_t) i].name = s; }); });
        m.addSeparator(); juce::PopupMenu tr; for (int s : { 12, 1, -1, -12 }) tr.addItem (String (s > 0 ? "+" : "") + String (s) + " semitonos", [this, i, s] { const int c = p.selected(); p.edit ([=] (Project& q) { for (auto& n : q.pats[(size_t) i].notes[(size_t) c]) n.note = juce::jlimit (0, 127, n.note + s); }); });
        m.addSubMenu ("Transponer el canal " + String (p.selected() + 1), tr);
        juce::PopupMenu ta; for (int s : { 1, 2, 3, 4, 5, -1, -2, -3, -4, -5 }) ta.addItem (String (s > 0 ? "+" : "") + String (s) + " semitonos", [this, s] { p.edit ([=] (Project& q) { for (auto& t : q.pats) for (size_t c = 8; c < 16; ++c) for (auto& n : t.notes[c]) n.note = juce::jlimit (0, 127, n.note + s); }); }); m.addSubMenu ("Cambiar el tono de todo el riddim (canales 9-16)", ta);
        m.addItem ("Borrar el canal " + String (p.selected() + 1) + " en esta secuencia", [this] { p.clearChannel(); }); m.addItem ("Vaciar la secuencia", [this] { p.clearPattern(); });
        m.addItem ("Eliminar la secuencia", P.pats.size() > 1, false, [this, i] { p.edit ([i] (Project& q) { q.pats.erase (q.pats.begin() + i); for (size_t k = 0; k < q.song.size();) { if (q.song[k].pattern == i) q.song.erase (q.song.begin() + (long) k); else { if (q.song[k].pattern > i) --q.song[k].pattern; ++k; } } }); p.choosePattern (juce::jmax (0, i - 1)); });
        m.addSeparator(); m.addItem ("Proyecto nuevo (deja los sonidos)", [this] { p.newProject(); });
        m.addItem ("Cambiar nombre del riddim...", [this] { rename ("Nombre del riddim", p.project().name, [] (Project& q, const std::string& s) { q.name = s; }); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target));
    }

    void paint (Graphics& g) override
    {
        g.addTransform (juce::AffineTransform::scale (zoom())); auto r = page(); g.setColour (Colour (0xff08090a)); g.fillRoundedRectangle (r, 8); g.setColour (kCream.withAlpha (0.35f)); g.drawRoundedRectangle (r.reduced (0.7f), 8, 1.2f); r.reduce (6, 6);
        g.setGradientFill (juce::ColourGradient (kLcd.brighter (0.12f), r.getCentreX(), r.getY(), kLcd.darker (0.22f), r.getCentreX(), r.getBottom(), false)); g.fillRoundedRectangle (r, 4);
        if (! p.powered()) { g.setColour (juce::Colours::black.withAlpha (0.75f)); g.fillRoundedRectangle (r, 4); return; }
        // pestanas
        static const char* const tabs[8] = { "RIDDIM", "SONIDO", "MODUL.", "EFECTOS", "PADS", "SAMPLER", "CANCION", "FM" };
        for (int i = 0; i < 8; ++i) { auto t = tab (i); const bool on = i == ed.page; if (on) { g.setColour (kInk); g.fillRoundedRectangle (t.reduced (1, 0), 2); } text (g, tabs[i], t, 11, on ? kLcd : kInk); }
        g.setColour (kInk); g.fillRect (12.0f, 27.0f, LW - 24, 1.2f);
        build();
        const auto& P = p.project(); const auto& c = p.patch();
        if (ed.page == 0)
        {
            text (g, "RIDDIM: " + String (P.name), { 14, 31, 432, 26 }, 22, kInk, Justification::centredLeft); text (g, P.style, { 14, 55, 432, 16 }, 13, kInk, Justification::centredLeft, false);
            // posicion, canal y medidores
            const int t = (int) p.tick(); g.setFont (mono (17)); g.setColour (kInk);
            g.drawText (p.counting() ? String ("CUENTA...") : String (t / kTicksBar + 1).paddedLeft ('0', 3) + "." + String (t % kTicksBar / kPpq + 1) + "." + String (t % kPpq).paddedLeft ('0', 2), 14, 186, 130, 22, Justification::centredLeft);
            text (g, "CH " + String (p.selected() + 1).paddedLeft ('0', 2) + "  " + String (c.name) + "  [" + engineName (c) + "]", { 150, 186, 296, 22 }, 14, kInk, Justification::centredLeft);
            for (int i = 0; i < 16; ++i)
            {
                const float x = 16 + (float) i * 27, db = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (p.meter (i), -48.0f) + 48) / 48); const int n = (int) (db * 10);
                for (int k = 0; k < 10; ++k) { g.setColour (kInk.withAlpha (k < n ? 0.95f : 0.13f)); g.fillRect (x, 252 - (float) k * 4.2f, 22.0f, 3.2f); }
                text (g, String (i + 1), { x, 256, 22, 11 }, 9.5f, kInk.withAlpha (P.ch[(size_t) i].mute ? 0.35f : 1.0f));
            }
        }
        else if (ed.page == 5) wave (g);
        else if (ed.page == 6) song (g);
        else text (g, "CH " + String (p.selected() + 1).paddedLeft ('0', 2) + "  " + String (c.name) + "   " + (ed.page == 7 ? "PROGRAMA " + String (c.fm.name) + "  -  OPERADOR " + String (ed.op + 1) : engineName (c)), { 14, 30, 432, 18 }, 13.5f, kInk, Justification::centredLeft);
        for (size_t i = 0; i < cells.size(); ++i)
        {
            const auto& q = cells[i]; const bool on = (int) i == cur; g.setColour (kInk.withAlpha (on ? 0.92f : q.lit ? 0.30f : 0.09f)); g.fillRoundedRectangle (q.r, 2.5f);
            const auto col = on ? kLcd.brighter (0.3f) : kInk;
            if (q.value.isEmpty()) { text (g, q.label, q.r.reduced (3, 0), 11.5f, col); continue; }
            text (g, q.label, q.r.withHeight (12).translated (0, 1).reduced (4, 0), 9.8f, col.withAlpha (0.8f), Justification::centredLeft, false);
            text (g, on && typed.isNotEmpty() ? typed + "_" : q.value, q.r.withTrimmedTop (11).reduced (4, 0), 14, col, Justification::centredLeft);
        }
        // linea baja: lo ultimo que se toco, o ayuda
        const bool now = juce::Time::getMillisecondCounter() < ed.hintUntil; const String help = p.learning().isNotEmpty() ? "APRENDIENDO MIDI: mueve una perilla..." : now ? ed.hint : bottom();
        g.setColour (kInk); g.fillRect (12.0f, 270.0f, LW - 24, 1.0f); text (g, help, { 14, 271, 432, 17 }, 12, kInk, Justification::centredLeft, now);
        g.setColour (juce::Colours::white.withAlpha (0.07f)); juce::Path gl; gl.addQuadrilateral (12, 8, 200, 8, 120, 288, 12, 288); g.fillPath (gl);
    }

    void mouseDown (const juce::MouseEvent& ev) override
    {
        const auto e = at (ev); drag = -1; for (int i = 0; i < 8; ++i) if (tab (i).contains (e.position)) { ed.setPage (i); return; }
        if (! p.powered()) return; build(); typed = {};
        if (ed.page == 0 && e.position.y < 72) { ed.showBrowser (0); return; }
        if (ed.page == 5 && waveArea().contains (e.position) && ! p.take.data.empty()) { const float f = (e.position.x - waveArea().getX()) / waveArea().getWidth(); edge = std::abs (f - p.take.start) < std::abs (f - p.take.end) ? 1 : 2; mouseDrag (ev); return; }
        if (ed.page == 6) for (int i = 0; i < 12; ++i) if (songCell (i).contains (e.position)) { songMenu (scroll + i); return; }
        for (int i = 0; i < (int) cells.size(); ++i) if (cells[(size_t) i].r.contains (e.position)) { cur = i; drag = i; steps = 0; if (e.mods.isPopupMenu() && cells[(size_t) i].click) cells[(size_t) i].click(); }
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& ev) override
    {
        const auto e = at (ev); if (edge) { const float f = juce::jlimit (0.0f, 1.0f, (e.position.x - waveArea().getX()) / waveArea().getWidth()); if (edge == 1) p.take.start = juce::jmin (f, p.take.end - 0.002f); else p.take.end = juce::jmax (f, p.take.start + 0.002f); repaint(); return; }
        if (drag < 0 || drag >= (int) cells.size() || ! cells[(size_t) drag].turn) return;
        const int n = -e.getDistanceFromDragStartY() / 5 + e.getDistanceFromDragStartX() / 12; if (n != steps) { const auto f = cells[(size_t) drag].turn; const int d = n - steps; steps = n; f (d); build(); repaint(); }
    }
    void mouseUp (const juce::MouseEvent& e) override { if (edge) { edge = 0; return; } if (drag >= 0 && steps == 0 && ! e.mods.isPopupMenu() && drag < (int) cells.size()) if (const auto f = cells[(size_t) drag].click) f(); drag = -1; repaint(); }
    void mouseWheelMove (const juce::MouseEvent& ev, const juce::MouseWheelDetails& w) override
    {
        const auto e = at (ev); build(); for (int i = 0; i < (int) cells.size(); ++i) if (cells[(size_t) i].r.contains (e.position) && cells[(size_t) i].turn) { cur = i; const auto f = cells[(size_t) i].turn; f (w.deltaY > 0 ? 1 : -1); repaint(); return; }
        if (ed.page == 6) { scroll = juce::jlimit (0, juce::jmax (0, (int) p.project().song.size() - 11), scroll + (w.deltaY > 0 ? -4 : 4)); repaint(); }
    }

    juce::MouseEvent at (const juce::MouseEvent& e) const { return e.withNewPosition (e.position / zoom()); }

private:
    std::vector<Cell> cells; int cur = 0, drag = -1, steps = 0, edge = 0, scroll = 0; String typed;
    RectF tab (int i) const { const float w = ((float) getWidth() - 20) / 8; return { 10 + (float) i * w, 9, w, 17 }; }
    static String engineName (const Patch& c) { return c.engine == Engine::FM ? "FM " + String (c.fm.name) : c.engine == Engine::Analog ? String ("ANALOG CS") : soundTitle (c.source); }
    String bottom() const
    {
        static const char* const t[8] = { "Clic en el nombre: elegir riddim. Arrastra los valores o usa el DATA DIAL", "Fuentes del sonido del canal. Clic en SONIDO para elegir otro", "Filtro, LFO y envolventes del canal", "Insercion y EQ del canal, y efectos generales",
            "Como responde el pad de este canal", "Graba, recorta y trocea. Arrastra los bordes de la onda", "Clic en un paso: secuencia, repeticiones, insertar o quitar", "Clic en OP para cambiar de operador" }; return t[ed.page];
    }
    void setBars (int i, int n) { n = juce::jlimit (1, 64, n); if (p.project().pats[(size_t) i].bars != n) p.edit ([=] (Project& q) { q.pats[(size_t) i].bars = n; }, "bars"); }
    void rename (const String& title, const std::string& now, std::function<void (Project&, const std::string&)> f)
    {
        auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon); w->addTextEditor ("n", now); w->addButton ("Aceptar", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancelar", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<Lcd> (this), w, f] (int r) { if (r == 1 && safe) { const auto s = w->getTextEditorContents ("n").substring (0, 32).toStdString(); safe->p.edit ([&] (Project& q) { f (q, s); }); } }), true);
    }

    //---- celdas
    void par (const String& id, const String& name = {})
    {
        const auto v = p.get (id); const auto& c = p.patch();
        cells.push_back ({ name.isEmpty() ? nameOf (id, c) : name, valueOf (id, v, c), [this, id] (int n) { change (id, p.get (id) + (float) n * 0.01f); }, [this, id] (double x) { change (id, (float) x / 100); }, {}, 1, false, {} });
    }
    void choice (const String& name, const String& v, int now, int count, std::function<void (Project&, int)> f, std::function<void()> click = {}, int span = 1)
    {
        auto put = [this, f, count] (int x) { x = (x % count + count) % count; p.edit ([&] (Project& q) { f (q, x); }, "celda"); };
        cells.push_back ({ name, v, [put, now] (int n) { put (now + n); }, {}, click ? click : std::function<void()> ([put, now] { put (now + 1); }), span, false, {} });
    }
    void number (const String& name, const String& v, int now, int lo, int hi, std::function<void (int)> f, std::function<void()> click = {})
    { cells.push_back ({ name, v, [=] (int n) { f (juce::jlimit (lo, hi, now + n)); }, [=] (double x) { f (juce::jlimit (lo, hi, (int) std::lround (x))); }, click, 1, false, {} }); }
    void action (const String& name, std::function<void()> f, bool lit = false, int span = 1) { cells.push_back ({ name, {}, {}, {}, std::move (f), span, lit, {} }); }
    void patchNumber (const String& name, const String& v, int now, int lo, int hi, std::function<void (Patch&, int)> f) { const int c = p.selected(); number (name, v, now, lo, hi, [this, c, f] (int x) { p.edit ([&] (Project& q) { f (q.ch[(size_t) c], x); }, "celda"); }); }
    void place (float y, float h, int columns = 4, size_t from = 0)
    {
        const float w = ((float) getWidth() - 26) / (float) columns; int col = 0; float yy = y;
        for (size_t i = from; i < cells.size(); ++i) { auto& c = cells[i]; if (col + c.span > columns) { col = 0; yy += h + 3; } c.r = { 13 + (float) col * w, yy, w * (float) c.span - 3, h }; col += c.span; }
    }
    void build()
    {
        cells.clear(); const auto& P = p.project(); const auto& c = p.patch(); const int ch = p.selected(), pt = p.editPattern();
        switch (ed.page)
        {
            case 0:
                cells.push_back ({ p.hostDriven() ? "TEMPO (LO LLEVA EL DAW)" : "TEMPO", String (P.bpm, 1) + " BPM", [this] (int n) { p.edit ([n] (Project& q) { q.bpm = juce::jlimit (40.0, 250.0, std::round (q.bpm * 10 + n * 5) / 10); }, "bpm"); }, [this] (double x) { p.edit ([x] (Project& q) { q.bpm = juce::jlimit (40.0, 250.0, x); }); }, {}, 1, false, {} });
                cells.push_back ({ "SWING", String (juce::roundToInt (nearestSwing (P.clock, P.swing))) + " %", [this] (int n) { p.setSwing (n); },
                    [this] (double x) { p.edit ([x] (Project& q) { q.swing = juce::jlimit (50.0f, 75.0f, (float) x); }); }, {}, 1, false, {} });
                choice ("SWING EN", P.swing8 ? "1/8" : "1/16", P.swing8, 2, [] (Project& q, int x) { q.swing8 = x != 0; });
                choice ("SECUENCIADOR", clocks()[(size_t) P.clock].name, P.clock, (int) clocks().size(), [] (Project& q, int x) { q.clock = x; });
                number ("SECUENCIA", String (pt + 1) + " " + String (P.pats[(size_t) pt].name), pt, 0, (int) P.pats.size() - 1, [this] (int x) { p.choosePattern (x); }, [this] { patternMenu (*this); });
                number ("COMPASES", String (P.pats[(size_t) pt].bars), P.pats[(size_t) pt].bars, 1, 64, [this, pt] (int x) { setBars (pt, x); });
                { const auto& v = clocks()[(size_t) P.clock].steps; const int at = (int) (std::find (v.begin(), v.end(), p.timingStep()) - v.begin()); number ("CORRECCION", kSteps[p.timingStep()], at, 0, (int) v.size() - 1, [this, v] (int x) { p.correctRiddim (v[(size_t) juce::jlimit (0, (int) v.size() - 1, x)]); }); }
                number ("CANAL", String (ch + 1), ch + 1, 1, 16, [this] (int x) { p.select (x - 1); });
                action ("NUEVO", [this] { p.newProject(); }); action ("< RIDDIM", [this] { p.loadRiddim ((p.riddimIndex() + (int) p.riddims.size() - 1) % (int) p.riddims.size()); }); action ("RIDDIM >", [this] { p.loadRiddim ((p.riddimIndex() + 1) % (int) p.riddims.size()); }); action ("CUANTIZAR CANAL", [this] { p.quantiseChannel(); });
                place (76, 32); break;
            case 1:
                choice ("MOTOR", c.engine == Engine::FM ? "FM" : c.engine == Engine::Analog ? "ANALOG" : "PCM", (int) c.engine, 3, [ch] (Project& q, int x) { auto& d = q.ch[(size_t) ch]; d.engine = (Engine) x; d.engineDefaults(); if (d.engine == Engine::Rompler && d.source.empty()) d.source = "M1/Piano 16"; if (d.engine != Engine::Rompler) d.oneShot = false; });
                if (c.engine == Engine::Rompler) { choice ("SONIDO", c.source.empty() ? String ("-") : soundTitle (c.source), 0, 1, [] (Project&, int) {}, [this] { ed.showBrowser (2); }, 2); choice ("CAPA 2", c.source2.empty() ? String ("-") : String (c.source2), 0, 1, [] (Project&, int) {}, [this] { layerMenu(); }); }
                else if (c.engine == Engine::FM) { choice ("PROGRAMA", c.fm.name, 0, 1, [] (Project&, int) {}, [this] { ed.showBrowser (3); }, 2); patchNumber ("TRANSPORTE", String (c.fm.transpose), c.fm.transpose, -24, 24, [] (Patch& d, int x) { d.fm.transpose = x; }); }
                else { choice ("PRESET", c.name, 0, 1, [] (Project&, int) {}, [this] { ed.showBrowser (1); }, 3); }
                for (int k : { (int) kX1, (int) kX2, (int) kX3, (int) kNoise, (int) kTune, (int) kFine, (int) kGlide, (int) kVelocity, (int) kDrive }) par ("k" + String (k));
                patchNumber ("DINAMICA", String (juce::roundToInt (c.touch * 100)), juce::roundToInt (c.touch * 100), 0, 100, [] (Patch& d, int x) { d.touch = (float) x / 100; });
                patchNumber ("EXPRESION", String (juce::roundToInt (c.human * 100)), juce::roundToInt (c.human * 100), 0, 100, [] (Patch& d, int x) { d.human = (float) x / 100; });
                choice ("VOCES", c.mono ? "MONO" : "POLI 8", c.mono, 2, [ch] (Project& q, int x) { q.ch[(size_t) ch].mono = x != 0; });
                choice ("SAMPLER COLOR", kColorNames[(int) c.color], (int) c.color, kNumColors, [ch] (Project& q, int x) { q.ch[(size_t) ch].color = (Color) x; }); par ("clock");
                par ("volume"); par ("pan"); choice ("NOMBRE", c.name, 0, 1, [] (Project&, int) {}, [this, ch] { rename ("Nombre del canal", p.patch().name, [ch] (Project& q, const std::string& s) { q.ch[(size_t) ch].name = s; }); }, 2);
                place (52, 35); break;
            case 2:
                choice ("FILTRO", kFilterNames[(int) c.filter], (int) c.filter, kNumFilters, [ch] (Project& q, int x) { q.ch[(size_t) ch].filter = (Filter) x; });
                for (int k : { (int) kCutoff, (int) kReso, (int) kEnvAmt }) par ("k" + String (k)); for (int k = kFAttack; k <= kRelease; ++k) par ("k" + String (k));
                choice ("LFO ONDA", kLfoNames[(int) c.lfoWave], (int) c.lfoWave, 4, [ch] (Project& q, int x) { q.ch[(size_t) ch].lfoWave = (LfoWave) x; }); for (int k = kLfoRate; k <= kLfoAmp; ++k) par ("k" + String (k));
                place (52, 38); break;
            case 3:
                choice ("INSERCION CANAL", kInserts[c.insert], c.insert, 7, [ch] (Project& q, int x) { q.ch[(size_t) ch].insert = x; }); par ("insRate"); par ("insDepth"); par ("insMix");
                par ("eqLow", "EQ GRAVES"); par ("eqMid", "EQ MEDIOS"); par ("eqHigh", "EQ AGUDOS"); par ("delaySend"); par ("reverbSend");
                choice ("DELAY", kDivs[juce::jlimit (1, 8, P.fx.delayDiv)], P.fx.delayDiv - 1, 8, [] (Project& q, int x) { q.fx.delayDiv = x + 1; }); par ("fx.delayFeedback"); par ("fx.delayTone"); par ("fx.delayMix");
                choice ("REVERB", kReverbs[P.fx.reverb], P.fx.reverb, 5, [] (Project& q, int x) { q.fx.reverb = x; }); par ("fx.springDecay"); par ("fx.springTone"); par ("fx.springMix"); par ("fx.consoleHp"); par ("fx.drive"); par ("fx.limiter");
                choice ("SIRENA", kSirenWaves[P.fx.sirenWave & 3], P.fx.sirenWave, 4, [] (Project& q, int x) { q.fx.sirenWave = x; }); par ("fx.sirenLevel"); par ("fx.sirenDepth"); par ("fx.sirenRate");
                place (50, 33); break;
            case 4:
                choice ("MODO DEL PAD", c.oneShot ? "ONE SHOT" : "NOTE ON", c.oneShot, 2, [ch] (Project& q, int x) { q.ch[(size_t) ch].oneShot = x != 0; }, {}, 2);
                number ("NOTA DEL PAD", noteName (c.padNote), c.padNote, 0, 127, [this, ch] (int x) { p.setPadNote (ch, x); }); patchNumber ("GRUPO CHOKE", c.choke ? String (c.choke) : String ("-"), c.choke, 0, 8, [] (Patch& d, int x) { d.choke = x; });
                patchNumber ("SHIFT TIMING", c.shift == 0 ? String ("0") : c.shift < 0 ? "EARLIER " + String (-c.shift) : "LATER " + String (c.shift), c.shift, -11, 11, [] (Patch& d, int x) { d.shift = x; }); par ("k14"); par ("k11"); par ("clock");
                action ("16 LEVELS: FUERZA", [this] { p.levels = p.levels == KingstonProcessor::Levels::Velocity ? KingstonProcessor::Levels::Off : KingstonProcessor::Levels::Velocity; }, p.levels == KingstonProcessor::Levels::Velocity, 2);
                action ("16 LEVELS: TONO", [this] { p.levels = p.levels == KingstonProcessor::Levels::Pitch ? KingstonProcessor::Levels::Off : KingstonProcessor::Levels::Pitch; }, p.levels == KingstonProcessor::Levels::Pitch, 2);
                action ("COPIAR EL CANAL A...", [this] { copyMenu(); }, false, 2); action ("CARGAR ARCHIVO...", [this] { ed.loadDialog(); }, false, 2);
                place (56, 40); break;
            case 5:
            {
                using S = KingstonProcessor::SamplerState; const auto st = p.samplerState();
                action (st == S::Idle ? "GRABAR" : st == S::Armed ? "ESPERANDO..." : "PARAR " + String (p.samplerSeconds(), 1) + " s", [this, st] { if (st == S::Idle) p.samplerStart(); else p.samplerStop(); }, st != S::Idle);
                action (p.sampleFromOutput ? "DE: SALIDA" : "DE: ENTRADA", [this] { p.sampleFromOutput = ! p.sampleFromOutput; }); action ("ABRIR...", [this] { openTake(); }); action ("DEL CANAL", [this] { String m; p.takeFromChannel (m); ed.say (m); });
                using T = KingstonProcessor::TakeEdit; for (auto& [n, t] : { std::pair ("RECORTAR", T::Trim), { "NORMALIZAR", T::Normalise }, { "AL REVES", T::Reverse }, { "FUNDIDO", T::FadeOut } }) action (n, [this, t = t] { p.editTake (t); });
                action ("AL CANAL " + String (ch + 1), [this, ch] { String m; p.takeToChannel (ch, m); ed.say (m); }); action ("TROCEAR GOLPES", [this] { chop (0); }); action ("TROCEAR EN 8", [this] { chop (8); }); action ("TROCEAR EN 16", [this] { chop (16); });
                action ("ESCUCHAR", [this] { hear(); }); action ("GUARDAR WAV...", [this] { xstudio::chooseFile ("Guardar muestra", xstudio::bridgeFolder ("Kingston").getChildFile ("Muestras").getChildFile (p.take.name + ".wav"), "*.wav", juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::File& f) { f.getParentDirectory().createDirectory(); ed.say (p.saveTake (f.withFileExtension ("wav")) ? "Guardada: " + f.getFileName() : String ("No hay nada que guardar")); }); }); action ("MAS FUERTE", [this] { p.editTake (T::Louder); });
                place (138, 29); break;
            }
            case 6:
                action (p.songMode() ? "MODO CANCION: SI" : "MODO CANCION: NO", [this] { p.setSongMode (! p.songMode()); }, p.songMode()); action ("AGREGAR PASO", [this, pt] { p.edit ([pt] (Project& q) { q.song.push_back ({ pt, 1 }); }); }); action ("VACIAR", [this] { p.setSongMode (false); p.edit ([] (Project& q) { q.song.clear(); }); }); action ("EXPORTAR...", [this] { ed.exportMenu (*this); });
                place (236, 28); break;
            case 7:
            {
                const auto& v = c.fm; ed.op = juce::jlimit (0, v.ops - 1, ed.op); const int o = ed.op; const auto& q = v.op[(size_t) o]; auto f = [&] (const String& n, const String& t, int now, int lo, int hi, std::function<void (FmOp&, int)> s) { patchNumber (n, t, now, lo, hi, [o, s] (Patch& d, int x) { s (d.fm.op[(size_t) o], x); }); };
                number ("OP", String (o + 1), o + 1, 1, v.ops, [this] (int x) { ed.op = x - 1; ed.repaint(); }, [this, v] { ed.op = (ed.op + 1) % v.ops; });
                cells.push_back ({ q.fixed ? "FRECUENCIA" : "RATIO", q.fixed ? String (q.ratio, 1) + " Hz" : "x " + String (q.ratio, 2), [this, ch, o] (int n) { p.edit ([=] (Project& z) { auto& w = z.ch[(size_t) ch].fm.op[(size_t) o]; w.ratio = w.fixed ? juce::jlimit (1.0f, 9999.0f, w.ratio * std::pow (1.03f, (float) n)) : n > 0 ? (w.ratio < 1 ? 1.0f : juce::jmin (31.0f, std::floor (w.ratio) + (float) n)) : w.ratio <= 1 ? 0.5f : juce::jmax (1.0f, std::ceil (w.ratio) + (float) n); }, "ratio"); }, [this, ch, o] (double x) { p.edit ([=] (Project& z) { z.ch[(size_t) ch].fm.op[(size_t) o].ratio = juce::jlimit (0.1f, 9999.0f, (float) x); }); }, {}, 1, false, {} });
                f ("MODO", q.fixed ? "FIJO" : "RATIO", q.fixed, 0, 1, [] (FmOp& w, int x) { if (w.fixed != (x != 0)) { w.fixed = x != 0; w.ratio = x ? 440.0f : 1.0f; } }); f ("DESAFINA", String (juce::roundToInt (q.detune)) + " c", juce::roundToInt (q.detune), -50, 50, [] (FmOp& w, int x) { w.detune = (float) x; });
                f ("NIVEL", String (q.level), q.level, 0, 99, [] (FmOp& w, int x) { w.level = x; }); f ("VELOCIDAD", String (q.velSens), q.velSens, 0, 7, [] (FmOp& w, int x) { w.velSens = x; }); f ("ESCALA RATE", String (q.rateScale), q.rateScale, 0, 7, [] (FmOp& w, int x) { w.rateScale = x; });
                f ("ONDA (4 OP)", "W" + String (q.wave + 1), q.wave, 0, 7, [] (FmOp& w, int x) { w.wave = x; });
                for (int i = 0; i < 4; ++i) f ("RATE " + String (i + 1), String (q.rate[i]), q.rate[i], 0, 99, [i] (FmOp& w, int x) { w.rate[i] = x; }); for (int i = 0; i < 4; ++i) f ("LEVEL " + String (i + 1), String (q.env[i]), q.env[i], 0, 99, [i] (FmOp& w, int x) { w.env[i] = x; });
                patchNumber ("ALGORITMO", String (v.algorithm + 1), v.algorithm + 1, 1, v.ops == 6 ? 32 : 8, [] (Patch& d, int x) { d.fm.algorithm = x - 1; }); patchNumber ("FEEDBACK", String (v.feedback), v.feedback, 0, 7, [] (Patch& d, int x) { d.fm.feedback = x; }); patchNumber ("OPERADORES", String (v.ops), v.ops == 6, 0, 1, [] (Patch& d, int x) { d.fm.ops = x ? 6 : 4; d.fm.algorithm = juce::jmin (d.fm.algorithm, x ? 31 : 7); }); patchNumber ("TRANSPORTE", String (v.transpose), v.transpose, -24, 24, [] (Patch& d, int x) { d.fm.transpose = x; });
                place (52, 39); break;
            }
            default: break;
        }
        cur = juce::jlimit (0, juce::jmax (0, (int) cells.size() - 1), cur);
    }
    void layerMenu()
    {
        juce::PopupMenu m; const int c = p.selected(); m.addItem ("Sin segunda capa", [this, c] { p.edit ([c] (Project& q) { q.ch[(size_t) c].source2.clear(); q.ch[(size_t) c].k[kX2] = 0; }); }); std::map<String, juce::PopupMenu> sub;
        for (auto& n : p.soundNames()) sub[String (n).upToFirstOccurrenceOf ("/", false, false)].addItem (String (n).fromFirstOccurrenceOf ("/", false, false), [this, c, n] { p.edit ([=] (Project& q) { auto& d = q.ch[(size_t) c]; d.source2 = n; if (d.k[kX2] < 0.05f) d.k[kX2] = 0.6f; }); });
        for (auto& [n, s] : sub) m.addSubMenu (n, s); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }
    void copyMenu() { juce::PopupMenu m; const int c = p.selected(); for (int i = 0; i < 16; ++i) if (i != c) m.addItem ("Canal " + String (i + 1) + "  " + String (p.project().ch[(size_t) i].name), [this, c, i] { p.edit ([=] (Project& q) { q.ch[(size_t) i] = q.ch[(size_t) c]; }); }); m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)); }

    //---- sampler
    static RectF waveArea() { return { 14, 50, 432, 82 }; }
    void wave (Graphics& g)
    {
        const auto& t = p.take; auto r = waveArea(); text (g, t.data.empty() ? String ("SAMPLER  -  sin muestra") : t.name + "   " + String ((double) t.data.size() / t.rate, 2) + " s   " + String (juce::roundToInt (t.rate)) + " Hz", { 14, 30, 330, 18 }, 13.5f, kInk, Justification::centredLeft);
        const float lv = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (p.samplerLevel(), -48.0f) + 48) / 48); g.setColour (kInk.withAlpha (0.2f)); g.fillRect (350.0f, 35.0f, 96.0f, 8.0f); g.setColour (kInk); g.fillRect (350.0f, 35.0f, 96 * lv, 8.0f);
        g.setColour (kInk.withAlpha (0.10f)); g.fillRect (r); if (t.data.empty()) { text (g, "GRABAR espera a que entre sonido y empieza sola. ABRIR carga WAV, MP3, AIFF o FLAC.", r.reduced (10), 12, kInk, Justification::centred, false); return; }
        g.setColour (kInk); const auto n = t.data.size(); for (int x = 0; x < (int) r.getWidth(); ++x) { const size_t a = n * (size_t) x / (size_t) r.getWidth(), b = juce::jmax (a + 1, n * (size_t) (x + 1) / (size_t) r.getWidth()), st = juce::jmax ((size_t) 1, (b - a) / 40); float lo = 0, hi = 0; for (size_t i = a; i < b; i += st) { lo = juce::jmin (lo, t.data[i]); hi = juce::jmax (hi, t.data[i]); } g.fillRect (r.getX() + (float) x, r.getCentreY() - hi * 40, 1.0f, juce::jmax (1.0f, (hi - lo) * 40)); }
        g.setColour (kInk.withAlpha (0.35f)); g.fillRect (r.withWidth (r.getWidth() * t.start)); g.fillRect (r.withLeft (r.getX() + r.getWidth() * t.end)); g.setColour (kRed.darker (0.3f)); g.fillRect (r.getX() + r.getWidth() * t.start - 1, r.getY(), 2.5f, r.getHeight()); g.fillRect (r.getX() + r.getWidth() * t.end - 1.5f, r.getY(), 2.5f, r.getHeight());
    }
    void chop (int n) { String m; p.chopTake (n, m); ed.say (m); }
    void hear() { if (p.take.data.empty()) return; const auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("kingston_escucha.wav"); if (p.saveTake (f)) p.preview (f); }
    void openTake()
    {
        xstudio::chooseFile ("Abrir muestra", p.libraryFolder(), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg;*.snd", juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<Lcd> (this)] (const juce::File& f)
        { if (! safe) return; auto& q = safe->p; String m; if (q.loadFile (f, q.selected(), m)) { String x; q.takeFromChannel (x); } safe->ed.say (m); });
    }

    //---- cancion
    RectF songCell (int i) const { return { 13 + (float) (i % 4) * 108.5f, 52 + (float) (i / 4) * 60, 105, 56 }; }
    void song (Graphics& g)
    {
        const auto& P = p.project(); text (g, "CANCION: " + String ((int) P.song.size()) + " pasos" + (P.song.size() > 12 ? "  (rueda del raton para ver mas)" : ""), { 14, 30, 432, 18 }, 13.5f, kInk, Justification::centredLeft); const int now = p.playing() ? p.songStep() : -1;
        for (int i = 0; i < 12; ++i)
        {
            auto r = songCell (i); const int k = scroll + i; if (k > (int) P.song.size()) break; const bool on = k == now; g.setColour (kInk.withAlpha (on ? 0.92f : 0.09f)); g.fillRoundedRectangle (r, 3); const auto c = on ? kLcd.brighter (0.3f) : kInk;
            if (k == (int) P.song.size()) { text (g, "+", r, 24, c); continue; } const auto& s = P.song[(size_t) k];
            text (g, "PASO " + String (k + 1), r.withHeight (15).reduced (5, 0), 10, c.withAlpha (0.8f), Justification::centredLeft, false); text (g, String (s.pattern + 1) + " " + String (P.pats[(size_t) juce::jlimit (0, (int) P.pats.size() - 1, s.pattern)].name), r.withTrimmedTop (14).withHeight (22).reduced (5, 0), 14, c, Justification::centredLeft); text (g, "x " + String (s.repeats), r.withTrimmedTop (35).reduced (5, 0), 13, c, Justification::centredLeft);
        }
    }
    void songMenu (int k)
    {
        const auto& P = p.project(); if (k > (int) P.song.size()) return; const bool fresh = k == (int) P.song.size(); juce::PopupMenu m, ins;
        for (int i = 0; i < (int) P.pats.size(); ++i) { const String n = String (i + 1) + " " + String (P.pats[(size_t) i].name); m.addItem ((fresh ? "Agregar " : "Secuencia ") + n, true, ! fresh && P.song[(size_t) k].pattern == i, [this, k, i, fresh] { p.edit ([=] (Project& q) { if (fresh) q.song.push_back ({ i, 1 }); else q.song[(size_t) k].pattern = i; }); }); ins.addItem (n, [this, k, i] { p.edit ([=] (Project& q) { q.song.insert (q.song.begin() + k, { i, 1 }); }); }); }
        if (! fresh) { juce::PopupMenu r; for (int n : { 1, 2, 3, 4, 6, 8, 12, 16 }) r.addItem ("x " + String (n), true, P.song[(size_t) k].repeats == n, [this, k, n] { p.edit ([=] (Project& q) { q.song[(size_t) k].repeats = n; }); }); m.addSeparator(); m.addSubMenu ("Repeticiones", r); m.addSubMenu ("Insertar antes", ins); m.addItem ("Quitar el paso", [this, k] { p.edit ([=] (Project& q) { q.song.erase (q.song.begin() + k); }); }); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (songCell (juce::jlimit (0, 11, k - scroll)).toNearestInt())));
    }
};
