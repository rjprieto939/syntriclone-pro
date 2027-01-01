// Explorador: riddims, presets, sonidos PCM, programas FM y la biblioteca del usuario. (se incluye desde KingstonEditor.cpp)
#pragma once

class KingstonEditor::Browser final : public juce::Component, private juce::ListBoxModel, private juce::TextEditor::Listener
{
public:
    Browser (KingstonEditor& e, int c) : ed (e), p (e.proc), cat (c)
    {
        groupModel.owner = this; list.setModel (this); list.setRowHeight (25); list.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff101213)); addAndMakeVisible (list);
        groups.setModel (&groupModel); groups.setRowHeight (25); groups.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff17191b)); addAndMakeVisible (groups);
        search.setTextToShowWhenEmpty ("Buscar...", kDim); search.setFont (font (15, false)); search.addListener (this); addAndMakeVisible (search);
        static const char* const t[5] = { "RIDDIMS", "PRESETS", "MAQUINAS", "FM", "MI BIBLIOTECA" };
        for (int i = 0; i < 5; ++i) { tabs[i].setButtonText (t[i]); tabs[i].onClick = [this, i] { cat = i; group = 0; search.clear(); start(); }; addAndMakeVisible (tabs[i]); }
        close.setButtonText ("CERRAR"); close.onClick = [this] { auto* q = &ed; juce::MessageManager::callAsync ([s = juce::Component::SafePointer<KingstonEditor> (q)] { if (s) s->browser.reset(); }); }; addAndMakeVisible (close);
        up.setButtonText ("SUBIR"); up.onClick = [this] { folder = folder.getParentDirectory(); fill(); }; addChildComponent (up);
        use.onClick = [this] { load (list.getSelectedRow()); }; addAndMakeVisible (use);
        for (auto* b : { &close, &up, &use }) b->setWantsKeyboardFocus (false); folder = p.libraryFolder();
    }
    int category() const { return cat; }
    void sync() { if (cat == 2 && shownPresets != (int) p.romPresets.size()) start(); }      // al terminar de leer tus carpetas entran las maquinas que faltaban
    void start()
    {
        names.clear(); const auto keep = group < 0 || shownPresets < 0 ? String() : chosen; shownPresets = (int) p.romPresets.size();
        if (cat == 0) { names = { "Todos", "Grabaciones", "Maquinas emuladas" }; if (! kits::all().empty()) { names.add ("KITS: solo sonidos"); names.add ("Con tus kits (elegidos)"); for (const auto& k : kits::names()) names.add ("Con " + k); } }
        else if (cat == 1) { names = { "Todos" }; for (auto& q : p.presets) names.addIfNotAlreadyThere (q.category); }
        else if (cat == 2) { for (auto& r : p.romPresets) names.addIfNotAlreadyThere (String (r.machine)); machinesCount = names.size(); names.add ("ONDAS: todas"); for (auto& n : p.soundNames()) names.addIfNotAlreadyThere ("Ondas " + String (n).upToFirstOccurrenceOf ("/", false, false)); }
        else if (cat == 3) { names = { "De fabrica" }; for (auto& b : p.fmBanks) names.add (b.first); }
        else names = { "Carpeta" };
        for (int i = 0; i < 5; ++i) tabs[i].setColour (juce::TextButton::buttonColourId, i == cat ? juce::Colour (0xff1f6b65) : juce::Colour (0xff2c2e31));
        up.setVisible (cat == 4); if (const int k = names.indexOf (keep); keep.isNotEmpty() && k >= 0) group = k; groups.updateContent(); groups.selectRow (juce::jmin (group, names.size() - 1)); fill();
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat(); g.setColour (juce::Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r, 8); r.reduce (3, 3); g.setColour (juce::Colour (0xff26282a)); g.fillRoundedRectangle (r, 7); g.setColour (kLcd); g.drawRoundedRectangle (r, 7, 2);
        static const char* const help[5] = { "Un clic lo carga y sigue sonando si estabas tocando", "Un clic lo pone en el canal y lo hace sonar", "Un clic pone ese sonido en el canal, con sus mandos", "Un clic pone el programa en el canal", "Un clic escucha, doble clic carga en el canal" };
        text (g, cat == 4 ? folder.getFullPathName() : "Canal " + String (p.selected() + 1) + ": " + String (p.patch().name) + "   -   " + help[cat], { 14, (float) getHeight() - 36, (float) getWidth() - 220, 24 }, 13, kCream, Justification::centredLeft, false);
    }
    void resized() override
    {
        for (int i = 0; i < 5; ++i) tabs[i].setBounds (12 + i * 128, 12, 124, 30); search.setBounds (658, 12, 128, 30); close.setBounds (792, 12, 80, 30);
        groups.setBounds (12, 50, 190, getHeight() - 94); list.setBounds (208, 50, getWidth() - 220, getHeight() - 94); use.setBounds (getWidth() - 196, getHeight() - 38, 184, 28); up.setBounds (12, getHeight() - 78, 190, 28);
    }

private:
    struct Row { String title, detail; int index = 0; juce::File file; bool folder = false; };
    struct Groups final : public juce::ListBoxModel
    {
        Browser* owner = nullptr; int getNumRows() override { return owner->names.size(); }
        void paintListBoxItem (int i, Graphics& g, int w, int h, bool s) override { if (s) g.fillAll (juce::Colour (0xff1f6b65)); text (g, owner->names[i], RectF (8, 0, (float) w - 12, (float) h), 13, kCream, Justification::centredLeft); }
        void listBoxItemClicked (int i, const juce::MouseEvent&) override { owner->group = i; owner->chosen = owner->names[i]; owner->fill(); }
    } groupModel;
    void fill()
    {
        rows.clear(); const auto q = search.getText().trim(); const auto g = names[group]; auto ok = [&] (const String& s) { return q.isEmpty() || s.containsIgnoreCase (q); };
        if (cat == 0 && group == 3) { const auto& v = kits::all(); for (int i = 0; i < (int) v.size(); ++i) if (ok (String (v[(size_t) i].name) + v[(size_t) i].about)) rows.push_back ({ "Kit " + String (v[(size_t) i].name), v[(size_t) i].about, kOnlyKit + i, {}, false }); }
        else if (cat == 0 && group > 3) { int n = 0; for (int i = 0; i < (int) p.riddims.size(); ++i) { auto& r = p.riddims[(size_t) i]; if (r.machines >= 0) continue; const int k = group == 4 ? kits::recommended (n) : group - 5; ++n; if (k >= 0 && ok (r.name + r.style)) rows.push_back ({ r.name, "Kit " + kits::names()[k] + "   " + String (r.bpm, 0) + " BPM", kWithKit + k * 1000 + i, {}, false }); } }
        else if (cat == 0) for (int i = 0; i < (int) p.riddims.size(); ++i) { auto& r = p.riddims[(size_t) i]; if (ok (r.name + r.style) && (group <= 0 || (group == 2) == (r.machines >= 0))) rows.push_back ({ r.name, r.style + "   " + String (r.bpm, 0) + " BPM", i, {}, false }); }
        if (cat == 1) for (int i = 0; i < (int) p.presets.size(); ++i) { auto& r = p.presets[(size_t) i]; if ((group == 0 || r.category == g) && ok (r.category + r.patch.name)) rows.push_back ({ r.patch.name, r.category, i, {}, false }); }
        if (cat == 2 && group < machinesCount) { for (int i = 0; i < (int) p.romPresets.size(); ++i) { const auto& r = p.romPresets[(size_t) i]; if (q.isNotEmpty() ? (r.machine + " " + r.patch.name).size() && String (r.machine + " " + r.patch.name).containsIgnoreCase (q) : String (r.machine) == g) rows.push_back ({ r.patch.name, r.machine + (r.patch.source.rfind ("MODELO", 0) == 0 ? "   (onda modelada)" : ""), i, {}, false }); } }
        else if (cat == 2) { sounds = p.soundNames(); const auto m = group == machinesCount ? String() : g.fromFirstOccurrenceOf (" ", false, false) + "/"; for (int i = 0; i < (int) sounds.size(); ++i) { const String n (sounds[(size_t) i]); if (n.startsWith (m) && ok (n)) rows.push_back ({ n.fromFirstOccurrenceOf ("/", false, false), n.upToFirstOccurrenceOf ("/", false, false), i, {}, false }); } }
        if (cat == 3) { const auto& v = group <= 0 || group > (int) p.fmBanks.size() ? fmFactory() : p.fmBanks[(size_t) group - 1].second; for (int i = 0; i < (int) v.size(); ++i) if (ok (v[(size_t) i].name)) rows.push_back ({ v[(size_t) i].name, String (v[(size_t) i].ops) + " operadores, algoritmo " + String (v[(size_t) i].algorithm + 1), i, {}, false }); }
        if (cat == 4)
        {
            const bool deep = q.length() > 1; int n = 0;
            for (const auto& e : juce::RangedDirectoryIterator (folder, deep, "*", juce::File::findFilesAndDirectories | juce::File::ignoreHiddenFiles))
            { if (++n > 20000 || rows.size() > 3000) break; const auto f = e.getFile(); const bool d = e.isDirectory(); if (! ok (f.getFileName()) || (! d && ! KingstonProcessor::isAudio (f) && ! f.hasFileExtension ("snd;syx;mid;json"))) continue; rows.push_back ({ f.getFileName(), d ? String ("carpeta") : juce::File::descriptionOfSizeInBytes (e.getFileSize()), 0, f, d }); }
            std::sort (rows.begin(), rows.end(), [] (const Row& a, const Row& b) { return a.folder != b.folder ? a.folder : a.title.compareNatural (b.title) < 0; });
        }
        use.setButtonText (cat == 0 ? group == 3 ? "CARGAR KIT" : "CARGAR RIDDIM" : "CARGAR EN CANAL " + String (p.selected() + 1)); list.updateContent(); list.deselectAllRows(); list.scrollToEnsureRowIsOnscreen (0); list.repaint(); repaint();
    }
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int i, Graphics& g, int w, int h, bool s) override
    {
        if (! juce::isPositiveAndBelow (i, (int) rows.size())) return; const auto& r = rows[(size_t) i]; const bool now = cat == 0 && r.index == p.riddimIndex();
        if (s || now) g.fillAll (s ? juce::Colour (0xff1f6b65) : juce::Colour (0xff3b3018)); else if (i % 2) g.fillAll (juce::Colour (0xff16181a));
        text (g, (r.folder ? "> " : "") + r.title, RectF (10, 0, (float) w * 0.5f, (float) h), 14, now ? kAmber : kCream, Justification::centredLeft); text (g, r.detail, RectF ((float) w * 0.5f, 0, (float) w * 0.5f - 12, (float) h), 12.5f, kDim, Justification::centredRight, false);
    }
    void listBoxItemClicked (int i, const juce::MouseEvent&) override { if (! juce::isPositiveAndBelow (i, (int) rows.size())) return; if (cat != 4) { load (i); return; } auto& r = rows[(size_t) i]; if (! r.folder) p.preview (r.file); }
    void listBoxItemDoubleClicked (int i, const juce::MouseEvent&) override { if (cat == 4) load (i); }
    void returnKeyPressed (int i) override { load (i); }
    void textEditorTextChanged (juce::TextEditor&) override { fill(); }
    void load (int i)
    {
        if (! juce::isPositiveAndBelow (i, (int) rows.size())) return; const auto r = rows[(size_t) i]; const int c = p.selected();
        if (cat == 0) { if (r.index >= kOnlyKit) p.loadKit (r.index - kOnlyKit); else if (r.index >= kWithKit) p.loadRiddimKit ((r.index - kWithKit) % 1000, (r.index - kWithKit) / 1000); else p.loadRiddim (r.index); }
        else if (cat == 1) p.loadPreset (p.presets[(size_t) r.index].patch, c);
        else if (cat == 2 && group < machinesCount) p.loadPreset (p.romPresets[(size_t) r.index].patch, c);
        else if (cat == 2) { const auto n = sounds[(size_t) r.index]; p.edit ([&] (Project& q) { auto& d = q.ch[(size_t) c]; if (d.engine != Engine::Rompler) { d.engine = Engine::Rompler; d.engineDefaults(); } d.source = n; d.rom.clear(); d.name = r.title.substring (0, 24).toStdString(); }); }
        else if (cat == 3) { const auto v = group <= 0 || group > (int) p.fmBanks.size() ? fmFactory()[(size_t) r.index] : p.fmBanks[(size_t) group - 1].second[(size_t) r.index]; p.edit ([&] (Project& q) { auto& d = q.ch[(size_t) c]; if (d.engine != Engine::FM) { d.engine = Engine::FM; d.engineDefaults(); d.oneShot = false; d.k[kSustain] = 1; d.k[kRelease] = 0.25f; } d.fm = v; d.name = v.name; }); }
        else if (r.folder) { folder = r.file; p.setLibraryFolder (folder); search.clear(); fill(); return; }
        else { String m; p.loadFile (r.file, c, m); ed.say (m); }
        if (cat >= 1 && cat <= 3 && ! p.playing()) { const int n = p.patch().padNote; p.keyDown (n, 0.8f); juce::Timer::callAfterDelay (350, [s = juce::Component::SafePointer<KingstonEditor> (&ed), n] { if (s) s->proc.keyUp (n); }); }
        list.repaint(); repaint();
    }
    static constexpr int kWithKit = 100000, kOnlyKit = 900000;
    KingstonEditor& ed; KingstonProcessor& p; int cat, group = 0, machinesCount = 0, shownPresets = -1; String chosen; juce::ListBox list, groups; juce::TextEditor search; juce::TextButton tabs[5], close, up, use; juce::StringArray names; std::vector<Row> rows; std::vector<std::string> sounds; juce::File folder;
};
