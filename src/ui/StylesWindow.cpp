#include "ui/StylesWindow.h"
#include "ui/CreateView.h"
#include "seq/MusicTools.h"

namespace syntri
{
using namespace juce;
using namespace seq;

StylesWindow::StylesWindow (SequencerEngine& e, CreateView& o) : engine (e), owner (o)
{
    families = genreFamilies();
    familyModel.w = this;
    styleModel.w = this;
    familyList.setModel (&familyModel);
    styleList.setModel (&styleModel);
    for (auto* l : { &familyList, &styleList })
    {
        l->setRowHeight (24);
        l->setColour (ListBox::backgroundColourId, Colour (0xff10141a));
        l->setColour (ListBox::outlineColourId, theme::bevelDark);
        l->setOutlineThickness (1);
        addAndMakeVisible (*l);
    }
    search.setTextToShowWhenEmpty ("Buscar estilo (salsa, dembow, reggae, rock...)", theme::textDim);
    search.onTextChange = [this] { refilter(); };
    addAndMakeVisible (search);

    for (auto* t : { &drums, &instruments, &song, &replaceSong, &tempo })
    {
        t->setToggleState (true, dontSendNotification);
        t->setColour (ToggleButton::textColourId, theme::text);
        addAndMakeVisible (*t);
    }
    song.onClick = [this] { replaceSong.setEnabled (song.getToggleState()); };
    for (int b = 0; b < 4; ++b) bank.addItem ("Kit en el BANCO " + String::charToString ((juce_wchar) ('A' + b)), b + 1);
    bank.setSelectedId (1, dontSendNotification);
    addAndMakeVisible (bank);
    transpose.setSliderStyle (Slider::IncDecButtons);
    transpose.setRange (-6, 6, 1);
    transpose.setValue (0, dontSendNotification);
    transpose.setTextValueSuffix (" st");
    transpose.setTextBoxStyle (Slider::TextBoxLeft, false, 60, 24);
    transpose.onValueChange = [this] { selectStyle (current); };
    addAndMakeVisible (transpose);

    createBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    listenBtn.setColour (TextButton::buttonColourId, Colour (0xff23506e));
    randomBtn.setColour (TextButton::buttonColourId, Colour (0xff6a3a14));
    createBtn.onClick = [this] { apply (false); };
    listenBtn.onClick = [this] { apply (true); };
    randomBtn.onClick = [this] {
        const auto& all = genreStyles();
        if (all.empty()) return;
        const int pick = Random::getSystemRandom().nextInt ((int) all.size());
        search.clear();
        family = jmax (0, families.indexOf (all[(size_t) pick].family));
        familyList.selectRow (family, true, true);
        refilter();
        for (size_t i = 0; i < visible.size(); ++i)
            if (visible[i] == pick) { styleList.selectRow ((int) i); styleList.scrollToEnsureRowIsOnscreen ((int) i); }
    };
    for (auto* b : { &createBtn, &listenBtn, &randomBtn }) addAndMakeVisible (*b);

    info.setJustificationType (Justification::topLeft);
    info.setColour (Label::textColourId, theme::text);
    info.setFont (theme::uiFont (13.0f));
    addAndMakeVisible (info);

    familyList.selectRow (0);
    refilter();
    setSize (980, 600);
}

void StylesWindow::refilter()
{
    visible.clear();
    const auto& all = genreStyles();
    const auto q = search.getText().trim();
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& s = all[i];
        if (q.isNotEmpty())
        {
            if (s.name.containsIgnoreCase (q) || s.family.containsIgnoreCase (q) || s.hint.containsIgnoreCase (q))
                visible.push_back ((int) i);
        }
        else if (isPositiveAndBelow (family, families.size()) && s.family == families[family])
            visible.push_back ((int) i);
    }
    styleList.updateContent();
    styleList.repaint();
    if (! visible.empty()) styleList.selectRow (0);
    else selectStyle (-1);
}

void StylesWindow::selectStyle (int index)
{
    current = index;
    const auto& all = genreStyles();
    if (! isPositiveAndBelow (index, (int) all.size()))
    {
        info.setText ("Elige un estilo de la lista.", dontSendNotification);
        createBtn.setEnabled (false);
        listenBtn.setEnabled (false);
        return;
    }
    createBtn.setEnabled (true);
    listenBtn.setEnabled (true);
    const auto& s = all[(size_t) index];
    const auto names = noteNames();
    const int key = ((s.key + (int) transpose.getValue()) % 12 + 12) % 12;
    String parts;
    for (auto& p : s.parts) parts << (parts.isEmpty() ? "" : ", ") << p.name;
    String t;
    t << s.name << "\n\n"
      << s.hint << "\n\n"
      << "Tempo: " << String (s.bpm, 0) << " BPM" << (s.swing > 52 ? "   Swing: " + String (s.swing) + " %" : String())
      << "     Tono: " << names[key] << "\n"
      << "Bateria: " << (s.drums.empty() ? String ("(sin bateria)") : String ((int) s.drums.size()) + " sonidos") << "\n"
      << "Instrumentos: " << (parts.isEmpty() ? String ("-") : parts) << "\n"
      << "Acordes: " << (s.chords.isEmpty() ? String ("-") : s.chords) << "\n"
      << "Cancion: " << (s.structure.isEmpty() ? String ("-") : s.structure) << "\n"
      << "Efectos: cada canal con su cadena (EQ, compresor, reverb, delay...)"
      << (s.masterFx.isNotEmpty() ? " y la salida maestra" : "") << "\n\n"
      << "Es un punto de partida \"al estilo de\" el genero, escrito en el programa: no copia grabaciones, melodias ni letras.";
    info.setText (t, dontSendNotification);
}

int StylesWindow::apply (bool thenPlay)
{
    const auto& all = genreStyles();
    if (! isPositiveAndBelow (current, (int) all.size())) return 0;
    if (! drums.getToggleState() && ! instruments.getToggleState()) { owner.notify ("ELIGE BATERIA O INSTRUMENTOS"); return 0; }
    const auto& st = all[(size_t) current];
    GenreApplyOptions o;
    o.bank = bank.getSelectedId() - 1;
    o.drums = drums.getToggleState();
    o.instruments = instruments.getToggleState();
    o.song = song.getToggleState();
    o.replaceSong = replaceSong.getToggleState();
    o.setTempo = tempo.getToggleState();
    o.transpose = (int) transpose.getValue();
    if (owner.onStop) owner.onStop();
    const auto r = applyGenreStyle (engine, st, o);
    if (! r.ok)
    {
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Estilos", r.error.isNotEmpty() ? r.error : String ("No se pudo crear el estilo."), {}, this);
        return 0;
    }
    if (owner.onApplyStyleFx) owner.onApplyStyleFx (r.fx);
    engine.commit();
    owner.setSongMode (o.song);
    owner.edited();
    owner.refreshAll();
    owner.notify ("ESTILO: " + st.name.toUpperCase());
    if (thenPlay && owner.onPlayStart) owner.onPlayStart();
    return (int) r.channels.size();
}

void StylesWindow::paint (Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (12.0f, true));
    g.drawText ("GENERO", 12, 40, 200, 18, Justification::centredLeft);
    g.drawText ("ESTILO", 232, 40, 260, 18, Justification::centredLeft);
}

void StylesWindow::resized()
{
    auto r = getLocalBounds().reduced (12);
    search.setBounds (r.removeFromTop (26).withWidth (480));
    r.removeFromTop (24);
    familyList.setBounds (r.getX(), r.getY(), 210, r.getHeight());
    styleList.setBounds (r.getX() + 220, r.getY(), 270, r.getHeight());
    auto right = r.withTrimmedLeft (502);
    auto bottom = right.removeFromBottom (36);
    randomBtn.setBounds (bottom.removeFromLeft (130));
    bottom.removeFromLeft (8);
    listenBtn.setBounds (bottom.removeFromRight (170));
    bottom.removeFromRight (8);
    createBtn.setBounds (bottom.removeFromRight (130));
    right.removeFromBottom (8);
    auto opts = right.removeFromBottom (92);
    auto row1 = opts.removeFromTop (28);
    drums.setBounds (row1.removeFromLeft (90));
    instruments.setBounds (row1.removeFromLeft (120));
    tempo.setBounds (row1.removeFromLeft (150));
    opts.removeFromTop (4);
    auto row2 = opts.removeFromTop (28);
    song.setBounds (row2.removeFromLeft (190));
    replaceSong.setBounds (row2.removeFromLeft (190));
    opts.removeFromTop (4);
    auto row3 = opts.removeFromTop (28);
    bank.setBounds (row3.removeFromLeft (190));
    row3.removeFromLeft (10);
    transpose.setBounds (row3.removeFromLeft (150));
    info.setBounds (right);
}

void StylesWindow::FamilyModel::paintListBoxItem (int row, Graphics& g, int width, int height, bool sel)
{
    if (sel) g.fillAll (theme::waveBg.interpolatedWith (theme::wave, 0.22f));
    int n = 0;
    for (auto& s : genreStyles()) if (s.family == w->families[row]) ++n;
    g.setColour (sel ? theme::wave : theme::text);
    g.setFont (theme::uiFont (13.0f, sel));
    g.drawText (w->families[row], 8, 0, width - 44, height, Justification::centredLeft, true);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (11.0f));
    g.drawText (String (n), width - 36, 0, 30, height, Justification::centredRight);
}

void StylesWindow::StyleModel::paintListBoxItem (int row, Graphics& g, int width, int height, bool sel)
{
    if (! isPositiveAndBelow (row, (int) w->visible.size())) return;
    const auto& s = genreStyles()[(size_t) w->visible[(size_t) row]];
    if (sel) g.fillAll (theme::waveBg.interpolatedWith (theme::wave, 0.22f));
    g.setColour (sel ? theme::wave : theme::text);
    g.setFont (theme::uiFont (13.0f, sel));
    g.drawText (s.name, 8, 0, width - 60, height, Justification::centredLeft, true);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (11.0f));
    g.drawText (String (s.bpm, 0), width - 50, 0, 44, height, Justification::centredRight);
}

void StylesWindow::StyleModel::selectedRowsChanged (int row)
{
    w->selectStyle (isPositiveAndBelow (row, (int) w->visible.size()) ? w->visible[(size_t) row] : -1);
}
}
