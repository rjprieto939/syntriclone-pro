#include "ui/PlaylistView.h"
#include "seq/SampleChannel.h"
#include "ui/InAppWindow.h"
#include "ui/CreateView.h"
#include "seq/NativeSynths.h"
#include "seq/PluginInstrument.h"
#include "seq/SongTools.h"
#include "seq/SongStructures.h"

namespace syntri
{
using namespace juce;
using namespace syntri::seq;

namespace
{
    const int snapValues[] = { ticksPerBar4_4, ticksPerBar4_4 / 2, PPQ, PPQ / 2, PPQ / 4, 1 };
}

/** Onda de la muestra de un canal Sampler dentro de un bloque (x0..x1 visible; full = pixeles de la nota entera). */
static void drawWave (Graphics& g, const SampleChannel& sc, int x0, int x1, double full, Rectangle<int> r, int)
{
    const auto a = sc.getSample();
    if (a == nullptr || a->getNumSamples() < 2 || full < 1.0) return;
    const int n = a->getNumSamples(), ch = a->getNumChannels();
    const auto clip = g.getClipBounds();
    for (int x = jmax (x0, clip.getX()); x < jmin (x1, clip.getRight()); ++x)
    {
        const int s0 = (int) ((double) (x - x0) / full * n), s1 = jmin (n, (int) ((double) (x + 1 - x0) / full * n) + 1);
        if (s0 >= n) break;
        float pk = 0.0f;
        const int st = jmax (1, (s1 - s0) / 48);
        for (int c = 0; c < ch; ++c) { const auto* d = a->getReadPointer (c); for (int s = s0; s < s1; s += st) pk = jmax (pk, std::abs (d[s])); }
        const float h = jmax (1.0f, jmin (1.0f, pk) * (float) r.getHeight());
        g.fillRect ((float) x, (float) r.getCentreY() - h * 0.5f, 1.0f, h);
    }
}

PlaylistView::PlaylistView (SequencerEngine& e, CreateView& o) : engine (e), owner (o)
{
    snapBox.addItemList ({ "Rejilla: compas", "Rejilla: 1/2 compas", "Rejilla: negra", "Rejilla: corchea (1/8)", "Rejilla: semicorchea (1/16)", "Sin rejilla" }, 1);
    snapBox.setSelectedItemIndex (0, dontSendNotification);
    snapBox.onChange = [this] { repaint(); };
    snapBox.setTooltip ("Rejilla para mover, alargar y cuantizar bloques y puntos de automatizacion");
    // transporte propio de la Playlist (independiente del de patrones)
    playSongBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    recSongBtn.setColour (TextButton::buttonColourId, Colour (0xff6a1e1e));
    playSongBtn.setTooltip ("Reproduce la cancion desde el principio (la Playlist), sin depender del patron");
    recSongBtn.setTooltip ("Reproduce la cancion grabando la automatizacion (volumen, paneo, parametros)");
    playSongBtn.onClick = [this] {
        if (engine.getSong().lengthTicks() <= 0) return;
        owner.setSongMode (true);
        if (owner.onStop) owner.onStop();
        if (owner.onPlayStart) owner.onPlayStart();
    };
    stopSongBtn.onClick = [this] { if (owner.onStop) owner.onStop(); };
    recSongBtn.onClick = [this] {
        if (engine.getSong().lengthTicks() <= 0) return;
        owner.setSongMode (true);
        if (owner.onStop) owner.onStop();
        if (owner.onRecord) owner.onRecord();
    };
    songBtn.setVisible (false);
    songBtn.setClickingTogglesState (true);
    songBtn.setTooltip ("Encendido: PLAY reproduce la cancion (Playlist). Apagado: repite el patron actual. Con REC se graba la automatizacion de la cancion");
    songBtn.onClick = [this] { owner.setSongMode (songBtn.getToggleState()); };
    quantBtn.setTooltip ("Ajusta a la rejilla el inicio y la duracion de todos los bloques y los puntos de automatizacion");
    quantBtn.onClick = [this] { quantizeSong (engine.editSong(), snapTicks()); owner.edited(); repaint(); };
    autoBtn.setTooltip ("Anade un carril de automatizacion de la cancion (volumen, paneo o parametros de un canal)");
    autoBtn.onClick = [this] { showAddLaneMenu(); };
    splitBtn.setTooltip ("Separa el bloque seleccionado (o todos) en un bloque por canal, cada uno en su pista, para arreglar canal por canal");
    splitBtn.onClick = [this] {
        PopupMenu m;
        auto doSplit = [this] (bool all, bool pads) {
            std::vector<int> ids;
            for (auto& c : engine.getSong().clips)
                if ((all || c.id == selectedId) && c.channel < 0) ids.push_back (c.id);
            for (int id : ids) splitClipByChannels (engine, id, pads);
            owner.edited();
            repaint();
        };
        const bool hasSel = findClip (selectedId) != nullptr;
        m.addItem ("Bloque seleccionado: por canal", hasSel, false, [doSplit] { doSplit (false, false); });
        m.addItem ("Bloque seleccionado: por canal y cada pad aparte", hasSel, false, [doSplit] { doSplit (false, true); });
        m.addSeparator();
        m.addItem ("Todos los bloques: por canal", [doSplit] { doSplit (true, false); });
        m.addItem ("Todos los bloques: por canal y cada pad aparte", [doSplit] { doSplit (true, true); });
        m.showMenuAsync ({});
    };
    exportBtn.setTooltip ("Renderiza cada canal (con su automatizacion) y lo coloca como pista de audio en el multipista");
    exportBtn.onClick = [this] {
        PopupMenu m;
        m.addItem ("Cada canal a una pista (pads juntos)", [this] { if (owner.onExportChannelsToMultitrack) owner.onExportChannelsToMultitrack (false); });
        m.addItem ("Cada canal y cada pad a su pista", [this] { if (owner.onExportChannelsToMultitrack) owner.onExportChannelsToMultitrack (true); });
        m.addSeparator();
        m.addItem ("Cada pista de la Playlist a su pista del multipista (mismo orden y nombres)",
                   [this] { if (owner.onExportPlaylistTracks) owner.onExportPlaylistTracks(); });
        m.showMenuAsync ({});
    };
    grooveBtn.setTooltip ("Aplica un groove (swing, SP-1200, MPC 3000, analizado de un loop...) al bloque seleccionado o a toda la cancion");
    grooveBtn.setColour (TextButton::buttonColourId, Colour (0xff3a2c5a));
    structBtn.setTooltip ("Guia de estructura por genero (intro, verso, coro, puente...). Opcional: se puede ocultar o quitar");
    structBtn.onClick = [this] { showStructureMenu(); };
    grooveBtn.onClick = [this] {
        auto apply = [this] (bool all, int g, float amount) {
            for (auto& c : engine.editSong().clips)
                if (all || c.id == selectedId) { c.groove = g; if (amount >= 0) c.grooveAmount = amount; }
            engine.commit();
            owner.edited();
            repaint();
        };
        auto build = [this, apply] (bool all) {
            PopupMenu m;
            m.addItem ("El del canal (rack)", [apply, all] { apply (all, -2, -1.0f); });
            m.addItem ("Sin groove", [apply, all] { apply (all, -1, -1.0f); });
            m.addSeparator();
            for (int i = 0; i < (int) engine.grooves.size(); ++i)
            {
                PopupMenu amt;
                for (int a : { 25, 50, 75, 100 })
                    amt.addItem (String (a) + " %", [apply, all, i, a] { apply (all, i, a / 100.0f); });
                m.addSubMenu (engine.grooves[(size_t) i].name, amt);
            }
            m.addSeparator();
            m.addItem ("Analizar un loop / mas grooves...", [this] { owner.showGrooveWindow(); });
            return m;
        };
        PopupMenu m;
        m.addSubMenu ("Toda la cancion (todos los bloques)", build (true));
        m.addSubMenu ("Bloque seleccionado", build (false), findClip (selectedId) != nullptr);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&grooveBtn));
    };
    for (Component* c : { (Component*) &playSongBtn, (Component*) &stopSongBtn, (Component*) &recSongBtn })
        addAndMakeVisible (c);
    for (Component* c : { (Component*) &grooveBtn, (Component*) &snapBox, (Component*) &songBtn, (Component*) &quantBtn, (Component*) &autoBtn, (Component*) &splitBtn, (Component*) &exportBtn, (Component*) &structBtn })
        addAndMakeVisible (c);
    loopTgl.setClickingTogglesState (true);
    loopTgl.setTooltip ("Bucle de la cancion. Arrastra en la regla de compases para marcar la zona que se repite; clic derecho en la regla: menu. Cada pista tiene su propio bucle en la cabecera");
    loopTgl.onClick = [this] { engine.editSong().loop = loopTgl.getToggleState(); owner.edited(); owner.refreshAll(); repaint(); };
    addAndMakeVisible (loopTgl);
    static const char* tips[] = { "Lapiz: pinta, mueve y alarga bloques", "Brocha: arrastra para pintar bloques seguidos", "Goma: clic o arrastrar para borrar bloques", "Corte: parte el bloque donde haces clic", "Lupa: clic acerca, clic derecho aleja" };
    for (int i = 0; i < 5; ++i)
    {
        toolBtns[i].setTooltip (tips[i]);
        toolBtns[i].setClickingTogglesState (true);
        toolBtns[i].setRadioGroupId (92);
        toolBtns[i].onClick = [this, i] { tool = i; repaint(); };
        addAndMakeVisible (toolBtns[i]);
    }
    toolBtns[0].setToggleState (true, dontSendNotification);
    for (int i = 0; i < 3; ++i)
    {
        pickTabs[i].setClickingTogglesState (true);
        pickTabs[i].setRadioGroupId (93);
        pickTabs[i].onClick = [this, i] { pickTab = i; pickScroll = 0; repaint(); };
        addAndMakeVisible (pickTabs[i]);
    }
    pickTabs[0].setToggleState (true, dontSendNotification);
    syncSongButton();
    startTimerHz (25);
}

void PlaylistView::syncSongButton()
{
    songBtn.setToggleState (engine.songMode.load(), dontSendNotification);
    songBtn.setColour (TextButton::buttonOnColourId, Colour (0xff1e6a34));
}

int PlaylistView::snapTicks() const { return snapValues[jlimit (0, 5, snapBox.getSelectedItemIndex())]; }

int PlaylistView::visibleTracks() const
{
    const int lanes = (int) engine.getSong().automation.size();
    const int avail = getHeight() - tracksTop() - lanes * laneH;
    return jlimit (1, jmax (1, engine.getSong().numTracks - scrollTrack), jmax (1, avail / trackH));
}

Rectangle<int> PlaylistView::laneRect (int lane) const { return { 0, tracksBottom() + lane * laneH, getWidth(), laneH }; }

int PlaylistView::laneAt (int y) const
{
    if (y < tracksBottom()) return -1;
    const int l = (y - tracksBottom()) / laneH;
    return isPositiveAndBelow (l, (int) engine.getSong().automation.size()) ? l : -1;
}

Rectangle<int> PlaylistView::clipRect (const PlaylistClip& c) const
{
    const int x0 = tickToX (c.start), x1 = tickToX (c.end());
    return { x0, tracksTop() + (c.track - scrollTrack) * trackH, jmax (3, x1 - x0), trackH };
}

PlaylistClip* PlaylistView::findClip (int id)
{
    for (auto& c : engine.editSong().clips)
        if (c.id == id) return &c;
    return nullptr;
}

PlaylistClip* PlaylistView::clipAt (Point<int> p, bool& edge)
{
    if (p.y < tracksTop() || p.y >= tracksBottom()) return nullptr;
    auto& clips = engine.editSong().clips;
    for (auto it = clips.rbegin(); it != clips.rend(); ++it)
    {
        const auto r = clipRect (*it);
        if (r.contains (p))
        {
            edge = p.x > r.getRight() - 7;
            return &*it;
        }
    }
    return nullptr;
}

String PlaylistView::clipLabel (const PlaylistClip& c) const
{
    const auto& seqs = engine.getSequences();
    String s = String (c.sequence + 1).paddedLeft ('0', 2);
    if (isPositiveAndBelow (c.sequence, (int) seqs.size())) s << " " << seqs[(size_t) c.sequence].name;
    if (c.note >= 0)
        s << "  |  Pad " << padLabel (c.note - PadSampler::baseNote) << " " << engine.getDrumSampler().getPad (c.note - PadSampler::baseNote).name;
    else if (c.channel >= 0)
        s << "  |  " << owner.channelName (c.channel);
    if (c.groove == -1) s << "  [sin groove]";
    else if (isPositiveAndBelow (c.groove, (int) engine.grooves.size())) s << "  [G: " << engine.grooves[(size_t) c.groove].name << "]";
    return s;
}

String PlaylistView::laneTitle (const SeqAutomation& a) const
{
    String p = a.param == "vol" ? "Volumen" : a.param == "pan" ? "Paneo" : a.param;
    if (a.param.startsWith ("p:"))
        if (auto* pi = dynamic_cast<ParamInstrument*> (engine.getInstrument (a.channel)))
            for (auto& info : pi->getParamInfo())
                if (info.id == a.param.substring (2)) p = info.name;
    if (a.param.startsWith ("vst:"))
        if (auto* pl = dynamic_cast<PluginInstrument*> (engine.getInstrument (a.channel)))
        {
            const int i = a.param.substring (4).getIntValue();
            if (isPositiveAndBelow (i, pl->getPlugin().getParameters().size())) p = pl->getPlugin().getParameters()[i]->getName (24);
        }
    return "Canal " + String (a.channel) + ": " + p;
}

// ============================================================================
void PlaylistView::showStructureMenu()
{
    auto& song = engine.editSong();
    PopupMenu m, gen;
    for (auto& p : allStructures())
        gen.addItem (p.name + "  (" + String (p.totalBars()) + " compases)" + (p.factory ? String() : String ("  [propia]")), true, p.name == song.structure, [this, p] {
            applyStructure (engine.editSong(), p);
            owner.edited();
            repaint();
        });
    m.addSubMenu ("Plantilla por genero", gen);
    m.addItem ("Mostrar la guia de estructura", ! song.sections.empty(), song.showSections && ! song.sections.empty(), [this] {
        auto& s = engine.editSong();
        s.showSections = ! s.showSections;
        owner.edited();
        repaint();
    });
    m.addItem ("Quitar la estructura", ! song.sections.empty(), false, [this] {
        auto& s = engine.editSong();
        s.sections.clear();
        s.structure = {};
        owner.edited();
        repaint();
    });
    m.addSeparator();
    m.addItem ("Guardar esta estructura como plantilla...", ! song.sections.empty(), false, [this] {
        auto* w = new InAppAlert ("Guardar estructura", "Nombre de la plantilla:", MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", engine.getSong().structure.isNotEmpty() ? engine.getSong().structure + " (mia)" : String ("Mi estructura"));
        w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w] (int r) {
            if (r != 1) return;
            const auto name = w->getTextEditorContents ("name").trim();
            if (name.isNotEmpty() && saveUserStructure (name, engine.getSong().sections)) { engine.editSong().structure = name; repaint(); }
        }), true);
    });
    PopupMenu del;
    for (auto& p : allStructures())
        if (! p.factory) del.addItem (p.name, [n = p.name] { deleteUserStructure (n); });
    m.addSubMenu ("Borrar plantilla propia", del, del.getNumItems() > 0);
    m.addSeparator();
    m.addItem ("Clic en la banda de estructura = editar seccion (nombre, compases, insertar, borrar). Es solo una guia: no cambia lo que suena.", false, false, nullptr);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&structBtn));
}

void PlaylistView::showSectionMenu (int index, int bar)
{
    auto& song = engine.editSong();
    PopupMenu m;
    auto commit = [this] { relayoutSections (engine.editSong()); owner.edited(); repaint(); };
    if (isPositiveAndBelow (index, (int) song.sections.size()))
    {
        const auto sec = song.sections[(size_t) index];
        m.addSectionHeader (sec.name + " - compases " + String (sec.startBar + 1) + "-" + String (sec.startBar + sec.bars));
        m.addItem ("Renombrar...", [this, index, commit] {
            auto* w = new InAppAlert ("Seccion", "Nombre:", MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", engine.getSong().sections[(size_t) index].name);
            w->addButton ("Aceptar", 1, KeyPress (KeyPress::returnKey));
            w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
            w->enterModalState (true, ModalCallbackFunction::create ([this, w, index, commit] (int r) {
                if (r == 1 && isPositiveAndBelow (index, (int) engine.getSong().sections.size()))
                {
                    engine.editSong().sections[(size_t) index].name = w->getTextEditorContents ("name").trim();
                    commit();
                }
            }), true);
        });
        PopupMenu len;
        for (int b : { 1, 2, 4, 6, 8, 12, 16, 24, 32 })
            len.addItem (String (b) + (b == 1 ? " compas" : " compases"), true, b == sec.bars, [this, index, b, commit] {
                engine.editSong().sections[(size_t) index].bars = b;
                commit();
            });
        m.addSubMenu ("Duracion", len);
        PopupMenu ins;
        for (auto n : { "Intro", "Verso", "Pre-coro", "Coro", "Puente", "Break", "Build-up", "Drop", "Mambo", "Solo", "Outro" })
            ins.addItem (n, [this, index, n, commit] {
                auto& s = engine.editSong();
                SongSection ns { n, s.sections[(size_t) index].startBar + s.sections[(size_t) index].bars, 8 };
                s.sections.insert (s.sections.begin() + index + 1, ns);
                for (size_t k = (size_t) index + 2; k < s.sections.size(); ++k) s.sections[k].startBar += 8;
                commit();
            });
        m.addSubMenu ("Insertar seccion despues", ins);
        m.addItem ("Duplicar", [this, index, commit] {
            auto& s = engine.editSong();
            auto copy = s.sections[(size_t) index];
            copy.startBar += copy.bars;
            s.sections.insert (s.sections.begin() + index + 1, copy);
            for (size_t k = (size_t) index + 2; k < s.sections.size(); ++k) s.sections[k].startBar += copy.bars;
            commit();
        });
        m.addItem ("Borrar seccion", [this, index, commit] {
            auto& s = engine.editSong();
            const int b = s.sections[(size_t) index].bars;
            s.sections.erase (s.sections.begin() + index);
            for (size_t k = (size_t) index; k < s.sections.size(); ++k) s.sections[k].startBar -= b;
            commit();
        });
    }
    else
    {
        m.addSectionHeader ("Compas " + String (bar + 1));
        m.addItem ("Plantillas de estructura...", [this] { showStructureMenu(); });
    }
    m.showMenuAsync ({});
}

void PlaylistView::resized()
{
    trackH = getHeight() >= 330 ? 46 : 28;
    auto r = getLocalBounds().removeFromTop (toolH).reduced (8, 5);
    r.removeFromLeft (76);   // titulo
    std::vector<std::pair<Component*, int>> items { { &playSongBtn, 112 }, { &stopSongBtn, 50 }, { &recSongBtn, 44 }, { &loopTgl, 54 }, { nullptr, 6 } };
    for (auto& b : toolBtns) items.push_back ({ &b, 27 });
    for (auto& [c, w] : std::initializer_list<std::pair<Component*, int>> { { nullptr, 6 }, { &snapBox, 150 }, { &quantBtn, 78 }, { &autoBtn, 118 }, { &splitBtn, 126 }, { &exportBtn, 146 }, { &grooveBtn, 62 }, { &structBtn, 78 } })
        items.push_back ({ c, w });
    int total = 0;
    for (auto& [c, w] : items) total += w;
    const float k = jmin (1.15f, (float) (r.getWidth() - 4 * (int) items.size()) / (float) total);
    for (auto& [c, w] : items) { const auto b = r.removeFromLeft (jmax (3, (int) ((float) w * k))); if (c != nullptr) c->setBounds (b); r.removeFromLeft (4); }
    for (int i = 0; i < 3; ++i) { pickTabs[i].setVisible (pickW() > 0); pickTabs[i].setBounds (4 + i * 48, toolH + 5, 46, 21); }
}

// ============================================================================
Colour PlaylistView::clipColour (int sequence, int channel) const
{
    const auto& seqs = engine.getSequences();
    if (channel > 0 && channel < SequencerEngine::maxChannels) return engine.channelColour[(size_t) channel] != 0 ? Colour (engine.channelColour[(size_t) channel]) : theme::palette (channel - 1);
    if (isPositiveAndBelow (sequence, (int) seqs.size()) && seqs[(size_t) sequence].colour != 0) return Colour (seqs[(size_t) sequence].colour);
    static const int order[] = { 1, 2, 4, 3, 6, 5, 0, 7 };
    return theme::palette (order[jmax (0, sequence) % 8]);
}

std::vector<PlaylistView::PickItem> PlaylistView::pickItems() const
{
    std::vector<PickItem> v;
    const auto& seqs = engine.getSequences();
    auto onlySampler = [this] (const Sequence& sq) {
        int found = -1;   // patron de audio: todas sus notas son de un solo canal Sampler
        for (auto& t : sq.tracks)
            if (! t.notes.empty())
            {
                if (found >= 0 || dynamic_cast<SampleChannel*> (engine.getInstrument (t.program)) == nullptr) return -1;
                found = t.program;
            }
        return found;
    };
    for (int i = 0; i < (int) seqs.size(); ++i)
    {
        const int audio = onlySampler (seqs[(size_t) i]);
        if (pickTab == 0) v.push_back ({ i, -1, String (i + 1).paddedLeft ('0', 2) + " " + seqs[(size_t) i].name, clipColour (i, -1) });
        else if (pickTab == 1 && audio >= 0) v.push_back ({ i, audio, dynamic_cast<SampleChannel*> (engine.getInstrument (audio))->sampleName, clipColour (i, audio) });
    }
    if (pickTab == 1) v.push_back ({ -1, -1, "+ Archivo de audio...", theme::green });
    if (pickTab == 2)
    {
        for (auto& a : engine.getSong().automation) v.push_back ({ -2, a.channel, laneTitle (a), theme::violet });
        v.push_back ({ -1, -1, "+ Automatizacion...", theme::violet });
    }
    return v;
}

void PlaylistView::drawNotes (Graphics& g, Rectangle<int> r, const Sequence& sq, int channel, int note, Colour c) const
{
    int lo = 127, hi = 0;
    for (auto& t : sq.tracks)
        if (channel < 0 || t.program == channel)
            for (auto& n : t.notes) if (note < 0 || n.note == note) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
    if (hi < lo) return;
    const int span = jmax (8, hi - lo + 1);
    const double k = (double) r.getWidth() / (double) std::max<int64> (1, sq.lengthTicks());
    g.setColour (c);
    for (auto& t : sq.tracks)
        if (channel < 0 || t.program == channel)
            for (auto& n : t.notes)
                if (note < 0 || n.note == note) g.fillRect ((float) (r.getX() + n.tick * k), (float) r.getY() + (float) (hi - n.note) * (float) (r.getHeight() - 3) / (float) span, (float) jmax (2.0, n.length * k - 0.5), 2.5f);
}

void PlaylistView::drawPicker (Graphics& g)
{
    if (pickW() == 0) return;
    const Rectangle<int> area (0, toolH, pickW() - 1, getHeight() - toolH);
    g.setColour (theme::panel); g.fillRect (area);
    g.setColour (theme::bevelLight.withAlpha (0.6f)); g.fillRect (area.withLeft (area.getRight() - 1));
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.withTrimmedTop (30));
    const auto items = pickItems();
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto& it = items[(size_t) i];
        const auto r = pickRect (i);
        if (r.getBottom() < area.getY() || r.getY() > area.getBottom()) continue;
        const bool on = it.sequence >= 0 && it.sequence == engine.getCurrentSequence();
        g.setColour (theme::panel.interpolatedWith (it.colour, on ? 0.40f : 0.22f)); g.fillRoundedRectangle (r.toFloat(), 6.0f);
        if (on) { g.setColour (it.colour.withAlpha (0.35f)); g.drawRoundedRectangle (r.toFloat().expanded (1.0f), 7.0f, 3.0f); }
        g.setColour (it.colour); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, on ? 1.6f : 1.0f);
        g.setColour (Colours::white); g.setFont (theme::uiFont (11.5f));
        if (it.sequence < 0) { g.drawFittedText (it.name, r.reduced (6, 2), Justification::centredLeft, 2); continue; }
        g.drawText (it.name, r.reduced (7, 3).withHeight (14), Justification::centredLeft, true);
        drawNotes (g, r.reduced (7, 0).withTrimmedTop (19).withTrimmedBottom (4), engine.getSequences()[(size_t) it.sequence], it.channel, -1, it.colour.brighter (0.2f));
    }
}

void PlaylistView::drawTool (Graphics& g, Rectangle<float> r, int which, Colour c) const
{
    r = r.withSizeKeepingCentre (14.0f, 14.0f);
    const float x = r.getX(), y = r.getY();
    g.setColour (c);
    Path p;
    switch (which)
    {
        case 0: p.addQuadrilateral (x + 10, y, x + 14, y + 4, x + 5, y + 13, x + 1, y + 9); p.addTriangle (x, y + 14, x + 0.6f, y + 10, x + 4, y + 13.4f); break;
        case 1: p.addQuadrilateral (x + 11, y, x + 14, y + 3, x + 7, y + 10, x + 4, y + 7); p.addEllipse (x, y + 8, 6.5f, 6.0f); break;
        case 2: p.addQuadrilateral (x + 6, y + 1, x + 13, y + 8, x + 8, y + 13, x + 1, y + 6); g.strokePath (p, PathStrokeType (1.5f)); p.clear(); p.addQuadrilateral (x + 3.5f, y + 3.5f, x + 10.5f, y + 10.5f, x + 8, y + 13, x + 1, y + 6); break;
        case 3: g.drawLine (x + 7, y, x + 7, y + 14, 1.4f); p.addTriangle (x + 5, y + 7, x + 1, y + 4, x + 1, y + 10); p.addTriangle (x + 9, y + 7, x + 13, y + 4, x + 13, y + 10); break;
        default: g.drawEllipse (x + 0.5f, y + 0.5f, 9.0f, 9.0f, 1.6f); g.drawLine (x + 8.5f, y + 8.5f, x + 13.5f, y + 13.5f, 2.2f); break;
    }
    g.fillPath (p);
}

void PlaylistView::paintOverChildren (Graphics& g)
{
    for (int i = 0; i < 5; ++i) drawTool (g, toolBtns[i].getBounds().toFloat(), i, tool == i ? Colours::white : theme::textDim);
}

void PlaylistView::paintClip (int track, int start)
{
    auto& song = engine.editSong();
    PlaylistClip nc;
    nc.sequence = engine.getCurrentSequence();
    nc.track = jlimit (0, song.numTracks - 1, track);
    nc.start = start;
    nc.length = (int) engine.getSequences()[(size_t) nc.sequence].lengthTicks();
    for (auto& o : song.clips)
    {
        if (o.track != nc.track) continue;
        if (o.start < nc.start + nc.length && o.end() > nc.start) return;   // ya hay un bloque ahi
        nc.channel = o.channel; nc.note = o.note;
    }
    nc.id = engine.nextClipId();
    song.clips.push_back (nc);
    selectedId = nc.id;
    if (! engine.songMode.load()) owner.setSongMode (true);
    owner.edited();
    repaint();
}

void PlaylistView::applyTool (const MouseEvent& e, bool dragging)
{
    if (e.x < gx() || e.y < tracksTop() || e.y >= tracksBottom()) return;
    auto& song = engine.editSong();
    bool edge = false;
    if (tool == 1)
    {
        const int len = (int) std::max<int64> (1, engine.currentSequence().lengthTicks());
        const int t = snapDown (xToTick (e.x));
        if (! dragging) { dragStart0 = t; dragTrack0 = trackAt (e.y); }
        paintClip (trackAt (e.y), dragStart0 + (int) std::floor ((double) (t - dragStart0) / len) * len < 0 ? 0 : dragStart0 + (int) std::floor ((double) (t - dragStart0) / len) * len);
    }
    else if (tool == 2)
    {
        if (auto* c = clipAt (e.getPosition(), edge))
        {
            const int id = c->id;
            song.clips.erase (std::remove_if (song.clips.begin(), song.clips.end(), [id] (auto& x) { return x.id == id; }), song.clips.end());
            owner.edited(); repaint();
        }
    }
    else if (tool == 3 && ! dragging)
    {
        if (auto* c = clipAt (e.getPosition(), edge))
        {
            const int at = snap (xToTick (e.x));
            if (at <= c->start || at >= c->end()) return;
            auto b = *c;
            b.start = at; b.length = c->end() - at; b.offset = c->offset + (at - c->start); b.id = engine.nextClipId();
            c->length = at - c->start;
            song.clips.push_back (b);
            owner.edited(); repaint();
        }
    }
    else if (tool == 4 && ! dragging)
    {
        const int anchor = xToTick (e.x);
        barW = jlimit (8.0, 600.0, barW * (e.mods.isPopupMenu() ? 1.0 / 1.4 : 1.4));
        scrollTick = jmax (0, anchor - (int) ((e.x - gx()) / pxPerTick()));
        repaint();
    }
}

void PlaylistView::addAudioPattern (const File& f)
{
    // un audio en la Playlist = canal Sampler nuevo con el archivo + un patron con esa muestra entera
    if (! f.existsAsFile() || owner.formats == nullptr) return;
    double seconds = 4.0;
    if (std::unique_ptr<AudioFormatReader> r { owner.formats->createReaderFor (f) }) seconds = (double) r->lengthInSamples / jmax (1.0, r->sampleRate);
    else return;
    const int ch = owner.newSamplerChannel (f);
    if (ch < 1) return;
    owner.newSequence (false);
    auto& sq = engine.currentSequence();
    engine.ensureTracks();
    sq.name = f.getFileNameWithoutExtension().substring (0, 24);
    const int ticks = jmax (24, (int) std::ceil (seconds * engine.getTempo() / 60.0 * PPQ));
    sq.bars = jlimit (1, 256, (ticks + sq.beatsPerBar * PPQ - 1) / (sq.beatsPerBar * PPQ));
    Note n;
    n.note = 60; n.length = ticks; n.velocity = 100; n.id = engine.nextNoteId();
    sq.tracks[(size_t) ch].notes.push_back (n);
    owner.edited();
    owner.refreshAll();
    pickTab = 1; pickTabs[1].setToggleState (true, dontSendNotification);
    repaint();
}

void PlaylistView::pickMenu (const PickItem& it)
{
    PopupMenu m, cols;
    m.addSectionHeader (it.name);
    static const char* names[] = { "Rojo", "Azul claro", "Violeta", "Ambar", "Rosa", "Azul", "Verde", "Amarillo", "Turquesa", "Lila", "Rosa claro", "Celeste", "Lima", "Naranja", "Gris", "Arena" };
    auto set = [this, it] (uint32 c) {
        if (it.channel > 0) engine.channelColour[(size_t) it.channel] = c;
        else engine.edit()[(size_t) it.sequence].colour = c;
        owner.edited(); repaint();
    };
    for (int i = 0; i < 16; ++i) { PopupMenu::Item x (names[i]); x.colour = theme::palette (i); x.action = [set, i] { set (theme::palette (i).getARGB()); }; cols.addItem (x); }
    cols.addSeparator();
    cols.addItem ("Automatico", [set] { set (0); });
    m.addSubMenu ("Color", cols);
    m.addItem ("Editar el patron", [this, it] { owner.selectSequence (it.sequence); if (it.channel > 0) owner.selectChannel (it.channel); owner.refreshAll(); });
    m.showMenuAsync ({});
}

void PlaylistView::paint (Graphics& g)
{
    loopTgl.setToggleState (engine.getSong().loop, dontSendNotification);
    g.fillAll (theme::waveBg.interpolatedWith (theme::panel, 0.35f));
    theme::drawPanelTop (g, { 0, 0, getWidth(), toolH });
    g.setColour (theme::text); g.setFont (theme::uiFont (13.0f, true).withExtraKerningFactor (0.06f));
    g.drawText ("PLAYLIST", 10, 0, 76, toolH, Justification::centredLeft);
    const auto& song = engine.getSong();
    const auto& seqs = engine.getSequences();
    const int grid = snapTicks();
    const int top = tracksTop(), bottom = tracksBottom();
    const int endY = bottom + (int) song.automation.size() * laneH;

    // regla de compases
    g.setColour (theme::panel.darker (0.2f));
    g.fillRect (0, toolH, getWidth(), rulerH);
    g.setFont (theme::monoFont (10.0f));
    const int firstBar = scrollTick / ticksPerBar4_4;
    for (int b = firstBar; tickToX ((int64) b * ticksPerBar4_4) < getWidth(); ++b)
    {
        const int x = tickToX ((int64) b * ticksPerBar4_4);
        if (x < gx()) continue;
        g.setColour (b % 4 == 0 ? theme::text : theme::textDim);
        g.drawText (String (b + 1), x + 2, toolH + 2, 30, 16, Justification::centredLeft);
    }
    // rejilla
    {
        const double step = grid * pxPerTick();
        if (grid > 1 && step >= 5.0)
            for (int64 t = (scrollTick / grid) * grid; tickToX (t) < getWidth(); t += grid)
            {
                const int x = tickToX (t);
                if (x < gx()) continue;
                const bool isBar = t % ticksPerBar4_4 == 0, isBeat = t % PPQ == 0;
                g.setColour (isBar ? ((t / ticksPerBar4_4) % 4 == 0 ? theme::gridStrong : theme::gridStrong.withAlpha (0.55f)) : isBeat ? theme::grid : theme::grid.withAlpha (0.6f));
                g.drawVerticalLine (x, (float) top, (float) endY);
            }
        else
            for (int b = firstBar; tickToX ((int64) b * ticksPerBar4_4) < getWidth(); ++b)
            {
                const int x = tickToX ((int64) b * ticksPerBar4_4);
                if (x < gx()) continue;
                g.setColour (b % 4 == 0 ? theme::gridStrong : theme::gridStrong.withAlpha (0.55f));
                g.drawVerticalLine (x, (float) top, (float) endY);
            }
    }
    // guia de estructura (intro, verso, coro...)
    if (const int sh = sectionsH(); sh > 0)
    {
        const int y0 = toolH + rulerH;
        g.setColour (theme::panel);
        g.fillRect (gx(), y0, getWidth() - gx(), sh);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (10.0f));
        g.drawText ("Estructura: " + song.structure, pickW() + 6, y0, gx() - pickW() - 10, sh, Justification::centredLeft, true);
        g.saveState();
        g.reduceClipRegion (gx(), y0, getWidth() - gx(), endY - y0);
        for (auto& sec : song.sections)
        {
            const int x0 = tickToX ((int64) sec.startBar * ticksPerBar4_4), x1 = tickToX ((int64) (sec.startBar + sec.bars) * ticksPerBar4_4);
            if (x1 < gx() || x0 > getWidth()) continue;
            const auto col = sectionColour (sec.name);
            g.setColour (col.withAlpha (0.07f));
            g.fillRect (x0, y0 + sh, x1 - x0, endY - y0 - sh);
            g.setColour (theme::panelLight.interpolatedWith (col, 0.35f));
            g.fillRoundedRectangle ((float) x0 + 1, (float) y0 + 1, (float) jmax (1, x1 - x0 - 2), (float) sh - 2, 3.0f);
            g.setColour (col.brighter (0.3f).withAlpha (0.6f));
            g.drawVerticalLine (x0, (float) y0, (float) endY);
            g.setColour (Colours::white);
            g.setFont (theme::uiFont (11.0f, true));
            g.drawText (sec.name + "  (" + String (sec.bars) + ")", x0 + 4, y0, jmax (0, x1 - x0 - 6), sh, Justification::centredLeft, true);
        }
        g.restoreState();
    }
    // pistas
    for (int t = scrollTrack; t < scrollTrack + visibleTracks() && t < song.numTracks; ++t)
    {
        const int y = top + (t - scrollTrack) * trackH;
        const auto hdr = trackHeader (t);
        const bool muted = isPositiveAndBelow (t, (int) song.trackMute.size()) && song.trackMute[(size_t) t];
        const bool solo = isPositiveAndBelow (t, (int) song.trackSolo.size()) && song.trackSolo[(size_t) t], audible = song.audible (t);
        if ((t & 1) != 0) { g.setColour (Colours::white.withAlpha (0.012f)); g.fillRect (gx(), y, getWidth() - gx(), trackH); }
        g.setGradientFill (ColourGradient::vertical (theme::panelLight.interpolatedWith (theme::panel, 0.55f), (float) y, theme::panel, (float) hdr.getBottom()));
        g.fillRect (hdr);
        g.setColour (theme::bevelLight.withAlpha (0.5f)); g.fillRect (hdr.withLeft (hdr.getRight() - 1));
        g.setColour (audible ? theme::text : theme::textDim);
        g.setFont (theme::uiFont (12.0f, true));
        const String nm = isPositiveAndBelow (t, (int) song.trackNames.size()) && song.trackNames[(size_t) t].isNotEmpty() ? song.trackNames[(size_t) t] : "Pista " + String (t + 1);
        g.drawText (nm, trackH >= 40 ? hdr.reduced (8, 4).withHeight (16) : hdr.withTrimmedLeft (19).withWidth (46), Justification::centredLeft, true);
        const auto led = ledR (hdr).toFloat().withSizeKeepingCentre (8.0f, 8.0f);
        if (audible) { g.setColour (theme::green.withAlpha (0.25f)); g.fillEllipse (led.expanded (2.5f)); }
        g.setColour (audible ? theme::green : theme::bevelLight); g.fillEllipse (led);
        for (int b = 0; b < 2; ++b)
        {
            const bool on = b == 0 ? muted : solo;
            theme::drawPill (g, msR (hdr, b).toFloat(), on ? (b == 0 ? theme::amber : theme::green) : theme::bevelLight, on);
            g.setColour (on ? Colours::white : theme::textDim); g.setFont (theme::uiFont (10.0f, true)); g.drawText (b == 0 ? "M" : "S", msR (hdr, b), Justification::centred);
        }
        {
            const bool on = song.loopOf (t).on;
            theme::drawPill (g, msR (hdr, 2).toFloat(), on ? theme::green : theme::bevelLight, on);
            drawLoopIcon (g, msR (hdr, 2).toFloat().withSizeKeepingCentre (11.0f, 11.0f), on ? Colours::white : theme::textDim);
        }
        {
            const auto vr = volR (hdr).toFloat();
            const float x = vr.getX() + vr.getWidth() * jlimit (0.0f, 1.0f, song.volumeOf (t) / 1.27f), cy = vr.getCentreY();
            g.setColour (theme::lcdBg); g.fillRoundedRectangle (vr.getX(), cy - 2.0f, vr.getWidth(), 4.0f, 2.0f);
            g.setGradientFill (ColourGradient::horizontal (theme::wave, vr.getX(), theme::hot, vr.getRight())); g.fillRoundedRectangle (vr.getX(), cy - 1.5f, x - vr.getX(), 3.0f, 1.5f);
            g.setColour (theme::text); g.fillRoundedRectangle (x - 3.0f, cy - 6.0f, 6.0f, 12.0f, 2.0f);
        }
        g.setColour (theme::grid);
        g.drawHorizontalLine (y + trackH - 1, (float) gx(), (float) getWidth());
    }
    // bloques
    g.saveState();
    g.reduceClipRegion (gx(), top, getWidth() - gx(), bottom - top);
    for (auto& c : song.clips)
    {
        if (c.track < scrollTrack || c.track >= scrollTrack + visibleTracks()) continue;
        const auto r = clipRect (c);
        if (r.getRight() < gx() || r.getX() > getWidth()) continue;
        const bool muted = ! song.audible (c.track);
        const auto col = clipColour (c.sequence, c.channel).withMultipliedAlpha (muted ? 0.45f : 1.0f);
        theme::drawBlock (g, r.toFloat().reduced (0.5f), clipColour (c.sequence, c.channel), 13.0f, c.id == selectedId, muted);
        if (isPositiveAndBelow (c.sequence, (int) seqs.size()))
        {
            const auto& sq = seqs[(size_t) c.sequence];
            const int64 plen = std::max<int64> (1, sq.lengthTicks());
            // un canal Sampler ensena su onda
            const SampleChannel* wave = nullptr;
            {
                int only = c.channel, used = 0;
                if (only < 0) for (auto& t : sq.tracks) if (! t.notes.empty()) { only = t.program; ++used; }
                if (used <= 1 && only > 0) wave = dynamic_cast<SampleChannel*> (engine.getInstrument (only));
            }
            g.setColour (col.brighter (0.25f));
            // miniatura de las notas que suenan en este bloque
            int lo = 127, hi = 0;
            for (auto& t : sq.tracks)
                if (c.channel < 0 || t.program == c.channel)
                    for (auto& n : t.notes)
                        if (c.note < 0 || n.note == c.note) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
            const int span = jmax (12, hi - lo + 1);
            for (int64 rep = c.start - (c.offset % plen); rep < c.end(); rep += plen)
                for (auto& t : sq.tracks)
                {
                    if (c.channel >= 0 && t.program != c.channel) continue;
                    for (auto& n : t.notes)
                    {
                        if (c.note >= 0 && n.note != c.note) continue;
                        const int64 tt = rep + n.tick;
                        if (tt < c.start || tt >= c.end()) continue;
                        const int x = tickToX (tt);
                        if (wave != nullptr) { drawWave (g, *wave, x, jmin (tickToX (tt + n.length), tickToX (c.end())), n.length * pxPerTick(), r.withTrimmedTop (14).withTrimmedBottom (3), n.length); continue; }
                        const int y = r.getY() + 13 + (hi - n.note) * (trackH - 18) / span;
                        g.fillRect (x, y + 1, jmax (2, (int) (n.length * pxPerTick()) - 1), trackH >= 40 ? 3 : 2);
                    }
                }
            // marcas de repeticion del patron
            g.setColour (Colours::black.withAlpha (0.35f));
            for (int64 rep = c.start - (c.offset % plen) + plen; rep < c.end(); rep += plen)
                if (rep > c.start) g.drawVerticalLine (tickToX (rep), (float) r.getY() + 12, (float) r.getBottom() - 1);
        }
        g.setColour (Colours::white.withAlpha (muted ? 0.5f : 1.0f));
        g.setFont (theme::uiFont (10.5f, true));
        g.drawText (clipLabel (c), r.reduced (5, 0).removeFromTop (12), Justification::centredLeft, true);
    }
    g.restoreState();

    // carriles de automatizacion de la cancion
    for (int l = 0; l < (int) song.automation.size(); ++l)
    {
        const auto& a = song.automation[(size_t) l];
        const auto lr = laneRect (l);
        Rectangle<int> hdr (pickW(), lr.getY(), headerW - 1, laneH - 1);
        g.setColour (theme::panel.interpolatedWith (theme::violet, 0.18f));
        g.fillRect (hdr);
        theme::drawBevel (g, hdr, false);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (11.0f, true));
        g.drawFittedText (laneTitle (a), hdr.reduced (6, 2), Justification::topLeft, 2);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (9.5f));
        g.drawText ("clic der.: borrar", hdr.reduced (6, 2), Justification::bottomLeft);
        auto area = lr.withTrimmedLeft (gx()).reduced (0, 4);
        g.setColour (theme::waveBg);
        g.fillRect (area);
        g.setColour (theme::grid);
        g.drawHorizontalLine (lr.getBottom() - 1, 0.0f, (float) getWidth());
        if (a.points.empty()) continue;
        Path p;
        auto yOf = [&] (float v) { return (float) area.getBottom() - v * (float) area.getHeight(); };
        p.startNewSubPath ((float) gx(), yOf (a.points.front().second));
        for (auto& [t, v] : a.points) p.lineTo ((float) tickToX (t), yOf (v));
        p.lineTo ((float) getWidth(), yOf (a.points.back().second));
        g.saveState();
        g.reduceClipRegion (area);
        g.setColour (theme::violet.brighter (0.25f));
        {
            Path f (p); f.lineTo ((float) getWidth(), (float) area.getBottom()); f.lineTo ((float) gx(), (float) area.getBottom()); f.closeSubPath();
            g.setGradientFill (ColourGradient::vertical (theme::violet.withAlpha (0.35f), (float) area.getY(), theme::violet.withAlpha (0.05f), (float) area.getBottom()));
            g.fillPath (f);
            g.setColour (theme::violet.brighter (0.25f));
        }
        g.strokePath (p, PathStrokeType (1.8f));
        for (auto& [t, v] : a.points)
            g.fillEllipse ((float) tickToX (t) - 3.5f, yOf (v) - 3.5f, 7.0f, 7.0f);
        g.restoreState();
    }

    drawLoops (g);
    // cabezal (modo cancion)
    if (engine.isPlaying() && engine.songMode.load() && engine.getCurrentTick() >= 0)
    {
        const int x = tickToX (engine.getPosition());
        if (x >= gx())
        {
            g.setColour (theme::playhead.withAlpha (0.25f)); g.fillRect (x - 2, toolH, 5, endY - toolH);
            g.setColour (theme::playhead); g.fillRect ((float) x, (float) toolH, 1.5f, (float) (endY - toolH));
            Path h; h.addTriangle ((float) x - 6, (float) toolH, (float) x + 7, (float) toolH, (float) x + 0.5f, (float) toolH + 9); g.fillPath (h);
        }
    }
    if (song.clips.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.0f));
        g.drawFittedText ("Clic: pinta el patron seleccionado (en una pista con bloques de un canal, pinta ese canal) - arrastrar: mover - borde: alargar\n"
                          "Mayus + arrastrar: copiar - clic derecho: menu (canal, dividir, borrar) - doble clic: editar el patron - Ctrl + rueda: zoom",
                          Rectangle<int> (gx(), top, getWidth() - gx(), jmax (40, bottom - top)), Justification::centred, 3);
    }
    drawPicker (g);
}

// ============================================================================
int PlaylistView::pointAt (int lane, Point<int> p) const
{
    const auto& a = engine.getSong().automation[(size_t) lane];
    const auto area = laneRect (lane).withTrimmedLeft (gx()).reduced (0, 4);
    for (int i = 0; i < (int) a.points.size(); ++i)
    {
        const int x = tickToX (a.points[(size_t) i].first);
        const int y = area.getBottom() - (int) (a.points[(size_t) i].second * area.getHeight());
        if (std::abs (p.x - x) <= 5 && std::abs (p.y - y) <= 6) return i;
    }
    return -1;
}

float PlaylistView::laneValueAt (int lane, int y) const
{
    const auto area = laneRect (lane).withTrimmedLeft (gx()).reduced (0, 4);
    return jlimit (0.0f, 1.0f, (float) (area.getBottom() - y) / (float) jmax (1, area.getHeight()));
}

void PlaylistView::mouseDown (const MouseEvent& e)
{
    drag = Drag::none;
    dragId = -1;
    volTrack = -1;
    auto& song = engine.editSong();
    if (e.x < pickW())
    {
        if (e.y < toolH + 30) return;
        const auto items = pickItems();
        for (int i = 0; i < (int) items.size(); ++i)
            if (pickRect (i).contains (e.getPosition()))
            {
                const auto it = items[(size_t) i];
                if (it.sequence >= 0)
                {
                    if (e.mods.isPopupMenu()) { pickMenu (it); return; }
                    owner.selectSequence (it.sequence);
                    if (it.channel > 0) owner.selectChannel (it.channel);
                    repaint();
                }
                else if (it.sequence == -1 && pickTab == 2) showAddLaneMenu();
                else if (it.sequence == -1)
                {
                    chooser = std::make_unique<FileChooser> ("Audio para la Playlist", File::getSpecialLocation (File::userMusicDirectory), owner.formats != nullptr ? owner.formats->getWildcardForAllFormats() : String ("*.wav"));
                    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) { addAudioPattern (c.getResult()); });
                }
                return;
            }
        return;
    }
    if (const int sh = sectionsH(); sh > 0 && e.y >= toolH + rulerH && e.y < toolH + rulerH + sh && e.x >= gx())
    {
        const int bar = xToTick (e.x) / ticksPerBar4_4;
        showSectionMenu (sectionAtBar (song, bar), bar);
        return;
    }
    // regla: arrastrar marca la zona del bucle global; clic: desde ahi suena
    if (e.y >= toolH && e.y < toolH + rulerH && e.x >= gx())
    {
        if (e.mods.isPopupMenu()) { regionMenu().showMenuAsync ({}); return; }
        if (e.getNumberOfClicks() > 1) { setRegion (0, 0); return; }
        int t = -1;
        drag = loopEdgeAt (e.getPosition(), t);
        if (drag == Drag::none) drag = Drag::ruler;
        dragX0 = e.x; dragStart0 = song.loopStart; dragLen0 = song.loopEnd - song.loopStart;
        return;
    }
    if (e.y < tracksTop()) return;
    if (tool == 0 && ! e.mods.isPopupMenu() && e.x >= gx())
        if (int t = -1; loopEdgeAt (e.getPosition(), t) == Drag::trackA || loopEdgeAt (e.getPosition(), t) == Drag::trackB) { drag = loopEdgeAt (e.getPosition(), t); loopTrack = t; return; }

    // carriles de automatizacion
    if (const int lane = laneAt (e.y); lane >= 0)
    {
        auto& pts = song.automation[(size_t) lane].points;
        if (e.x < gx())
        {
            if (e.mods.isPopupMenu())
            {
                song.automation.erase (song.automation.begin() + lane);
                owner.edited();
                repaint();
            }
            return;
        }
        const int pi = pointAt (lane, e.getPosition());
        if (e.mods.isPopupMenu())
        {
            if (pi >= 0) { pts.erase (pts.begin() + pi); owner.edited(); repaint(); }
            return;
        }
        if (pi >= 0) dragPoint = pi;
        else
        {
            const int64 t = snap (xToTick (e.x));
            const float v = laneValueAt (lane, e.y);
            auto it = std::lower_bound (pts.begin(), pts.end(), t, [] (const std::pair<int64, float>& p, int64 tt) { return p.first < tt; });
            if (it != pts.end() && it->first == t) it->second = v;
            else it = pts.insert (it, { t, v });
            dragPoint = (int) (it - pts.begin());
        }
        dragLane = lane;
        drag = Drag::autoPoint;
        owner.edited();
        repaint();
        return;
    }

    // cabecera de pista: mute
    if (e.x < gx())
    {
        const int t = trackAt (e.y);
        if (! isPositiveAndBelow (t, (int) song.trackMute.size())) return;
        const auto h = trackHeader (t);
        const auto p = e.getPosition();
        if (ledR (h).contains (p) || msR (h, 0).contains (p)) song.trackMute[(size_t) t] = ! song.trackMute[(size_t) t];
        else if (msR (h, 2).contains (p))
        {
            if (e.mods.isPopupMenu()) { showTrackLoopMenu (t); return; }
            setTrackLoop (t, ! song.loopOf (t).on);
            return;
        }
        else if (msR (h, 1).contains (p))
        {
            const bool on = ! song.trackSolo[(size_t) t];
            if (! e.mods.isCtrlDown()) std::fill (song.trackSolo.begin(), song.trackSolo.end(), false);   // Ctrl: varias pistas en solo
            song.trackSolo[(size_t) t] = on;
        }
        else if (volR (h).expanded (4, 0).contains (p))
        {
            volTrack = t;
            if (e.getNumberOfClicks() > 1) { song.trackVol[(size_t) t] = 1.0f; volTrack = -1; }
            else { const auto v = volR (h); song.trackVol[(size_t) t] = jlimit (0.0f, 1.27f, 1.27f * (float) (p.x - v.getX()) / (float) v.getWidth()); repaint(); return; }
        }
        else return;
        owner.edited();
        repaint();
        return;
    }
    if (e.y >= tracksBottom()) return;
    if (tool != 0) { applyTool (e, false); return; }

    bool edge = false;
    auto* c = clipAt (e.getPosition(), edge);
    if (e.mods.isPopupMenu())
    {
        if (c != nullptr) { selectedId = c->id; repaint(); showClipMenu (c->id); }
        return;
    }
    if (c == nullptr || e.mods.isShiftDown())
    {
        PlaylistClip nc;
        if (c != nullptr) nc = *c; // Mayus + arrastrar = copiar
        else
        {
            nc.sequence = engine.getCurrentSequence();
            nc.track = jlimit (0, song.numTracks - 1, trackAt (e.y));
            nc.start = snapDown (xToTick (e.x));
            nc.length = (int) engine.getSequences()[(size_t) nc.sequence].lengthTicks();
            // una pista con bloques de un solo canal funciona como pista de ese canal
            for (auto& o : song.clips)
                if (o.track == nc.track) { nc.channel = o.channel; nc.note = o.note; }
        }
        nc.id = engine.nextClipId();
        song.clips.push_back (nc);
        c = &song.clips.back();
        edge = false;
        if (! engine.songMode.load()) owner.setSongMode (true); // el primer bloque activa el modo cancion
        owner.edited();
    }
    selectedId = c->id;
    dragId = c->id;
    dragStart0 = c->start;
    dragTrack0 = c->track;
    dragLen0 = c->length;
    dragX0 = e.x;
    dragY0 = e.y;
    drag = edge ? Drag::resize : Drag::move;
    repaint();
}

void PlaylistView::mouseDrag (const MouseEvent& e)
{
    if (drag == Drag::autoPoint)
    {
        auto& lanes = engine.editSong().automation;
        if (! isPositiveAndBelow (dragLane, (int) lanes.size())) return;
        auto& pts = lanes[(size_t) dragLane].points;
        if (! isPositiveAndBelow (dragPoint, (int) pts.size())) return;
        int64 t = snap (xToTick (e.x));
        const int64 lo = dragPoint > 0 ? pts[(size_t) dragPoint - 1].first + 1 : 0;
        const int64 hi = dragPoint + 1 < (int) pts.size() ? pts[(size_t) dragPoint + 1].first - 1 : (int64) 1 << 40;
        pts[(size_t) dragPoint] = { jlimit (lo, hi, t), laneValueAt (dragLane, e.y) };
        repaint();
        return;
    }
    if (drag == Drag::ruler || drag == Drag::loopA || drag == Drag::loopB || drag == Drag::loopMove)
    {
        auto& s = engine.editSong();
        const int g = jmax (24, snapTicks()), at = jmax (0, snap (xToTick (e.x)));
        if (drag == Drag::ruler)
        {
            if (std::abs (e.x - dragX0) < 5) return;
            const int a = snapDown (xToTick (jmin (dragX0, e.x))), b = snap (xToTick (jmax (dragX0, e.x)));
            s.loopStart = a; s.loopEnd = jmax (a + g, b); s.loop = true;
        }
        else if (drag == Drag::loopA) s.loopStart = jlimit (0, s.loopEnd - g, at);
        else if (drag == Drag::loopB) s.loopEnd = jmax (s.loopStart + g, at);
        else { s.loopStart = jmax (0, snap (dragStart0 + (int) std::round ((e.x - dragX0) / pxPerTick()))); s.loopEnd = s.loopStart + dragLen0; }
        repaint();
        return;
    }
    if (drag == Drag::trackA || drag == Drag::trackB)
    {
        auto& l = engine.editSong().trackLoop[(size_t) loopTrack];
        const int g = jmax (24, snapTicks()), at = jmax (0, snap (xToTick (e.x)));
        if (drag == Drag::trackA) l.start = jlimit (0, l.end - g, at); else l.end = jmax (l.start + g, at);
        repaint();
        return;
    }
    if (volTrack >= 0)
    {
        const auto v = volR (trackHeader (volTrack));
        engine.editSong().trackVol[(size_t) volTrack] = jlimit (0.0f, 1.27f, 1.27f * (float) (e.x - v.getX()) / (float) v.getWidth());
        repaint();
        return;
    }
    if (tool != 0 && dragId < 0) { if (e.getMouseDownX() >= gx()) applyTool (e, true); return; }
    if (dragId < 0) return;
    auto* c = findClip (dragId);
    if (c == nullptr) return;
    const int dt = (int) std::round ((e.x - dragX0) / pxPerTick());
    if (drag == Drag::resize)
        c->length = jmax (snapTicks() > 1 ? snapTicks() : 24, snap (dragStart0 + dragLen0 + dt) - c->start);
    else
    {
        c->start = jmax (0, snap (dragStart0 + dt));
        c->track = jlimit (0, engine.getSong().numTracks - 1, dragTrack0 + (int) std::round ((e.y - dragY0) / (double) trackH));
    }
    repaint();
}

void PlaylistView::mouseUp (const MouseEvent& e)
{
    if (drag == Drag::ruler && std::abs (e.x - dragX0) < 5)
    {
        // clic en la regla: ahi se pone la marca; si esta sonando, salta a ese punto
        drag = Drag::none;
        engine.playFrom = snapDown (xToTick (e.x));
        if (engine.isPlaying() && ! engine.isRecording() && engine.songMode.load()) engine.start (engine.playFrom, false);
        repaint();
        return;
    }
    if (drag != Drag::none || volTrack >= 0)
        owner.edited();
    volTrack = -1;
    drag = Drag::none;
    dragId = -1;
}

void PlaylistView::mouseDoubleClick (const MouseEvent& e)
{
    if (e.x < pickW()) return;
    if (e.x < gx() && e.y >= tracksTop() && e.y < tracksBottom())
    {
        const int t = trackAt (e.y);
        const auto h = trackHeader (t);
        if (volR (h).expanded (4, 0).contains (e.getPosition()) || msR (h, 0).contains (e.getPosition()) || msR (h, 1).contains (e.getPosition()) || ledR (h).contains (e.getPosition())) return;
        if (! isPositiveAndBelow (t, (int) engine.getSong().trackNames.size())) return;
        auto* w = new InAppAlert ("Nombre de la pista", {}, MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", engine.getSong().trackNames[(size_t) t], "Nombre:");
        w->addButton ("Aceptar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w, t] (int r) {
            if (r == 1)
            {
                engine.editSong().trackNames[(size_t) t] = w->getTextEditorContents ("name").trim();
                owner.edited();
                repaint();
            }
        }), true);
        return;
    }
    bool edge = false;
    if (auto* c = clipAt (e.getPosition(), edge))
    {
        owner.selectSequence (c->sequence);
        if (c->channel > 0) owner.selectChannel (c->channel);
        owner.refreshAll();
    }
}

void PlaylistView::mouseMove (const MouseEvent& e)
{
    bool edge = false;
    if (int lt = -1; e.x >= gx() && (tool == 0 || e.y < tracksTop()))
        if (const auto d = loopEdgeAt (e.getPosition(), lt); d != Drag::none) { setMouseCursor (d == Drag::loopMove ? MouseCursor::DraggingHandCursor : MouseCursor::LeftRightResizeCursor); return; }
    if (e.x >= gx() && e.y >= toolH && e.y < toolH + rulerH) { setMouseCursor (MouseCursor::IBeamCursor); return; }
    if (tool != 0 && e.x > gx()) { setMouseCursor (MouseCursor::CrosshairCursor); return; }
    if (const int lane = laneAt (e.y); lane >= 0 && e.x > gx())
    {
        setMouseCursor (pointAt (lane, e.getPosition()) >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::CrosshairCursor);
        return;
    }
    auto* c = e.x > gx() ? clipAt (e.getPosition(), edge) : nullptr;
    setMouseCursor (c == nullptr ? MouseCursor::NormalCursor : edge ? MouseCursor::LeftRightResizeCursor : MouseCursor::DraggingHandCursor);
}

void PlaylistView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.x < pickW())
    {
        pickScroll = jlimit (0, jmax (0, (int) pickItems().size() * 44 + 36 - (getHeight() - toolH)), pickScroll - (int) (w.deltaY * 160.0f));
        repaint();
        return;
    }
    if (e.mods.isCtrlDown())
    {
        const int anchor = xToTick (e.x);
        barW = jlimit (8.0, 600.0, barW * (w.deltaY > 0 ? 1.2 : 1.0 / 1.2));
        scrollTick = jmax (0, anchor - (int) ((e.x - gx()) / pxPerTick()));
    }
    else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        scrollTick = jmax (0, scrollTick - (int) ((w.deltaY + w.deltaX) * 4.0 * ticksPerBar4_4 * 48.0 / barW));
    else
        scrollTrack = jlimit (0, jmax (0, engine.getSong().numTracks - 2), scrollTrack - (w.deltaY > 0 ? 1 : -1));
    repaint();
}

// ============================================================================
void PlaylistView::showClipMenu (int clipId)
{
    auto* c = findClip (clipId);
    if (c == nullptr) return;
    const auto& seqs = engine.getSequences();
    if (! isPositiveAndBelow (c->sequence, (int) seqs.size())) return;
    const auto& sq = seqs[(size_t) c->sequence];
    PopupMenu m, chans, pats;
    m.addSectionHeader (clipLabel (*c));
    // canales con notas en el patron
    std::set<int> used, padNotes;
    for (auto& t : sq.tracks)
        if (! t.notes.empty())
        {
            used.insert (t.program);
            if (t.program == 0)
                for (auto& n : t.notes) padNotes.insert (n.note);
        }
    chans.addItem ("Todos los canales", true, c->channel < 0, [this, clipId] { if (auto* x = findClip (clipId)) { x->channel = -1; x->note = -1; owner.edited(); repaint(); } });
    for (int ch : used)
    {
        chans.addItem (owner.channelName (ch), true, c->channel == ch && c->note < 0,
                       [this, clipId, ch] { if (auto* x = findClip (clipId)) { x->channel = ch; x->note = -1; owner.edited(); repaint(); } });
        if (ch == 0)
            for (int n : padNotes)
                chans.addItem ("   Pad " + padLabel (n - PadSampler::baseNote) + " " + engine.getDrumSampler().getPad (n - PadSampler::baseNote).name, true, c->note == n,
                               [this, clipId, n] { if (auto* x = findClip (clipId)) { x->channel = 0; x->note = n; owner.edited(); repaint(); } });
    }
    m.addSubMenu ("Suena solo...", chans);
    for (int i = 0; i < (int) seqs.size(); ++i)
        pats.addItem (String (i + 1).paddedLeft ('0', 2) + " " + seqs[(size_t) i].name, true, i == c->sequence,
                      [this, clipId, i] { if (auto* x = findClip (clipId)) { x->sequence = i; owner.edited(); repaint(); } });
    m.addSubMenu ("Cambiar patron", pats);
    {
        PopupMenu gm;
        auto setG = [this, clipId] (int g) { if (auto* x = findClip (clipId)) { x->groove = g; engine.commit(); owner.edited(); repaint(); } };
        gm.addItem ("El del canal (rack)", true, c->groove == -2, [setG] { setG (-2); });
        gm.addItem ("Sin groove en este bloque", true, c->groove == -1, [setG] { setG (-1); });
        gm.addSeparator();
        for (int i = 0; i < (int) engine.grooves.size(); ++i)
            gm.addItem (engine.grooves[(size_t) i].name, true, c->groove == i, [setG, i] { setG (i); });
        PopupMenu amt;
        for (int a : { 25, 50, 75, 100 })
            amt.addItem (String (a) + " %", true, roundToInt (c->grooveAmount * 100) == a,
                         [this, clipId, a] { if (auto* x = findClip (clipId)) { x->grooveAmount = a / 100.0f; engine.commit(); owner.edited(); } });
        gm.addSubMenu ("Cantidad (si el bloque tiene su groove)", amt);
        m.addSubMenu ("Groove", gm);
    }
    m.addItem ("Dividir por canales", c->channel < 0, false, [this, clipId] { splitClipByChannels (engine, clipId, false); owner.edited(); repaint(); });
    m.addItem ("Dividir por canales y pads", c->channel < 0, false, [this, clipId] { splitClipByChannels (engine, clipId, true); owner.edited(); repaint(); });
    m.addItem ("Repetir este bloque en su pista (bucle de la pista)", [this, clipId] { if (auto* x = findClip (clipId)) setTrackLoop (x->track, true, x->start, x->end()); });
    m.addItem ("Repetir esta zona en toda la cancion (bucle global)", [this, clipId] { if (auto* x = findClip (clipId)) setRegion (x->start, x->end()); });
    m.addItem ("Duplicar a continuacion", [this, clipId] {
        if (auto* x = findClip (clipId))
        {
            auto d = *x;
            d.start = x->end();
            d.id = engine.nextClipId();
            engine.editSong().clips.push_back (d);
            selectedId = d.id;
            owner.edited();
            repaint();
        }
    });
    m.addItem ("Editar el patron (piano roll)", [this, clipId] {
        if (auto* x = findClip (clipId)) { owner.selectSequence (x->sequence); if (x->channel > 0) owner.selectChannel (x->channel); owner.refreshAll(); }
    });
    m.addSeparator();
    m.addItem ("Borrar bloque", [this, clipId] {
        auto& clips = engine.editSong().clips;
        clips.erase (std::remove_if (clips.begin(), clips.end(), [clipId] (auto& x) { return x.id == clipId; }), clips.end());
        if (selectedId == clipId) selectedId = -1;
        owner.edited();
        repaint();
    });
    m.showMenuAsync ({});
}

void PlaylistView::drawLoopIcon (Graphics& g, Rectangle<float> r, Colour c)
{
    Path p; const auto o = r.getCentre(); const float d = r.getWidth() * 0.42f;
    p.addCentredArc (o.x, o.y, d, d, 0, 0.75f, MathConstants<float>::twoPi - 0.15f, true);
    g.setColour (c); g.strokePath (p, PathStrokeType (1.7f));
    Path a; a.addTriangle (o.x - 0.5f, o.y - d - 3.0f, o.x - 0.5f, o.y - d + 3.0f, o.x + 4.0f, o.y - d); g.fillPath (a);
}

PlaylistView::Drag PlaylistView::loopEdgeAt (Point<int> p, int& track) const
{
    const auto& s = engine.getSong();
    if (p.y >= toolH && p.y < toolH + rulerH)
    {
        if (! (s.loopEnd > s.loopStart)) return Drag::none;
        const int a = tickToX (s.loopStart), b = tickToX (s.loopEnd);
        if (std::abs (p.x - b) <= 5) return Drag::loopB;
        if (std::abs (p.x - a) <= 5) return Drag::loopA;
        return p.x > a && p.x < b ? Drag::loopMove : Drag::none;
    }
    if (p.y < tracksTop() || p.y >= tracksBottom() || (p.y - tracksTop()) % trackH > 9) return Drag::none;
    track = trackAt (p.y);
    const auto l = s.loopOf (track);
    if (! l.active()) return Drag::none;
    return std::abs (p.x - tickToX (l.end)) <= 5 ? Drag::trackB : std::abs (p.x - tickToX (l.start)) <= 5 ? Drag::trackA : Drag::none;
}

void PlaylistView::drawLoops (Graphics& g)
{
    const auto& song = engine.getSong();
    const int top = tracksTop(), bottom = tracksBottom();
    const int64 len = (int64) song.lengthBars() * ticksPerBar4_4;
    Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (gx(), toolH, getWidth() - gx(), getHeight() - toolH);
    // bucle de cada pista: su zona, las repeticiones y lo que queda tapado detras
    for (int t = scrollTrack; t < scrollTrack + visibleTracks() && t < song.numTracks; ++t)
    {
        const auto l = song.loopOf (t);
        if (! l.active()) continue;
        const float y = (float) (top + (t - scrollTrack) * trackH), h = (float) trackH, x0 = (float) tickToX (l.start), x1 = (float) tickToX (l.end), xe = (float) tickToX (jmax (len, (int64) l.end));
        g.setColour (theme::waveBg.withAlpha (0.82f)); g.fillRect (x1, y + 1, (float) getWidth() - x1, h - 2);
        for (int64 k = l.len(); l.start + k < len; k += l.len())
        {
            for (auto& c : song.clips)
            {
                if (c.track != t) continue;
                const int64 a = jmax (c.start, l.start) + k, b = jmin ((int64) jmin (c.end(), l.end) + k, len);
                if (a >= b) continue;
                Rectangle<float> r ((float) tickToX (a), y + 1, (float) (tickToX (b) - tickToX (a)), h - 2);
                if (r.getRight() < gx() || r.getX() > getWidth()) continue;
                const auto col = clipColour (c.sequence, c.channel);
                g.setColour (col.withAlpha (song.audible (t) ? 0.30f : 0.12f)); g.fillRoundedRectangle (r.reduced (1, 0), 3.0f);
                g.setColour (col.withAlpha (0.55f)); g.drawRoundedRectangle (r.reduced (1.5f, 0.5f), 3.0f, 1.0f);
                if (r.getWidth() > 20) drawLoopIcon (g, Rectangle<float> (12, 12).withCentre (r.getCentre()), Colours::white.withAlpha (0.55f));
            }
        }
        g.setColour (theme::green.withAlpha (0.35f)); g.fillRect (x1, y, xe - x1, 2.0f);
        g.setColour (theme::green); g.fillRect (x0, y, x1 - x0, 4.0f);
        for (float x : { x0, x1 }) { g.fillRect (x - 1.0f, y, 2.0f, h); g.fillRoundedRectangle (x - 4.0f, y, 8.0f, 9.0f, 2.0f); }
    }
    // bucle global en la regla
    if (song.loopEnd > song.loopStart)
    {
        const float x0 = (float) tickToX (song.loopStart), x1 = (float) tickToX (song.loopEnd);
        const auto col = song.loop ? theme::amber : theme::textDim;
        g.setColour (col.withAlpha (0.40f)); g.fillRect (x0, (float) toolH, x1 - x0, (float) rulerH);
        g.setColour (col); g.fillRect (x0, (float) toolH, x1 - x0, 3.0f);
        for (float x : { x0, x1 }) { g.fillRoundedRectangle (x - 3.0f, (float) toolH, 6.0f, (float) rulerH, 2.0f); if (song.loop) { g.setColour (col.withAlpha (0.45f)); g.fillRect (x - 0.5f, (float) toolH + rulerH, 1.0f, (float) (bottom - toolH - rulerH)); g.setColour (col); } }
        if (song.loop) { g.setColour (Colours::black.withAlpha (0.28f)); g.fillRect ((float) gx(), (float) top, x0 - gx(), (float) (bottom - top)); g.fillRect (x1, (float) top, (float) getWidth() - x1, (float) (bottom - top)); }
        if (x1 - x0 > 46) drawLoopIcon (g, Rectangle<float> (13, 13).withCentre ({ (x0 + x1) * 0.5f, (float) toolH + 11.0f }), Colours::white);
    }
    if (engine.playFrom > 0 && ! song.hasRegion())
    {
        const float x = (float) tickToX (engine.playFrom); Path p; p.addTriangle (x, (float) toolH + 4, x, (float) toolH + rulerH, x + 9, (float) toolH + 12);
        g.setColour (theme::playhead.withAlpha (0.8f)); g.fillPath (p);
    }
}

void PlaylistView::setRegion (int start, int end)
{
    auto& s = engine.editSong();
    s.loopStart = start; s.loopEnd = end;
    if (end > start) s.loop = true;
    if (! engine.songMode.load()) owner.setSongMode (true);
    owner.edited();
    owner.refreshAll();
    repaint();
}

void PlaylistView::setTrackLoop (int track, bool on, int start, int end)
{
    auto& s = engine.editSong();
    if (! isPositiveAndBelow (track, (int) s.trackLoop.size())) return;
    auto& l = s.trackLoop[(size_t) track];
    if (end > start && start >= 0) { l.start = start; l.end = end; }
    else if (on && ! (l.end > l.start))
    {
        // sin zona todavia: el bloque elegido de esa pista o todo lo que tiene la pista, en compases enteros
        auto [a, b] = s.extentOf (track);
        if (auto* c = findClip (selectedId); c != nullptr && c->track == track) { a = c->start; b = c->end(); }
        if (b <= a) { a = 0; b = 4 * ticksPerBar4_4; }
        l.start = a; l.end = a + jmax (ticksPerBar4_4, (b - a + ticksPerBar4_4 - 1) / ticksPerBar4_4 * ticksPerBar4_4);
    }
    l.on = on;
    if (on && ! engine.songMode.load()) owner.setSongMode (true);
    owner.edited();
    repaint();
}

PopupMenu PlaylistView::regionMenu()
{
    const auto& s = engine.getSong();
    PopupMenu m;
    m.addSectionHeader ("Bucle de la cancion");
    m.addItem ("Repetir", true, s.loop, [this] { engine.editSong().loop = ! engine.getSong().loop; owner.edited(); owner.refreshAll(); repaint(); });
    m.addItem ("Toda la cancion", true, s.loop && ! s.hasRegion(), [this] { engine.editSong().loop = true; setRegion (0, 0); });
    if (auto* c = findClip (selectedId)) { const int a = c->start, b = c->end(); m.addItem ("La zona del bloque elegido", [this, a, b] { setRegion (a, b); }); }
    for (int n : { 1, 2, 4, 8, 16 }) m.addItem (String (n) + (n == 1 ? " compas" : " compases") + " desde el inicio de la zona", [this, n] { const int a = engine.getSong().loopEnd > engine.getSong().loopStart ? engine.getSong().loopStart : (int) engine.playFrom; setRegion (a, a + n * ticksPerBar4_4); });
    if (! s.sections.empty()) { PopupMenu q; for (auto& x : s.sections) { const int a = x.startBar * ticksPerBar4_4, b = (x.startBar + x.bars) * ticksPerBar4_4; q.addItem (x.name, [this, a, b] { setRegion (a, b); }); } m.addSubMenu ("Una seccion de la estructura", q); }
    return m;
}

void PlaylistView::showTrackLoopMenu (int t)
{
    const auto& s = engine.getSong(); const auto l = s.loopOf (t); const auto ext = s.extentOf (t);
    PopupMenu m;
    m.addSectionHeader ("Bucle de la pista");
    m.addItem ("Repetir", true, l.on, [this, t, l] { setTrackLoop (t, ! l.on); });
    m.addItem ("Todo lo que tiene la pista", ext.second > ext.first, false, [this, t, ext] { setTrackLoop (t, true, ext.first, ext.second); });
    if (auto* c = findClip (selectedId); c != nullptr && c->track == t) { const int a = c->start, b = c->end(); m.addItem ("El bloque elegido", [this, t, a, b] { setTrackLoop (t, true, a, b); }); }
    if (s.loopEnd > s.loopStart) m.addItem ("La misma zona que el bucle de la cancion", [this, t] { setTrackLoop (t, true, engine.getSong().loopStart, engine.getSong().loopEnd); });
    for (int n : { 1, 2, 4, 8, 16 }) { const int a = l.end > l.start ? l.start : ext.first; m.addItem (String (n) + (n == 1 ? " compas" : " compases"), [this, t, a, n] { setTrackLoop (t, true, a, a + n * ticksPerBar4_4); }); }
    m.addSeparator();
    m.addItem ("Quitar los bucles de todas las pistas", [this] { for (auto& x : engine.editSong().trackLoop) x.on = false; owner.edited(); repaint(); });
    m.showMenuAsync ({});
}

void PlaylistView::showAddLaneMenu()
{
    PopupMenu m;
    auto add = [this] (int ch, const String& param, float initial) {
        auto& lanes = engine.editSong().automation;
        for (auto& a : lanes)
            if (a.channel == ch && a.param == param) return; // ya existe
        SeqAutomation a;
        a.channel = ch;
        a.param = param;
        a.points.push_back ({ 0, initial });
        lanes.push_back (a);
        owner.edited();
        repaint();
    };
    for (int ch = 1; ch < engine.getNumInstruments() && ch < SequencerEngine::maxChannels; ++ch)
    {
        PopupMenu sub;
        sub.addItem ("Volumen", [add, ch, this] { add (ch, "vol", SequencerEngine::normFromVol (engine.channelVolume[(size_t) ch].load())); });
        sub.addItem ("Paneo", [add, ch, this] { add (ch, "pan", engine.channelPan[(size_t) ch].load() * 0.5f + 0.5f); });
        if (auto* pi = dynamic_cast<ParamInstrument*> (engine.getInstrument (ch)))
        {
            sub.addSeparator();
            for (int i = 0; i < pi->numParams(); ++i)
            {
                const auto& info = pi->getParamInfo()[(size_t) i];
                const float norm = (pi->get (i) - info.min) / jmax (1.0e-6f, info.max - info.min);
                sub.addItem ((info.group.isNotEmpty() ? info.group + ": " : String()) + info.name, [add, ch, id = info.id, norm] { add (ch, "p:" + id, norm); });
            }
        }
        if (auto* pl = dynamic_cast<PluginInstrument*> (engine.getInstrument (ch)))
        {
            sub.addSeparator();
            const auto& params = pl->getPlugin().getParameters();
            for (int i = 0; i < jmin (64, params.size()); ++i)
                sub.addItem (params[i]->getName (32), [add, ch, i, v = params[i]->getValue()] { add (ch, "vst:" + String (i), v); });
        }
        m.addSubMenu (owner.channelName (ch), sub);
    }
    if (engine.getNumInstruments() <= 1)
        m.addItem ("(anade un instrumento al Channel Rack primero)", false, false, [] {});
    m.showMenuAsync ({});
}

// ============================================================================
int PlaylistView::splitClipByChannels (SequencerEngine& eng, int clipId, bool splitPads) { return seq::splitClipByChannels (eng, clipId, splitPads); }
void PlaylistView::quantizeSong (Song& song, int grid) { seq::quantizeSong (song, grid); }
}
