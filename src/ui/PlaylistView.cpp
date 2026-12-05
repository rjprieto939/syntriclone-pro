#include "ui/PlaylistView.h"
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
    auto r = getLocalBounds().removeFromTop (toolH).reduced (2, 2);
    playSongBtn.setBounds (r.removeFromLeft (110));
    r.removeFromLeft (2);
    stopSongBtn.setBounds (r.removeFromLeft (50));
    r.removeFromLeft (2);
    recSongBtn.setBounds (r.removeFromLeft (44));
    r.removeFromLeft (8);
    snapBox.setBounds (r.removeFromLeft (190));
    r.removeFromLeft (4);
    quantBtn.setBounds (r.removeFromLeft (90));
    r.removeFromLeft (10);
    autoBtn.setBounds (r.removeFromLeft (130));
    r.removeFromLeft (4);
    splitBtn.setBounds (r.removeFromLeft (150));
    r.removeFromLeft (4);
    exportBtn.setBounds (r.removeFromLeft (170));
    r.removeFromLeft (4);
    grooveBtn.setBounds (r.removeFromLeft (80));
    r.removeFromLeft (4);
    structBtn.setBounds (r.removeFromLeft (100));
}

void PlaylistView::paint (Graphics& g)
{
    g.fillAll (Colour (0xff1e242b));
    g.setColour (theme::panel);
    g.fillRect (0, 0, getWidth(), toolH);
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
        if (x < headerW) continue;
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
                if (x < headerW) continue;
                const bool isBar = t % ticksPerBar4_4 == 0, isBeat = t % PPQ == 0;
                g.setColour (isBar ? ((t / ticksPerBar4_4) % 4 == 0 ? Colour (0xff4a5868) : Colour (0xff36414d)) : isBeat ? Colour (0xff2c353f) : Colour (0xff252d35));
                g.drawVerticalLine (x, (float) top, (float) endY);
            }
        else
            for (int b = firstBar; tickToX ((int64) b * ticksPerBar4_4) < getWidth(); ++b)
            {
                const int x = tickToX ((int64) b * ticksPerBar4_4);
                if (x < headerW) continue;
                g.setColour (b % 4 == 0 ? Colour (0xff4a5868) : Colour (0xff36414d));
                g.drawVerticalLine (x, (float) top, (float) endY);
            }
    }
    // guia de estructura (intro, verso, coro...)
    if (const int sh = sectionsH(); sh > 0)
    {
        const int y0 = toolH + rulerH;
        g.setColour (Colour (0xff181d22));
        g.fillRect (headerW, y0, getWidth() - headerW, sh);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (10.0f));
        g.drawText ("Estructura: " + song.structure, 4, y0, headerW - 8, sh, Justification::centredLeft, true);
        g.saveState();
        g.reduceClipRegion (headerW, y0, getWidth() - headerW, endY - y0);
        for (auto& sec : song.sections)
        {
            const int x0 = tickToX ((int64) sec.startBar * ticksPerBar4_4), x1 = tickToX ((int64) (sec.startBar + sec.bars) * ticksPerBar4_4);
            if (x1 < headerW || x0 > getWidth()) continue;
            const auto col = sectionColour (sec.name);
            g.setColour (col.withAlpha (0.07f));
            g.fillRect (x0, y0 + sh, x1 - x0, endY - y0 - sh);
            g.setColour (col.withAlpha (0.85f));
            g.fillRect (x0 + 1, y0 + 1, jmax (1, x1 - x0 - 2), sh - 2);
            g.setColour (col.brighter (0.3f).withAlpha (0.6f));
            g.drawVerticalLine (x0, (float) y0, (float) endY);
            g.setColour (Colours::black);
            g.setFont (theme::uiFont (11.0f));
            g.drawText (sec.name + "  (" + String (sec.bars) + ")", x0 + 4, y0, jmax (0, x1 - x0 - 6), sh, Justification::centredLeft, true);
        }
        g.restoreState();
    }
    // pistas
    for (int t = scrollTrack; t < scrollTrack + visibleTracks() && t < song.numTracks; ++t)
    {
        const int y = top + (t - scrollTrack) * trackH;
        Rectangle<int> hdr (0, y, headerW - 2, trackH - 1);
        const bool muted = isPositiveAndBelow (t, (int) song.trackMute.size()) && song.trackMute[(size_t) t];
        g.setColour (theme::panel);
        g.fillRect (hdr);
        theme::drawBevel (g, hdr, false);
        g.setColour (muted ? theme::textDim : theme::text);
        g.setFont (theme::uiFont (11.0f));
        const String nm = isPositiveAndBelow (t, (int) song.trackNames.size()) && song.trackNames[(size_t) t].isNotEmpty() ? song.trackNames[(size_t) t] : "Pista " + String (t + 1);
        g.drawText (nm, hdr.reduced (6, 0).withTrimmedRight (22), Justification::centredLeft, true);
        auto mb = Rectangle<int> (hdr.getRight() - 22, hdr.getY() + 4, 18, hdr.getHeight() - 8);
        g.setColour (muted ? theme::meterYellow : theme::panelLight);
        g.fillRect (mb);
        g.setColour (Colours::black);
        g.drawText ("M", mb, Justification::centred);
        g.setColour (Colour (0xff2a323b));
        g.drawHorizontalLine (y + trackH - 1, (float) headerW, (float) getWidth());
    }
    // bloques
    g.saveState();
    g.reduceClipRegion (headerW, top, getWidth() - headerW, bottom - top);
    for (auto& c : song.clips)
    {
        if (c.track < scrollTrack || c.track >= scrollTrack + visibleTracks()) continue;
        const auto r = clipRect (c);
        if (r.getRight() < headerW || r.getX() > getWidth()) continue;
        const bool muted = isPositiveAndBelow (c.track, (int) song.trackMute.size()) && song.trackMute[(size_t) c.track];
        auto col = colourFor (c.sequence, c.channel).withAlpha (muted ? 0.3f : 1.0f);
        g.setColour (col.darker (0.55f));
        g.fillRect (r.reduced (1));
        g.setColour (col);
        g.fillRect (r.reduced (1).removeFromTop (12));
        if (c.id == selectedId)
        {
            g.setColour (Colours::white);
            g.drawRect (r, 2);
        }
        if (isPositiveAndBelow (c.sequence, (int) seqs.size()))
        {
            const auto& sq = seqs[(size_t) c.sequence];
            const int64 plen = std::max<int64> (1, sq.lengthTicks());
            g.setColour (col.brighter (0.4f));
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
                        const int y = r.getY() + 13 + (hi - n.note) * (trackH - 16) / span;
                        g.fillRect (x, y, jmax (1, (int) (n.length * pxPerTick())), 2);
                    }
                }
            // marcas de repeticion del patron
            g.setColour (Colours::black.withAlpha (0.35f));
            for (int64 rep = c.start - (c.offset % plen) + plen; rep < c.end(); rep += plen)
                if (rep > c.start) g.drawVerticalLine (tickToX (rep), (float) r.getY() + 12, (float) r.getBottom() - 1);
        }
        g.setColour (Colours::black);
        g.setFont (theme::uiFont (10.0f, true));
        g.drawText (clipLabel (c), r.reduced (3, 0).removeFromTop (12), Justification::centredLeft, true);
    }
    g.restoreState();

    // carriles de automatizacion de la cancion
    for (int l = 0; l < (int) song.automation.size(); ++l)
    {
        const auto& a = song.automation[(size_t) l];
        const auto lr = laneRect (l);
        Rectangle<int> hdr (0, lr.getY(), headerW - 2, laneH - 1);
        g.setColour (Colour (0xff3a3550));
        g.fillRect (hdr);
        theme::drawBevel (g, hdr, false);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (11.0f, true));
        g.drawFittedText (laneTitle (a), hdr.reduced (6, 2), Justification::topLeft, 2);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (9.5f));
        g.drawText ("clic der.: borrar", hdr.reduced (6, 2), Justification::bottomLeft);
        auto area = lr.withTrimmedLeft (headerW).reduced (0, 4);
        g.setColour (Colour (0xff181c22));
        g.fillRect (area);
        g.setColour (Colour (0xff2a323b));
        g.drawHorizontalLine (lr.getBottom() - 1, 0.0f, (float) getWidth());
        if (a.points.empty()) continue;
        Path p;
        auto yOf = [&] (float v) { return (float) area.getBottom() - v * (float) area.getHeight(); };
        p.startNewSubPath ((float) headerW, yOf (a.points.front().second));
        for (auto& [t, v] : a.points) p.lineTo ((float) tickToX (t), yOf (v));
        p.lineTo ((float) getWidth(), yOf (a.points.back().second));
        g.saveState();
        g.reduceClipRegion (area);
        g.setColour (Colour (0xffc58bff));
        g.strokePath (p, PathStrokeType (1.6f));
        for (auto& [t, v] : a.points)
            g.fillEllipse ((float) tickToX (t) - 3.5f, yOf (v) - 3.5f, 7.0f, 7.0f);
        g.restoreState();
    }

    // cabezal (modo cancion)
    if (engine.isPlaying() && engine.songMode.load() && engine.getCurrentTick() >= 0)
    {
        const int64 len = std::max<int64> (1, engine.getPlayLength());
        const int x = tickToX (engine.getCurrentTick() % len);
        if (x >= headerW)
        {
            g.setColour (theme::playhead);
            g.drawVerticalLine (x, (float) toolH, (float) endY);
        }
    }
    if (song.clips.empty())
    {
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.0f));
        g.drawFittedText ("Clic: pinta el patron seleccionado (en una pista con bloques de un canal, pinta ese canal) - arrastrar: mover - borde: alargar\n"
                          "Mayus + arrastrar: copiar - clic derecho: menu (canal, dividir, borrar) - doble clic: editar el patron - Ctrl + rueda: zoom",
                          Rectangle<int> (headerW, top, getWidth() - headerW, jmax (40, bottom - top)), Justification::centred, 3);
    }
}

// ============================================================================
int PlaylistView::pointAt (int lane, Point<int> p) const
{
    const auto& a = engine.getSong().automation[(size_t) lane];
    const auto area = laneRect (lane).withTrimmedLeft (headerW).reduced (0, 4);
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
    const auto area = laneRect (lane).withTrimmedLeft (headerW).reduced (0, 4);
    return jlimit (0.0f, 1.0f, (float) (area.getBottom() - y) / (float) jmax (1, area.getHeight()));
}

void PlaylistView::mouseDown (const MouseEvent& e)
{
    drag = Drag::none;
    dragId = -1;
    auto& song = engine.editSong();
    if (const int sh = sectionsH(); sh > 0 && e.y >= toolH + rulerH && e.y < toolH + rulerH + sh && e.x >= headerW)
    {
        const int bar = xToTick (e.x) / ticksPerBar4_4;
        showSectionMenu (sectionAtBar (song, bar), bar);
        return;
    }
    if (e.y < tracksTop()) return;

    // carriles de automatizacion
    if (const int lane = laneAt (e.y); lane >= 0)
    {
        auto& pts = song.automation[(size_t) lane].points;
        if (e.x < headerW)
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
    if (e.x < headerW)
    {
        const int t = trackAt (e.y);
        if (isPositiveAndBelow (t, (int) song.trackMute.size()) && e.x > headerW - 26)
        {
            song.trackMute[(size_t) t] = ! song.trackMute[(size_t) t];
            owner.edited();
            repaint();
        }
        return;
    }
    if (e.y >= tracksBottom()) return;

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

void PlaylistView::mouseUp (const MouseEvent&)
{
    if (drag != Drag::none)
        owner.edited();
    drag = Drag::none;
    dragId = -1;
}

void PlaylistView::mouseDoubleClick (const MouseEvent& e)
{
    if (e.x < headerW && e.y >= tracksTop() && e.y < tracksBottom() && e.x < headerW - 26)
    {
        const int t = trackAt (e.y);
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
    if (const int lane = laneAt (e.y); lane >= 0 && e.x > headerW)
    {
        setMouseCursor (pointAt (lane, e.getPosition()) >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::CrosshairCursor);
        return;
    }
    auto* c = e.x > headerW ? clipAt (e.getPosition(), edge) : nullptr;
    setMouseCursor (c == nullptr ? MouseCursor::NormalCursor : edge ? MouseCursor::LeftRightResizeCursor : MouseCursor::DraggingHandCursor);
}

void PlaylistView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown())
    {
        const int anchor = xToTick (e.x);
        barW = jlimit (8.0, 600.0, barW * (w.deltaY > 0 ? 1.2 : 1.0 / 1.2));
        scrollTick = jmax (0, anchor - (int) ((e.x - headerW) / pxPerTick()));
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
