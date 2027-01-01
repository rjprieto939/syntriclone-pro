#include <set>
#include "ui/ColourPanel.h"
#include "ui/CreateView.h"
#include "seq/SampleChannel.h"
#include "ui/FillGenerator.h"
#include "ui/ChannelSettings.h"
#include "ui/PadSettings.h"
#include "ui/ProgramBrowser.h"
#include "ui/SampleRecorder.h"
#include "ui/LoopResynthWindow.h"
#include "ui/StylesWindow.h"
#include "ui/FM6Editor.h"
#include "ui/OB8Editor.h"
#include "ui/PolyMemoryEditor.h"
#include "ui/ThunderEditor.h"
#include "ui/SampleBrowser.h"
#include "ui/UiPrefs.h"
#include "ui/KitBuilder.h"
#include "ui/TruncateEditor.h"
#include "ui/DrumCloner.h"
#include "seq/FM6Synth.h"
#include "seq/OB8Synth.h"
#include "seq/SFXSynth.h"
#include "ui/ControllerLearn.h"
#include "ui/ToolWindow.h"
#include "seq/Synth.h"
#include "seq/PluginInstrument.h"
#include "seq/MusicTools.h"
#include "seq/Chords.h"
#include "seq/NativeSynths.h"
#include "seq/BeatProject.h"
#include "seq/KitImport.h"
#include "seq/LatinKits.h"
#include "seq/NativeSynths2.h"
#include "ui/SynthEditor.h"
#include "ui/ChopEditor.h"
#include "ui/GrooveWindow.h"
#include "ui/MpcMixer.h"
#include "ui/TrackCopyDialog.h"
#include "core/PluginPresets.h"
#include "ui/ToolWindow.h"
#include "ui/ParamDialog.h"

namespace syntri
{
using namespace juce;
using namespace syntri::seq;

namespace
{

    String bankLetter (int b) { return String::charToString ((juce_wchar) ('A' + jlimit (0, 3, b))); }
}

// ============================================================================
// LCD
// ============================================================================
void MpcLcd::paint (Graphics& g)
{
    auto r = getLocalBounds();
    const auto lcd = r.reduced (1);
    const Colour lcdInk = theme::lcdText.brighter (0.25f), lcdDim = theme::lcdText.withMultipliedBrightness (0.7f);
    g.setGradientFill (ColourGradient (theme::lcdBg.interpolatedWith (theme::wave, 0.16f), lcd.getCentreX(), lcd.getCentreY(), theme::lcdBg, 0.0f, 0.0f, true));
    g.fillRoundedRectangle (lcd.toFloat(), 7.0f);
    g.setColour (theme::wave.withAlpha (0.5f)); g.drawRoundedRectangle (lcd.toFloat().reduced (0.5f), 7.0f, 1.0f);

    const auto& seqs = engine.getSequences();
    const auto& sq = seqs[(size_t) engine.getCurrentSequence()];
    const auto tc = engine.timingCorrect;
    const auto spec = engine.getEngineSpec();
    const String state = engine.isCountingIn() ? "CUENTA" : engine.isRecording() ? (engine.overdub.load() ? "OVERDUB" : "REC") : engine.isPlaying() ? "PLAY" : "STOP";
    const Division rd = engine.repeatFollowsTC.load() ? tc.division : (Division) engine.repeatDivision.load();
    const int lv = engine.sixteenLevels.load();
    int voices = 0;
    for (int i = 0; i < engine.getNumInstruments(); ++i)
        voices += engine.getInstrument (i)->getActiveVoices();

    const auto midi = engine.midiActivity.load();
    if (midi != lastMidi) { lastMidi = midi; midiBlink = 6; }
    else if (midiBlink > 0) --midiBlink;

    StringArray lines {
        "SEQ:" + String (engine.getCurrentSequence() + 1).paddedLeft ('0', 2) + "-" + sq.name.substring (0, 18).paddedRight (' ', 18)
            + " BPM:" + String (engine.getTempo(), 1).paddedLeft (' ', 6) + "  " + String (sq.bars) + " COMP",
        "NOW:" + formatBBT (engine.isPlaying() ? engine.getPosition() : 0, sq.beatsPerBar)
            + "   " + state.paddedRight (' ', 8) + (engine.metronome.load() ? " CLICK" : "      ") + ((engine.songMode.load() ? engine.getSong().loop : sq.loop) ? " LOOP" : ""),
        "TIMING CORRECT:" + divisionName (tc.division).paddedRight (' ', 8) + "SWING:" + String (tc.swing) + "%  STR:" + String (tc.strength) + "%",
        "NOTE REPEAT:" + divisionName (rd).paddedRight (' ', 8) + (engine.noteRepeat.load() ? "[ON] " : "     ")
            + "16 LEV:" + (lv == 0 ? String ("OFF") : lv == 1 ? String ("VEL") : String ("TUNE")) + "  BANCO:" + bankLetter (engine.padBank.load()),
        Time::getMillisecondCounter() < flashUntil ? ">> " + flashText
                                                   : "MOTOR:" + spec.name + "  VOCES:" + String (voices) + "/" + String (spec.voices),
    };
    g.setFont (theme::monoFont (jmin (15.0f, (float) ((lcd.getHeight() - 8) / 5 - 2), (float) (lcd.getWidth() - 20) / 27.5f), true));   // caben 45 letras
    auto text = lcd.reduced (12, 6);
    const int lh = text.getHeight() / lines.size();
    for (int i = 0; i < lines.size(); ++i)
    {
        g.setColour (lcdInk);
        g.drawText (lines[i], text.getX(), text.getY() + i * lh, text.getWidth(), lh, Justification::centredLeft, false);
    }
    // Indicador MIDI USB
    auto led = Rectangle<int> (lcd.getRight() - 64, lcd.getY() + 6, 56, 14);
    g.setColour (midiBlink > 0 ? lcdInk : lcdDim.withAlpha (0.5f));
    g.setFont (theme::monoFont (11.0f, true));
    g.drawText (String (CharPointer_UTF8 ("MIDI \xe2\x97\x8f")), led, Justification::centredRight);
}

// ============================================================================
// Pads
// ============================================================================
PadGrid::PadGrid (SequencerEngine& e, CreateView& o) : engine (e), owner (o)
{
    startTimerHz (30);
    setTooltip ("Pads: clic (arriba = mas fuerte). Teclado del PC: Z X C V / A S D F / Q W E R / 1 2 3 4");
}

Rectangle<int> PadGrid::padRect (int i) const
{
    auto r = getLocalBounds().reduced (6);
    const int w = r.getWidth() / 4, h = r.getHeight() / 4;
    const int row = 3 - i / 4, col = i % 4; // pad 1 abajo a la izquierda, como la MPC
    return Rectangle<int> (r.getX() + col * w, r.getY() + row * h, w, h).reduced (4);
}

int PadGrid::padAt (Point<int> p) const
{
    for (int i = 0; i < 16; ++i)
        if (padRect (i).contains (p))
            return i;
    return -1;
}

void PadGrid::timerCallback()
{
    const int bank = engine.padBank.load();
    bool any = false;
    for (int i = 0; i < 64; ++i)
    {
        const int v = engine.padActivity[(size_t) i].exchange (0);
        if (v > 0) glow[(size_t) i] = v / 127.0f;
        else glow[(size_t) i] *= 0.82f;
        if (i / 16 == bank && glow[(size_t) i] > 0.01f) any = true;
    }
    if (any) repaint();
}

void PadGrid::paint (Graphics& g)
{
    const int bank = engine.padBank.load();
    auto& sampler = engine.getDrumSampler();
    for (int i = 0; i < 16; ++i)
    {
        const int pad = bank * 16 + i;
        auto r = padRect (i);
        const float gl = glow[(size_t) pad];
        const Colour pc = engine.padColour[(size_t) pad] != 0 ? Colour (engine.padColour[(size_t) pad]) : theme::palette ((pad / 4) % 4);
        const auto rf = r.toFloat().reduced (0.5f);
        const bool active = pad == engine.sixteenLevelsPad.load();
        g.setGradientFill (ColourGradient::vertical (theme::panelLight, rf.getY(), theme::panel, rf.getBottom()));
        g.fillRoundedRectangle (rf, 7.0f);
        if (gl > 0.01f)
        {
            g.setGradientFill (ColourGradient (pc.interpolatedWith (Colours::white, 0.5f).withAlpha (gl), rf.getCentreX(), rf.getCentreY(), pc.withAlpha (gl), rf.getX(), rf.getY(), true));
            g.fillRoundedRectangle (rf, 7.0f);
            g.setColour (pc.withAlpha (0.35f * gl)); g.drawRoundedRectangle (rf.expanded (1.5f), 8.0f, 3.0f);
        }
        g.setColour (active ? pc : pc.withAlpha (0.45f));
        g.drawRoundedRectangle (rf, 7.0f, active ? 2.0f : 1.0f);
        if (engine.liveHitChannel.load() == 0 && engine.liveHitPad.load() == pad)
        {
            // ultimo pad tocado desde el controlador (el sonido con el que se trabaja)
            g.setColour (theme::text);
            Path tri; const float tx = (float) r.getRight() - 14, ty = (float) r.getBottom() - 14;
            tri.addTriangle (tx, ty, tx, ty + 9, tx + 8, ty + 4.5f);
            g.fillPath (tri);
        }
        g.setColour (theme::text);
        g.setFont (theme::monoFont (12.0f, true));
        g.drawText (padLabel (pad), r.reduced (6, 4), Justification::topLeft);
        g.setFont (theme::uiFont (11.0f));
        g.setColour (gl > 0.4f ? Colours::white : theme::textDim.brighter (0.2f));
        const auto name = sampler.getPad (pad).name;
        g.drawFittedText (name, r.reduced (6, 4), Justification::bottomLeft, 2);
        if (engine.sixteenLevels.load() != 0)
        {
            g.setColour (theme::meterYellow);
            const int lt = SequencerEngine::levelTune (engine.sixteenLevels.load(), i);
            g.drawText (engine.sixteenLevels.load() == 1 ? "V" + String ((i + 1) * 8 - 1) : (lt > 0 ? "+" : "") + String (lt) + "st", r.reduced (6, 4), Justification::topRight);
        }
    }
}

void PadGrid::filesDropped (const StringArray& files, int x, int y)
{
    const int i = padAt ({ x, y });
    if (i < 0 || files.isEmpty() || ! owner.onPadFileDropped) return;
    // varios archivos: se reparten en pads consecutivos
    for (int k = 0; k < files.size() && i + k < 16; ++k)
        owner.onPadFileDropped (engine.padBank.load() * 16 + i + k, File (files[k]));
    repaint();
}

void PadGrid::itemDropped (const SourceDetails& d)
{
    const int i = padAt (d.localPosition.toInt());
    if (i < 0 || ! owner.onPadFileDropped) return;
    owner.onPadFileDropped (engine.padBank.load() * 16 + i, File (d.description.toString().substring (7)));
    repaint();
}

void ChannelRack::dropFile (const File& f, Point<int> p)
{
    if (! f.existsAsFile()) return;
    const auto rs = rows();
    const int i = (p.y - 24 + scroll) / rowH;
    if (p.y >= 24 && isPositiveAndBelow (i, (int) rs.size()))
    {
        const auto& row = rs[(size_t) i];
        if (row.isPad) { if (owner.onPadFileDropped) owner.onPadFileDropped (row.note - PadSampler::baseNote, f); owner.refreshAll(); return; }
        if (dynamic_cast<SampleChannel*> (engine.getInstrument (row.channel)) != nullptr) { owner.setChannelSample (row.channel, f); return; }
    }
    owner.newSamplerChannel (f);   // fuera de un canal Sampler: canal nuevo
}

void PadGrid::mouseDown (const MouseEvent& e)
{
    const int i = padAt (e.getPosition());
    if (i < 0) return;
    const int pad = engine.padBank.load() * 16 + i;
    if (e.mods.isPopupMenu())
    {
        engine.sixteenLevelsPad = pad;
        owner.showPadMenu (pad);
        return;
    }
    auto r = padRect (i);
    const int vel = e.mods.isShiftDown() ? 127 : jlimit (20, 127, 127 - (int) ((e.y - r.getY()) * 90.0f / jmax (1, r.getHeight())));
    mousePad = pad;
    if (engine.sixteenLevels.load() == 0)
        engine.sixteenLevelsPad = pad;
    engine.padInput (pad, vel);
    owner.selectChannel (engine.padChannel.load());
    repaint();
}

void PadGrid::mouseUp (const MouseEvent&)
{
    if (mousePad >= 0)
        engine.padInput (mousePad, 0);
    mousePad = -1;
}

// ============================================================================
// Channel Rack
// ============================================================================
std::vector<ChannelRack::Row> ChannelRack::rows() const
{
    std::vector<Row> r;
    // primero los instrumentos (Bajo 303, FM, Pluck, VSTi...), luego una fila para anadir y los 16 pads del banco
    for (int c = 1; c < engine.getNumInstruments(); ++c)
        r.push_back ({ c, 60, owner.channelName (c), false });
    const int bank = engine.padBank.load();
    auto& sampler = engine.getDrumSampler();
    for (int i = 0; i < 16; ++i)
    {
        const int pad = bank * 16 + i;
        r.push_back ({ 0, PadSampler::baseNote + pad, padLabel (pad) + "  " + sampler.getPad (pad).name, true });
    }
    return r;
}

Colour ChannelRack::rowColour (const Row& row) const
{
    if (row.isPad)
    {
        const int pad = (row.note - PadSampler::baseNote) & 63;
        return engine.padColour[(size_t) pad] != 0 ? Colour (engine.padColour[(size_t) pad]) : theme::palette (pad % 16);
    }
    if (isPositiveAndBelow (row.channel, SequencerEngine::maxChannels) && engine.channelColour[(size_t) row.channel] != 0)
        return Colour (engine.channelColour[(size_t) row.channel]);
    return theme::palette (jmax (0, row.channel - 1));
}

void ChannelRack::showColourMenu (int channel)
{
    if (! isPositiveAndBelow (channel, SequencerEngine::maxChannels)) return;
    static const uint32 cols[] = { 0xff5fb3ff, 0xffff7a5c, 0xff7ee07a, 0xffffc94a, 0xffc78bff, 0xff4fe0d0, 0xffff6fb5, 0xffa8d65a,
                                   0xffff9a3c, 0xff6f8dff, 0xffe8e06a, 0xff58c8a0, 0xffd98cff, 0xffff5a5a, 0xff8fd3ff, 0xffb7a07a };
    static const char* names[] = { "Azul", "Coral", "Verde", "Amarillo", "Violeta", "Turquesa", "Rosa", "Lima",
                                   "Naranja", "Indigo", "Limon", "Menta", "Lila", "Rojo", "Celeste", "Arena" };
    PopupMenu m;
    m.addSectionHeader ("Color del canal");
    for (int i = 0; i < 16; ++i)
    {
        PopupMenu::Item it (names[i]);
        it.itemID = i + 1;
        it.colour = Colour (cols[i]);
        it.isTicked = engine.channelColour[(size_t) channel] == cols[i];
        m.addItem (it);
    }
    m.addSeparator();
    m.addItem (100, "Automatico");
    m.showMenuAsync (PopupMenu::Options(), [this, channel] (int r) {
        if (r <= 0) return;
        static const uint32 c2[] = { 0xff5fb3ff, 0xffff7a5c, 0xff7ee07a, 0xffffc94a, 0xffc78bff, 0xff4fe0d0, 0xffff6fb5, 0xffa8d65a,
                                     0xffff9a3c, 0xff6f8dff, 0xffe8e06a, 0xff58c8a0, 0xffd98cff, 0xffff5a5a, 0xff8fd3ff, 0xffb7a07a };
        engine.channelColour[(size_t) channel] = r == 100 ? 0u : c2[r - 1];
        repaint();
    });
}

Rectangle<int> ChannelRack::btnRect (int y, int which) const
{
    static const int xs[] = { 286, 304, 322, 360, 266 };   // < > EDIT menu, piano roll
    static const int ws[] = { 16, 16, 36, 18, 18 };
    return { xs[which], y + 6, ws[which], rowH - 14 };
}

// ============================================================================
// Selector de patrones (FL Studio 4)
// ============================================================================
int PatternStrip::rightWidth() const { return 236 + 104 + (getWidth() >= 1000 ? 240 : 0); }

int PatternStrip::visibleCount() const
{
    return jmax (1, (getWidth() - patX0 - 60 - rightWidth()) / (btnW + 3));
}

PatternStrip::PatternStrip (seq::SequencerEngine& e, CreateView& o) : engine (e), owner (o)
{
    addAndMakeVisible (colours);
    colours.setColour (TextButton::buttonColourId, Colour (0xff0e7a9a));
    colours.setTooltip ("Tema, color de los pasos y color del canal o pad elegido");
    colours.onClick = [this] { ColourPanel::show (engine, engine.selectedChannel.load() == 0 ? padLabel (engine.sixteenLevelsPad.load()) : owner.channelName (engine.selectedChannel.load()), colours); };
    addAndMakeVisible (swing); addAndMakeVisible (grid);
    swing.setRange (50, 75, 1);
    swing.setTooltip ("Swing (el mismo de Timing Correct)");
    swing.onValueChange = [this] { owner.setSwing ((int) swing.getValue()); };
    grid.addItemList ({ "OFF", "1/4", "1/8", "1/8(3)", "1/16", "1/16(3)", "1/32", "1/32(3)" }, 1);
    grid.setTooltip ("Rejilla (la misma de Timing Correct)");
    grid.onChange = [this] { owner.setGrid (grid.getSelectedItemIndex()); };
    syncTiming();
}

void PatternStrip::syncTiming()
{
    if (! swing.isMouseButtonDown()) swing.setValue (engine.timingCorrect.swing, dontSendNotification);
    if (! grid.isPopupActive()) grid.setSelectedItemIndex ((int) engine.timingCorrect.division, dontSendNotification);
}

void PatternStrip::resized()
{
    auto r = getLocalBounds().reduced (8, 5);
    colours.setBounds (r.removeFromRight (92));
    r.removeFromRight (8 + 236);
    const bool wide = getWidth() >= 1000;
    swing.setVisible (wide); grid.setVisible (wide);
    if (wide) { grid.setBounds (r.removeFromRight (72)); r.removeFromRight (8); swing.setBounds (r.removeFromRight (110)); }
}

void PatternStrip::paint (Graphics& g)
{
    {
        Path clip; clip.addRoundedRectangle (0.0f, 0.0f, (float) getWidth(), (float) getHeight() + 10.0f, 8.0f);
        Graphics::ScopedSaveState ss (g); g.reduceClipRegion (clip);
        theme::drawPanelTop (g, getLocalBounds());
    }
    auto r = getLocalBounds().reduced (8, 6);
    g.setColour (theme::text);
    g.setFont (theme::uiFont (13.0f, true).withExtraKerningFactor (0.06f));
    g.drawText ("CHANNEL RACK", r.removeFromLeft (patX0 - 8 - 28), Justification::centredLeft);
    const auto& seqs = engine.getSequences();
    const int cur = engine.getCurrentSequence();
    auto btn = [&] (Rectangle<int> b, const String& t, bool on, Colour edge) {
        theme::drawPill (g, b.toFloat(), edge, on);
        g.setColour (on ? Colours::white : theme::text);
        g.setFont (theme::uiFont (12.0f, true));
        g.drawText (t, b, Justification::centred);
    };
    prevArea = r.removeFromLeft (24);
    btn (prevArea, "<", false, theme::bevelLight);
    r.removeFromLeft (4);
    const int vis = visibleCount();
    for (int i = first; i < jmin ((int) seqs.size(), first + vis); ++i)
    {
        auto b = r.removeFromLeft (btnW);
        r.removeFromLeft (3);
        const bool hasNotes = std::any_of (seqs[(size_t) i].tracks.begin(), seqs[(size_t) i].tracks.end(), [] (const Track& t) { return ! t.notes.empty(); });
        btn (b, String (i + 1), i == cur, i == cur ? theme::wave : hasNotes ? theme::wave.withAlpha (0.6f) : theme::bevelLight);
    }
    addArea = r.removeFromLeft (26);
    btn (addArea, "+", false, theme::green);
    r.removeFromLeft (3);
    nextArea = r.removeFromLeft (24);
    btn (nextArea, ">", false, theme::bevelLight);
    if (swing.isVisible()) { g.setColour (theme::textDim); g.setFont (theme::uiFont (12.0f)); g.drawText ("Swing", swing.getBounds().withWidth (44).translated (-46, 0), Justification::centredRight); }
    // derecha: compas y numero de compases
    auto right = getLocalBounds().reduced (8, 6).withTrimmedRight (100).removeFromRight (230);
    sigArea = right.removeFromRight (44);
    const int bpb = cur < (int) seqs.size() ? seqs[(size_t) cur].beatsPerBar : 4;
    btn (sigArea, String (bpb) + "/4", false, theme::bevelLight);
    right.removeFromRight (6);
    barsPlus = right.removeFromRight (24);
    btn (barsPlus, "+", false, theme::bevelLight);
    right.removeFromRight (3);
    barsArea = right.removeFromRight (62);
    g.setColour (theme::lcdBg); g.fillRoundedRectangle (barsArea.toFloat(), 5.0f);
    g.setColour (theme::bevelLight); g.drawRoundedRectangle (barsArea.toFloat().reduced (0.5f), 5.0f, 1.0f);
    g.setColour (theme::lcdText);
    g.setFont (theme::monoFont (12.0f, true));
    g.drawText (String (seqs[(size_t) cur].bars) + " COMP", barsArea, Justification::centred);
    right.removeFromRight (3);
    barsMinus = right.removeFromRight (24);
    btn (barsMinus, "-", false, theme::bevelLight);
    g.setColour (theme::textDim); g.setFont (theme::uiFont (12.0f));
    g.drawText ("Compases", right.withTrimmedRight (5), Justification::centredRight);
}

void PatternStrip::mouseDown (const MouseEvent& e)
{
    const auto p = e.getPosition();
    const int n = (int) engine.getSequences().size();
    if (prevArea.contains (p)) { owner.selectSequence (jmax (0, engine.getCurrentSequence() - 1)); return; }
    if (nextArea.contains (p)) { owner.selectSequence (jmin (n - 1, engine.getCurrentSequence() + 1)); return; }
    if (addArea.contains (p))
    {
        PopupMenu m;
        m.addItem ("Patron nuevo (vacio)", [this] { owner.newSequence (false); });
        m.addItem ("Clonar el patron actual (todas las pistas)", [this] { owner.newSequence (true); });
        m.addItem ("Copiar pistas elegidas a otro patron...", [this] { owner.showTrackCopy(); });
        m.showMenuAsync ({});
        return;
    }
    const int bars = engine.getSequences()[(size_t) engine.getCurrentSequence()].bars;
    if (barsMinus.contains (p)) { owner.setBars (bars <= 1 ? 1 : bars - 1); return; }
    if (barsPlus.contains (p)) { owner.setBars (jmin (256, bars + 1)); return; }
    if (barsArea.contains (p))
    {
        PopupMenu m;
        for (int b : { 1, 2, 4, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256 })
            m.addItem (String (b) + " compases", true, b == bars, [this, b] { owner.setBars (b); });
        m.showMenuAsync ({});
        return;
    }
    if (sigArea.contains (p))
    {
        PopupMenu m;
        for (int b : { 2, 3, 4, 5, 6, 7 })
            m.addItem (String (b) + "/4", [this, b] {
                engine.currentSequence().beatsPerBar = b;
                owner.edited();
                owner.refreshAll();
            });
        m.showMenuAsync ({});
        return;
    }
    // botones de patron
    const int idx = (p.x - patX0 - 8) / (btnW + 3) + first;
    if (p.x >= patX0 + 8 && idx < jmin (n, first + visibleCount()))
    {
        if (e.mods.isPopupMenu())
        {
            owner.selectSequence (idx);
            PopupMenu m;
            m.addItem ("Clonar este patron", [this] { owner.newSequence (true); });
            m.addItem ("Borrar notas del patron", [this] {
                for (auto& t : engine.currentSequence().tracks) t.notes.clear();
                owner.edited();
                owner.refreshAll();
            });
            m.showMenuAsync ({});
        }
        else
            owner.selectSequence (idx);
    }
}

void PatternStrip::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    const int n = (int) engine.getSequences().size();
    first = jlimit (0, jmax (0, n - visibleCount()), first + (w.deltaY < 0 ? 1 : -1));
    repaint();
}

void ChannelRack::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    owner.scrollRack ((int) (-w.deltaY * 240.0f));
}

int ChannelRack::rowYOfChannel (int channel) const
{
    const auto r = rows();
    for (size_t i = 0; i < r.size(); ++i)
        if (! r[i].isPad && r[i].channel == channel)
            return (int) i * rowH;
    return 0;
}

int ChannelRack::numSteps() const
{
    return (int) std::max<int64> (1, engine.getSequences()[(size_t) engine.getCurrentSequence()].lengthTicks() / 24);
}

int ChannelRack::visibleSteps() const
{
    const int ns = numSteps();
    const int w = getWidth() - headerW - 8;
    if (w <= 0 || (float) w / ns >= 14.0f) return ns;
    const int bars = jmax (1, w / (16 * 14));
    return jmin (ns, bars * 16);
}

int ChannelRack::firstStep() const
{
    const int vis = visibleSteps(), ns = numSteps();
    const int pages = jmax (1, (ns + vis - 1) / vis);
    return jlimit (0, pages - 1, stepPage) * vis;
}

int ChannelRack::getIdealHeight() const { return (int) rows().size() * rowH + 26; }

int ChannelRack::stepAt (int x) const
{
    const int w = getWidth() - headerW - 8;
    const int vis = visibleSteps(), first = firstStep();
    const float sw = (float) w / vis;
    const int s = (int) ((x - headerW) / sw);
    return x < headerW ? -1 : jlimit (0, numSteps() - 1, first + jlimit (0, vis - 1, s));
}

bool ChannelRack::isLiveRow (int channel, bool isPad, int note) const
{
    const int hc = engine.liveHitChannel.load(), hp = engine.liveHitPad.load();
    if (hc < 0) return false;
    if (isPad) return hc == 0 && hp == ((note - PadSampler::baseNote) & 63);
    return hc == channel && channel > 0;
}

void ChannelRack::tickMeters()
{
    bool dirty = false;
    auto fall = [&dirty] (float& lv, float pk) {
        const float nv = jmax (pk, lv * 0.80f);
        if (std::abs (nv - lv) > 0.002f || (nv < 0.002f && lv > 0)) dirty = true;
        lv = nv < 0.002f ? 0.0f : nv;
    };
    for (int c = 0; c < SequencerEngine::maxChannels && c < 64; ++c)
        fall (chLvl[(size_t) c], engine.channelPeakRack[(size_t) c].exchange (0.0f));
    auto& smp = engine.getDrumSampler();
    for (int p = 0; p < 64; ++p)
        fall (padLvl[(size_t) p], smp.padPeakRack[(size_t) p].exchange (0.0f));
    const int hits = engine.liveHitCount.load();
    if (hits != lastHitCount)
    {
        lastHitCount = hits;
        hitGlow = 1.0f;
        dirty = true;
        // si el sonido tocado esta fuera de la vista del rack, se desplaza hasta el
        const int hp = engine.liveHitPad.load(), hc = engine.liveHitChannel.load();
        const auto rs = rows();
        for (size_t i = 0; i < rs.size(); ++i)
            if (isLiveRow (rs[i].channel, rs[i].isPad, rs[i].note))
            {
                const int y = 24 + (int) i * rowH - scroll;
                if (y < 24 || y + rowH > getHeight())
                    scroll = jlimit (0, jmax (0, getIdealHeight() - getHeight()), (int) i * rowH - getHeight() / 3);
                break;
            }
        ignoreUnused (hp, hc);
    }
    else if (hitGlow > 0.0f) { hitGlow = hitGlow < 0.05f ? 0.0f : hitGlow * 0.85f; dirty = true; }
    if (dirty) repaint();
}

bool ChannelRack::isRollRow (const Row& row) const
{
    const auto& sq = engine.getSequences()[(size_t) engine.getCurrentSequence()];
    if (row.isPad || ! isPositiveAndBelow (row.channel, (int) sq.tracks.size())) return false;
    for (auto& n : sq.tracks[(size_t) row.channel].notes)
        if (n.note != row.note || n.length > 30 || ((n.tick / 24) % 2 == 0 && n.tick % 24 != 0)) return true;   // un paso: Do central, corto y en su sitio
    return false;
}

void ChannelRack::drawMiniRoll (Graphics& g, Rectangle<int> r, const Track& t, int first, int vis, Colour c) const
{
    g.setColour (theme::waveBg);
    g.fillRoundedRectangle (r.toFloat(), 4.0f);
    g.setColour (theme::grid.withAlpha (0.7f));
    for (int yy = r.getY() + 5; yy < r.getBottom() - 2; yy += 5) g.drawHorizontalLine (yy, (float) r.getX(), (float) r.getRight());
    const double px = (double) r.getWidth() / (vis * 24);
    for (int s = 4; s < vis; s += 4)
    {
        g.setColour (Colours::white.withAlpha ((first + s) % 16 == 0 ? 0.20f : 0.07f));
        g.drawVerticalLine (r.getX() + (int) (s * 24 * px), (float) r.getY(), (float) r.getBottom());
    }
    int lo = 127, hi = 0;
    for (auto& n : t.notes) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
    const float in = (float) r.getHeight() - 4.0f;
    const float span = (float) jmax (1, hi - lo), h = jlimit (2.0f, 5.0f, in / (span + 1.0f));
    Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (r);
    for (auto& n : t.notes)
    {
        const double x = (double) (n.tick - (int64) first * 24) * px, w = jmax (2.0, n.length * px - 1.0);
        if (x + w < 0 || x > r.getWidth()) continue;
        const float y = hi == lo ? (float) r.getCentreY() - h * 0.5f : (float) r.getY() + 2.0f + (in - h) * (float) (hi - n.note) / span;
        const Colour nc = n.muted ? Colours::grey : theme::notesByPitch ? theme::palette (n.note % 12) : c;
        g.setColour (nc.withAlpha (0.22f)); g.fillRoundedRectangle ((float) (r.getX() + x) - 1.0f, y - 1.0f, (float) w + 2.0f, h + 2.0f, 2.0f);
        g.setColour (nc.brighter (0.15f).withMultipliedBrightness (0.6f + 0.4f * (float) n.velocity / 127.0f));
        g.fillRoundedRectangle ((float) (r.getX() + x), y, (float) w, h, jmin (1.5f, h * 0.5f));
    }
    g.setColour (theme::bevelLight.withAlpha (0.8f));
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 4.0f, 1.0f);
}

void ChannelRack::paint (Graphics& g)
{
    g.fillAll (theme::panel.interpolatedWith (theme::background, 0.4f));
    const auto rs = rows();
    const auto& sq = engine.getSequences()[(size_t) engine.getCurrentSequence()];
    const int ns = numSteps();
    const int vis = visibleSteps();
    const float sw = (float) (getWidth() - headerW - 8) / vis;
    const int playStep = engine.isPlaying() ? (int) ((engine.getPosition() % std::max<int64> (1, sq.lengthTicks())) / 24) : -1;
    if (playStep >= 0 && vis < ns && (playStep < firstStep() || playStep >= firstStep() + vis))
        stepPage = playStep / vis;   // la pagina sigue a la reproduccion
    const int first = firstStep();
    auto pill = [&g] (Rectangle<int> r, const String& t, Colour edge, bool on, float size) {
        theme::drawPill (g, r.toFloat(), edge, on);
        g.setColour (on ? Colours::white : edge == theme::bevelLight ? theme::text : edge.interpolatedWith (Colours::white, 0.45f));
        g.setFont (theme::uiFont (size, true));
        g.drawText (t, r, Justification::centred);
    };

    for (size_t i = 0; i < rs.size(); ++i)
    {
        const int y = 24 + (int) i * rowH - scroll;
        if (y + rowH < 22 || y > getHeight()) continue;
        const auto& row = rs[i];
        const Colour rc = rowColour (row);
        const int pad = (row.note - PadSampler::baseNote) & 63;
        const bool known = isPositiveAndBelow (row.channel, SequencerEngine::maxChannels);
        const bool sel = engine.selectedChannel.load() == row.channel && (! row.isPad || engine.sixteenLevelsPad.load() == row.note - PadSampler::baseNote);
        const bool muted = row.isPad ? engine.getDrumSampler().padMute[(size_t) pad].load() : known && engine.channelMute[(size_t) row.channel].load();
        const bool soloed = row.isPad ? engine.getDrumSampler().padSolo[(size_t) pad].load() : known && engine.channelSolo[(size_t) row.channel].load();
        const Rectangle<int> bar (2, y, getWidth() - 6, rowH - 3);
        g.setGradientFill (ColourGradient::vertical (theme::panelLight.interpolatedWith (theme::panel, 0.45f), (float) y, theme::panel, (float) bar.getBottom()));
        g.fillRoundedRectangle (bar.toFloat(), 6.0f);
        const bool live = isLiveRow (row.channel, row.isPad, row.note);
        if (live) { g.setColour (rc.withAlpha (0.08f + 0.30f * hitGlow)); g.fillRoundedRectangle (bar.toFloat(), 6.0f); }
        g.setColour (sel ? theme::wave : live ? rc.withAlpha (0.8f) : theme::bevelLight.withAlpha (0.55f));
        g.drawRoundedRectangle (bar.toFloat().reduced (0.5f), 6.0f, sel ? 1.4f : 1.0f);

        // luz de encendido (clic = mute), M y S
        {
            const auto led = ledRect (y).toFloat().withSizeKeepingCentre (9.0f, 9.0f);
            const Colour lc = muted ? theme::bevelLight : theme::green;
            if (! muted) { g.setColour (lc.withAlpha (0.25f)); g.fillEllipse (led.expanded (3.0f)); }
            g.setColour (lc); g.fillEllipse (led);
        }
        pill (msRect (y, 0), "M", muted ? theme::amber : theme::bevelLight, muted, 10.0f);
        pill (msRect (y, 1), "S", soloed ? theme::green : theme::bevelLight, soloed, 10.0f);
        if (! row.isPad && known)
        {
            drawKnob (g, knobRect (y, 0), SequencerEngine::normFromVol (engine.channelVolume[(size_t) row.channel].load()), false, theme::wave);
            drawKnob (g, knobRect (y, 1), engine.channelPan[(size_t) row.channel].load() * 0.5f + 0.5f, true, theme::wave);
        }
        else if (row.isPad)
        {
            const auto pd = engine.getDrumSampler().getPad (pad);
            drawKnob (g, knobRect (y, 0), pd.level, false, theme::wave);
            drawKnob (g, knobRect (y, 1), pd.pan * 0.5f + 0.5f, true, theme::wave);
        }
        // nombre, en el color del canal
        {
            const auto nr = nameRect (y, row.isPad).toFloat();
            const float k = muted ? 0.45f : 1.0f;
            g.setGradientFill (ColourGradient::vertical (theme::panel.interpolatedWith (rc, 0.45f * k), nr.getY(), theme::panel.interpolatedWith (rc, 0.22f * k), nr.getBottom()));
            g.fillRoundedRectangle (nr, 5.0f);
            if (sel) { g.setColour (rc.withAlpha (0.3f)); g.drawRoundedRectangle (nr.expanded (1.0f), 6.0f, 2.0f); }
            g.setColour (rc.withMultipliedAlpha (k)); g.drawRoundedRectangle (nr.reduced (0.5f), 5.0f, 1.3f);
            g.setColour (muted ? theme::textDim : Colours::white);
            g.setFont (theme::uiFont (12.5f));
            g.drawFittedText (row.name, nr.toNearestInt().reduced (6, 0), Justification::centred, 1, 0.75f);
        }
        if (! row.isPad)
        {
            // botones del canal: piano roll, preset anterior / siguiente, editar sonido, cambiar instrumento
            const char* labels[] = { "<", ">", "EDIT", "\xe2\x96\xbe" };
            for (int b = 0; b < 4; ++b) pill (btnRect (y, b), String (CharPointer_UTF8 (labels[b])), b == 2 ? theme::green : theme::bevelLight, false, b == 2 ? 10.0f : 11.0f);
            const auto pr = btnRect (y, 4);
            pill (pr, {}, theme::bevelLight, false, 10.0f);
            const auto k = pr.toFloat().reduced (3.5f, 4.5f);
            g.setColour (theme::text); g.fillRect (k);
            g.setColour (theme::panel);
            for (int q = 1; q < 3; ++q) { const float x = k.getX() + (float) q * k.getWidth() / 3.0f; g.fillRect (x - 0.5f, k.getY(), 1.0f, k.getHeight()); g.fillRect (x - 1.5f, k.getY(), 3.0f, k.getHeight() * 0.55f); }
        }
        if (known && engine.channelGroove[(size_t) row.channel].groove >= 0 && (! row.isPad || row.note == PadSampler::baseNote + engine.padBank.load() * 16))
        {
            const auto nr = nameRect (y, row.isPad);   // groove activo en el canal
            pill ({ nr.getRight() - 17, nr.getY() + 5, 14, nr.getHeight() - 10 }, "G", theme::violet, true, 9.5f);
        }
        // medidor vertical con el color del canal (clic = cambiar el color)
        {
            const float pk = row.isPad ? padLvl[(size_t) pad] : (isPositiveAndBelow (row.channel, 64) ? chLvl[(size_t) row.channel] : 0.0f);
            const auto mr = colourRect (y).toFloat();
            g.setColour (theme::lcdBg); g.fillRoundedRectangle (mr, 3.0f);
            const float norm = pk > 0.0f ? jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (pk, -60.0f) + 60.0f) / 63.0f) : 0.0f;
            g.setColour (rc.withAlpha (0.35f)); g.drawRoundedRectangle (mr.reduced (0.5f), 3.0f, 1.0f);
            if (norm > 0.0f) { g.setColour (pk >= 0.99f ? theme::red : rc.brighter (0.2f)); g.fillRoundedRectangle (mr.withTop (mr.getBottom() - mr.getHeight() * norm), 3.0f); }
        }

        const Track* t = isPositiveAndBelow (row.channel, (int) sq.tracks.size()) ? &sq.tracks[(size_t) row.channel] : nullptr;
        if (t != nullptr && isRollRow (row))
        {
            const Rectangle<int> lane (headerW + 1, y + 3, (int) (vis * sw) - 2, rowH - 9);
            drawMiniRoll (g, lane, *t, first, vis, rc);
            if (playStep >= first && playStep < first + vis)
            {
                g.setColour (Colours::white.withAlpha (0.8f));
                g.fillRect ((float) headerW + (float) (playStep - first) * sw, (float) lane.getY(), 1.5f, (float) lane.getHeight());
            }
            continue;
        }
        for (int s = first; s < first + vis; ++s)
        {
            bool on = false;
            int vel = 100;
            int len = 0;
            if (t != nullptr)
                for (auto& n : t->notes)
                    if (n.note == row.note && n.tick >= s * 24 && n.tick < (s + 1) * 24) { on = true; vel = n.velocity; len = n.length; break; }
            const bool beatB = (s / 4) % 2 != 0;
            const float x = (float) headerW + (float) (s - first) * sw;
            if (beatB) { g.setColour (theme::hot.withAlpha (0.07f)); g.fillRect (x, (float) y + 2.0f, sw, (float) rowH - 7.0f); }
            const auto cell = Rectangle<float> (x + 1.5f, (float) y + 3.0f, sw - 3.0f, (float) rowH - 9.0f);
            const float cr = jmin (4.0f, cell.getWidth() * 0.25f);
            const bool accent = on && vel >= 110;
            if (on)
            {
                const Colour c = (accent ? theme::stepAccent : theme::stepOn).withMultipliedBrightness (0.55f + 0.45f * jmin (1.0f, (float) vel / 100.0f));
                g.setColour (c.withAlpha (0.28f)); g.fillRoundedRectangle (cell.expanded (1.8f), cr + 1.5f);
                g.setGradientFill (ColourGradient (c.interpolatedWith (Colours::white, 0.45f), cell.getCentreX(), cell.getCentreY(), c, cell.getX(), cell.getY(), true));
                g.fillRoundedRectangle (cell, cr);
                g.setColour (c.brighter (0.5f)); g.drawRoundedRectangle (cell.reduced (0.5f), cr, 1.0f);
            }
            else
            {
                const auto a = theme::panelLight.interpolatedWith (theme::hot, beatB ? 0.16f : 0.0f).brighter (0.10f);
                g.setGradientFill (ColourGradient::vertical (a, cell.getY(), a.darker (0.35f), cell.getBottom()));
                g.fillRoundedRectangle (cell, cr);
            }
            g.setColour (theme::bevelDark.withAlpha (on ? 0.55f : 0.8f));
            g.fillRoundedRectangle (cell.getCentreX() - cell.getWidth() * 0.24f, cell.getY() + 4.0f, cell.getWidth() * 0.48f, 2.0f, 1.0f);
            if (on && len > 24)
            {
                // slide / legato: flecha hacia el paso siguiente
                g.setColour (Colours::white.withAlpha (0.9f));
                g.drawLine (cell.getCentreX(), cell.getBottom() - 4, cell.getRight() + 2, cell.getBottom() - 4, 2.0f);
            }
            if (s == playStep) { g.setColour (Colours::white.withAlpha (0.35f)); g.fillRoundedRectangle (cell, cr); }
        }
    }

    // cabecera: anadir canal, acento, slide y regla de pasos (encima de las filas al desplazar)
    g.setColour (theme::panel);
    g.fillRect (0, 0, getWidth(), 23);
    pill (plusRect(), "+  ANADIR CANAL", theme::green, false, 10.5f);
    for (int t = 0; t < 2; ++t) pill (toolRect (t), t == 0 ? "ACENTO" : "SLIDE", stepTool == t + 1 ? (t == 0 ? theme::stepAccent : theme::wave) : theme::bevelLight, stepTool == t + 1, 10.5f);
    g.setFont (theme::monoFont (10.5f));
    for (int s = first; s < first + vis; s += 4)
    {
        g.setColour (s % 16 == 0 ? theme::text : theme::textDim);
        g.drawText (String (s / 16 + 1) + "." + String ((s % 16) / 4 + 1), headerW + (int) ((s - first) * sw) + 3, 4, 40, 14, Justification::centredLeft);
    }
    if (vis < ns)
    {
        for (int b = 0; b < 2; ++b) pill (pageRect (b), b == 0 ? "<" : ">", theme::bevelLight, false, 12.0f);   // paginas de compases
        const auto box = Rectangle<int> (pageRect (0).getX() - 104, 2, 100, 18);
        g.setColour (theme::panel); g.fillRect (box);
        g.setColour (theme::lcdText); g.setFont (theme::monoFont (10.0f, true));
        g.drawText ("COMP " + String (first / 16 + 1) + "-" + String ((first + vis - 1) / 16 + 1) + "/" + String ((ns + 15) / 16), box, Justification::centredRight);
    }
}

void ChannelRack::toggleStep (const Row& row, int step, int forceMode, int special)
{
    if (row.channel < 0) return;
    auto& sq = engine.currentSequence();
    engine.ensureTracks();
    auto& notes = sq.tracks[(size_t) row.channel].notes;
    auto it = std::find_if (notes.begin(), notes.end(), [&] (const Note& n) { return n.note == row.note && n.tick >= step * 24 && n.tick < (step + 1) * 24; });
    const bool exists = it != notes.end();
    if (special != 0 && exists)
    {
        if (special == 1) it->velocity = it->velocity >= 110 ? 100 : 127;            // acento
        else it->length = it->length > 24 ? (row.isPad ? 12 : 22) : 30;             // slide (se solapa con el siguiente)
        owner.edited();
        return;
    }
    const int mode = special != 0 ? 1 : forceMode != 0 ? forceMode : (exists ? -1 : 1);
    if (mode < 0 && exists)
        notes.erase (it);
    else if (mode > 0 && ! exists)
    {
        Note n;
        n.tick = step * 24;
        // los pasos impares siguen el swing activo (como el secuenciador por pasos de la MPC)
        TimingCorrect tc = engine.timingCorrect;
        tc.division = Division::q16;
        if (step & 1) n.tick += tc.swingOffsetTicks();
        n.length = row.isPad ? 12 : 22;
        n.note = row.note;
        n.velocity = special == 1 ? 127 : 100;
        if (special == 2) n.length = 30;
        n.id = engine.nextNoteId();
        notes.push_back (n);
        sq.tracks[(size_t) row.channel].sort();
    }
    paintMode = mode;
    owner.edited();
}

Rectangle<int> ChannelRack::knobRect (int y, int type) const
{
    return { type == 0 ? 98 : 66, y + 2, 30, rowH - 7 };   // paneo y luego volumen
}

void ChannelRack::drawKnob (Graphics& g, Rectangle<int> r, float v, bool bipolar, Colour c)
{
    const auto b = r.toFloat().withSizeKeepingCentre (25.0f, 25.0f);
    const auto c0 = b.getCentre();
    const float a0 = MathConstants<float>::pi * 1.25f, a1 = MathConstants<float>::pi * 2.75f;
    const float av = a0 + (a1 - a0) * jlimit (0.0f, 1.0f, v);
    Path back, arc;
    back.addCentredArc (c0.x, c0.y, 11.0f, 11.0f, 0.0f, a0, a1, true);
    g.setColour (theme::bevelDark); g.strokePath (back, PathStrokeType (2.6f));
    const float from = bipolar ? (a0 + a1) * 0.5f : a0;
    arc.addCentredArc (c0.x, c0.y, 11.0f, 11.0f, 0.0f, jmin (from, av), jmax (from, av), true);
    g.setColour (c); g.strokePath (arc, PathStrokeType (2.3f));
    g.setGradientFill (ColourGradient::vertical (theme::panelLight.brighter (0.12f), c0.y - 8.0f, theme::panel, c0.y + 8.0f));
    g.fillEllipse (c0.x - 8.2f, c0.y - 8.2f, 16.4f, 16.4f);
    g.setColour (Colours::white);
    g.drawLine (c0.x + 2.0f * std::sin (av), c0.y - 2.0f * std::cos (av), c0.x + 7.2f * std::sin (av), c0.y - 7.2f * std::cos (av), 1.6f);
}

void ChannelRack::mouseUp (const MouseEvent&)
{
    knobPad = -1;
    if (knobChannel >= 0)
    {
        engine.autoTouched[(size_t) knobChannel] = 0;
        knobChannel = -1;
    }
}

void ChannelRack::mouseDown (const MouseEvent& e)
{
    if (plusRect().contains (e.getPosition()))
    {
        owner.showInstrumentPicker (-1);
        return;
    }
    if (visibleSteps() < numSteps())
        for (int b = 0; b < 2; ++b)
            if (pageRect (b).contains (e.getPosition()))
            {
                const int pages = (numSteps() + visibleSteps() - 1) / visibleSteps();
                stepPage = jlimit (0, pages - 1, firstStep() / visibleSteps() + (b == 0 ? -1 : 1));
                repaint();
                return;
            }
    for (int t = 0; t < 2; ++t)
        if (toolRect (t).contains (e.getPosition()))
        {
            stepTool = stepTool == t + 1 ? 0 : t + 1;
            repaint();
            return;
        }
    // Perillas de volumen y paneo del canal
    {
        const auto rs0 = rows();
        const int i0 = (e.y - 24 + scroll) / rowH;
        if (e.y >= 24 && isPositiveAndBelow (i0, (int) rs0.size()) && rs0[(size_t) i0].channel >= 0)
        {
            const auto& r0 = rs0[(size_t) i0];
            const int y = 24 + i0 * rowH - scroll;
            const int pad = (r0.note - PadSampler::baseNote) & 63;
            for (int b = 0; b < 2; ++b)
                if (msRect (y, b).contains (e.getPosition()) || (b == 0 && ledRect (y).contains (e.getPosition())))
                {
                    auto& smp = engine.getDrumSampler();
                    if (r0.isPad)
                    {
                        if (b == 0)
                        {
                            const bool m = engine.togglePadMute (pad);   // con su grupo (note group)
                            const int g = smp.noteGroup[(size_t) pad].load();
                            for (int p = 0; p < 64; ++p)
                                if (p == pad || (g > 0 && smp.noteGroup[(size_t) p].load() == g))
                                    owner.recordPadMute (p, m);
                        }
                        else smp.padSolo[(size_t) pad] = ! smp.padSolo[(size_t) pad].load();
                    }
                    else if (r0.channel < SequencerEngine::maxChannels)
                    {
                        auto& arr = b == 0 ? engine.channelMute : engine.channelSolo;
                        if (b == 1 && e.mods.isCtrlDown())
                            for (auto& x : engine.channelSolo) x = false;
                        arr[(size_t) r0.channel] = ! arr[(size_t) r0.channel].load();
                    }
                    repaint();
                    return;
                }
            if (colourRect (y).expanded (3, 0).contains (e.getPosition()))
            {
                owner.selectChannel (r0.channel);
                if (r0.isPad) engine.sixteenLevelsPad = pad;
                if (r0.isPad) ColourPanel::show (engine, r0.name, *this);
                else showColourMenu (r0.channel);
                return;
            }
            if (r0.isPad)
                for (int type = 0; type < 2; ++type)
                    if (knobRect (y, type).contains (e.getPosition()))
                    {
                        auto pd = engine.getDrumSampler().getPad (pad);
                        if (e.getNumberOfClicks() > 1)
                        {
                            if (type == 0) pd.level = 1.0f; else pd.pan = 0.0f;
                            engine.getDrumSampler().setPad (pad, pd);
                            repaint();
                            return;
                        }
                        knobPad = pad;
                        knobType = type;
                        knobY0 = e.y;
                        knobV0 = type == 0 ? pd.level : pd.pan * 0.5f + 0.5f;
                        return;
                    }
        }
        if (e.y >= 24 && isPositiveAndBelow (i0, (int) rs0.size()) && rs0[(size_t) i0].channel == -2)
        {
            owner.showInstrumentPicker (-1);
            return;
        }
        if (e.y >= 24 && isPositiveAndBelow (i0, (int) rs0.size()) && ! rs0[(size_t) i0].isPad && rs0[(size_t) i0].channel >= 1)
        {
            const int y = 24 + i0 * rowH - scroll;
            const int ch = rs0[(size_t) i0].channel;
            for (int b = 0; b < 5; ++b)
                if (btnRect (y, b).contains (e.getPosition()))
                {
                    owner.selectChannel (ch);
                    if (b == 0) owner.stepPreset (ch, -1);
                    else if (b == 1) owner.stepPreset (ch, 1);
                    else if (b == 2) owner.openChannelEditor (ch);
                    else if (b == 4) owner.openInPianoRoll (ch, true);   // piano roll grande en ventana aparte
                    else owner.showInstrumentPicker (ch);
                    repaint();
                    return;
                }
        }
        if (e.y >= 24 && isPositiveAndBelow (i0, (int) rs0.size()) && ! rs0[(size_t) i0].isPad && rs0[(size_t) i0].channel >= 1 && rs0[(size_t) i0].channel < SequencerEngine::maxChannels)
        {
            const int y = 24 + i0 * rowH - scroll;
            for (int type = 0; type < 2; ++type)
                if (knobRect (y, type).contains (e.getPosition()))
                {
                    const int ch = rs0[(size_t) i0].channel;
                    if (e.getNumberOfClicks() > 1)
                    {
                        if (type == 0) engine.channelVolume[(size_t) ch] = 1.0f; else engine.channelPan[(size_t) ch] = 0.0f;
                        repaint();
                        return;
                    }
                    knobChannel = ch;
                    knobType = type;
                    knobY0 = e.y;
                    knobV0 = type == 0 ? SequencerEngine::normFromVol (engine.channelVolume[(size_t) ch].load())
                                       : engine.channelPan[(size_t) ch].load() * 0.5f + 0.5f;
                    engine.autoTouched[(size_t) ch] = (uint8) (type == 0 ? 1 : 2);
                    return;
                }
        }
    }
    const auto rs = rows();
    const int i = (e.y - 24 + scroll) / rowH;
    if (e.y < 24 || ! isPositiveAndBelow (i, (int) rs.size())) return;
    const auto& row = rs[(size_t) i];
    if (e.x < headerW)
    {
        owner.selectChannel (row.channel);
        if (row.isPad)
        {
            engine.sixteenLevelsPad = row.note - PadSampler::baseNote;
            if (e.mods.isPopupMenu())
                owner.showPadMenu (row.note - PadSampler::baseNote);   // clic derecho: menu del pad (anadir instrumento, abrir en canal nuevo...)
            else if (e.mods.isCtrlDown() || e.mods.isCommandDown())
                owner.openInPianoRoll (0);                                   // Ctrl+clic: piano roll de los pads
            else
            {
                engine.padInput (row.note - PadSampler::baseNote, 100), engine.padInput (row.note - PadSampler::baseNote, 0);
                owner.openPadEditor (row.note - PadSampler::baseNote);       // clic: ventana del pad (onda, inicio/final, efectos)
            }
        }
        else if (e.mods.isPopupMenu())
            owner.showChannelMenu (row.channel);
        else if (e.mods.isAltDown())
            owner.openInPianoRoll (row.channel, true);   // Alt+clic: piano roll grande en ventana aparte
        else if (e.mods.isCtrlDown() || e.mods.isCommandDown())
            owner.openInPianoRoll (row.channel);     // Ctrl+clic: el canal se abre en el piano roll
        else if (e.getNumberOfClicks() == 1)
            owner.openChannelEditor (row.channel);   // clic: ventana del canal con sus parametros (como FL Studio)
        repaint();
        return;
    }
    if (isRollRow (row))
    {
        // notas grabadas: el mini piano roll abre el piano roll del canal (clic derecho: menu del canal)
        paintMode = 0;
        owner.selectChannel (row.channel);
        if (e.mods.isPopupMenu()) owner.showChannelMenu (row.channel);
        else owner.openInPianoRoll (row.channel, e.mods.isAltDown());
        return;
    }
    lastStep = stepAt (e.x);
    lastRow = i;
    if (e.mods.isShiftDown() || e.mods.isAltDown() || (stepTool != 0 && ! e.mods.isPopupMenu()))
    {
        // Mayus o boton ACENTO = acento; Alt o boton SLIDE = slide
        toggleStep (row, lastStep, 0, e.mods.isShiftDown() ? 1 : e.mods.isAltDown() ? 2 : stepTool);
        paintMode = 0;
        return;
    }
    toggleStep (row, lastStep, e.mods.isPopupMenu() ? -1 : 0);
}

void ChannelRack::mouseDrag (const MouseEvent& e)
{
    if (knobPad >= 0)
    {
        const float v = jlimit (0.0f, 1.0f, knobV0 + (float) (knobY0 - e.y) / 120.0f);
        auto pd = engine.getDrumSampler().getPad (knobPad);
        if (knobType == 0) pd.level = v; else pd.pan = v * 2.0f - 1.0f;
        engine.getDrumSampler().setPad (knobPad, pd);
        repaint();
        return;
    }
    if (knobChannel >= 0)
    {
        const float v = jlimit (0.0f, 1.0f, knobV0 + (float) (knobY0 - e.y) / 120.0f);
        if (knobType == 0) engine.channelVolume[(size_t) knobChannel] = SequencerEngine::volFromNorm (v);
        else engine.channelPan[(size_t) knobChannel] = v * 2.0f - 1.0f;
        owner.recordAutomation (knobChannel, knobType == 0 ? "vol" : "pan", v);
        repaint();
        return;
    }
    const auto rs = rows();
    const int i = (e.y - 24 + scroll) / rowH;
    if (e.x < headerW || e.y < 24 || ! isPositiveAndBelow (i, (int) rs.size()) || paintMode == 0) return;
    // rellenar los pasos intermedios si el raton salta varias celdas
    const int st = stepAt (e.x);
    if (i == lastRow && st == lastStep) return;
    const int from = i == lastRow ? lastStep : st;
    if (isRollRow (rs[(size_t) i])) return;
    for (int k = jmin (from, st); k <= jmax (from, st); ++k)
        toggleStep (rs[(size_t) i], k, paintMode);
    lastStep = st;
    lastRow = i;
}

// ============================================================================
// Piano roll
// ============================================================================
PianoRoll::PianoRoll (SequencerEngine& e, CreateView& o) : engine (e), owner (o) { setWantsKeyboardFocus (true); }

Rectangle<int> PianoRoll::gridArea() const { return { keysW, 18, getWidth() - keysW, getHeight() - 18 - velH }; }
Rectangle<int> PianoRoll::velArea() const  { return { keysW, getHeight() - velH, getWidth() - keysW, velH }; }
int64 PianoRoll::xToTick (int x) const     { return std::max<int64> (0, (int64) ((x - keysW) / ppt) + scrollTicks); }
int PianoRoll::tickToX (int64 t) const     { return keysW + (int) ((t - scrollTicks) * ppt); }
int PianoRoll::yToNote (int y) const       { return jlimit (0, 127, topNote - (y - gridArea().getY()) / keyH); }
int PianoRoll::noteToY (int n) const       { return gridArea().getY() + (topNote - n) * keyH; }

int PianoRoll::snapTicks() const
{
    static const int modes[] = { 0, 1, PPQ, PPQ / 2, PPQ / 4, PPQ / 8, PPQ / 3, PPQ / 6 };
    if (gridMode > 0 && gridMode < 8) return modes[gridMode];
    const auto d = engine.timingCorrect.division;
    return d == Division::off ? 1 : divisionTicks (d);
}

String PianoRoll::laneTitle() const
{
    if (autoParam.isEmpty()) return "VEL";
    if (autoParam == "vol") return "VOL";
    if (autoParam == "pan") return "PAN";
    if (autoParam == "nvar") return "NOTE VAR";
    const int ch = engine.selectedChannel.load();
    if (autoParam.startsWith ("p:"))
        if (auto* ps = dynamic_cast<ParamInstrument*> (engine.getInstrument (ch)))
        {
            const int i = ps->indexOf (autoParam.substring (2));
            if (i >= 0) return ps->getParamInfo()[(size_t) i].name;
        }
    if (autoParam.startsWith ("vst:"))
        return "VST " + String (autoParam.substring (4).getIntValue() + 1);
    return autoParam;
}

SeqAutomation* PianoRoll::autoLane (bool create)
{
    auto& sq = engine.currentSequence();
    const int ch = engine.selectedChannel.load();
    for (auto& a : sq.automation)
        if (a.channel == ch && a.param == autoParam)
            return &a;
    if (! create) return nullptr;
    SeqAutomation a;
    a.channel = ch;
    a.param = autoParam;
    sq.automation.push_back (a);
    return &sq.automation.back();
}

void PianoRoll::showLaneMenu()
{
    const int ch = engine.selectedChannel.load();
    PopupMenu m;
    auto pick = [this] (const String& p) { autoParam = p; repaint(); };
    m.addItem ("Velocidad de las notas", true, autoParam.isEmpty(), [pick] { pick ({}); });
    if (ch == 0)
    {
        m.addSectionHeader ("Pads de la MPC");
        m.addItem ("Fader NOTE VARIATION (afinacion / decay / attack / filtro)", true, autoParam == "nvar", [pick] { pick ("nvar"); });
    }
    if (ch > 0)
    {
        m.addSectionHeader ("Automatizacion del canal " + String (ch));
        m.addItem ("Volumen del canal", true, autoParam == "vol", [pick] { pick ("vol"); });
        m.addItem ("Paneo del canal", true, autoParam == "pan", [pick] { pick ("pan"); });
        if (auto* ps = dynamic_cast<ParamInstrument*> (engine.getInstrument (ch)))
        {
            PopupMenu sub;
            for (auto& pi : ps->getParamInfo())
                sub.addItem ((pi.group.isNotEmpty() ? pi.group + " - " : String()) + pi.name, true, autoParam == "p:" + pi.id, [pick, id = pi.id] { pick ("p:" + id); });
            m.addSubMenu ("Parametros del sinte", sub);
        }
        if (auto* pl = dynamic_cast<PluginInstrument*> (engine.getInstrument (ch)))
        {
            PopupMenu sub;
            const auto& params = pl->getPlugin().getParameters();
            for (int i = 0; i < jmin (128, params.size()); ++i)
                sub.addItem (params[i]->getName (40), true, autoParam == "vst:" + String (i), [pick, i] { pick ("vst:" + String (i)); });
            m.addSubMenu ("Parametros del VSTi", sub);
        }
        m.addSeparator();
        m.addItem ("Borrar este carril", autoParam.isNotEmpty(), false, [this, ch] {
            auto& v = engine.currentSequence().automation;
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const SeqAutomation& a) { return a.channel == ch && a.param == autoParam; }), v.end());
            owner.edited();
            repaint();
        });
    }
    else
        m.addItem ("(selecciona un canal de sinte/VSTi para automatizar)", false, false, [] {});
    m.showMenuAsync ({});
}

void PianoRoll::focusNotes()
{
    auto* t = track();
    if (t == nullptr) return;
    if (t->notes.empty())
    {
        // bateria sin notas: se ven los pads desde A01 (nota 36) hacia arriba
        if (engine.selectedChannel.load() == 0)
        {
            const int rows = jmax (4, gridArea().getHeight() / keyH);
            topNote = jlimit (rows - 1, 127, PadSampler::baseNote + rows - 2);
            repaint();
        }
        return;
    }
    int lo = 127, hi = 0;
    for (auto& n : t->notes) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
    const int rows = jmax (4, gridArea().getHeight() / keyH);
    topNote = jlimit (rows - 1, 127, (lo + hi) / 2 + rows / 2);
    repaint();
}

Track* PianoRoll::track()
{
    auto& sq = engine.currentSequence();
    engine.ensureTracks();
    const int c = engine.selectedChannel.load();
    return isPositiveAndBelow (c, (int) sq.tracks.size()) ? &sq.tracks[(size_t) c] : nullptr;
}

Note* PianoRoll::noteAt (Point<int> p, bool& onEdge)
{
    auto* t = track();
    if (t == nullptr) return nullptr;
    for (auto it = t->notes.rbegin(); it != t->notes.rend(); ++it)
    {
        Rectangle<int> r (tickToX (it->tick), noteToY (it->note), jmax (4, (int) (it->length * ppt)), keyH);
        if (r.contains (p))
        {
            onEdge = p.x > r.getRight() - 6;
            return &*it;
        }
    }
    return nullptr;
}

void PianoRoll::paint (Graphics& g)
{
    g.fillAll (theme::waveBg);
    auto grid = gridArea();
    const auto& sq = engine.getSequences()[(size_t) engine.getCurrentSequence()];
    const int64 len = sq.lengthTicks();
    const int snap = snapTicks();
    const TimingCorrect tc = engine.timingCorrect;

    // filas (teclas negras mas oscuras)
    for (int n = topNote; n >= 0; --n)
    {
        const int y = noteToY (n);
        if (y > grid.getBottom()) break;
        const bool black = MidiMessage::isMidiNoteBlack (n);
        const bool scaleRow = engine.scaleLock.load() && inScale (n, engine.scaleRoot.load(), engine.scaleIndex.load());
        g.setColour (scaleRow ? theme::waveBg.interpolatedWith (theme::wave, 0.12f) : black ? theme::waveBg.darker (0.35f) : theme::waveBg);
        g.fillRect (grid.getX(), y, grid.getWidth(), keyH);
        g.setColour (theme::grid);
        g.drawHorizontalLine (y, (float) grid.getX(), (float) grid.getRight());
        // teclado
        g.setColour (black ? Colour (0xff222222) : Colour (0xffe8e8e8));
        g.fillRect (0, y, keysW - 2, keyH - 1);
        if (n % 12 == 0)
        {
            g.setColour (Colours::black);
            g.setFont (theme::uiFont (9.0f));
            g.drawText ("C" + String (n / 12 - 1), 2, y, keysW - 6, keyH, Justification::centredRight);
        }
        // en la bateria cada fila es un pad (nota 36 = A01): su nombre al principio de la fila
        if (engine.selectedChannel.load() == 0 && n >= PadSampler::baseNote && n < PadSampler::baseNote + PadSampler::numPads && keyH >= 9)
        {
            const int pad = n - PadSampler::baseNote;
            const auto pd = engine.getDrumSampler().getPad (pad);
            g.setColour (pd.hasSound() ? theme::lcdText : theme::textDim.withAlpha (0.6f));
            g.setFont (theme::uiFont ((float) jmin (11, keyH - 1)));
            const bool named = pd.name.isNotEmpty() && pd.name != padLabel (pad);
            g.drawText (padLabel (pad) + (named ? "  " + pd.name : String()), grid.getX() + 4, y, 220, keyH, Justification::centredLeft, true);
        }
    }
    // rejilla de tiempo (incluye el desplazamiento del swing en las posiciones pares)
    for (int64 t = (scrollTicks / snap) * snap; t < len; t += snap)
    {
        const int64 k = t / snap;
        int64 tt = t;
        if ((tc.division == Division::q16 || tc.division == Division::q8) && (k & 1)) tt += tc.swingOffsetTicks();
        const int x = tickToX (tt);
        if (x > getWidth()) break;
        g.setColour (t % (PPQ * sq.beatsPerBar) == 0 ? theme::wave.withAlpha (0.5f) : t % PPQ == 0 ? theme::gridStrong : theme::grid);
        g.drawVerticalLine (x, (float) grid.getY(), (float) grid.getBottom());
    }
    // fin de secuencia
    g.setColour (theme::meterRed.withAlpha (0.6f));
    g.drawVerticalLine (tickToX (len), (float) grid.getY(), (float) getHeight());

    // regla
    g.setColour (theme::panel);
    g.fillRect (keysW, 0, getWidth() - keysW, 18);
    g.setFont (theme::monoFont (10.0f));
    const int step = ppt * PPQ >= 40 ? PPQ : PPQ * sq.beatsPerBar;
    for (int64 t = 0; t < len; t += step)
    {
        const int x = tickToX (t);
        if (x < keysW) continue;
        g.setColour (theme::text);
        g.drawText (String (t / (PPQ * sq.beatsPerBar) + 1) + (step == PPQ ? "." + String ((t / PPQ) % sq.beatsPerBar + 1) : String()),
                    x + 2, 2, 40, 14, Justification::centredLeft);
    }
    g.setColour (theme::panel);
    g.fillRect (0, 0, keysW, 18);
    g.setColour (theme::text);
    g.drawText ("PIANO", 2, 2, keysW - 4, 14, Justification::centred);
    {
        // canal que se esta editando
        const String nm = "Editando: " + owner.channelName (engine.selectedChannel.load()) + "   (Ctrl+clic en un canal del rack para abrirlo aqui; clic = ventana del canal)";
        g.setFont (theme::uiFont (11.0f, true));
        const int w = jmin (getWidth() / 2, GlyphArrangement::getStringWidthInt (g.getCurrentFont(), nm) + 16);
        auto r = Rectangle<int> (getWidth() - w - 4, 1, w, 16);
        g.setColour (theme::panel.interpolatedWith (theme::wave, 0.35f));
        g.fillRect (r);
        g.setColour (Colours::white);
        g.drawText (nm, r.reduced (6, 0), Justification::centredLeft, true);
    }

    // notas
    if (auto* t = const_cast<PianoRoll*> (this)->track())
    {
        g.saveState();
        g.reduceClipRegion (grid);
        for (auto& n : t->notes)
        {
            Rectangle<int> r (tickToX (n.tick), noteToY (n.note), jmax (4, (int) (n.length * ppt)), keyH);
            const bool isSel = sel.count (n.id) > 0;
            g.setColour (n.muted ? theme::bevelLight : (isSel ? theme::hot : theme::wave).withMultipliedBrightness (0.45f + 0.55f * n.velocity / 127.0f));
            g.fillRoundedRectangle (r.reduced (0, 1).toFloat(), jmin (3.0f, keyH * 0.25f));
            g.setColour (isSel ? Colours::white : Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (r.reduced (0, 1).toFloat().reduced (0.5f), jmin (3.0f, keyH * 0.25f), 1.0f);
            if (keyH >= 11 && r.getWidth() > 26 && ! n.muted)
            {
                g.setColour (Colours::black.withAlpha (0.75f));
                g.setFont (theme::uiFont ((float) jmin (11, keyH - 2)));
                g.drawText (MidiMessage::getMidiNoteName (n.note, true, true, 4), r.reduced (3, 0), Justification::centredLeft, false);
            }
        }
        // Nombres de los acordes detectados (corrector de acordes)
        if (engine.selectedChannel.load() != 0)
        {
            g.setFont (theme::uiFont (11.0f, true));
            for (auto& [tick, chord] : chordsInTrack (t->notes))
            {
                const int x = tickToX (tick);
                if (x < keysW - 40 || x > getWidth()) continue;
                const auto nm = chord.name();
                const int w = jmax (28, (int) GlyphArrangement::getStringWidth (g.getCurrentFont(), nm) + 8);
                Rectangle<int> badge (x + 1, grid.getY() + 2, w, 15);
                g.setColour (Colour (0xdd1d2733));
                g.fillRoundedRectangle (badge.toFloat(), 3.0f);
                g.setColour (theme::meterYellow);
                g.drawText (nm, badge, Justification::centred);
            }
        }
        g.restoreState();
        // carril inferior: velocidad o automatizacion
        auto va = velArea();
        g.setColour (theme::waveBg);
        g.fillRect (va);
        g.setColour (theme::gridStrong);
        g.drawHorizontalLine (va.getY(), (float) va.getX(), (float) va.getRight());
        if (autoParam.isEmpty())
        {
            for (auto& n : t->notes)
            {
                const int x = tickToX (n.tick);
                if (x < keysW || x > getWidth()) continue;
                const int h = (int) (n.velocity / 127.0f * (va.getHeight() - 6));
                g.setColour (n.velocity >= 110 ? theme::stepAccent : theme::wave);
                g.fillRect (x, va.getBottom() - h, 3, h);
            }
        }
        else if (auto* lane = const_cast<PianoRoll*> (this)->autoLane (false))
        {
            const Colour col (0xffffb347);
            auto yOf = [&] (float v) { return (float) va.getBottom() - 3.0f - v * (float) (va.getHeight() - 6); };
            Path p;
            p.startNewSubPath ((float) keysW, yOf (lane->points.empty() ? 0.5f : lane->points.front().second));
            for (auto& [tk, v] : lane->points) p.lineTo ((float) tickToX (tk), yOf (v));
            if (! lane->points.empty()) p.lineTo ((float) getWidth(), yOf (lane->points.back().second));
            g.setColour (col);
            g.strokePath (p, PathStrokeType (1.6f));
            for (auto& [tk, v] : lane->points)
            {
                const float x = (float) tickToX (tk), y = yOf (v);
                g.setColour (Colours::black); g.fillEllipse (x - 3.5f, y - 3.5f, 7, 7);
                g.setColour (col); g.drawEllipse (x - 3.5f, y - 3.5f, 7, 7, 1.4f);
            }
        }
        g.setColour (theme::panel);
        g.fillRect (0, va.getY(), keysW - 1, va.getHeight());
        g.setColour (autoParam.isEmpty() ? theme::textDim : Colour (0xffffb347));
        g.setFont (theme::uiFont (9.5f, true));
        g.drawFittedText (laneTitle() + String (CharPointer_UTF8 (" \xe2\x96\xbe")), Rectangle<int> (2, va.getY() + 2, keysW - 4, va.getHeight() - 4),
                          Justification::centredTop, 4);
    }
    if (! boxRect.isEmpty())
    {
        g.setColour (Colours::white.withAlpha (0.12f));
        g.fillRect (boxRect);
        g.setColour (Colours::white.withAlpha (0.7f));
        g.drawRect (boxRect);
    }
    // cabezal
    if (engine.isPlaying() && engine.getCurrentTick() >= 0)
    {
        const int x = tickToX (engine.getPosition() % std::max<int64> (1, len));
        g.setColour (theme::playhead);
        g.drawVerticalLine (x, 0.0f, (float) getHeight());
    }
}

void PianoRoll::mouseDown (const MouseEvent& e)
{
    drag = Drag::none;
    grabKeyboardFocus();
    auto* t = track();
    if (t == nullptr) return;
    if (Rectangle<int> (0, velArea().getY(), keysW, velH).contains (e.getPosition()))
    {
        showLaneMenu();
        return;
    }
    if (velArea().contains (e.getPosition()) && autoParam.isNotEmpty())
    {
        auto va = velArea();
        auto yOf = [&] (float v) { return (float) va.getBottom() - 3.0f - v * (float) (va.getHeight() - 6); };
        auto* lane = autoLane (true);
        autoPointIdx = -1;
        for (int i = 0; i < (int) lane->points.size(); ++i)
            if (std::abs (tickToX (lane->points[(size_t) i].first) - e.x) < 6 && std::abs (yOf (lane->points[(size_t) i].second) - (float) e.y) < 6)
                autoPointIdx = i;
        if (e.mods.isPopupMenu())
        {
            if (autoPointIdx >= 0) { lane->points.erase (lane->points.begin() + autoPointIdx); owner.edited(); }
            autoPointIdx = -1;
            repaint();
            return;
        }
        if (autoPointIdx < 0)
        {
            const int snap = e.mods.isAltDown() ? 1 : snapTicks();
            const int64 tk = jlimit<int64> (0, engine.currentSequence().lengthTicks(), ((xToTick (e.x) + snap / 2) / snap) * snap);
            const float v = jlimit (0.0f, 1.0f, ((float) va.getBottom() - 3.0f - (float) e.y) / (float) (va.getHeight() - 6));
            auto it = std::lower_bound (lane->points.begin(), lane->points.end(), tk, [] (const std::pair<int64, float>& p, int64 tt) { return p.first < tt; });
            autoPointIdx = (int) (it - lane->points.begin());
            lane->points.insert (it, { tk, v });
        }
        drag = Drag::autoPoint;
        owner.edited();
        return;
    }
    if (velArea().contains (e.getPosition()))
    {
        drag = Drag::velocity;
        mouseDrag (e);
        return;
    }
    if (e.x < keysW && e.y >= gridArea().getY() && e.y < gridArea().getBottom() && ! e.mods.isPopupMenu())
    {
        // teclado del piano roll: se escucha la nota en el canal que se edita (en la bateria, su pad)
        const int note = yToNote (e.y);
        if (note >= 0 && note < 128)
        {
            auditionNote = note;
            auditionChannel = engine.selectedChannel.load();
            if (auditionChannel == 0) { if (note >= PadSampler::baseNote && note < PadSampler::baseNote + PadSampler::numPads) engine.padInput (note - PadSampler::baseNote, 100); }
            else engine.keyInput (note, 100);
        }
        return;
    }
    if (! gridArea().contains (e.getPosition())) return;
    bool edge = false;
    auto* n = noteAt (e.getPosition(), edge);
    const int snap = e.mods.isAltDown() ? 1 : snapTicks();
    auto eraseNote = [this, t] (int id) {
        t->notes.erase (std::remove_if (t->notes.begin(), t->notes.end(), [id] (const Note& x) { return x.id == id; }), t->notes.end());
        sel.erase (id);
    };

    // Ctrl + arrastrar (o herramienta Seleccionar sobre vacio) = seleccion por recuadro
    if ((e.mods.isCtrlDown() || (tool == Tool::select && n == nullptr)) && ! e.mods.isPopupMenu())
    {
        if (! e.mods.isShiftDown()) sel.clear();
        drag = Drag::box;
        dragX0 = e.x;
        dragY0 = e.y;
        boxRect = {};
        repaint();
        return;
    }
    if (e.mods.isPopupMenu() || tool == Tool::erase)
    {
        if (n != nullptr) { eraseNote (n->id); owner.edited(); }
        if (tool == Tool::erase) drag = Drag::erase;
        repaint();
        return;
    }
    if (tool == Tool::mute)
    {
        if (n != nullptr)
        {
            const bool m = ! n->muted;
            if (sel.count (n->id) > 0) applyToTargets ([m] (Note& x) { x.muted = m; });
            else n->muted = m;
            owner.edited();
        }
        return;
    }
    if (tool == Tool::slice)
    {
        if (n != nullptr)
        {
            int64 cut = (xToTick (e.x) / snap) * snap;
            if (cut <= n->tick || cut >= n->tick + n->length) cut = n->tick + n->length / 2;
            Note b = *n;
            b.tick = cut;
            b.length = (int) (n->tick + n->length - cut);
            b.id = engine.nextNoteId();
            n->length = (int) (cut - n->tick);
            t->notes.push_back (b);
            t->sort();
            owner.edited();
        }
        return;
    }
    if (n == nullptr)
    {
        if (tool == Tool::select) return;
        // nueva nota en la rejilla (con swing)
        sel.clear();
        Note nn;
        TimingCorrect tc = engine.timingCorrect;
        int64 tk = (xToTick (e.x) / snap) * snap;
        if (gridMode == 0 && ! e.mods.isAltDown() && (tc.division == Division::q16 || tc.division == Division::q8) && ((tk / snap) & 1))
            tk += tc.swingOffsetTicks();
        nn.tick = std::min<int64> (tk, engine.currentSequence().lengthTicks() - 1);
        nn.length = jmax (tool == Tool::brush ? snap : lastLength, 1);
        nn.note = yToNote (e.y);
        nn.velocity = 100;
        nn.id = engine.nextNoteId();
        t->notes.push_back (nn);
        t->sort();
        engine.keyInput (nn.note, 100);
        engine.keyInput (nn.note, 0);
        dragNoteId = nn.id;
        dragX0 = e.x;
        dragY0 = e.y;
        dragLen0 = nn.length;
        if (tool == Tool::brush)
        {
            drag = Drag::brush;
            brushLastStep = (int) (nn.tick / jmax (1, snap));
            dragNote0 = nn.note;
        }
        else
            drag = Drag::resize;
        owner.edited();
        return;
    }
    // nota existente: seleccionar / mover / alargar (todas las seleccionadas a la vez)
    if (e.mods.isShiftDown())
    {
        if (sel.count (n->id) > 0) sel.erase (n->id); else sel.insert (n->id);
        repaint();
        return;
    }
    if (sel.count (n->id) == 0) { sel.clear(); }
    dragNoteId = n->id;
    dragTick0 = n->tick;
    dragNote0 = n->note;
    dragLen0 = n->length;
    dragX0 = e.x;
    dragY0 = e.y;
    dragOrig.clear();
    for (auto& x : t->notes)
        if (x.id == n->id || sel.count (x.id) > 0) dragOrig[x.id] = { x.tick, x.note, x.length };
    lastLength = n->length;
    drag = edge ? Drag::resize : Drag::move;
    engine.keyInput (n->note, n->velocity);
    engine.keyInput (n->note, 0);
}

void PianoRoll::mouseDrag (const MouseEvent& e)
{
    auto* t = track();
    if (t == nullptr) return;
    if (drag == Drag::autoPoint)
    {
        auto* lane = autoLane (false);
        if (lane == nullptr || ! isPositiveAndBelow (autoPointIdx, (int) lane->points.size())) return;
        auto va = velArea();
        const int snap = e.mods.isAltDown() ? 1 : snapTicks();
        int64 tk = jlimit<int64> (0, engine.currentSequence().lengthTicks(), ((xToTick (e.x) + snap / 2) / snap) * snap);
        const int64 lo = autoPointIdx > 0 ? lane->points[(size_t) autoPointIdx - 1].first : 0;
        const int64 hi = autoPointIdx + 1 < (int) lane->points.size() ? lane->points[(size_t) autoPointIdx + 1].first : engine.currentSequence().lengthTicks();
        tk = jlimit (lo, hi, tk);
        const float v = jlimit (0.0f, 1.0f, ((float) va.getBottom() - 3.0f - (float) e.y) / (float) (va.getHeight() - 6));
        lane->points[(size_t) autoPointIdx] = { tk, v };
        owner.edited();
        return;
    }
    if (drag == Drag::velocity)
    {
        const int64 tk = xToTick (e.x);
        auto va = velArea();
        const int v = jlimit (1, 127, (int) ((va.getBottom() - e.y) * 127.0f / (va.getHeight() - 6)));
        bool any = false;
        if (! sel.empty() && e.mods.isShiftDown())
        {
            for (auto* x : selectedNotes()) { x->velocity = v; any = true; }
        }
        else
        {
            Note* best = nullptr;
            for (auto& n : t->notes)
                if (best == nullptr || std::abs (n.tick - tk) < std::abs (best->tick - tk)) best = &n;
            if (best != nullptr && std::abs (tickToX (best->tick) - e.x) < 12) { best->velocity = v; any = true; }
        }
        if (any) owner.edited();
        return;
    }
    if (drag == Drag::box)
    {
        boxRect = Rectangle<int> (Point<int> (dragX0, dragY0), e.getPosition());
        sel.clear();
        for (auto& n : t->notes)
        {
            Rectangle<int> r (tickToX (n.tick), noteToY (n.note), jmax (4, (int) (n.length * ppt)), keyH);
            if (r.intersects (boxRect)) sel.insert (n.id);
        }
        repaint();
        return;
    }
    if (drag == Drag::erase)
    {
        bool edge = false;
        if (auto* n = noteAt (e.getPosition(), edge))
        {
            const int id = n->id;
            t->notes.erase (std::remove_if (t->notes.begin(), t->notes.end(), [id] (const Note& x) { return x.id == id; }), t->notes.end());
            owner.edited();
        }
        return;
    }
    const int snap = e.mods.isAltDown() ? 1 : snapTicks();
    if (drag == Drag::brush)
    {
        // pincel: una nota por paso de rejilla a lo largo del arrastre
        const int64 tk = jlimit<int64> (0, engine.currentSequence().lengthTicks() - 1, xToTick (e.x));
        const int step = (int) (tk / jmax (1, snap));
        if (step != brushLastStep && step >= 0)
        {
            brushLastStep = step;
            Note nn;
            nn.tick = (int64) step * snap;
            nn.length = jmax (1, dragLen0);
            nn.note = yToNote (e.y);
            nn.velocity = 100;
            nn.id = engine.nextNoteId();
            bool exists = false;
            for (auto& x : t->notes) if (x.tick == nn.tick && x.note == nn.note) exists = true;
            if (! exists) { t->notes.push_back (nn); t->sort(); owner.edited(); }
        }
        return;
    }
    const int64 dt = (int64) std::round ((e.x - dragX0) / ppt / snap) * snap;
    const int dn = (dragY0 - e.y) / keyH;
    if (drag == Drag::move)
    {
        const int64 maxT = engine.currentSequence().lengthTicks() - 1;
        for (auto& x : t->notes)
            if (auto it = dragOrig.find (x.id); it != dragOrig.end())
            {
                x.tick = jlimit<int64> (0, maxT, it->second.tick + dt);
                x.note = jlimit (0, 127, it->second.note + dn);
            }
    }
    else if (drag == Drag::resize)
    {
        if (dragOrig.empty())
        {
            auto it = std::find_if (t->notes.begin(), t->notes.end(), [this] (const Note& n) { return n.id == dragNoteId; });
            if (it != t->notes.end()) { it->length = (int) jlimit<int64> (1, jmax ((int64) 1, engine.currentSequence().lengthTicks() - it->tick), dragLen0 + dt); lastLength = it->length; }
        }
        else
            for (auto& x : t->notes)
                if (auto it = dragOrig.find (x.id); it != dragOrig.end())
                {
                    x.length = (int) std::max<int64> (1, it->second.len + dt);
                    if (x.id == dragNoteId) lastLength = x.length;
                }
    }
    owner.edited();
}

void PianoRoll::mouseUp (const MouseEvent&)
{
    if (auditionNote >= 0)
    {
        if (auditionChannel == 0) { if (auditionNote >= PadSampler::baseNote && auditionNote < PadSampler::baseNote + PadSampler::numPads) engine.padInput (auditionNote - PadSampler::baseNote, 0); }
        else engine.keyInput (auditionNote, 0);
        auditionNote = -1;
        return;
    }
    if (drag == Drag::move || drag == Drag::resize || drag == Drag::brush)
        if (auto* t = track()) t->sort();
    boxRect = {};
    dragOrig.clear();
    drag = Drag::none;
    owner.edited();
    repaint();
}

void PianoRoll::mouseMove (const MouseEvent& e)
{
    bool edge = false;
    auto* n = gridArea().contains (e.getPosition()) ? noteAt (e.getPosition(), edge) : nullptr;
    MouseCursor c = MouseCursor::CrosshairCursor;
    switch (tool)
    {
        case Tool::erase: c = MouseCursor::CrosshairCursor; break;
        case Tool::select: c = n != nullptr ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor; break;
        case Tool::slice: c = MouseCursor::IBeamCursor; break;
        case Tool::mute: c = MouseCursor::PointingHandCursor; break;
        default: c = n == nullptr ? MouseCursor::CrosshairCursor : edge ? MouseCursor::LeftRightResizeCursor : MouseCursor::DraggingHandCursor; break;
    }
    setMouseCursor (c);
}

void PianoRoll::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (e.mods.isCtrlDown())
        zoomH (w.deltaY > 0 ? 1.25 : 0.8);
    else if (e.mods.isAltDown())
        zoomV (w.deltaY > 0 ? 1 : -1);
    else if (e.mods.isShiftDown())
        scrollTicks = jmax (0, scrollTicks - (int) (w.deltaY * 400 / ppt * 0.1));
    else
        topNote = jlimit (12, 127, topNote + (w.deltaY > 0 ? 3 : -3));
    repaint();
}

void PianoRoll::zoomH (double f) { ppt = jlimit (0.02, 8.0, ppt * f); repaint(); }
void PianoRoll::zoomV (int d) { keyH = jlimit (5, 32, keyH + d * 2); repaint(); }

void PianoRoll::fitToPattern()
{
    const auto len = engine.currentSequence().lengthTicks();
    ppt = jlimit (0.02, 8.0, (double) jmax (100, getWidth() - keysW - 8) / (double) jmax ((int64) 1, len));
    scrollTicks = 0;
    focusNotes();
    repaint();
}

std::vector<Note*> PianoRoll::selectedNotes()
{
    std::vector<Note*> v;
    if (auto* t = track())
        for (auto& n : t->notes)
            if (sel.count (n.id) > 0) v.push_back (&n);
    return v;
}

bool PianoRoll::applyToTargets (std::function<void (Note&)> fn)
{
    auto* t = track();
    if (t == nullptr) return false;
    bool any = false;
    for (auto& n : t->notes)
        if (sel.empty() || sel.count (n.id) > 0) { fn (n); any = true; }
    if (any) { t->sort(); owner.edited(); repaint(); }
    return any;
}

void PianoRoll::selectAll()
{
    sel.clear();
    if (auto* t = track()) for (auto& n : t->notes) sel.insert (n.id);
    repaint();
}

void PianoRoll::deleteSelection()
{
    auto* t = track();
    if (t == nullptr || sel.empty()) return;
    t->notes.erase (std::remove_if (t->notes.begin(), t->notes.end(), [this] (const Note& n) { return sel.count (n.id) > 0; }), t->notes.end());
    sel.clear();
    owner.edited();
    repaint();
}

void PianoRoll::copySelection()
{
    clipboard.clear();
    int64 lo = std::numeric_limits<int64>::max(), hi = 0;
    for (auto* n : selectedNotes()) { clipboard.push_back (*n); lo = jmin (lo, n->tick); hi = jmax (hi, n->tick + n->length); }
    if (clipboard.empty()) return;
    for (auto& n : clipboard) n.tick -= lo;
    const int bar = PPQ * engine.currentSequence().beatsPerBar;
    clipboardSpan = jmax ((int64) PPQ, ((hi - lo + bar - 1) / bar) * bar);
}

void PianoRoll::paste()
{
    auto* t = track();
    if (t == nullptr || clipboard.empty()) return;
    // pega en el primer compas despues de la seleccion actual (o al principio de la vista)
    int64 at = (int64) scrollTicks;
    if (! sel.empty())
    {
        int64 hi = 0;
        for (auto* n : selectedNotes()) hi = jmax (hi, n->tick + n->length);
        const int bar = PPQ * engine.currentSequence().beatsPerBar;
        at = ((hi + bar - 1) / bar) * bar;
    }
    sel.clear();
    const int64 len = engine.currentSequence().lengthTicks();
    for (auto n : clipboard)
    {
        n.tick += at;
        if (n.tick >= len) continue;
        n.id = engine.nextNoteId();
        t->notes.push_back (n);
        sel.insert (n.id);
    }
    t->sort();
    owner.edited();
    repaint();
}

void PianoRoll::duplicateSelection()
{
    if (sel.empty()) selectAll();
    copySelection();
    paste();
}

void PianoRoll::transposeSelection (int semis) { applyToTargets ([semis] (Note& n) { n.note = jlimit (0, 127, n.note + semis); }); }

void PianoRoll::nudgeSelection (int steps)
{
    const int g = snapTicks();
    const int64 len = engine.currentSequence().lengthTicks();
    applyToTargets ([g, steps, len] (Note& n) { n.tick = jlimit<int64> (0, len - 1, n.tick + (int64) steps * g); });
}

void PianoRoll::quantizeSelection()
{
    const int g = jmax (1, snapTicks());
    applyToTargets ([g] (Note& n) {
        n.tick = ((n.tick + g / 2) / g) * g;
        n.length = jmax (g, (int) (((n.length + g / 2) / g) * g));
    });
}

void PianoRoll::legatoSelection()
{
    auto* t = track();
    if (t == nullptr) return;
    t->sort();
    std::vector<Note*> v;
    for (auto& n : t->notes) if (sel.empty() || sel.count (n.id) > 0) v.push_back (&n);
    for (size_t i = 0; i < v.size(); ++i)
    {
        int64 next = engine.currentSequence().lengthTicks();
        for (size_t j = i + 1; j < v.size(); ++j) if (v[j]->tick > v[i]->tick) { next = v[j]->tick; break; }
        v[i]->length = (int) jmax ((int64) 1, next - v[i]->tick);
    }
    owner.edited();
    repaint();
}

void PianoRoll::muteSelection()
{
    bool anyUnmuted = false;
    for (auto* n : selectedNotes()) anyUnmuted = anyUnmuted || ! n->muted;
    applyToTargets ([anyUnmuted] (Note& n) { n.muted = anyUnmuted; });
}

bool PianoRoll::keyPressed (const KeyPress& k)
{
    const auto m = k.getModifiers();
    const int c = k.getKeyCode();
    if (m.isCommandDown())
    {
        if (c == 'A') { selectAll(); return true; }
        if (c == 'C') { copySelection(); return true; }
        if (c == 'X') { copySelection(); deleteSelection(); return true; }
        if (c == 'V') { paste(); return true; }
        if (c == 'B' || c == 'D') { duplicateSelection(); return true; }
        if (c == 'Q') { quantizeSelection(); return true; }
        if (c == 'L') { legatoSelection(); return true; }
        return false;
    }
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { deleteSelection(); return true; }
    if (k == KeyPress::escapeKey) { sel.clear(); repaint(); return true; }
    if (c == KeyPress::upKey || c == KeyPress::downKey) { transposeSelection ((c == KeyPress::upKey ? 1 : -1) * (m.isShiftDown() ? 12 : 1)); return true; }
    if (c == KeyPress::leftKey || c == KeyPress::rightKey) { nudgeSelection (c == KeyPress::leftKey ? -1 : 1); return true; }
    switch (CharacterFunctions::toUpperCase (k.getTextCharacter()))
    {
        case 'P': setTool (Tool::pencil); return true;
        case 'B': setTool (Tool::brush); return true;
        case 'D': setTool (Tool::erase); return true;
        case 'E': setTool (Tool::select); return true;
        case 'C': setTool (Tool::slice); return true;
        case 'T': setTool (Tool::mute); return true;
        default: break;
    }
    return false;
}

// ============================================================================
PianoRollPanel::PianoRollPanel (PianoRoll& r, CreateView& o) : roll (r), owner (o)
{
    addAndMakeVisible (roll);
    const char* names[] = { "Lapiz (P)", "Pincel (B)", "Borrador (D)", "Seleccion (E)", "Cortar (C)", "Silenciar (T)" };
    const char* tips[] = { "Clic = nota, arrastrar = mover, borde = alargar, clic derecho = borrar",
                           "Arrastra para pintar una nota en cada paso de la rejilla",
                           "Clic o arrastrar sobre las notas para borrarlas",
                           "Arrastra un recuadro para seleccionar; Mayus = anadir. Tambien Ctrl+arrastrar con cualquier herramienta",
                           "Clic sobre una nota para cortarla en ese punto de la rejilla",
                           "Clic para silenciar / activar una nota (se conserva pero no suena)" };
    for (int i = 0; i < 6; ++i)
    {
        auto* b = toolBtns.add (new TextButton (names[i]));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (771);
        b->setTooltip (tips[i]);
        b->onClick = [this, i] { roll.setTool ((PianoRoll::Tool) i); roll.grabKeyboardFocus(); };
        addAndMakeVisible (b);
    }
    gridBox.addItemList ({ "Rejilla: Timing Correct", "Rejilla: libre", "Rejilla: 1/4", "Rejilla: 1/8", "Rejilla: 1/16", "Rejilla: 1/32", "Rejilla: 1/8T", "Rejilla: 1/16T" }, 1);
    gridBox.setSelectedItemIndex (0, dontSendNotification);
    gridBox.onChange = [this] { roll.gridMode = gridBox.getSelectedItemIndex(); roll.repaint(); };
    chanBox.setTooltip ("Canal del rack que se edita en el piano roll (el 0 es la bateria: cada fila es un pad)");
    chanBox.onChange = [this] { const int id = chanBox.getSelectedId(); if (id > 0) { owner.selectChannel (id - 1); chanListSel = id - 1; roll.focusNotes(); } };
    addAndMakeVisible (chanBox);
    zhOut.onClick = [this] { roll.zoomH (0.8); };
    zhIn.onClick = [this] { roll.zoomH (1.25); };
    zvOut.onClick = [this] { roll.zoomV (-1); };
    zvIn.onClick = [this] { roll.zoomV (1); };
    fitBtn.onClick = [this] { roll.fitToPattern(); };
    quantBtn.onClick = [this] { roll.quantizeSelection(); };
    legatoBtn.onClick = [this] { roll.legatoSelection(); };
    dupBtn.onClick = [this] { roll.duplicateSelection(); };
    delBtn.onClick = [this] { roll.deleteSelection(); };
    muteBtn.onClick = [this] { roll.muteSelection(); };
    selAllBtn.onClick = [this] { roll.selectAll(); };
    winBtn.onClick = [this] { owner.isDetached (1) ? owner.attachPanel (1) : owner.detachPanel (1); };
    zhOut.setTooltip ("Zoom horizontal - (Ctrl + rueda)");
    zhIn.setTooltip ("Zoom horizontal +");
    zvOut.setTooltip ("Zoom vertical - (Alt + rueda)");
    zvIn.setTooltip ("Zoom vertical +");
    fitBtn.setTooltip ("Ver el patron entero");
    quantBtn.setTooltip ("Cuantiza la seleccion (o todo) a la rejilla (Ctrl+Q)");
    legatoBtn.setTooltip ("Alarga cada nota hasta la siguiente (Ctrl+L)");
    dupBtn.setTooltip ("Duplica la seleccion despues de si misma (Ctrl+B)");
    delBtn.setTooltip ("Borra la seleccion (Supr)");
    muteBtn.setTooltip ("Silencia / activa la seleccion");
    selAllBtn.setTooltip ("Selecciona todas las notas (Ctrl+A). Flechas: mover / transponer (Mayus = octava). Ctrl+C / V: copiar / pegar");
    winBtn.setTooltip ("Abre el piano roll en su propia ventana a tamano completo (o lo devuelve)");
    for (Component* c : { (Component*) &gridBox, (Component*) &zhOut, (Component*) &zhIn, (Component*) &zvOut, (Component*) &zvIn, (Component*) &fitBtn,
                          (Component*) &quantBtn, (Component*) &legatoBtn, (Component*) &dupBtn, (Component*) &delBtn, (Component*) &muteBtn,
                          (Component*) &selAllBtn, (Component*) &winBtn, (Component*) &zoomLbl })
        addAndMakeVisible (c);
    zoomLbl.setFont (theme::uiFont (11.0f));
    roll.onToolChanged = [this] { syncTools(); };
    syncTools();
}

void PianoRollPanel::syncTools()
{
    for (int i = 0; i < toolBtns.size(); ++i)
        toolBtns[i]->setToggleState ((int) roll.getTool() == i, dontSendNotification);
    winBtn.setButtonText (owner.isDetached (1) ? "Acoplar" : "Ventana");
}

void PianoRollPanel::paint (Graphics& g) { g.fillAll (theme::panel); }

void PianoRollPanel::syncChannels()
{
    auto& eng = owner.engine;
    const int count = eng.getNumInstruments(), cur = eng.selectedChannel.load();
    if (count != chanListCount)
    {
        chanBox.clear (dontSendNotification);
        for (int c = 0; c < count; ++c) chanBox.addItem ((c == 0 ? String ("0  ") : String()) + owner.channelName (c), c + 1);
        chanListCount = count;
        chanListSel = -1;
    }
    if (cur != chanListSel && ! chanBox.isPopupActive()) { chanBox.setSelectedId (cur + 1, dontSendNotification); chanListSel = cur; }
}

void PianoRollPanel::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (26).reduced (2, 2);
    auto put = [&bar] (Component& c, int w) { c.setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (2); };
    const int tw = bar.getWidth() > 1300 ? 92 : 74;
    for (auto* b : toolBtns) put (*b, tw);
    bar.removeFromLeft (6);
    put (gridBox, 168);
    bar.removeFromLeft (6);
    put (chanBox, 190);
    bar.removeFromLeft (6);
    put (zoomLbl, 34); put (zhOut, 24); put (zhIn, 24); put (zvOut, 24); put (zvIn, 24); put (fitBtn, 60);
    bar.removeFromLeft (6);
    winBtn.setBounds (bar.removeFromRight (74));
    bar.removeFromRight (4);
    for (auto* b : { &selAllBtn, &quantBtn, &legatoBtn, &dupBtn, &muteBtn, &delBtn })
    {
        const int w = jmin (74, jmax (40, bar.getWidth() / 6 - 2));
        put (*b, w);
    }
    roll.setBounds (r);
    syncTools();
}

// ============================================================================
// Vista Crear
// ============================================================================
CreateView::CreateView (SequencerEngine& e)
    : engine (e), lcd (e), pads (e, *this), rack (e, *this), roll (e, *this), rollPanel (roll, *this), playlist (e, *this)
{
    addChildComponent (playlist);
    addAndMakeVisible (patternStrip);
    addAndMakeVisible (chopBtn);
    chopBtn.setTooltip ("Auto-chop de loops (MPC): corta un loop por golpes o en partes iguales y lo reparte en los pads");
    chopBtn.onClick = [this] { openChopEditor(); };
    // NOTE VARIATION (fader de la MPC 2000XL)
    addAndMakeVisible (noteVar);
    addAndMakeVisible (noteVarModeBtn);
    addAndMakeVisible (noteVarLabel);
    noteVar.setRange (0.0, 1.0, 0.0);
    noteVar.setValue (0.5, dontSendNotification);
    noteVar.setDoubleClickReturnValue (true, 0.5);
    noteVar.setTooltip ("NOTE VARIATION (como la MPC 2000XL): afina los pads en vivo (+-12 st, se graba con la nota) o ajusta decay/attack/filtro del pad activo. Doble clic = centro");
    noteVarLabel.setJustificationType (Justification::centred);
    noteVarLabel.setFont (theme::monoFont (10.0f, true));
    noteVarLabel.setColour (Label::textColourId, theme::lcdText);
    auto updateNv = [this] {
        static const char* names[] = { "TUNE", "DECAY", "ATTCK", "FILTR" };
        const int m = engine.noteVarMode.load();
        noteVarModeBtn.setButtonText (names[m]);
        const float v = (float) noteVar.getValue();
        noteVarLabel.setText (m == 0 ? String (engine.noteVarTune()) + "st" : String (roundToInt (v * 100)) + "%", dontSendNotification);
    };
    noteVarModeBtn.setTooltip ("Funcion del fader NOTE VARIATION: afinacion / decay / attack / filtro");
    noteVarModeBtn.onClick = [this, updateNv] {
        engine.noteVarMode = (engine.noteVarMode.load() + 1) % 4;
        if (engine.noteVarMode.load() == 0) noteVar.setValue (0.5);
        updateNv();
    };
    noteVar.onDragStart = [this] { engine.autoTouched[0] = (uint8) (engine.autoTouched[0].load() | 16); };
    noteVar.onDragEnd = [this] { engine.autoTouched[0] = (uint8) (engine.autoTouched[0].load() & ~16); };
    noteVar.onValueChange = [this, updateNv] {
        engine.noteVar = (float) noteVar.getValue();
        if (noteVar.isMouseButtonDown()) recordAutomation (0, "nvar", (float) noteVar.getValue()); // se graba como automatizacion editable
        const int m = engine.noteVarMode.load();
        if (m != 0)
        {
            // decay / attack / filtro del pad activo (como la variacion de la MPC)
            auto& sm = engine.getDrumSampler();
            const int pad = engine.sixteenLevelsPad.load();
            auto p = sm.getPad (pad);
            const float v = (float) noteVar.getValue();
            if (m == 1) p.decayMs = v >= 0.99f ? 0.0f : 20.0f + v * v * 3000.0f;
            else if (m == 2) p.attackMs = v * v * 400.0f;
            else p.cutoff = 80.0f * std::pow (250.0f, v);
            sm.setPad (pad, p);
        }
        updateNv();
    };
    updateNv();
    noteVar.onValueChange = [this, prev = noteVar.onValueChange] { prev(); engine.updateLiveTune(); };
    noteVarModeBtn.onClick = [this, prev = noteVarModeBtn.onClick] { prev(); engine.updateLiveTune(); };
    addAndMakeVisible (noteVarApplyBtn);
    noteVarApplyBtn.setTooltip ("Aplica el valor del fader a las notas grabadas del pad activo (afinacion) y lo deja fijo; el fader vuelve al centro");
    noteVarApplyBtn.onClick = [this] { applyNoteVariation(); };
    addAndMakeVisible (padMuteBtn);
    addAndMakeVisible (programsBtn);
    addAndMakeVisible (sampleRecBtn);
    programsBtn.setTooltip ("Navegador de programas de la MPC con escaner (expansiones Akai, kits de NI, tus programas, kits nativos)");
    programsBtn.onClick = [this] { showProgramBrowser(); };
    sampleRecBtn.setTooltip ("Grabar un sample en un pad de lo que suena en la computadora o de una entrada");
    sampleRecBtn.setColour (TextButton::buttonColourId, Colour (0xff6a1e1e));
    sampleRecBtn.onClick = [this] { showSampleRecorder(); };
    addAndMakeVisible (kitBuilderBtn);
    kitBuilderBtn.setTooltip ("Crea tus propios kits: arrastra samples a los pads, ajustalos y guardalos en Mis kits");
    kitBuilderBtn.setColour (TextButton::buttonColourId, Colour (0xff1e4a5a));
    kitBuilderBtn.onClick = [this] { showKitBuilder(); };
    padMuteBtn.setClickingTogglesState (true);
    padMuteBtn.setColour (TextButton::buttonOnColourId, Colour (0xffd0661a));
    padMuteBtn.setTooltip ("PAD MUTE (como la MPC): al golpear un pad se mutea o desmutea (con su grupo). Si grabas, los mutes quedan en la secuencia");
    padMuteBtn.onClick = [this] { engine.padMuteMode = padMuteBtn.getToggleState(); lcd.flash (padMuteBtn.getToggleState() ? "PAD MUTE: ON" : "PAD MUTE: OFF"); pads.repaint(); };
    // volumen general de la seccion Crear
    addAndMakeVisible (masterFader);
    addAndMakeVisible (masterLabel);
    masterFader.setRange (0.0, 1.0, 0.0);
    masterFader.setValue (engine.masterLevel.load(), dontSendNotification);
    masterFader.setDoubleClickReturnValue (true, 0.8);
    masterFader.setTooltip ("Volumen general de todo lo de Crear (secuenciador, pads, rack)");
    masterFader.setColour (Slider::trackColourId, Colour (0xffd23a2e));
    masterLabel.setJustificationType (Justification::centred);
    masterLabel.setFont (theme::monoFont (10.0f, true));
    masterLabel.setColour (Label::textColourId, theme::hot);
    masterLabel.setText ("MASTER", dontSendNotification);
    masterFader.onValueChange = [this] {
        engine.masterLevel = (float) masterFader.getValue();
        masterLabel.setText (String (Decibels::gainToDecibels ((float) masterFader.getValue(), -60.0f), 1) + "dB", dontSendNotification);
    };
    // volumen del metronomo
    addAndMakeVisible (metroVol);
    metroVol.setRange (0.0, 1.0, 0.0);
    metroVol.setValue (engine.metronomeLevel.load(), dontSendNotification);
    metroVol.setDoubleClickReturnValue (true, 0.5);
    metroVol.setTooltip ("Volumen del metronomo");
    metroVol.onValueChange = [this] { engine.metronomeLevel = (float) metroVol.getValue(); UiPrefs::set ("metronomeLevel", metroVol.getValue()); };
    for (auto* b : { &undoBtn, &redoBtn, &octDownBtn, &octUpBtn, &trDownBtn, &trUpBtn })
        addAndMakeVisible (b);
    addAndMakeVisible (octLbl);
    octLbl.setJustificationType (Justification::centred);
    octLbl.setColour (Label::backgroundColourId, theme::lcdBg);
    octLbl.setColour (Label::textColourId, theme::lcdText);
    octLbl.setFont (theme::monoFont (13.0f, true));
    auto showOct = [this] { const int o = engine.keyOctave.load(); octLbl.setText ("OCT " + String (o > 0 ? "+" : "") + String (o), dontSendNotification); };
    showOct();
    undoBtn.setTooltip ("Deshacer (Ctrl+Z)");
    redoBtn.setTooltip ("Rehacer (Ctrl+Y)");
    undoBtn.onClick = [this] { undo(); };
    redoBtn.onClick = [this] { redo(); };
    octDownBtn.setTooltip ("Baja una octava el teclado MIDI / controlador");
    octUpBtn.setTooltip ("Sube una octava el teclado MIDI / controlador");
    octDownBtn.onClick = [this, showOct] { engine.keyOctave = jmax (-4, engine.keyOctave.load() - 1); showOct(); lcd.flash (octLbl.getText()); };
    octUpBtn.onClick = [this, showOct] { engine.keyOctave = jmin (4, engine.keyOctave.load() + 1); showOct(); lcd.flash (octLbl.getText()); };
    trDownBtn.setTooltip ("Baja una octava todas las notas de la pista del piano roll");
    trUpBtn.setTooltip ("Sube una octava todas las notas de la pista del piano roll");
    trDownBtn.onClick = [this] { transposeTrack (-12); };
    trUpBtn.onClick = [this] { transposeTrack (12); };
    for (auto* b : { &rollTab, &playlistTab })
    {
        addAndMakeVisible (b);
        b->setRadioGroupId (91);
        b->setClickingTogglesState (true);
    }
    rollTab.setToggleState (true, dontSendNotification);
    rollTab.onClick = [this] {
        if (isDetached (1)) return;
        // segundo clic sobre la pestana abierta: se esconde (el piano roll solo se ve cuando lo activas)
        if (bottomOpen && rollPanel.isVisible()) { setBottomOpen (false); return; }
        setBottomOpen (true);
        rollPanel.setVisible (true);
        if (! isDetached (2)) playlist.setVisible (false);
        rollTab.setToggleState (true, dontSendNotification);
        playlistTab.setToggleState (false, dontSendNotification);
    };
    playlistTab.onClick = [this] {
        if (isDetached (2)) return;
        if (bottomOpen && playlist.isVisible()) { setBottomOpen (false); return; }
        setBottomOpen (true);
        playlist.setVisible (true);
        if (! isDetached (1)) rollPanel.setVisible (false);
        playlistTab.setToggleState (true, dontSendNotification);
        rollTab.setToggleState (false, dontSendNotification);
    };
    addAndMakeVisible (windowsBtn);
    addAndMakeVisible (browserBtn);
    browserBtn.setTooltip ("Navegador de samples: tus carpetas, buscar, escuchar y arrastrar al rack o a los pads");
    browserBtn.setClickingTogglesState (true);
    browserBtn.onClick = [this] { setBrowserDocked (browserBtn.getToggleState()); };
    setBrowserDocked (UiPrefs::get().getBoolValue ("browserDocked", true));
    addChildComponent (dockedNote);
    dockedNote.setJustificationType (Justification::centred);
    dockedNote.setColour (Label::textColourId, theme::textDim);
    windowsBtn.setTooltip ("Abre el Channel Rack, el piano roll o la Playlist en su propia ventana a tamano completo");
    windowsBtn.onClick = [this] {
        PopupMenu m;
        const char* names[] = { "Channel Rack", "Piano roll", "Playlist (cancion)" };
        for (int i = 0; i < 3; ++i)
            m.addItem (String (isDetached (i) ? "Acoplar: " : "Abrir en ventana: ") + names[i], [this, i] { isDetached (i) ? attachPanel (i) : detachPanel (i); });
        m.addSeparator();
        m.addItem ("Acoplar todo", isDetached (0) || isDetached (1) || isDetached (2), false, [this] { for (int i = 0; i < 3; ++i) attachPanel (i); });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&windowsBtn));
    };
    addAndMakeVisible (songBtn);
    songBtn.setClickingTogglesState (true);
    songBtn.setTooltip ("PAT = reproduce la secuencia actual en bucle; SONG = reproduce la Playlist");
    songBtn.onClick = [this] { setSongMode (songBtn.getToggleState()); };
    songBtn.setButtonText ("PAT");
    for (Component* c : { (Component*) &lcd, (Component*) &pads, (Component*) &rack, (Component*) &rollPanel, (Component*) &rackScroll })
        addAndMakeVisible (c);
    rackScroll.setAutoHide (false);
    rackScroll.addListener (this);

    for (auto* b : { &playStartBtn, &playBtn, &stopBtn, &recBtn, &overdubBtn, &eraseBtn, &repeatBtn, &latchBtn, &tapBtn, &metroBtn,
                     &loopBtn, &followBtn, &addChannelBtn, &renderBtn, &newSeqBtn, &quantizeBtn })
        addAndMakeVisible (b);
    for (auto* b : { &overdubBtn, &latchBtn, &metroBtn, &loopBtn, &followBtn })
        b->setClickingTogglesState (true);
    recBtn.setColour (TextButton::buttonColourId, Colour (0xffc02a36));
    playBtn.setColour (TextButton::buttonColourId, Colour (0xff1f9a52));
    playStartBtn.setColour (TextButton::buttonColourId, Colour (0xff1f9a52));
    hideEngineBtn.setTooltip ("Esconde PATRON Y MOTOR. No apaga nada: solo hace sitio");
    showEngineTab.setTooltip ("Vuelve a mostrar PATRON Y MOTOR");
    addAndMakeVisible (hideEngineBtn);
    addChildComponent (showEngineTab);
    engineHidden = UiPrefs::get().getBoolValue ("engineHidden", false);
    hideEngineBtn.onClick = [this] { engineHidden = true; UiPrefs::set ("engineHidden", true); resized(); repaint(); };
    showEngineTab.onClick = [this] { engineHidden = false; UiPrefs::set ("engineHidden", false); resized(); repaint(); };

    // transporte de patrones: siempre toca el patron (la Playlist tiene su propio transporte)
    playStartBtn.onClick = [this] { if (engine.songMode.load()) setSongMode (false); if (onPlayStart) onPlayStart(); };
    playBtn.onClick = [this] {
        if (engine.songMode.load()) { setSongMode (false); if (onStop) onStop(); }
        if (onPlay) onPlay();
    };
    stopBtn.onClick = [this] { if (onStop) onStop(); };
    recBtn.onClick = [this] { if (onRecord) onRecord(); };
    overdubBtn.setToggleState (engine.overdub.load(), dontSendNotification);
    overdubBtn.onClick = [this] { engine.overdub = overdubBtn.getToggleState(); };
    eraseBtn.setTooltip ("Mantener pulsado + pad: borra ese pad mientras gira el bucle");
    eraseBtn.onStateChange = [this] { engine.erase = eraseBtn.getState() == Button::buttonDown; };
    repeatBtn.setTooltip ("Mantener pulsado (o activar LATCH) y tocar pads");
    repeatBtn.onStateChange = [this] {
        if (! latchBtn.getToggleState())
            engine.noteRepeat = repeatBtn.getState() == Button::buttonDown;
    };
    repeatBtn.onClick = [this] { if (latchBtn.getToggleState()) engine.noteRepeat = ! engine.noteRepeat.load(); };
    latchBtn.onClick = [this] { if (! latchBtn.getToggleState()) engine.noteRepeat = false; };
    followBtn.setTooltip ("Note Repeat usa la division de Timing Correct");
    followBtn.onClick = [this] { engine.repeatFollowsTC = followBtn.getToggleState(); repeatBox.setEnabled (! followBtn.getToggleState()); };
    engine.metronome = UiPrefs::get().getBoolValue ("metronome", engine.metronome.load());
    engine.metronomeRecordOnly = UiPrefs::get().getBoolValue ("metronomeRecOnly", false);
    engine.metronomeLevel = (float) UiPrefs::get().getDoubleValue ("metronomeLevel", engine.metronomeLevel.load());
    metroVol.setValue (engine.metronomeLevel.load(), dontSendNotification);
    metroBtn.setToggleState (engine.metronome.load(), dontSendNotification);
    metroBtn.onClick = [this] { engine.metronome = metroBtn.getToggleState(); UiPrefs::set ("metronome", engine.metronome.load()); };
    addAndMakeVisible (metroRecBtn);
    metroRecBtn.setClickingTogglesState (true);
    metroRecBtn.setToggleState (engine.metronomeRecordOnly.load(), dontSendNotification);
    metroRecBtn.setTooltip ("Metronomo solo al grabar: el clic suena en la cuenta previa y mientras grabas, no al reproducir");
    metroRecBtn.onClick = [this] {
        engine.metronomeRecordOnly = metroRecBtn.getToggleState();
        if (metroRecBtn.getToggleState() && ! metroBtn.getToggleState()) { metroBtn.setToggleState (true, dontSendNotification); engine.metronome = true; UiPrefs::set ("metronome", true); }
        UiPrefs::set ("metronomeRecOnly", engine.metronomeRecordOnly.load());
    };
    loopBtn.setToggleState (true, dontSendNotification);
    loopBtn.onClick = [this] { setLooping (loopBtn.getToggleState()); };
    tapBtn.onClick = [this] {
        const double now = Time::getMillisecondCounterHiRes();
        if (! taps.empty() && now - taps.back() > 2000.0) taps.clear();
        taps.push_back (now);
        if (taps.size() > 5) taps.erase (taps.begin());
        if (taps.size() >= 2)
        {
            const double avg = (taps.back() - taps.front()) / (double) (taps.size() - 1);
            tempo.setValue (std::round (600000.0 / avg) / 10.0);
        }
    };
    quantizeBtn.onClick = [this] { showQuantizeWindow(); };
    addAndMakeVisible (shuffleBtn);
    shuffleBtn.setTooltip ("NOTE SHUFFLE: aplica shuffle/swing cuantizado a la rejilla elegida (1/8 o 1/16) o baraja las notas");
    shuffleBtn.onClick = [this] {
        PopupMenu m, all;
        const int ch = engine.selectedChannel.load();
        auto apply = [this] (int amount, int track) {
            swing.setValue (amount);                       // ajusta el swing (se ve en el LCD)
            if (tcBox.getSelectedId() != (int) Division::q8 + 1 && tcBox.getSelectedId() != (int) Division::q16 + 1)
                tcBox.setSelectedId ((int) Division::q16 + 1);   // el shuffle de la MPC solo actua en 1/8 y 1/16
            engine.quantizeExisting (track);
            edited();
            lcd.flash ("SHUFFLE " + String (amount) + "% " + divisionName (engine.timingCorrect.division));
        };
        m.addSectionHeader ("Shuffle cuantizado (" + divisionName (engine.timingCorrect.division) + ") - pista actual");
        for (int a : { 50, 54, 58, 62, 66, 71, 75 })
        {
            m.addItem (String (a) + " %" + (a == 50 ? "  (recto)" : a == 66 ? "  (tresillo, MPC)" : ""), [apply, a, ch] { apply (a, ch); });
            all.addItem (String (a) + " %", [apply, a] { apply (a, -1); });
        }
        m.addSubMenu ("Aplicar a todas las pistas", all);
        m.addSeparator();
        m.addItem ("Barajar alturas de las notas (mismo ritmo)", [this, ch] {
            engine.ensureTracks();
            auto& notes = engine.currentSequence().tracks[(size_t) ch].notes;
            std::vector<int> pitches;
            for (auto& n : notes) pitches.push_back (n.note);
            Random r;
            for (int i = (int) pitches.size() - 1; i > 0; --i) std::swap (pitches[(size_t) i], pitches[(size_t) r.nextInt (i + 1)]);
            for (size_t i = 0; i < notes.size(); ++i) notes[i].note = pitches[i];
            edited();
            lcd.flash ("NOTAS BARAJADAS");
        });
        m.addItem ("Barajar posiciones en la rejilla (cuantizado)", [this, ch] {
            engine.ensureTracks();
            auto& t = engine.currentSequence().tracks[(size_t) ch];
            const int g = divisionTicks (engine.timingCorrect.division);
            const int slots = (int) jmax ((int64) 1, engine.currentSequence().lengthTicks() / g);
            Random r;
            for (auto& n : t.notes) n.tick = (int64) r.nextInt (slots) * g;
            t.sort();
            engine.quantizeExisting (ch);   // aplica el swing actual
            edited();
            lcd.flash ("POSICIONES BARAJADAS");
        });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&shuffleBtn));
    };
    quantizeBtn.setTooltip ("Aplica Timing Correct (division, swing, fuerza) a las notas de la pista del canal seleccionado");

    const StringArray divs { "OFF", "1/4", "1/8", "1/8(3)", "1/16", "1/16(3)", "1/32", "1/32(3)" };
    tcBox.addItemList (divs, 1);
    tcBox.setSelectedItemIndex ((int) engine.timingCorrect.division, dontSendNotification);
    tcBox.onChange = [this] { engine.timingCorrect.division = (Division) tcBox.getSelectedItemIndex(); roll.repaint(); };
    repeatBox.addItemList ({ "1/4", "1/8", "1/8(3)", "1/16", "1/16(3)", "1/32", "1/32(3)", "1/64" }, 1);
    repeatBox.setSelectedItemIndex (3, dontSendNotification);
    repeatBox.onChange = [this] { engine.repeatDivision = repeatBox.getSelectedItemIndex() + 1; };

    swing.setRange (50, 75, 1);
    swing.setValue (engine.timingCorrect.swing, dontSendNotification);
    swing.setTextValueSuffix (" %");
    swing.onValueChange = [this] { engine.timingCorrect.swing = (int) swing.getValue(); roll.repaint(); };
    strength.setRange (0, 100, 1);
    strength.setValue (100, dontSendNotification);
    strength.setTextValueSuffix (" %");
    strength.onValueChange = [this] { engine.timingCorrect.strength = (int) strength.getValue(); };
    tempo.setRange (30.0, 300.0, 0.1);
    tempo.setValue (engine.getTempo(), dontSendNotification);
    tempo.onValueChange = [this] { engine.setTempo (tempo.getValue()); };
    for (auto* s : { &swing, &strength })
        s->setTextBoxStyle (Slider::TextBoxRight, false, 40, 18);
    for (auto* s : { &swing, &strength, &tempo })
        addAndMakeVisible (s);
    tempo.setTextBoxStyle (Slider::TextBoxLeft, false, 60, 20);
    for (auto* l : { &swingLbl, &tempoLbl, &strengthLbl })
    {
        l->setFont (theme::uiFont (11.0f));
        l->setBorderSize ({ 0, 1, 0, 1 });
        l->setColour (Label::textColourId, theme::textDim);
        addAndMakeVisible (l);
    }

    engineBox.addItemList ({ "MPC60 - 12 bits no lineal / 40 kHz / 96 PPQ", "MPC60 - 12 bits lineal / 40 kHz / 96 PPQ", "MPC3000 - 16 bits / 44,1 kHz / 96 PPQ",
                             "Moderno - 32 bits float", "SP-1200 - 12 bits / 26,04 kHz / 24 PPQ", "ASR-10 - 16 bits / 44,1 kHz / 96 PPQ (aprox.)",
                             "M1 - 16 bits / 32 kHz / 48 PPQ (aprox.)", "Triton - 16 bits / 48 kHz / 480 PPQ (aprox.)" }, 1);
    engineBox.setSelectedItemIndex (0, dontSendNotification);
    engineBox.onChange = [this] {
        static const EngineModel models[] = { EngineModel::model60, EngineModel::model60, EngineModel::model3000, EngineModel::modern,
                                              EngineModel::sp1200, EngineModel::asr10, EngineModel::m1, EngineModel::triton };
        const int i = jlimit (0, 7, engineBox.getSelectedItemIndex());
        MouseCursor::showWaitCursor();
        engine.setEngineModel (models[i], i == 1);
        MouseCursor::hideWaitCursor();
        engine.commit(); // la resolucion del secuenciador del modelo cambia la reproduccion
        lcd.flash ("MOTOR: " + engine.getEngineSpec().name.toUpperCase());
        colourSlider.setTooltip (getColour (models[i]).description + " (aproximacion). 0 = limpio.");
    };
    colourSlider.setSliderStyle (Slider::LinearBar);
    colourSlider.setRange (0.0, 100.0, 1.0);
    colourSlider.setTextValueSuffix ("% color");
    colourSlider.setValue (engine.engineColour.load() * 100.0, dontSendNotification);
    colourSlider.onValueChange = [this] { engine.engineColour = (float) colourSlider.getValue() / 100.0f; };
    colourSlider.setTooltip ("Color de la maquina: convertidor, calidez de la etapa analogica, saturacion y ruido del motor elegido (0 = limpio)");
    addAndMakeVisible (colourSlider);
    engineBox.setTooltip ("Motor: frecuencia, bits, polifonia y filtros del sonido, y resolucion del secuenciador (PPQ) con la que se graba y reproduce");
    for (auto& m : ControllerMap::presets())
        mapBox.addItem (m.name, mapBox.getNumItems() + 1);
    mapBox.addItem ("Personalizado (aprendido)", 100);
    mapBox.addSeparator();
    mapBox.addItem ("MIDI Learn: aprender mi controlador...", 200);
    customMap = engine.getControllerMap();
    mapBox.onChange = [this] {
        const int id = mapBox.getSelectedId();
        if (id == 200)
        {
            selectCurrentMap();
            ToolWindow::show ("MIDI Learn del controlador", new ControllerLearn (engine, [this] (const ControllerMap& m) {
                customMap = m;
                engine.setControllerMap (m);
                if (onControllerMapChanged) onControllerMapChanged (m.toString());
                selectCurrentMap();
            }), this);
            return;
        }
        auto m = id == 100 ? customMap : ControllerMap::presets()[(size_t) jlimit (0, (int) ControllerMap::presets().size() - 1, id - 1)];
        engine.setControllerMap (m);
        if (onControllerMapChanged) onControllerMapChanged (m.toString());
    };
    selectCurrentMap();
    mapBox.setTooltip ("Controlador MIDI USB (Akai MPK mini: pads canal 10 desde la nota 36, mandos CC 70-77). Usa MIDI Learn si tu controlador tiene otro programa");
    levelsBox.addItemList ({ "16 LEVELS: OFF", "16 LEVELS: velocidad", "16 LEVELS: afinacion (-8..+7)",
                            "16 LEVELS: cromatica (0..+15)", "16 LEVELS: cromatica (-12..+3)" }, 1);
    levelsBox.setSelectedItemIndex (0, dontSendNotification);
    velBox.addItemList ({ "VEL: sensible", "VEL: suave", "VEL: dura", "FULL LEVEL" }, 1);
    engine.velocityMode = jlimit (0, 3, (int) UiPrefs::get().getIntValue ("velocityMode", 0));
    velBox.setSelectedItemIndex (engine.velocityMode.load(), dontSendNotification);
    velBox.setTooltip ("Como responde a la fuerza del golpe (pads y controlador USB) al tocar y al grabar: sensible, suave, dura o FULL LEVEL (todo al maximo, como la MPC)");
    velBox.onChange = [this] { engine.velocityMode = velBox.getSelectedItemIndex(); UiPrefs::set ("velocityMode", velBox.getSelectedItemIndex()); lcd.flash (velBox.getText().toUpperCase()); };
    levelsBox.onChange = [this] { engine.sixteenLevels = levelsBox.getSelectedItemIndex(); pads.repaint(); };
    countInBox.addItemList ({ "Sin cuenta", "Cuenta 1 comp.", "Cuenta 2 comp." }, 1);
    countInBox.setSelectedItemIndex (1, dontSendNotification);
    countInBox.onChange = [this] { engine.countInBars = countInBox.getSelectedItemIndex(); };
    for (int b : { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256 })
        barsBox.addItem (String (b) + " compas" + (b > 1 ? "es" : ""), b);
    barsBox.onChange = [this] { engine.currentSequence().bars = barsBox.getSelectedId(); edited(); };
    seqBox.onChange = [this] {
        const int i = seqBox.getSelectedItemIndex();
        if (i >= 0 && i != engine.getCurrentSequence()) { engine.setCurrentSequence (i); refreshAll(); }
    };
    newSeqBtn.setTooltip ("Nueva secuencia (hasta 99)");
    newSeqBtn.onClick = [this] {
        auto& v = engine.edit();
        if (v.size() >= 99) return;
        Sequence s;
        s.name = "Secuencia " + String ((int) v.size() + 1).paddedLeft ('0', 2);
        s.bars = engine.currentSequence().bars;
        s.bpm = engine.getTempo();
        v.push_back (s);
        engine.setCurrentSequence ((int) v.size() - 1);
        refreshAll();
    };
    for (auto* c : { &tcBox, &repeatBox, &engineBox, &mapBox, &levelsBox, &seqBox, &barsBox, &countInBox, &velBox })
        addAndMakeVisible (c);

    for (int b = 0; b < 4; ++b)
    {
        auto& btn = bankBtns[(size_t) b];
        btn.setButtonText (bankLetter (b));
        btn.setTooltip ("Banco de pads " + bankLetter (b));
        btn.setRadioGroupId (77);
        btn.setClickingTogglesState (true);
        btn.onClick = [this, b] { engine.padBank = b; pads.repaint(); rack.repaint(); };
        addAndMakeVisible (btn);
    }
    bankBtns[0].setToggleState (true, dontSendNotification);

    addChannelBtn.onClick = [this] { showInstrumentPicker (-1); };
    addAndMakeVisible (projectBtn);
    projectBtn.onClick = [this] {
        PopupMenu m;
        m.addItem ("Calibrar latencia de grabacion del controlador...", [this] { showCalibration(); });
        m.addSeparator();
        m.addItem ("Nuevo proyecto", [this] { if (onNewProject) onNewProject(); });
        m.addItem ("Abrir proyecto (.scbeat)...", [this] { if (onOpenProject) onOpenProject(); });
        m.addItem ("Guardar proyecto", [this] { if (onSaveProject) onSaveProject(); });
        m.addItem ("Guardar proyecto como...", [this] { if (onSaveProjectAs) onSaveProjectAs(); });
        m.addSeparator();
        m.addSubMenu ("Programa / kit de la MPC", programMenu());
    m.addItem ("Efectos del canal de pads (VST3 / nativos)...", [this] { if (onOpenChannelFx) onOpenChannelFx (0); });
        m.showMenuAsync ({});
    };
    renderBtn.onClick = [this] {
        PopupMenu m;
        m.addItem ("Renderizar secuencia a la vista de onda", [this] { if (onRenderToWave) onRenderToWave(); });
        m.addItem ("Renderizar secuencia a una pista multipista", [this] { if (onRenderToMultitrack) onRenderToMultitrack(); });
        m.addItem ("Exportar cada canal / pad a WAV (stems)...", [this] { if (onExportStems) onExportStems(); });
        m.addItem ("Exportar MIDI (.mid, 96 PPQ)...", [this] { if (onExportMidi) onExportMidi(); });
        m.showMenuAsync ({});
    };

    // ---- Arpegiador / escala / generador
    for (auto* b : { &arpBtn, &arpLatchBtn, &scaleBtn, &fixScaleBtn, &chordFixBtn, &chordGenBtn, &melodyBtn, &patternsBtn, &stylesBtn, &fillsBtn, &clonerBtn, &importMidiBtn, &grooveBtn, &mixerBtn })
        addAndMakeVisible (b);
    for (auto* b : { &arpBtn, &arpLatchBtn, &scaleBtn })
        b->setClickingTogglesState (true);
    arpBtn.setTooltip ("Arpegiador: las teclas del teclado MIDI/piano roll se arpegian en la rejilla");
    arpBtn.onClick = [this] { engine.arpOn = arpBtn.getToggleState(); };
    arpLatchBtn.onClick = [this] { engine.arpLatch = arpLatchBtn.getToggleState(); };
    arpModeBox.addItemList (arpModeNames(), 1);
    arpModeBox.setSelectedItemIndex (0, dontSendNotification);
    arpModeBox.onChange = [this] { engine.arpMode = arpModeBox.getSelectedItemIndex(); };
    arpOctBox.addItemList ({ "1 oct", "2 oct", "3 oct", "4 oct" }, 1);
    arpOctBox.setSelectedItemIndex (0, dontSendNotification);
    arpOctBox.onChange = [this] { engine.arpOctaves = arpOctBox.getSelectedItemIndex() + 1; };
    arpDivBox.addItemList ({ "1/4", "1/8", "1/8(3)", "1/16", "1/16(3)", "1/32", "1/32(3)", "1/64" }, 1);
    arpDivBox.setSelectedItemIndex (3, dontSendNotification);
    arpDivBox.onChange = [this] { engine.arpDivision = arpDivBox.getSelectedItemIndex() + 1; };
    arpGate.setRange (5, 100, 1);
    arpGate.setValue (50, dontSendNotification);
    arpGate.setTextValueSuffix ("%");
    arpGate.setTooltip ("GATE: largo de las notas del arpegio");
    arpGate.setTextBoxStyle (Slider::TextBoxRight, false, 38, 18);
    arpGate.onValueChange = [this] { engine.arpGate = (int) arpGate.getValue(); };
    scaleBtn.setTooltip ("Corrige a la escala las notas que entran por el teclado");
    scaleBtn.onClick = [this] { engine.scaleLock = scaleBtn.getToggleState(); roll.repaint(); };
    rootBox.addItemList (noteNames(), 1);
    rootBox.setSelectedItemIndex (0, dontSendNotification);
    rootBox.onChange = [this] { engine.scaleRoot = rootBox.getSelectedItemIndex(); roll.repaint(); };
    for (auto& sc : scales()) scaleBox.addItem (sc.name, scaleBox.getNumItems() + 1);
    scaleBox.setSelectedItemIndex (1, dontSendNotification);
    scaleBox.onChange = [this] { engine.scaleIndex = scaleBox.getSelectedItemIndex(); roll.repaint(); };
    fixScaleBtn.onClick = [this] {
        engine.ensureTracks();
        for (auto& n : engine.currentSequence().tracks[(size_t) engine.selectedChannel.load()].notes)
            if (engine.selectedChannel.load() != 0)
                n.note = snapToScale (n.note, engine.scaleRoot.load(), engine.scaleIndex.load());
        edited();
    };
    melodyBtn.onClick = [this] { showMelodyGenerator(); };
    fillsBtn.setTooltip ("Generador de fills y redobles: presets por estilo, crea los tuyos y guardalos");
    clonerBtn.setTooltip ("Clon EXACTO de un loop: la IA lo separa (bateria por piezas, bajo, voces, guitarra, piano, otros) y cada parte va a su canal "
                          "con su audio real, al BPM exacto, mas los golpes y notas como MIDI para editar");
    clonerBtn.setColour (TextButton::buttonColourId, Colour (0xff5a3a1e));
    clonerBtn.onClick = [this] {
        if (onXtraker == nullptr) { showDrumCloner(); return; }
        chooser = std::make_unique<FileChooser> ("Loop para clonar", File::getSpecialLocation (File::userMusicDirectory), formats != nullptr ? formats->getWildcardForAllFormats() : String ("*.wav"));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) {
            if (c.getResult().existsAsFile()) onXtraker (c.getResult(), true);
        });
    };
    addChildComponent (xtrakerBtn);
    // espacio mas limpio: los generadores y los clonadores van agrupados en dos menus
    addAndMakeVisible (generateBtn);
    addAndMakeVisible (cloneMenuBtn);
    for (auto* b : { &chordGenBtn, &melodyBtn, &patternsBtn, &stylesBtn, &fillsBtn, &clonerBtn, &importMidiBtn }) b->setVisible (false);
    generateBtn.setColour (TextButton::buttonColourId, Colour (0xff6a4a12));
    cloneMenuBtn.setColour (TextButton::buttonColourId, Colour (0xff0e5a6a));
    generateBtn.setTooltip ("Generar: estilos completos, patrones, fills, acordes y melodias");
    cloneMenuBtn.setTooltip ("Clonar: un loop por canales o una cancion con XTRAKER (stems con IA)");
    generateBtn.onClick = [this] {
        PopupMenu m;
        m.addSectionHeader ("GENERAR");
        m.addItem ("ESTILOS: beat completo por genero...", [this] { stylesBtn.triggerClick(); });
        m.addItem ("Patrones de bateria...", [this] { patternsBtn.triggerClick(); });
        m.addItem ("Fills...", [this] { fillsBtn.triggerClick(); });
        m.addSeparator();
        m.addItem ("Acordes...", [this] { chordGenBtn.triggerClick(); });
        m.addItem ("Melodia...", [this] { melodyBtn.triggerClick(); });
        m.addSeparator();
        m.addItem ("Importar archivo MIDI (.mid)...", [this] { importMidiBtn.triggerClick(); });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (generateBtn));
    };
    cloneMenuBtn.onClick = [this] {
        PopupMenu m;
        m.addSectionHeader ("CLONAR");
        m.addItem ("Clonar un loop por canales...", [this] { clonerBtn.triggerClick(); });
        m.addItem ("XTRAKER: cancion a stems con IA (ir a la sala)", [this] { xtrakerBtn.triggerClick(); });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (cloneMenuBtn));
    };
    xtrakerBtn.setTooltip ("XTRAKER: separa canciones en stems con IA, mesa con efectos, editor de notas, armonias y exportacion de MIDI");
    xtrakerBtn.setColour (TextButton::buttonColourId, Colour (0xff0e5a6a));
    xtrakerBtn.onClick = [this] { if (onXtraker) onXtraker (File(), false); };
    fillsBtn.onClick = [this] { ToolWindow::show ("Fills y redobles", new FillGenerator (engine, *this), this); };
    chordGenBtn.onClick = [this] { showChordGenerator(); };
    chordFixBtn.setTooltip ("Corrige los acordes de la pista del piano roll (notas que empiezan juntas)");
    chordFixBtn.onClick = [this] {
        PopupMenu m;
        const auto names = chordFixNames();
        for (int i = 0; i < names.size(); ++i)
            m.addItem (names[i], [this, i] {
                engine.ensureTracks();
                const int ch = engine.selectedChannel.load();
                if (ch == 0)
                {
                    AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Corregir acordes",
                                                      "Selecciona un canal melodico (sinte, sampler o VSTi) en el Channel Rack.", {}, this);
                    return;
                }
                auto& notes = engine.currentSequence().tracks[(size_t) ch].notes;
                const int n = correctChordsInTrack (notes, (ChordFix) i, engine.scaleRoot.load(), engine.scaleIndex.load());
                engine.currentSequence().tracks[(size_t) ch].sort();
                edited();
                refreshAll();
                lcd.flash (String (n) + " ACORDES CORREGIDOS");
            });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&chordFixBtn));
    };
    stylesBtn.setColour (TextButton::buttonColourId, Colour (0xff6a3a14));
    stylesBtn.onClick = [this] { showStyles(); };
    patternsBtn.onClick = [this] {
        PopupMenu drums, mel;
        const auto& lib = patternLibrary();
        for (size_t i = 0; i < lib.size(); ++i)
            (lib[i].drums ? drums : mel).addItem (lib[i].name, [this, i] {
                const auto& p = patternLibrary()[i];
                const int bars = engine.currentSequence().bars;
                putNotes (p.drums ? 0 : ensureMelodicChannel(), p.make (bars), true);
            });
        PopupMenu m;
        m.addItem ("Copiar pistas elegidas a otro patron...", [this] { showTrackCopy(); });
        m.addItem ("Clonar el patron actual", [this] { newSequence (true); });
        m.addSeparator();
        m.addSubMenu ("Bateria (pads)", drums);
        m.addSubMenu ("Acordes / bajos / arpegios", mel);
        m.showMenuAsync ({});
    };
    importMidiBtn.onClick = [this] { importMidi(); };
    grooveBtn.onClick = [this] { showGrooveWindow(); };
    mixerBtn.onClick = [this] { showMpcMixer(); };
    mixerBtn.setTooltip ("Mixer de la MPC: volumen, paneo, mute, solo y EQ por canal; nivel/paneo/mute/solo por pad");
    mixerBtn.setColour (TextButton::buttonColourId, Colour (0xff2c4a5a));
    grooveBtn.setTooltip ("Analizador de groove y plantillas (SP-1200, MPC 3000, ASR-10, M1...): se aplican por canal y por bloque");
    grooveBtn.setColour (TextButton::buttonColourId, Colour (0xff3a2c5a));
    for (auto* c : { (Component*) &arpModeBox, (Component*) &arpOctBox, (Component*) &arpDivBox, (Component*) &rootBox,
                     (Component*) &scaleBox, (Component*) &arpGate })
        addAndMakeVisible (c);

    engine.addChangeListener (this);
    setWantsKeyboardFocus (true);
    refreshAll();
    startTimerHz (30);
}

CreateView::~CreateView()
{
    engine.removeChangeListener (this);
    for (auto& w : detached) w.reset();
}

void CreateView::layoutRack (Rectangle<int> r)
{
    rackArea = r;
    if (! isDetached (0)) layoutRack (r);
    if (dockedNote.isVisible())
    {
        const bool bottomEmpty = isDetached (1) && isDetached (2);
        dockedNote.setBounds (isDetached (0) ? rackArea.withHeight (40) : bottomArea.withHeight (40));
        if (bottomEmpty && ! isDetached (0)) dockedNote.setBounds (bottomArea.withHeight (40));
    }
}

PopupMenu CreateView::programMenu()
{
    PopupMenu m;
    m.addItem ("Navegador de programas (escaner de expansiones y kits)...", [this] { showProgramBrowser(); });
    m.addSeparator();
    m.addItem ("Guardar programa (todos los pads y sus ajustes)...", [this] {
        BeatProject::programDir().createDirectory();
        auto fc = std::make_shared<FileChooser> ("Guardar programa", BeatProject::programDir().getChildFile ("Mi kit.xsprog"), "*.xsprog");
        fc->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, fc] (const FileChooser& c) {
            auto f = c.getResult();
            if (f == File()) return;
            f = f.withFileExtension ("xsprog");
            String err;
            if (BeatProject::saveProgram (engine, f, err)) lcd.flash ("PROGRAMA GUARDADO: " + f.getFileNameWithoutExtension().toUpperCase());
            else AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Programa", err, {}, this);
        });
    });
    auto load = [this] (const File& f) {
        if (formats == nullptr) return;
        String err;
        if (BeatProject::loadProgram (engine, f, *formats, err))
        {
            lcd.flash ("PROGRAMA: " + f.getFileNameWithoutExtension().toUpperCase());
            refreshAll();
            if (err.isNotEmpty()) AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Programa", err, {}, this);
        }
        else AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Programa", err, {}, this);
    };
    m.addItem ("Cargar programa...", [this, load] {
        auto fc = std::make_shared<FileChooser> ("Cargar programa", BeatProject::programDir(), "*.xsprog");
        fc->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [load, fc] (const FileChooser& c) {
            if (c.getResult().existsAsFile()) load (c.getResult());
        });
    });
    PopupMenu mine;
    for (auto& f : BeatProject::programDir().findChildFiles (File::findFiles, false, "*.xsprog"))
        mine.addItem (f.getFileNameWithoutExtension(), [load, f] { load (f); });
    m.addSubMenu ("Mis programas", mine, mine.getNumItems() > 0);
    PopupMenu library;
    for (auto& f : BeatProject::kitLibraryPrograms())
        library.addItem (f.getFileNameWithoutExtension(), [load, f] { load (f); });
    m.addSubMenu ("Kits XStudio (tus sonidos)", library, library.getNumItems() > 0);
    m.addSeparator();
    const int bankPad = engine.padBank.load() * 16;
    auto report = [this] (const KitImportResult& r) {
        lcd.flash ("KIT: " + r.name.toUpperCase() + " (" + String (r.loaded) + " PADS)");
        refreshAll();
        if (! r.missing.isEmpty())
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Importar kit",
                                              "No se encontraron estas muestras (pueden estar cifradas o en otra carpeta):\n" + r.missing.joinIntoString (", "), {}, this);
    };
    m.addItem ("Importar programa de MPC (.xpm) al banco actual...", [this, bankPad, report] {
        auto fc = std::make_shared<FileChooser> ("Programa de MPC", File(), "*.xpm");
        fc->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, fc, bankPad, report] (const FileChooser& c) {
            if (c.getResult().existsAsFile() && formats != nullptr) report (importMpcProgram (engine, c.getResult(), *formats, bankPad));
        });
    });
    PopupMenu exps;
    {
        std::map<String, PopupMenu> byFolder;
        for (auto& f : findMpcPrograms (600))
            byFolder[f.getParentDirectory().getFileName()].addItem (f.getFileNameWithoutExtension(), [this, f, bankPad, report] {
                if (formats != nullptr) report (importMpcProgram (engine, f, *formats, bankPad));
            });
        for (auto& [name, sub] : byFolder) exps.addSubMenu (name, sub);
        exps.addSeparator();
        exps.addItem ("Anadir carpeta de expansiones...", [this] {
            auto fc = std::make_shared<FileChooser> ("Carpeta de expansiones (Akai / Native Instruments)", File::getSpecialLocation (File::userDocumentsDirectory));
            fc->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [fc] (const FileChooser& c) {
                if (! c.getResult().isDirectory()) return;
                auto file = expansionFoldersFile();
                file.getParentDirectory().createDirectory();
                file.appendText (c.getResult().getFullPathName() + "\n");
            });
        });
    }
    m.addSubMenu ("Expansiones instaladas (programas .xpm)", exps);
    m.addItem ("Importar kit desde carpeta (mapeo automatico: kick, snare, hat...)...", [this, bankPad, report] {
        auto fc = std::make_shared<FileChooser> ("Carpeta del kit", File::getSpecialLocation (File::userDocumentsDirectory));
        fc->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this, fc, bankPad, report] (const FileChooser& c) {
            if (c.getResult().isDirectory() && formats != nullptr) report (importFolderKit (engine, c.getResult(), *formats, bankPad));
        });
    });
    PopupMenu classics;
    const auto names = classicKitNames();
    for (int i = 0; i < names.size(); ++i)
        classics.addItem (names[i], [this, i, bankPad] { loadClassicKit (engine, i, bankPad); lcd.flash ("KIT CLASICO CARGADO"); refreshAll(); });
    m.addSubMenu ("Kits clasicos (estilo, sintetizados)", classics);
    {
        // kits latinos y caribenos (reggaeton, salsa, dancehall, soca, reggae)
        PopupMenu latin;
        std::map<String, PopupMenu> byGenre;
        StringArray order;
        const auto ln = latinKitNames();
        for (int i = 0; i < ln.size(); ++i)
        {
            const auto genre = ln[i].upToFirstOccurrenceOf (" - ", false, false);
            if (! order.contains (genre)) order.add (genre);
            byGenre[genre].addItem (ln[i].fromFirstOccurrenceOf (" - ", false, false), [this, i, bankPad, nm = ln[i]] {
                loadLatinKit (engine, i, bankPad);
                lcd.flash (nm.toUpperCase());
                refreshAll();
            });
        }
        for (auto& gname : order) latin.addSubMenu (gname, byGenre[gname]);
        m.addSubMenu ("Kits latinos (reggaeton, salsa, dancehall, soca, reggae)", latin);
    }
    m.addSeparator();
    m.addItem ("Programa nuevo (vaciar los 64 pads)", [this] {
        auto& s = engine.getDrumSampler();
        for (int i = 0; i < PadSampler::numPads; ++i)
        {
            Pad e;
            e.name = padLabel (i);
            s.setPad (i, e);
        }
        lcd.flash ("PROGRAMA NUEVO");
        refreshAll();
    });
    m.addItem ("Restaurar el kit por defecto", [this] { engine.getDrumSampler().loadDefaultKit(); refreshAll(); });
    return m;
}

int CreateView::newSamplerChannel (const File& f)
{
    if (engine.getNumInstruments() >= SequencerEngine::maxChannels) { lcd.flash ("RACK LLENO"); return -1; }
    auto sc = std::make_unique<SampleChannel>();
    auto* raw = sc.get();
    const int c = engine.addInstrument (std::move (sc));
    engine.ensureTracks();
    engine.commit();
    if (! setChannelSample (c, f)) raw->sampleName = f.getFileNameWithoutExtension();
    selectChannel (c);
    refreshAll();
    revealChannel (c);
    return c;
}

int CreateView::newSamplerChannel (AudioBuffer<float> audio, double rate, const String& name)
{
    if (audio.getNumSamples() == 0) return -1;
    if (engine.getNumInstruments() >= SequencerEngine::maxChannels) { lcd.flash ("RACK LLENO"); return -1; }
    auto sc = std::make_unique<SampleChannel>();
    sc->setSample (std::move (audio), rate, name);
    const int c = engine.addInstrument (std::move (sc));
    engine.ensureTracks();
    engine.commit();
    selectChannel (c);
    refreshAll();
    revealChannel (c);
    lcd.flash ("CANAL " + String (c) + ": " + name.toUpperCase());
    return c;
}

bool CreateView::importSequence (const Array<File>& files, const String& name, double bpm, int bars, int beats)
{
    if (files.isEmpty() || engine.getNumInstruments() + files.size() > SequencerEngine::maxChannels || engine.edit().size() >= 99) return false;
    auto& song = engine.editSong();
    // sin nada en la Playlist, la cancion toma el tempo de la maquina para que los compases coincidan
    if (song.clips.empty() && bpm >= 30.0) { engine.setTempo (bpm); tempo.setValue (bpm, dontSendNotification); }
    std::vector<int> channels;
    for (auto& f : files) if (const int c = newSamplerChannel (f); c > 0) channels.push_back (c);
    if (channels.empty()) return false;
    newSequence (false);
    engine.ensureTracks();
    auto& sq = engine.currentSequence();
    sq.name = name.substring (0, 24);
    sq.beatsPerBar = jlimit (1, 16, beats);
    sq.bars = jlimit (1, 256, bars);
    for (int c : channels)
    {
        Note n;
        n.note = 60; n.length = (int) sq.lengthTicks(); n.velocity = 100; n.id = engine.nextNoteId();
        sq.tracks[(size_t) c].notes.push_back (n);
    }
    int at = 0;
    for (auto& c : song.clips) at = jmax (at, c.end());
    at = (at + ticksPerBar4_4 - 1) / ticksPerBar4_4 * ticksPerBar4_4;
    song.numTracks = jlimit (song.numTracks, 64, (int) channels.size());
    for (int i = 0; i < (int) channels.size(); ++i)
    {
        PlaylistClip k;
        k.sequence = engine.getCurrentSequence(); k.track = i; k.start = at; k.length = (int) sq.lengthTicks(); k.channel = channels.size() > 1 ? channels[(size_t) i] : -1; k.id = engine.nextClipId();
        song.clips.push_back (k);
    }
    setSongMode (true);
    edited();
    refreshAll();
    return true;
}

bool CreateView::setChannelSample (int channel, const File& f)
{
    auto* sc = dynamic_cast<SampleChannel*> (engine.getInstrument (channel));
    if (sc == nullptr) return newSamplerChannel (f) > 0;
    if (formats == nullptr) return false;
    std::unique_ptr<AudioFormatReader> r (formats->createReaderFor (f));
    if (r == nullptr) { lcd.flash ("FORMATO NO SOPORTADO"); return false; }
    const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 600.0));
    AudioBuffer<float> b ((int) jlimit (1u, 2u, r->numChannels), len);
    r->read (&b, 0, len, 0, true, true);
    sc->setSample (std::move (b), r->sampleRate, f.getFileNameWithoutExtension(), f.getFullPathName());
    rack.repaint();
    lcd.flash ("CANAL " + String (channel) + ": " + f.getFileNameWithoutExtension().toUpperCase());
    return true;
}

void CreateView::cloneAudio (const AudioBuffer<float>& audio, double rate, const String& name)
{
    if (onXtraker == nullptr) { showDrumCloner (&audio, rate, name); return; }
    const auto f = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("Xtraker")
                       .getChildFile ("loops").getChildFile (File::createLegalFileName (name.isNotEmpty() ? name : String ("loop")) + ".wav");
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    if (auto os = std::unique_ptr<OutputStream> (f.createOutputStream()))
    {
        WavAudioFormat wav;
        if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (os.get(), rate, (unsigned int) audio.getNumChannels(), 32, {}, 0)))
        {
            os.release();
            w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        }
    }
    onXtraker (f, true);
}

void CreateView::showDrumCloner (const AudioBuffer<float>* loopData, double rate, const String& name)
{
    if (formats == nullptr) return;
    auto* dc = new DrumCloner (engine, *this, *formats);
    if (loopData != nullptr) dc->setLoop (*loopData, rate, name);
    ToolWindow::show ("Clonador de loops de bateria", dc, this);
}

void CreateView::setBrowserDocked (bool on)
{
    browserBtn.setToggleState (on, dontSendNotification);
    if (on && dockedBrowser == nullptr)
    {
        dockedBrowser.reset (new SampleBrowser (engine, *this));
        addAndMakeVisible (*dockedBrowser);
    }
    if (dockedBrowser != nullptr) dockedBrowser->setVisible (on);
    UiPrefs::set ("browserDocked", on);
    resized();
}

void CreateView::showSampleBrowser()
{
    // el navegador vive acoplado dentro de CREAR (no abre ventana aparte)
    setBrowserDocked (true);
}

void CreateView::detachPanel (int which)
{
    if (! isPositiveAndBelow (which, 3) || detached[(size_t) which] != nullptr) return;
    DetachHost* host = nullptr;
    String title;
    if (which == 0)
    {
        host = new DetachHost ({ &rack, &rackScroll }, [this] (Rectangle<int> r) { layoutRack (r.reduced (4)); });
        title = "Channel Rack";
    }
    else if (which == 1)
    {
        rollPanel.setVisible (true);
        host = new DetachHost ({ &rollPanel }, [this] (Rectangle<int> r) { rollPanel.setBounds (r); });
        title = "Piano roll - " + channelName (engine.selectedChannel.load());
    }
    else
    {
        playlist.setVisible (true);
        host = new DetachHost ({ &playlist }, [this] (Rectangle<int> r) { playlist.setBounds (r); });
        title = "Playlist (cancion)";
    }
    SafePointer<CreateView> safe (this);
    detached[(size_t) which] = std::make_unique<DetachWindow> ("XStudio Suite - " + title, host, [safe, which] {
        MessageManager::callAsync ([safe, which] { if (safe != nullptr) safe->attachPanel (which); });
    });
    updateDockedPanels();
}

void CreateView::attachPanel (int which)
{
    if (! isPositiveAndBelow (which, 3) || detached[(size_t) which] == nullptr) return;
    detached[(size_t) which].reset(); // el host suelta sus componentes al destruirse
    if (which == 0) { addAndMakeVisible (rack); addAndMakeVisible (rackScroll); }
    else if (which == 1) addChildComponent (rollPanel);
    else addChildComponent (playlist);
    updateDockedPanels();
    resized();
}

void CreateView::updateDockedPanels()
{
    const bool rollDocked = ! isDetached (1), listDocked = ! isDetached (2);
    if (rollDocked && listDocked)
    {
        if (! rollPanel.isVisible() && ! playlist.isVisible()) rollPanel.setVisible (true);
    }
    else if (rollDocked) rollPanel.setVisible (true);
    else if (listDocked) playlist.setVisible (true);
    rollTab.setEnabled (rollDocked);
    rollPanel.syncTools();
    playlistTab.setEnabled (listDocked);
    String note;
    if (isDetached (0)) note << "Channel Rack";
    const bool bottomEmpty = ! rollDocked && ! listDocked;
    dockedNote.setText ((isDetached (0) ? String ("El Channel Rack esta en una ventana aparte. ") : String())
                        + (bottomEmpty ? String ("El piano roll y la Playlist estan en ventanas aparte. ") : String())
                        + "Menu Ventanas > Acoplar para devolverlos.", dontSendNotification);
    dockedNote.setVisible (isDetached (0) || bottomEmpty);
    resized();
    repaint();
}

void CreateView::refreshAll()
{
    seqBox.clear (dontSendNotification);
    const auto& v = engine.getSequences();
    for (size_t i = 0; i < v.size(); ++i)
        seqBox.addItem (String ((int) i + 1).paddedLeft ('0', 2) + " - " + v[i].name, (int) i + 1);
    seqBox.setSelectedItemIndex (engine.getCurrentSequence(), dontSendNotification);
    barsBox.setSelectedId (engine.getSequences()[(size_t) engine.getCurrentSequence()].bars, dontSendNotification);
    if (barsBox.getSelectedId() == 0)
        barsBox.setText (String (engine.getSequences()[(size_t) engine.getCurrentSequence()].bars) + " compases", dontSendNotification);
    tempo.setValue (engine.getTempo(), dontSendNotification);
    loopBtn.setToggleState (isLooping(), dontSendNotification);
    songBtn.setToggleState (engine.songMode.load(), dontSendNotification);
    songBtn.setButtonText (engine.songMode.load() ? "SONG" : "PAT");
    {
        const auto& sp = engine.getEngineSpec();
        int ei = 3;
        switch (sp.model)
        {
            case EngineModel::model60: ei = sp.nonLinear ? 0 : 1; break;
            case EngineModel::model3000: ei = 2; break;
            case EngineModel::sp1200: ei = 4; break;
            case EngineModel::asr10: ei = 5; break;
            case EngineModel::m1: ei = 6; break;
            case EngineModel::triton: ei = 7; break;
            default: ei = 3; break;
        }
        engineBox.setSelectedItemIndex (ei, dontSendNotification);
        colourSlider.setValue (engine.engineColour.load() * 100.0, dontSendNotification);
        colourSlider.setTooltip (getColour (sp.model).description + " (aproximacion). 0 = limpio.");
    }
    playlist.syncSongButton();
    patternStrip.repaint();
    resized();
    repaint();
}

CreateView::Snapshot CreateView::capture() const
{
    return { engine.getSequences(), engine.getSong(), engine.getCurrentSequence() };
}

void CreateView::restore (const Snapshot& sn)
{
    engine.edit() = sn.seqs;
    if (engine.edit().empty()) engine.edit().push_back (Sequence());
    engine.editSong() = sn.song;
    engine.setCurrentSequence (jlimit (0, (int) engine.getSequences().size() - 1, sn.current));
    engine.ensureTracks();
    engine.commit();
    lastState = capture();
    refreshAll();
    rack.repaint(); roll.focusNotes(); playlist.repaint(); lcd.repaint();
    if (onHistoryChanged) onHistoryChanged();
}

void CreateView::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (capture());
    auto sn = std::move (undoStack.back());
    undoStack.pop_back();
    restore (sn);
    lcd.flash ("DESHACER");
}

void CreateView::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (capture());
    auto sn = std::move (redoStack.back());
    redoStack.pop_back();
    restore (sn);
    lcd.flash ("REHACER");
}

void CreateView::clearHistory()
{
    undoStack.clear();
    redoStack.clear();
    lastState = capture();
    lastPushMs = 0;
    if (onHistoryChanged) onHistoryChanged();
}

void CreateView::transposeTrack (int semis)
{
    engine.ensureTracks();
    const int ch = engine.selectedChannel.load();
    auto& t = engine.currentSequence().tracks[(size_t) ch];
    if (t.notes.empty()) return;
    int lo = 127, hi = 0;
    for (auto& n : t.notes) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
    if (lo + semis < 0 || hi + semis > 127) { lcd.flash ("FUERA DE RANGO"); return; }
    for (auto& n : t.notes) n.note += semis;
    edited();
    roll.focusNotes();
    lcd.flash (String ("PISTA ") + (semis > 0 ? "+" : "") + String (semis / 12) + " OCTAVA");
}

void CreateView::edited()
{
    // Historial: un paso por gesto (los cambios seguidos en <300 ms, como un arrastre, se agrupan)
    const auto now = Time::getMillisecondCounter();
    if (now - lastPushMs > 300 || undoStack.empty())
    {
        undoStack.push_back (lastState);
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
    }
    lastPushMs = now;
    redoStack.clear();
    lastState = capture();
    if (onHistoryChanged) onHistoryChanged();
    engine.commit();
    rack.repaint();
    roll.repaint();
    playlist.repaint();
    lcd.repaint();
}

juce::Image CreateView::pianoRollSnapshot (int channel, int w, int h)
{
    const auto old = rollPanel.getBounds();
    selectChannel (channel);
    rollPanel.setBounds (0, 0, w, h);
    rollPanel.syncChannels();
    roll.focusNotes();
    auto img = rollPanel.createComponentSnapshot (rollPanel.getLocalBounds(), false, 1.0f);
    rollPanel.setBounds (old);
    return img;
}

void CreateView::selectChannel (int c)
{
    engine.selectedChannel = jlimit (0, engine.getNumInstruments() - 1, c);
    engine.recordTrack = engine.selectedChannel.load();
    rack.repaint();
    roll.repaint();
}

void CreateView::showChannelMenu (int channel)
{
    auto* inst = engine.getInstrument (channel);
    PopupMenu m;
    m.addSectionHeader (channelName (channel));
    m.addItem ("Abrir en el piano roll", [this, channel] { openInPianoRoll (channel); });
    m.addItem ("Piano roll grande (ventana aparte)", [this, channel] { openInPianoRoll (channel, true); });
    m.addSubMenu ("Groove", grooveMenuForChannel (channel));
    m.addItem ("Editar sonido / parametros...", [this, channel] { openChannelEditor (channel); });
    m.addItem ("Ajustes del canal (volumen, paneo, mezcladora" + String (dynamic_cast<SampleChannel*> (inst) != nullptr ? ", muestra, envolvente, eco, arpegiador" : "") + ")...",
               [this, channel] { ToolWindow::show ("Ajustes del canal " + String (channel), new ChannelSettings (engine, *this, channel), this); });
    if (auto* psv = dynamic_cast<ParamInstrument*> (inst))
        m.addItem ("Guardar el sonido como preset propio...", [this, psv] {
            auto* w = new InAppAlert ("Guardar preset", "Nombre del preset:", MessageBoxIconType::NoIcon);
            w->addTextEditor ("name", psv->presetName + " (mio)");
            w->addButton ("Guardar", 1, KeyPress (KeyPress::returnKey));
            w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
            w->enterModalState (true, ModalCallbackFunction::create ([this, psv, w] (int r) {
                if (r == 1 && psv->saveUserPreset (w->getTextEditorContents ("name")).isNotEmpty()) { lcd.flash ("PRESET GUARDADO"); rack.repaint(); }
            }), true);
        });
    m.addItem ("Efectos del canal (VST3 / nativos)...", [this, channel] { if (onOpenChannelFx) onOpenChannelFx (channel); });
    m.addItem ("Cambiar instrumento...", [this, channel] { showInstrumentPicker (channel); });
    m.addItem ("Anadir instrumento en un canal nuevo...", [this] { showInstrumentPicker (-1); });
    if (auto* s = dynamic_cast<SubSynth*> (inst))
    {
        PopupMenu pr;
        for (auto& p : synthPresets())
            pr.addItem (p.name, true, p.name == s->presetName, [this, s, p] { s->setParams (p.p); s->presetName = p.name; rack.repaint(); });
        m.addSubMenu ("Preajuste del sintetizador", pr);
    }
    if (auto* ps = dynamic_cast<ParamInstrument*> (inst))
    {
        m.addItem ("Editar sonido (" + ps->getTypeName() + ")...", [this, channel] { showSynthEditor (channel); });
        PopupMenu pr;
        for (auto& p : ps->allPresets())
            pr.addItem (p.name, true, p.name == ps->presetName, [this, ps, name = p.name] { ps->applyPreset (name); rack.repaint(); });
        m.addSubMenu ("Preajuste", pr);
    }
    if (auto* pi = dynamic_cast<PluginInstrument*> (inst))
    {
        m.addItem ("Abrir editor del VSTi", [pi] { pi->showEditor(); });
        PopupMenu pm;
        PluginPresets::addToMenu (pm, pi->getPlugin(), this, [this] { rack.repaint(); });
        m.addSubMenu ("Presets del VSTi (guardar / cargar)", pm);
    }
    if (auto* sc = dynamic_cast<SampleChannel*> (inst))
    {
        m.addItem ("Cargar muestra en el canal...", [this, sc] {
            if (formats == nullptr) return;
            auto fc = std::make_shared<FileChooser> ("Muestra para el canal", File(), formats->getWildcardForAllFormats());
            fc->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, sc, fc] (const FileChooser& c) {
                const auto f = c.getResult();
                std::unique_ptr<AudioFormatReader> r (f.existsAsFile() ? formats->createReaderFor (f) : nullptr);
                if (r == nullptr) return;
                const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 600.0));
                AudioBuffer<float> b ((int) jlimit (1u, 2u, r->numChannels), len);
                r->read (&b, 0, len, 0, true, true);
                sc->setSample (std::move (b), r->sampleRate, f.getFileNameWithoutExtension(), f.getFullPathName());
                rack.repaint();
                lcd.flash ("MUESTRA: " + f.getFileNameWithoutExtension().toUpperCase());
            });
        });
        m.addItem ("Editar la muestra en la vista de Onda...", sc->getSample() != nullptr, false,
                   [this, channel] { if (onEditChannelInWave) onEditChannelInWave (channel); });
        m.addItem ("Escuchar la muestra", sc->getSample() != nullptr, false, [this, sc] { engine.previewAudio (sc->getSample(), sc->getSampleRate()); });
        m.addItem ("Clonar este loop (separar bombo, caja, charles... en canales)...", sc->getSample() != nullptr, false, [this, sc] {
            if (auto smp = sc->getSample()) cloneAudio (*smp, sc->getSampleRate(), sc->sampleName);
        });
    }
    if (auto* sfx = dynamic_cast<SFXSynth*> (inst))
    {
        // mapa de teclas del SFX Box: cada efecto con su nota; clic = escuchar / usar en modo melodico
        PopupMenu listen, melodic;
        std::map<String, PopupMenu> byCat, byCatM;
        StringArray order;
        const auto& list = sfxRecipes();
        for (int r = 0; r < (int) list.size(); ++r)
        {
            const auto& rc = list[(size_t) r];
            if (! order.contains (rc.category)) order.add (rc.category);
            const int note = SFXSynth::baseNote + r;
            byCat[rc.category].addItem (MidiMessage::getMidiNoteName (note, true, true, 3) + "   " + rc.name, [this, sfx, channel, note] {
                if (sfx->get ("mode") > 0.5f) sfx->set ("mode", 0.0f);
                engine.selectedChannel = channel;
                engine.keyInput (note, 110);
                Timer::callAfterDelay (300, [this, note] { engine.keyInput (note, 0); });
            });
            byCatM[rc.category].addItem (rc.name, true, sfx->get ("mode") > 0.5f && (int) sfx->get ("sound") == r, [this, sfx, r] {
                sfx->set ("mode", 1.0f);
                sfx->set ("sound", (float) r);
                sfx->presetName = "Melodico: " + sfxRecipes()[(size_t) r].name;
                rack.repaint();
            });
        }
        for (auto& c : order) { listen.addSubMenu (c, byCat[c]); melodic.addSubMenu (c, byCatM[c]); }
        m.addSubMenu ("SFX: mapa de teclas (clic = escuchar)", listen);
        m.addSubMenu ("SFX: tocar un efecto en todas las teclas (melodico)", melodic);
        m.addItem ("SFX: modo kit (un efecto por tecla)", true, sfx->get ("mode") < 0.5f, [this, sfx] { sfx->set ("mode", 0.0f); sfx->presetName = "Kit completo"; rack.repaint(); });
    }
    if (auto* dm = dynamic_cast<DrumMachine*> (inst))
    {
        PopupMenu banks;
        for (int b = 0; b < 4; ++b)
            banks.addItem ("Banco " + String::charToString ((juce_wchar) ('A' + b)) + " (pads " + String::charToString ((juce_wchar) ('A' + b)) + "01-16)",
                           [this, id = dm->getTypeId(), preset = dm->presetName, b] { loadKitToPads (id, preset, b); });
        m.addSubMenu ("Cargar este kit en los pads de la MPC", banks);
        const bool routed = engine.padChannel.load() == channel;
        m.addItem ("Tocar esta caja de ritmos con los pads (MPC / MPK)", true, routed, [this, channel, routed] {
            engine.padChannel = routed ? 0 : channel;
            lcd.flash (routed ? String ("PADS: SAMPLER") : "PADS: CANAL " + String (channel));
            rack.repaint();
            pads.repaint();
        });
    }
    m.addItem ("Borrar todas las notas de la pista", [this, channel] {
        engine.ensureTracks();
        engine.currentSequence().tracks[(size_t) channel].notes.clear();
        edited();
    });
    m.showMenuAsync ({});
}

void CreateView::showPadMenu (int pad)
{
    PopupMenu m;
    m.addSectionHeader ("Pad " + padLabel (pad) + " - " + engine.getDrumSampler().getPad (pad).name);
    m.addItem ("Cargar muestra (WAV/AIFF/FLAC/MP3)...", [this, pad] { if (onLoadPadSample) onLoadPadSample (pad); });
    m.addItem ("Ventana del pad (onda, inicio / final, envolvente, filtro, efectos)...", [this, pad] { openPadEditor (pad); });
    m.addItem ("Parametros del pad (afinacion, choke, one shot / note on, sample rate, reverb...)...", [this, pad] { showPadParams (pad); });
    m.addItem ("TRUNCATE (recortar inicio y final)...", engine.getDrumSampler().getPad (pad).original != nullptr, false,
               [this, pad] { ToolWindow::show ("TRUNCATE - pad " + padLabel (pad), new TruncateEditor (engine, *this, pad), this); });
    {
        PopupMenu groups;
        const int cur = engine.getDrumSampler().noteGroup[(size_t) pad].load();
        groups.addItem ("Ninguno", true, cur == 0, [this, pad] { engine.getDrumSampler().noteGroup[(size_t) pad] = 0; rack.repaint(); });
        for (int g2 = 1; g2 <= 8; ++g2)
        {
            String members;
            for (int p = 0; p < 64; ++p)
                if (p != pad && engine.getDrumSampler().noteGroup[(size_t) p].load() == g2) members << padLabel (p) << " ";
            groups.addItem ("Grupo " + String (g2) + (members.isNotEmpty() ? "  (" + members.trim() + ")" : String()), true, cur == g2,
                            [this, pad, g2] { engine.getDrumSampler().noteGroup[(size_t) pad] = g2; rack.repaint(); });
        }
        m.addSubMenu ("Grupo de mute (note group: se mutean juntos)", groups);
        m.addItem (engine.getDrumSampler().padMute[(size_t) pad].load() ? "Desmutear este pad" : "Mutear este pad", [this, pad] {
            const bool mm = engine.togglePadMute (pad);
            const int g2 = engine.getDrumSampler().noteGroup[(size_t) pad].load();
            for (int p = 0; p < 64; ++p)
                if (p == pad || (g2 > 0 && engine.getDrumSampler().noteGroup[(size_t) p].load() == g2)) recordPadMute (p, mm);
            rack.repaint();
            pads.repaint();
        });
    }
    {
        // cambiar SOLO el sonido de este pad por uno de los kits nativos
        PopupMenu swap;
        for (auto* id : { "dm808", "dm909", "dm707" })
        {
            auto inst = createNativeSynth (id);
            auto* dm = dynamic_cast<DrumMachine*> (inst.get());
            if (dm == nullptr) continue;
            PopupMenu machine;
            for (auto& pr : dm->getPresets())
            {
                PopupMenu sounds;
                for (int d = 0; d < (int) DrumMachine::numDrums; ++d)
                    sounds.addItem (DrumMachine::drumName (d), [this, pad, idS = String (id), prS = pr.name, d] {
                        BeatProject::loadSynthPad (engine, pad, "synth:" + idS + "|" + prS + "|" + String (d));
                        engine.getDrumSampler().noteOn (PadSampler::baseNote + pad, 110);
                        rack.repaint(); pads.repaint();
                        lcd.flash (padLabel (pad) + ": " + engine.getDrumSampler().getPad (pad).name.toUpperCase());
                    });
                machine.addSubMenu (pr.name, sounds);
            }
            swap.addSubMenu (String (id).substring (2) + " (caja de ritmos nativa)", machine);
        }
        const auto kits = classicKitNames();
        PopupMenu classic;
        const auto layout = DrumMachine::padLayout();
        for (int k = 0; k < kits.size(); ++k)
        {
            PopupMenu sounds;
            for (int i2 = 0; i2 < 16; ++i2)
                sounds.addItem (DrumMachine::drumName (layout[(size_t) i2]), [this, pad, k, i2] {
                    // se carga el kit en el banco del pad, se toma un sonido y se restauran los demas
                    auto& smp = engine.getDrumSampler();
                    const int bank = (pad / 16) * 16;
                    std::array<Pad, 16> backup;
                    for (int q = 0; q < 16; ++q) backup[(size_t) q] = smp.getPad (bank + q);
                    loadClassicKit (engine, k, bank);
                    auto chosen = smp.getPad (bank + i2);
                    for (int q = 0; q < 16; ++q) smp.setPad (bank + q, backup[(size_t) q]);
                    smp.setPad (pad, chosen);
                    smp.noteOn (PadSampler::baseNote + pad, 110);
                    rack.repaint(); pads.repaint();
                    lcd.flash (padLabel (pad) + ": " + chosen.name.toUpperCase());
                });
            classic.addSubMenu (kits[k], sounds);
        }
        swap.addSubMenu ("Kits clasicos (estilo)", classic);
        {
            PopupMenu latin;
            const auto ln = latinKitNames();
            for (int k = 0; k < ln.size(); ++k)
            {
                PopupMenu sounds;
                const auto sn = latinSoundNames (k);
                for (int i2 = 0; i2 < sn.size(); ++i2)
                    sounds.addItem (sn[i2], [this, pad, k, i2] {
                        loadLatinSound (engine, k, i2, pad);
                        engine.getDrumSampler().noteOn (PadSampler::baseNote + pad, 110);
                        rack.repaint(); pads.repaint();
                        lcd.flash (padLabel (pad) + ": " + engine.getDrumSampler().getPad (pad).name.toUpperCase());
                    });
                latin.addSubMenu (ln[k], sounds);
            }
            swap.addSubMenu ("Kits latinos", latin);
        }
        m.addSubMenu ("Cambiar solo este sonido (kits nativos)", swap);
    }
    m.addSubMenu ("Programa / kit de la MPC", programMenu());
    m.addItem ("Abrir esta muestra en un canal nuevo del rack (Sampler)", engine.getDrumSampler().getPad (pad).original != nullptr, false, [this, pad] {
        const auto p = engine.getDrumSampler().getPad (pad);
        if (p.original == nullptr || engine.getNumInstruments() >= SequencerEngine::maxChannels) return;
        auto sc = std::make_unique<SampleChannel>();
        sc->setSample (AudioBuffer<float> (*p.original), p.originalRate, p.name, (p.sourcePath.startsWith ("synth:") || p.sourcePath.startsWith ("kit:")) ? String() : p.sourcePath);
        const int c = engine.addInstrument (std::move (sc));
        engine.ensureTracks();
        engine.commit();
        selectChannel (c);
        refreshAll();
        revealChannel (c);
        lcd.flash ("CANAL " + String (c) + ": " + p.name.toUpperCase());
    });
    m.addItem ("Anadir instrumento en un canal nuevo...", [this] { showInstrumentPicker (-1); });
    m.addItem ("Clonar este loop (separar bombo, caja, charles... en canales)...", engine.getDrumSampler().getPad (pad).original != nullptr, false, [this, pad] {
        const auto p = engine.getDrumSampler().getPad (pad);
        if (p.original != nullptr) cloneAudio (*p.original, p.originalRate, p.name);
    });
    m.addItem ("Editar en la vista de Onda (todos los efectos de Cool Edit)...", engine.getDrumSampler().getPad (pad).original != nullptr, false,
               [this, pad] { if (onEditPadInWave) onEditPadInWave (pad); });
    m.addItem ("Editar muestra (recortar / normalizar / invertir)...", engine.getDrumSampler().getPad (pad).original != nullptr, false, [this, pad] { editPadSample (pad); });
    m.addItem ("Cortar la muestra de este pad (chop)...", engine.getDrumSampler().getPad (pad).original != nullptr, false, [this, pad] { openChopEditor (pad); });
    m.addSeparator();
    m.addItem ("Auto-chop de un loop a los pads...", [this] { openChopEditor(); });
    m.addItem ("Cargar una carpeta de samples desde este pad...", [this, pad] { loadFolderToPads (pad); });
    m.addItem ("Usar en 16 LEVELS", [this, pad] { engine.sixteenLevelsPad = pad; pads.repaint(); });
    {
        PopupMenu kits;
        for (auto id : { "dm808", "dm909", "dm707" })
        {
            PopupMenu sub;
            auto proto = createNativeSynth (id);
            for (auto& pr : proto->allPresets())
                sub.addItem (pr.name, [this, id = String (id), name = pr.name, pad] { loadKitToPads (id, name, pad / 16); });
            kits.addSubMenu (nativeSynthName (id), sub);
        }
        m.addSubMenu ("Cargar kit de caja de ritmos (808 / 909 / 707) en este banco", kits);
    }
    m.addSeparator();
    m.addItem ("Restaurar el kit por defecto (todos los pads)", [this] { engine.getDrumSampler().loadDefaultKit(); pads.repaint(); rack.repaint(); });
    m.showMenuAsync ({});
}

void CreateView::openChopEditor (int fromPad)
{
    if (formats == nullptr) return;
    auto* ed = new ChopEditor (engine, *this, *formats);
    if (fromPad >= 0)
    {
        const auto p = engine.getDrumSampler().getPad (fromPad);
        if (p.original != nullptr)
            ed->setBuffer (*p.original, p.originalRate, p.name);
    }
    ToolWindow::show ("Auto-chop de loops (estilo MPC)", ed, this);
}

void CreateView::editPadSample (int pad)
{
    const auto p = engine.getDrumSampler().getPad (pad);
    if (p.original == nullptr) return;
    std::vector<ParamSpec> specs {
        ParamSpec::slider ("start", "Inicio", 0, 99, 0, "%", 0, 1),
        ParamSpec::slider ("end", "Final", 1, 100, 100, "%", 0, 1),
        ParamSpec::slider ("fin", "Fundido de entrada", 0, 500, 0, "ms", 50, 0),
        ParamSpec::slider ("fout", "Fundido de salida", 0, 2000, 5, "ms", 100, 0),
        ParamSpec::slider ("gain", "Ganancia", -24, 24, 0, "dB", 0, 1),
        ParamSpec::check ("norm", "Normalizar a 0 dB", false),
        ParamSpec::check ("rev", "Invertir (reverse)", false) };
    ParamDialog::Callbacks cb;
    cb.onApply = [this, pad] (const ParamValues& v) {
        const auto pp = engine.getDrumSampler().getPad (pad);
        if (pp.original == nullptr) return;
        const auto& src = *pp.original;
        const int n = src.getNumSamples();
        const int s0 = (int) (n * v.at ("start") / 100.0), s1 = jmax (s0 + 32, (int) (n * v.at ("end") / 100.0));
        AudioBuffer<float> b (src.getNumChannels(), jmin (n, s1) - s0);
        for (int ch = 0; ch < b.getNumChannels(); ++ch) b.copyFrom (ch, 0, src, ch, s0, b.getNumSamples());
        if (v.at ("rev") > 0.5) b.reverse (0, b.getNumSamples());
        b.applyGain (Decibels::decibelsToGain ((float) v.at ("gain")));
        if (v.at ("norm") > 0.5) { const float m = b.getMagnitude (0, b.getNumSamples()); if (m > 0) b.applyGain (1.0f / m); }
        const int fi = jmin (b.getNumSamples() / 2, (int) (v.at ("fin") * 0.001 * pp.originalRate));
        const int fo = jmin (b.getNumSamples() / 2, (int) (v.at ("fout") * 0.001 * pp.originalRate));
        if (fi > 0) b.applyGainRamp (0, fi, 0.0f, 1.0f);
        if (fo > 0) b.applyGainRamp (b.getNumSamples() - fo, fo, 1.0f, 0.0f);
        engine.getDrumSampler().setPadSample (pad, b, pp.originalRate, pp.name);
        pads.repaint();
        lcd.flash ("MUESTRA EDITADA: " + padLabel (pad));
    };
    ParamDialog::launch (this, "Editar muestra del pad " + padLabel (pad), std::make_unique<ParamDialog> (specs, ParamValues(), cb, nullptr, 0, false));
}

void CreateView::loadFolderToPads (int firstPad)
{
    if (formats == nullptr) return;
    chooser = std::make_unique<FileChooser> ("Carpeta de samples", File(), "*");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this, firstPad] (const FileChooser& fc) {
        const auto dir = fc.getResult();
        if (! dir.isDirectory()) return;
        auto files = dir.findChildFiles (File::findFiles, false, formats->getWildcardForAllFormats());
        files.sort();
        int pad = firstPad;
        for (auto& f : files)
        {
            if (pad >= PadSampler::numPads) break;
            std::unique_ptr<AudioFormatReader> r (formats->createReaderFor (f));
            if (r == nullptr) continue;
            const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 30.0));
            AudioBuffer<float> b ((int) jmin (2u, r->numChannels), len);
            r->read (&b, 0, len, 0, true, b.getNumChannels() > 1);
            engine.getDrumSampler().setPadSample (pad, b, r->sampleRate, f.getFileNameWithoutExtension());
            ++pad;
        }
        pads.repaint();
        rack.repaint();
        lcd.flash (String (pad - firstPad) + " SAMPLES CARGADOS");
    });
}

void CreateView::showPadParams (int pad)
{
    auto& s = engine.getDrumSampler();
    const auto p = s.getPad (pad);
    std::vector<ParamSpec> specs {
        ParamSpec::slider ("tune", "Afinacion", -36, 36, 0, "st", 0, 1, 0.1),
        ParamSpec::slider ("level", "Nivel", 0, 100, 100, "%", 0, 0, 1),
        ParamSpec::slider ("pan", "Paneo", -100, 100, 0, "", 0, 0, 1),
        ParamSpec::slider ("attack", "Ataque", 0, 500, 0, "ms", 50, 0, 1),
        ParamSpec::slider ("decay", "Decaimiento (0 = completo)", 0, 5000, 0, "ms", 500, 0, 1),
        ParamSpec::choice ("mode", "Disparo", { "ONE SHOT", "NOTE ON (mientras se mantiene)" }, 0),
        ParamSpec::choice ("poly", "Voz", { "POLY", "MONO" }, 0),
        ParamSpec::slider ("mute", "Grupo de silencio (0 = no)", 0, 32, 0, "", 0, 0, 1),
        ParamSpec::slider ("vel", "Velocidad -> nivel", 0, 100, 100, "%", 0, 0, 1),
        ParamSpec::slider ("cutoff", "Filtro: corte (3000/moderno)", 50, 20000, 20000, "Hz", 1500, 0, 1),
        ParamSpec::slider ("res", "Filtro: resonancia", 0, 100, 0, "%", 0, 0, 1),
        ParamSpec::slider ("fenv", "Filtro: envolvente", -100, 100, 0, "%", 0, 0, 1),
        ParamSpec::choice ("srate", "Sample rate del pad", { "Del motor", "44,1 kHz", "32 kHz", "26 kHz (SP)", "22 kHz", "16 kHz", "12 kHz", "8 kHz", "6 kHz" }, 0),
        ParamSpec::choice ("bits", "Bits del pad", { "Del motor", "16", "12", "10", "8", "6", "4" }, 0),
        ParamSpec::choice ("rev", "Reproduccion", { "Normal", "Al reves (reverse)" }, 0),
        ParamSpec::slider ("send", "Envio a reverb", 0, 100, 0, "%", 0, 0, 1),
        ParamSpec::slider ("rsize", "Reverb del programa: tamano", 0, 100, 55, "%", 0, 0, 1) };
    static const float srates[] = { 0, 44100, 32000, 26040, 22050, 16000, 12000, 8000, 6000 };
    static const int bitsV[] = { 0, 16, 12, 10, 8, 6, 4 };
    int sri = 0, bi = 0;
    for (int k = 0; k < 9; ++k) if (std::abs (srates[k] - p.sampleRateHz) < 1.0f) sri = k;
    for (int k = 0; k < 7; ++k) if (bitsV[k] == p.bits) bi = k;
    ParamValues init { { "tune", p.tune }, { "level", p.level * 100 }, { "pan", p.pan * 100 }, { "attack", p.attackMs }, { "decay", p.decayMs },
                       { "mode", p.oneShot ? 0 : 1 }, { "poly", p.poly ? 0 : 1 }, { "mute", p.muteGroup }, { "vel", p.velToLevel * 100 },
                       { "cutoff", p.cutoff }, { "res", p.resonance * 100 }, { "fenv", p.filterEnv * 100 },
                       { "srate", sri }, { "bits", bi }, { "rev", p.reverse ? 1 : 0 }, { "send", p.reverbSend * 100 }, { "rsize", s.reverbSize.load() * 100 } };
    auto apply = [this, pad] (const ParamValues& v) {
        auto& sm = engine.getDrumSampler();
        auto q = sm.getPad (pad);
        q.tune = (float) v.at ("tune"); q.level = (float) v.at ("level") / 100.0f; q.pan = (float) v.at ("pan") / 100.0f;
        q.attackMs = (float) v.at ("attack"); q.decayMs = (float) v.at ("decay"); q.oneShot = v.at ("mode") < 0.5;
        q.poly = v.at ("poly") < 0.5; q.muteGroup = (int) v.at ("mute"); q.velToLevel = (float) v.at ("vel") / 100.0f;
        q.cutoff = (float) v.at ("cutoff"); q.resonance = (float) v.at ("res") / 100.0f; q.filterEnv = (float) v.at ("fenv") / 100.0f;
        q.sampleRateHz = srates[jlimit (0, 8, (int) v.at ("srate"))]; q.bits = bitsV[jlimit (0, 6, (int) v.at ("bits"))];
        q.reverse = v.at ("rev") > 0.5; q.reverbSend = (float) v.at ("send") / 100.0f;
        sm.reverbSize = (float) v.at ("rsize") / 100.0f;
        sm.setPad (pad, q);
    };
    ParamDialog::Callbacks cb;
    cb.onApply = apply;
    cb.onChange = [this, apply, pad] (const ParamValues& v) {
        apply (v);  // cambios en vivo: se oyen al tocar el pad
        engine.padInput (pad, 100);
        engine.padInput (pad, 0);
    };
    auto dlg = std::make_unique<ParamDialog> (specs, init, cb, nullptr, 0, false);
    dlg->setPresets ({ { "Bombo con pegada", { { "tune", -1 }, { "decay", 400 }, { "level", 100 } } },
                       { "Caja corta (gated)", { { "decay", 120 }, { "level", 95 } } },
                       { "Charles cerrado (grupo 1)", { { "mute", 1 }, { "decay", 80 } } },
                       { "Charles abierto (grupo 1)", { { "mute", 1 } } },
                       { "Bajo 808 largo (mono)", { { "poly", 1 }, { "mode", 1 }, { "tune", 0 } } },
                       { "Chop vocal (note on)", { { "mode", 1 }, { "attack", 5 } } },
                       { "Filtro lo-fi (3000)", { { "cutoff", 3500 }, { "res", 30 } } },
                       { "Afinado -12 (una octava abajo)", { { "tune", -12 } } },
                       { "Lo-fi 12 bits / 26 kHz", { { "srate", 3 }, { "bits", 2 } } },
                       { "Crujiente 8 bits / 12 kHz", { { "srate", 6 }, { "bits", 4 } } },
                       { "Reverse con reverb", { { "rev", 1 }, { "send", 40 } } },
                       { "Choke: corta al siguiente (mono)", { { "poly", 1 } } } },
                     {});
    ParamDialog::launch (this, "Parametros del pad " + padLabel (pad), std::move (dlg));
}

void CreateView::selectSequence (int i)
{
    const int n = (int) engine.getSequences().size();
    i = jlimit (0, n - 1, i);
    if (i != engine.getCurrentSequence())
    {
        engine.setCurrentSequence (i);
        refreshAll();
    }
    // mantiene visible el boton del patron
    if (i < patternStrip.first) patternStrip.first = i;
    if (i >= patternStrip.first + jmax (1, (patternStrip.getWidth() - 330) / (PatternStrip::btnW + 2)))
        patternStrip.first = i - jmax (1, (patternStrip.getWidth() - 330) / (PatternStrip::btnW + 2)) + 1;
    lcd.flash ("PATRON " + String (i + 1).paddedLeft ('0', 2));
    patternStrip.repaint();
}

void CreateView::newSequence (bool clone)
{
    auto& v = engine.edit();
    if (v.size() >= 99) { lcd.flash ("MAXIMO 99 SECUENCIAS"); return; }
    Sequence s = clone ? engine.currentSequence() : Sequence();
    if (! clone)
    {
        s.bars = engine.currentSequence().bars;
        s.beatsPerBar = engine.currentSequence().beatsPerBar;
    }
    s.name = (clone ? engine.currentSequence().name + " (copia)" : "Secuencia " + String ((int) v.size() + 1).paddedLeft ('0', 2));
    v.push_back (s);
    engine.ensureTracks();
    edited();
    selectSequence ((int) v.size() - 1);
}

void CreateView::setBars (int bars)
{
    engine.currentSequence().bars = jlimit (1, 256, bars);
    edited();
    refreshAll();
    lcd.flash (String (engine.currentSequence().bars) + " COMPASES");
}

void CreateView::recordAutomation (int channel, const String& param, float v)
{
    if (! engine.isRecording() || ! engine.isPlaying())
        return;
    // En modo cancion se graba en la automatizacion de la cancion (Playlist); si no, en la del patron
    const bool songRec = engine.songMode.load();
    auto& lanes = songRec ? engine.editSong().automation : engine.currentSequence().automation;
    const int64 len = jmax ((int64) 1, songRec ? engine.getPlayLength() : engine.currentSequence().lengthTicks());
    const int64 tick = engine.getPosition() % len;
    SeqAutomation* lane = nullptr;
    for (auto& a : lanes)
        if (a.channel == channel && a.param == param) lane = &a;
    if (lane == nullptr)
    {
        lanes.push_back ({ channel, param, {} });
        lane = &lanes.back();
    }
    auto& pts = lane->points;
    // sobrescribe lo grabado desde el ultimo punto de este gesto
    auto key = String (channel) + "/" + param;
    const int64 from = autoLastTick.count (key) > 0 ? autoLastTick[key] : tick;
    if (from <= tick)
        pts.erase (std::remove_if (pts.begin(), pts.end(), [&] (const std::pair<int64, float>& p) { return p.first > from && p.first <= tick; }), pts.end());
    auto it = std::lower_bound (pts.begin(), pts.end(), tick, [] (const std::pair<int64, float>& p, int64 t) { return p.first < t; });
    if (it != pts.end() && it->first == tick) it->second = v;
    else pts.insert (it, { tick, v });
    autoLastTick[key] = tick;
    autoDirty = true;
}

void CreateView::recordPadMute (int pad, bool muted)
{
    if (! engine.isRecording() || ! engine.isPlaying())
        return;
    recordPadMuteAt (pad, muted, engine.getPosition());
}

void CreateView::recordPadMuteAt (int pad, bool muted, int64 atTick)
{
    const bool songRec = engine.songMode.load();
    auto& lanes = songRec ? engine.editSong().automation : engine.currentSequence().automation;
    const int64 len = jmax ((int64) 1, songRec ? engine.getPlayLength() : engine.currentSequence().lengthTicks());
    const int64 tick = jmax ((int64) 0, atTick) % len;
    const String param = "mute:" + String (pad);
    SeqAutomation* lane = nullptr;
    for (auto& a : lanes)
        if (a.channel == 0 && a.param == param) lane = &a;
    if (lane == nullptr)
    {
        // el pad empieza sonando al principio de la secuencia
        lanes.push_back ({ 0, param, { { 0, 0.0f } } });
        lane = &lanes.back();
    }
    auto& pts = lane->points;
    // escalon: el estado anterior hasta justo antes y el nuevo desde este tick (sin rampa)
    auto put = [&pts] (int64 t, float v) {
        auto it = std::lower_bound (pts.begin(), pts.end(), t, [] (const std::pair<int64, float>& p, int64 x) { return p.first < x; });
        if (it != pts.end() && it->first == t) it->second = v;
        else pts.insert (it, { t, v });
    };
    if (tick > 0) put (tick - 1, lane->valueAt (tick - 1) > 0.5f ? 1.0f : 0.0f);
    put (tick, muted ? 1.0f : 0.0f);
    autoDirty = true;
}

void CreateView::scrollRack (int px)
{
    const int maxScroll = jmax (0, rack.getIdealHeight() - rack.getHeight());
    rack.scroll = jlimit (0, maxScroll, rack.scroll + px);
    rackScroll.setCurrentRangeStart (rack.scroll, dontSendNotification);
    rack.repaint();
}

void CreateView::revealChannel (int channel)
{
    const int y = rack.rowYOfChannel (channel);
    if (y < rack.scroll || y > rack.scroll + rack.getHeight() - 60)
        scrollRack (y - rack.getHeight() / 2 - rack.scroll);
}

Component* CreateView::createInstrumentPanel (int channel)
{
    auto* inst = engine.getInstrument (channel);
    auto record = [this, channel] (int index, float norm) {
        if (auto* ps = dynamic_cast<ParamInstrument*> (engine.getInstrument (channel)))
            recordAutomation (channel, "p:" + ps->getParamInfo()[(size_t) index].id, norm);
    };
    if (dynamic_cast<FM6Synth*> (inst) != nullptr)
    {
        auto* fe = new FM6Editor (engine, channel);
        fe->onChanged = [this] { rack.repaint(); };
        fe->onParamMoved = record;
        return fe;
    }
    if (dynamic_cast<PolyMemorySynth*> (inst) != nullptr)
    {
        auto* pe = new PolyMemoryEditor (engine, channel);
        pe->onChanged = [this] { rack.repaint(); };
        pe->onParamMoved = record;
        return pe;
    }
    if (dynamic_cast<ThunderDrum*> (inst) != nullptr)
    {
        auto* te = new ThunderEditor (engine, channel);
        te->onChanged = [this] { rack.repaint(); };
        te->onParamMoved = record;
        return te;
    }
    if (dynamic_cast<ParamInstrument*> (inst) != nullptr)
    {
        auto* ed = new SynthEditor (engine, channel);
        ed->onChanged = [this] { rack.repaint(); };
        ed->onParamMoved = record;
        return ed;
    }
    if (auto* sub = dynamic_cast<SubSynth*> (inst))
    {
        auto* ed = SynthEditor::forSubSynth (engine, channel, *sub);
        ed->onChanged = [this] { rack.repaint(); };
        return ed;
    }
    if (auto* pi = dynamic_cast<PluginInstrument*> (inst))
    {
        // VSTi: su interfaz va en la ventana propia del plugin; aqui un acceso directo
        struct VstPage : public Component
        {
            VstPage (PluginInstrument& p) : plugin (p)
            {
                addAndMakeVisible (open);
                open.onClick = [this] { plugin.showEditor(); };
                setSize (640, 300);
            }
            void paint (Graphics& g) override
            {
                g.setColour (Colours::white.withAlpha (0.85f));
                g.setFont (Font (FontOptions (16.0f, Font::bold)));
                g.drawText (plugin.getPlugin().getName(), getLocalBounds().reduced (20).removeFromTop (30), Justification::centredLeft);
                g.setFont (Font (FontOptions (13.0f)));
                g.setColour (Colours::white.withAlpha (0.6f));
                g.drawText (plugin.getPlugin().getPluginDescription().manufacturerName + "  -  VST3", getLocalBounds().reduced (20).withTrimmedTop (30).removeFromTop (22), Justification::centredLeft);
            }
            void resized() override { open.setBounds (20, 90, 260, 34); }
            PluginInstrument& plugin;
            TextButton open { "MOSTRAR LA INTERFAZ DEL PLUGIN" };
        };
        return new VstPage (*pi);
    }
    return nullptr;
}

void CreateView::showSynthEditor (int channel)
{
    openChannelEditor (channel);
}

int CreateView::ensureMelodicChannel()
{
    int c = engine.selectedChannel.load();
    if (c > 0) return c;
    for (int i = 1; i < engine.getNumInstruments(); ++i)
        return i;
    auto s = std::make_unique<SubSynth>();
    auto pr = synthPresets()[6]; // Pluck
    s->setParams (pr.p);
    s->presetName = pr.name;
    c = engine.addInstrument (std::move (s));
    engine.commit();
    return c;
}

void CreateView::putNotes (int channel, std::vector<Note> notes, bool replace)
{
    engine.ensureTracks();
    auto& sq = engine.currentSequence();
    auto& t = sq.tracks[(size_t) jlimit (0, (int) sq.tracks.size() - 1, channel)];
    if (replace) t.notes.clear();
    for (auto& n : notes)
        if (n.tick < sq.lengthTicks())
        {
            n.id = engine.nextNoteId();
            t.notes.push_back (n);
        }
    t.sort();
    selectChannel (channel);
    edited();
    refreshAll();
    roll.focusNotes();
}

void CreateView::showMelodyGenerator()
{
    StringArray roots = noteNames(), scs, bars { "1", "2", "4", "8" };
    for (auto& s : scales()) scs.add (s.name);
    std::vector<ParamSpec> specs {
        ParamSpec::choice ("style", "Estilo", melodyStyles(), 0),
        ParamSpec::choice ("root", "Tonica", roots, engine.scaleRoot.load()),
        ParamSpec::choice ("scale", "Escala", scs, engine.scaleIndex.load()),
        ParamSpec::slider ("octave", "Octava", 1, 7, 4, "", 0, 0, 1),
        ParamSpec::choice ("bars", "Compases", bars, 1),
        ParamSpec::slider ("density", "Densidad", 0, 100, 60, "%", 0, 0, 1),
        ParamSpec::slider ("range", "Amplitud melodica", 0, 100, 50, "%", 0, 0, 1),
        ParamSpec::slider ("seed", "Variacion (semilla)", 1, 999, 1, "", 0, 0, 1),
        ParamSpec::check ("replace", "Reemplazar las notas de la pista", true) };
    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        MelodyParams p;
        p.style = (int) v.at ("style");
        p.root = (int) v.at ("root");
        p.scale = (int) v.at ("scale");
        p.octave = (int) v.at ("octave");
        p.bars = jmin (engine.currentSequence().bars, (int) std::pow (2, (int) v.at ("bars")));
        p.density = (float) v.at ("density") / 100.0f;
        p.range = (float) v.at ("range") / 100.0f;
        p.seed = (int) v.at ("seed");
        putNotes (ensureMelodicChannel(), generateMelody (p, engine.currentSequence().beatsPerBar), v.at ("replace") > 0.5);
    };
    addLivePreview (cb);
    auto dlg = std::make_unique<ParamDialog> (specs, ParamValues(), cb, nullptr, 0, true);
    dlg->setAutoPreview (true);
    auto P = [] (int style, int root, int scale, int oct, double dens, double rng) {
        return ParamValues { { "style", style }, { "root", root }, { "scale", scale }, { "octave", oct }, { "bars", 1 },
                             { "density", dens }, { "range", rng }, { "seed", 1 }, { "replace", 1 } };
    };
    dlg->setPresets ({ { "Pop en Do mayor", P (0, 0, 1, 5, 60, 50) },
                       { "Trap oscuro en La menor (808)", P (4, 9, 2, 3, 70, 30) },
                       { "Reggaeton en Re menor", P (5, 2, 2, 4, 80, 40) },
                       { "Lo-fi en Fa mayor (dorica)", P (6, 5, 8, 4, 55, 60) },
                       { "Trance en Mi menor", P (7, 4, 2, 4, 90, 50) },
                       { "House en Sol menor", P (3, 7, 2, 3, 80, 30) },
                       { "Arpegio en Si menor armonica", P (1, 11, 3, 4, 90, 50) },
                       { "Acordes I-V-vi-IV en Sol", P (8, 7, 1, 4, 50, 50) },
                       { "Blues en Mi", P (0, 4, 7, 4, 65, 70) } },
                     {});
    ParamDialog::launch (this, "Generador de melodias", std::move (dlg));
}

void CreateView::addLivePreview (ParamDialog::Callbacks& cb)
{
    // Escucha en tiempo real: el resultado se escribe en el patron y suena en bucle mientras se
    // cambian los parametros; "Detener" o cerrar sin aplicar devuelve el patron como estaba.
    auto apply = cb.onApply;
    auto snap = std::make_shared<std::optional<Snapshot>>();
    auto wasPlaying = std::make_shared<bool> (false);
    cb.onPreviewStart = [this, apply, snap, wasPlaying] (const ParamValues& v) {
        if (! snap->has_value()) *snap = capture();
        *wasPlaying = engine.isPlaying();
        restore (**snap);
        apply (v);
        if (! engine.isPlaying() && onPlay) onPlay();
    };
    cb.onPreviewUpdate = [this, apply, snap] (const ParamValues& v) {
        if (! snap->has_value()) *snap = capture();
        restore (**snap);
        apply (v);
    };
    cb.onPreviewStop = [this, snap, wasPlaying] {
        if (snap->has_value()) { restore (**snap); snap->reset(); }
        if (! *wasPlaying && onStop) onStop();
    };
    cb.onApply = [this, apply, snap] (const ParamValues& v) {
        if (snap->has_value()) { restore (**snap); snap->reset(); }
        apply (v);
    };
}

void CreateView::showChordGenerator()
{
    StringArray roots = noteNames(), scs, progs, bars { "1", "2", "4", "8", "16" };
    for (auto& sc : scales()) scs.add (sc.name);
    for (auto& pr : progressions()) progs.add (pr.name);
    std::vector<ParamSpec> specs {
        ParamSpec::choice ("prog", "Progresion", progs, 0),
        ParamSpec::choice ("root", "Tonica", roots, engine.scaleRoot.load()),
        ParamSpec::choice ("scale", "Escala", scs, jmax (1, engine.scaleIndex.load())),
        ParamSpec::choice ("ext", "Tipo de acorde", { "Triadas", "Septimas", "Novenas", "Sus4", "Quintas (power)" }, 0),
        ParamSpec::choice ("voicing", "Disposicion", voicingNames(), 0),
        ParamSpec::choice ("rhythm", "Ritmo", chordRhythmNames(), 0),
        ParamSpec::choice ("bars", "Compases", bars, 2),
        ParamSpec::slider ("cpb", "Acordes por compas", 1, 4, 1, "", 0, 0, 1),
        ParamSpec::slider ("octave", "Octava", 2, 6, 4, "", 0, 0, 1),
        ParamSpec::slider ("vel", "Velocidad", 1, 127, 96, "", 0, 0, 1),
        ParamSpec::check ("lead", "Conduccion de voces (inversiones suaves)", true),
        ParamSpec::check ("bass", "Anadir bajo (tonica abajo)", false),
        ParamSpec::check ("replace", "Reemplazar las notas de la pista", true) };
    ParamDialog::Callbacks cb;
    cb.onApply = [this] (const ParamValues& v) {
        ChordGenParams p;
        p.progression = (int) v.at ("prog");
        p.root = (int) v.at ("root");
        p.scale = (int) v.at ("scale");
        p.extension = (int) v.at ("ext");
        p.voicing = (int) v.at ("voicing");
        p.rhythm = (int) v.at ("rhythm");
        p.bars = jmin (engine.currentSequence().bars, (int) std::pow (2, (int) v.at ("bars")));
        p.chordsPerBar = (int) v.at ("cpb");
        p.octave = (int) v.at ("octave");
        p.velocity = (int) v.at ("vel");
        p.voiceLeading = v.at ("lead") > 0.5;
        p.addBass = v.at ("bass") > 0.5;
        // la escala del corrector sigue a la del generador
        rootBox.setSelectedItemIndex (p.root);
        scaleBox.setSelectedItemIndex (p.scale);
        putNotes (ensureMelodicChannel(), generateChords (p, engine.currentSequence().beatsPerBar), v.at ("replace") > 0.5);
    };
    addLivePreview (cb);
    auto dlg = std::make_unique<ParamDialog> (specs, ParamValues(), cb, nullptr, 0, true);
    dlg->setAutoPreview (true);
    auto P = [] (int prog, int root, int scale, int ext, int voicing, int rhythm, int cpb = 1, bool bass = false) {
        return ParamValues { { "prog", prog }, { "root", root }, { "scale", scale }, { "ext", ext }, { "voicing", voicing },
                             { "rhythm", rhythm }, { "bars", 2 }, { "cpb", cpb }, { "octave", 4 }, { "vel", 96 },
                             { "lead", 1 }, { "bass", bass ? 1 : 0 }, { "replace", 1 } };
    };
    dlg->setPresets ({ { "Pop I-V-vi-IV en Do", P (0, 0, 1, 0, 0, 4) },
                       { "Balada emotiva vi-IV-I-V en Sol (septimas)", P (1, 7, 1, 1, 1, 0) },
                       { "Reggaeton i-VI-III-VII en La menor (dembow)", P (8, 9, 2, 0, 0, 5, 1, true) },
                       { "Trap oscuro i-VI-III-VII en Fa menor", P (8, 5, 2, 1, 3, 0) },
                       { "Jazz ii-V-I en Si bemol (novenas)", P (3, 10, 1, 2, 2, 6) },
                       { "Salsa I-IV-V-IV en Do (montuno)", P (5, 0, 1, 0, 0, 9, 2) },
                       { "Bachata i-VI-iv-v en Mi menor (arpegio)", P (12, 4, 2, 0, 0, 8) },
                       { "House off-beat en Re menor", P (13, 2, 2, 1, 0, 7) },
                       { "Blues 12 compases en La (septimas)", P (7, 9, 1, 1, 0, 6) },
                       { "Flamenco: cadencia andaluza en Mi", P (10, 4, 2, 0, 0, 3) },
                       { "Lo-fi i-iv en Do menor (novenas)", P (13, 0, 2, 2, 3, 0) } },
                     {});
    ParamDialog::launch (this, "Generador de acordes MIDI", std::move (dlg));
}

void CreateView::importMidi()
{
    chooser = std::make_unique<FileChooser> ("Importar MIDI a la secuencia", File(), "*.mid;*.midi");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        FileInputStream in (f);
        MidiFile mf;
        if (! mf.readFrom (in) || mf.getTimeFormat() <= 0)
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Importar MIDI", "Archivo MIDI no valido o con tiempo SMPTE.", {}, this);
            return;
        }
        const double scale = (double) PPQ / mf.getTimeFormat(); // convertir a 96 PPQ
        std::vector<Note> drums, mel;
        for (int t = 0; t < mf.getNumTracks(); ++t)
        {
            MidiMessageSequence sq (*mf.getTrack (t));
            sq.updateMatchedPairs();
            for (auto* ev : sq)
                if (ev->message.isNoteOn())
                {
                    Note n;
                    n.tick = (int64) std::llround (ev->message.getTimeStamp() * scale);
                    n.length = ev->noteOffObject != nullptr ? jmax (1, (int) std::llround ((ev->noteOffObject->message.getTimeStamp() - ev->message.getTimeStamp()) * scale)) : 24;
                    n.note = ev->message.getNoteNumber();
                    n.velocity = ev->message.getVelocity();
                    (ev->message.getChannel() == 10 ? drums : mel).push_back (n);
                }
        }
        if (! drums.empty()) putNotes (0, drums, true);
        if (! mel.empty()) putNotes (ensureMelodicChannel(), mel, true);
    });
}

void CreateView::timerCallback()
{
    if (rollPanel.isShowing()) rollPanel.syncChannels();
    lcd.repaint();
    patternStrip.syncTiming();
    rack.tickMeters();
    {
        // golpe en el controlador: la pantalla dice que sonido es y los pads marcan el pad
        const int hits = engine.liveHitCount.load();
        if (hits != lastLiveHits)
        {
            lastLiveHits = hits;
            const int hp = engine.liveHitPad.load(), hc = engine.liveHitChannel.load();
            const String what = hc == 0 && hp >= 0 ? "PAD " + padLabel (hp) + "  " + engine.getDrumSampler().getPad (hp).name
                                                   : (hc > 0 ? "CANAL " + String (hc) + "  " + channelName (hc) : String());
            if (what.isNotEmpty() && what != lastLiveWhat) { lcd.flash (what); lastLiveWhat = what; }
            pads.repaint();
        }
    }
    {
        // mutes de pads hechos con PAD MUTE durante la grabacion: se escriben en la secuencia
        SequencerEngine::MuteEvent me;
        bool any = false;
        while (engine.popMuteEvent (me)) { recordPadMuteAt (me.pad, me.muted, me.tick); any = true; }
        if (any) { rack.repaint(); pads.repaint(); }
    }
    if (! masterFader.isMouseButtonDown() && std::abs (masterFader.getValue() - engine.masterLevel.load()) > 0.001)
        masterFader.setValue (engine.masterLevel.load(), dontSendNotification);
    // la automatizacion del fader NOTE VARIATION mueve el fader (y aplica decay/attack/filtro al pad)
    if (! noteVar.isMouseButtonDown() && std::abs (noteVar.getValue() - engine.noteVar.load()) > 0.002)
        noteVar.setValue (engine.noteVar.load(), sendNotificationSync);
    // Al terminar una grabacion, lo grabado se vuelve un paso de deshacer
    const bool rec = engine.isRecording();
    if (autoDirty)
    {
        autoDirty = false;
        engine.commit();
        roll.repaint();
        playlist.repaint();
    }
    if (! rec) autoLastTick.clear();
    if (wasRecording && ! rec && ! lastState.seqs.empty())
    {
        undoStack.push_back (lastState);
        redoStack.clear();
        lastState = capture();
        if (onHistoryChanged) onHistoryChanged();
    }
    wasRecording = rec;
    if (engine.isPlaying())
    {
        rack.repaint();
        roll.repaint();
        playlist.repaint();
    }
    playBtn.setToggleState (engine.isPlaying() && ! engine.isRecording(), dontSendNotification);
    recBtn.setToggleState (engine.isRecording(), dontSendNotification);
    repeatBtn.setToggleState (engine.noteRepeat.load(), dontSendNotification);
    applyKnobs();
}

void CreateView::changeListenerCallback (ChangeBroadcaster*)
{
    rack.repaint();
    roll.repaint();
    pads.repaint();
}

void CreateView::applyKnobs()
{
    const auto c = engine.knobChanges.load();
    if (c == lastKnobChanges) return;
    lastKnobChanges = c;
    // Mandos (K1-K8, como los Q-Link): pad seleccionado y parametros globales
    const int pad = engine.sixteenLevelsPad.load();
    auto& sampler = engine.getDrumSampler();
    auto p = sampler.getPad (pad);
    auto k = [this] (int i) { return engine.knobValues[(size_t) i].load() / 127.0f; };
    p.level = k (0);
    p.pan = k (1) * 2.0f - 1.0f;
    p.tune = std::round ((k (2) - 0.5f) * 48.0f);
    p.cutoff = 200.0f * std::pow (100.0f, k (3));
    sampler.setPad (pad, p);
    swing.setValue (50 + std::round (k (4) * 25.0f));
    repeatBox.setSelectedItemIndex (jlimit (0, 7, (int) (k (5) * 8.0f)));
    tempo.setValue (std::round ((60.0 + k (6) * 120.0) * 10.0) / 10.0);
    engine.masterLevel = k (7);
}

int CreateView::keyToPad (int keyCode)
{
    // Disposicion 4x4 como los pads: fila inferior Z X C V = pads 1-4
    static const char* layout = "ZXCVASDFQWER1234";
    for (int i = 0; i < 16; ++i)
        if (CharacterFunctions::toUpperCase ((juce_wchar) keyCode) == (juce_wchar) layout[i])
            return i;
    return -1;
}

bool CreateView::keyPressed (const KeyPress& k)
{
    if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown())
        return false;
    return keyToPad (k.getKeyCode()) >= 0;
}

bool CreateView::keyStateChanged (bool)
{
    bool handled = false;
    static const char* layout = "ZXCVASDFQWER1234";
    for (int i = 0; i < 16; ++i)
    {
        const bool down = KeyPress::isKeyCurrentlyDown (layout[i]) || KeyPress::isKeyCurrentlyDown (CharacterFunctions::toLowerCase ((juce_wchar) layout[i]));
        const int pad = engine.padBank.load() * 16 + i;
        if (down && ! kbdHeld.count (i))
        {
            kbdHeld.insert (i);
            if (engine.sixteenLevels.load() == 0) engine.sixteenLevelsPad = pad;
            engine.padInput (pad, ModifierKeys::getCurrentModifiers().isShiftDown() ? 127 : 100);
            handled = true;
        }
        else if (! down && kbdHeld.count (i))
        {
            kbdHeld.erase (i);
            engine.padInput (pad, 0);
            handled = true;
        }
    }
    return handled;
}

void CreateView::setSwing (int v) { swing.setValue (v); }
void CreateView::setGrid (int index) { tcBox.setSelectedItemIndex (index); }

void CreateView::paint (Graphics& g)
{
    g.fillAll (theme::background);
    for (auto& [r, title] : groups) theme::drawGroup (g, r, title);
    if (! padPanel.isEmpty())
    {
        g.setColour (theme::panel); g.fillRoundedRectangle (padPanel.toFloat(), 8.0f);
        {
            Path clip; clip.addRoundedRectangle (padPanel.toFloat(), 8.0f);
            Graphics::ScopedSaveState ss (g); g.reduceClipRegion (clip);
            theme::drawPanelTop (g, padPanel.withHeight (34));
        }
        g.setColour (theme::text); g.setFont (theme::uiFont (13.0f, true).withExtraKerningFactor (0.06f));
        g.drawText ("PADS", padPanel.withHeight (34).reduced (10, 0), Justification::centredLeft);
        g.setColour (theme::bevelLight.withAlpha (0.8f)); g.drawRoundedRectangle (padPanel.toFloat().reduced (0.5f), 8.0f, 1.0f);
    }
}

void CreateView::resized()
{
    groups.clear();
    auto r = getLocalBounds().reduced (4);
    // reparte el ancho de la fila entre sus controles (con el ancho ideal de cada uno, encoge o crece un poco)
    auto flow = [] (Rectangle<int> row, std::initializer_list<std::pair<Component*, int>> items, float maxGrow = 1.35f) {
        int total = 0;
        for (auto& [c, w] : items) total += w;
        const int gaps = 4 * ((int) items.size() - 1);
        const float k = jmin (maxGrow, (float) (row.getWidth() - gaps) / (float) jmax (1, total));
        for (auto& [c, w] : items) { c->setBounds (row.removeFromLeft (jmax (4, (int) ((float) w * k)))); row.removeFromLeft (4); }
    };
    auto group = [this] (Rectangle<int> a, const char* title) { groups.push_back ({ a, title }); return a.withTrimmedTop (16).reduced (8, 0).withTrimmedBottom (6); };

    // ---- arriba: pantalla, transporte, tiempo, patron y motor (este se puede esconder)
    auto top = r.removeFromTop (116);
    lcd.setBounds (top.removeFromLeft (jlimit (300, 440, top.getWidth() * 27 / 100)));
    top.removeFromLeft (6);
    if (engineHidden) { showEngineTab.setBounds (top.removeFromRight (26)); top.removeFromRight (6); }
    showEngineTab.setVisible (engineHidden);
    hideEngineBtn.setVisible (! engineHidden);
    for (Component* c : { (Component*) &songBtn, (Component*) &seqBox, (Component*) &newSeqBtn, (Component*) &barsBox, (Component*) &engineBox, (Component*) &colourSlider, (Component*) &mapBox, (Component*) &velBox })
        c->setVisible (! engineHidden);
    const int tw = top.getWidth();
    auto gT = top.removeFromLeft (engineHidden ? tw / 2 : tw * 38 / 100);
    top.removeFromLeft (6);
    auto gQ = engineHidden ? top : top.removeFromLeft (tw * 35 / 100);
    auto third = [] (Rectangle<int> a, int i) { const int h = a.getHeight() / 3; return a.withHeight (h).translated (0, i * h).reduced (0, 2); };
    {
        const auto a = group (gT, "TRANSPORTE");
        flow (third (a, 0), { { &playStartBtn, 88 }, { &playBtn, 58 }, { &stopBtn, 54 }, { &recBtn, 48 }, { &overdubBtn, 74 }, { &eraseBtn, 56 } });
        flow (third (a, 1), { { &metroBtn, 92 }, { &metroVol, 26 }, { &metroRecBtn, 74 }, { &loopBtn, 56 }, { &countInBox, 118 } });
        flow (third (a, 2), { { &tempoLbl, 30 }, { &tempo, 130 }, { &tapBtn, 70 } });
        const auto b = group (gQ, "TIEMPO Y REPETICION");
        flow (third (b, 0), { { &tcBox, 66 }, { &swingLbl, 40 }, { &swing, 126 }, { &strengthLbl, 46 }, { &strength, 126 } });
        flow (third (b, 1), { { &shuffleBtn, 90 }, { &quantizeBtn, 130 } });
        flow (third (b, 2), { { &repeatBtn, 104 }, { &latchBtn, 52 }, { &followBtn, 42 }, { &repeatBox, 70 }, { &levelsBox, 120 } });
    }
    if (! engineHidden)
    {
        top.removeFromLeft (6);
        const auto a = group (top, "PATRON Y MOTOR");
        hideEngineBtn.setBounds (top.getRight() - 76, top.getY() + 2, 70, 15);
        flow (third (a, 0), { { &songBtn, 46 }, { &seqBox, 118 }, { &newSeqBtn, 24 }, { &barsBox, 84 } });
        flow (third (a, 1), { { &engineBox, 180 }, { &colourSlider, 92 } });
        flow (third (a, 2), { { &mapBox, 160 }, { &velBox, 112 } });
    }

    r.removeFromTop (6);
    if (dockedBrowser != nullptr && dockedBrowser->isVisible())
    {
        dockedBrowser->setBounds (r.removeFromLeft (jlimit (230, 280, r.getWidth() / 6)));
        r.removeFromLeft (6);
    }
    const bool wide = r.getWidth() >= 1500;   // en pantallas anchas los pads ocupan todo el alto, como en el diseno
    Rectangle<int> right;
    auto takeRight = [&] { right = r.removeFromRight (jlimit (300, 380, r.getWidth() / 4)); r.removeFromRight (6); };
    if (wide) takeRight();
    auto bottom = r.removeFromBottom (bottomOpen ? jmax (250, r.getHeight() * 46 / 100) : 78);
    {
        // ---- arpegio, escala, ideas y octava
        auto tools = bottom.removeFromTop (46);
        const int w = tools.getWidth() - 18;
        auto part = [&] (int pct, const char* title) { auto a = tools.removeFromLeft (w * pct / 100); tools.removeFromLeft (6); return group (a, title).withTrimmedBottom (-2); };
        flow (part (31, "ARPEGIO"), { { &arpBtn, 42 }, { &arpLatchBtn, 50 }, { &arpModeBox, 72 }, { &arpOctBox, 60 }, { &arpDivBox, 62 }, { &arpGate, 96 } });
        flow (part (26, "ESCALA"), { { &scaleBtn, 58 }, { &rootBox, 54 }, { &scaleBox, 80 }, { &fixScaleBtn, 62 }, { &chordFixBtn, 104 } });
        flow (part (24, "IDEAS Y MEZCLA"), { { &generateBtn, 78 }, { &cloneMenuBtn, 68 }, { &grooveBtn, 78 }, { &mixerBtn, 62 } });
        flow (group (tools, "OCTAVA").withTrimmedBottom (-2), { { &octDownBtn, 46 }, { &octLbl, 52 }, { &octUpBtn, 46 }, { &trDownBtn, 46 }, { &trUpBtn, 46 } });
    }
    bottom.removeFromTop (5);
    {
        auto tabs = bottom.removeFromTop (26);
        for (auto& [b, w] : std::initializer_list<std::pair<Component*, int>> { { &rollTab, 116 }, { &playlistTab, 166 }, { &windowsBtn, 96 }, { &browserBtn, 86 } })
        {
            b->setBounds (tabs.removeFromLeft (w));
            tabs.removeFromLeft (6);
        }
    }
    bottom.removeFromTop (5);
    // deshacer / rehacer estan en la barra del estudio (sirven para la sala activa)
    undoBtn.setVisible (false);
    redoBtn.setVisible (false);
    bottomArea = bottom;
    if (! bottomOpen) { rollTab.setToggleState (false, dontSendNotification); playlistTab.setToggleState (false, dontSendNotification); }
    if (! isDetached (1)) { rollPanel.setBounds (bottom); if (! bottomOpen) rollPanel.setVisible (false); }
    if (! isDetached (2)) { playlist.setBounds (bottom); if (! bottomOpen) playlist.setVisible (false); }
    r.removeFromBottom (6);
    if (! wide) takeRight();

    // ---- pads
    padPanel = right;
    {
        auto bank = right.removeFromTop (34).reduced (8, 5).withTrimmedLeft (52);
        const int bw = bank.getWidth() / 4;
        for (auto& b : bankBtns) b.setBounds (bank.removeFromLeft (bw).reduced (2, 0));
    }
    right = right.reduced (6, 5);
    flow (right.removeFromBottom (24), { { &padMuteBtn, 70 }, { &projectBtn, 70 }, { &addChannelBtn, 62 }, { &chopBtn, 52 }, { &renderBtn, 82 } }, 2.0f);
    right.removeFromBottom (4);
    flow (right.removeFromBottom (24), { { &programsBtn, 90 }, { &kitBuilderBtn, 84 }, { &sampleRecBtn, 84 } }, 3.0f);
    right.removeFromBottom (5);
    {
        // volumen general (MASTER) y fader NOTE VARIATION con su boton APLICAR
        auto mf = right.removeFromRight (42);
        masterLabel.setBounds (mf.removeFromBottom (18));
        masterFader.setBounds (mf.reduced (0, 8));
        auto nv = right.removeFromRight (54);
        noteVarModeBtn.setBounds (nv.removeFromTop (20).reduced (2, 0));
        noteVarApplyBtn.setBounds (nv.removeFromBottom (20).reduced (1, 0));
        noteVarLabel.setBounds (nv.removeFromBottom (15));
        noteVar.setBounds (nv.reduced (0, 6));
    }
    pads.setBounds (right.withTrimmedRight (2));

    // ---- rack
    patternStrip.setBounds (r.removeFromTop (36));
    rackScroll.setBounds (r.removeFromRight (12));
    if (! isDetached (0)) rack.setBounds (r);
    rackScroll.setRangeLimits (0, jmax (rack.getIdealHeight(), r.getHeight()));
    rackScroll.setCurrentRange (rack.scroll, r.getHeight());
}

void CreateView::selectCurrentMap()
{
    const auto cur = engine.getControllerMap().name;
    auto ps = ControllerMap::presets();
    for (size_t i = 0; i < ps.size(); ++i)
        if (ps[i].name == cur) { mapBox.setSelectedId ((int) i + 1, dontSendNotification); return; }
    customMap = engine.getControllerMap();
    mapBox.setSelectedId (100, dontSendNotification);
}

// ============================================================================
// Modo cancion y canales del rack
// ============================================================================
void CreateView::syncModeToView()
{
    // espacio / transporte principal: toca lo que se ve (Playlist = cancion, si no = patron)
    const bool song = playlist.isVisible() && engine.getSong().lengthTicks() > 0;
    if (song != engine.songMode.load()) setSongMode (song);
}

bool CreateView::isLooping() const { return engine.songMode.load() ? engine.getSong().loop : engine.getSequences()[(size_t) engine.getCurrentSequence()].loop; }

void CreateView::setLooping (bool on)
{
    if (engine.songMode.load()) engine.editSong().loop = on;
    else engine.currentSequence().loop = on;
    loopBtn.setToggleState (on, dontSendNotification);
    lcd.flash (engine.songMode.load() ? (on ? "BUCLE DE LA CANCION" : "LA CANCION PARA AL FINAL") : (on ? "BUCLE DEL PATRON" : "EL PATRON SUENA UNA VEZ"));
    edited();
    playlist.repaint();
}

void CreateView::setSongMode (bool song)
{
    engine.songMode = song;
    songBtn.setToggleState (song, dontSendNotification);
    songBtn.setButtonText (song ? "SONG" : "PAT");
    if (song && ! playlist.isVisible()) playlistTab.triggerClick();
    playlist.syncSongButton();
    loopBtn.setToggleState (isLooping(), dontSendNotification);
    engine.commit();
    lcd.repaint();
    playlist.repaint();
}

String CreateView::channelName (int channel) const
{
    if (channel == 0) return "Bateria (pads)";
    auto* inst = engine.getInstrument (channel);
    if (inst == nullptr) return "Canal " + String (channel);
    String name = inst->getTypeName();
    if (auto* sub = dynamic_cast<SubSynth*> (inst)) name = "Sinte: " + sub->presetName;
    else if (auto* sc = dynamic_cast<SampleChannel*> (inst)) name = sc->sampleName.isNotEmpty() ? sc->sampleName : String ("Sampler (vacio)");
    else if (auto* ps = dynamic_cast<ParamInstrument*> (inst))
    {
        const auto id = ps->getTypeId();
        const String tag = id == "bass303" ? "303" : id == "fm4" ? "DX" : id == "pluck" ? "Pluck" : id == "ws" ? "WS" : id == "la" ? "LA" : id == "cs01" ? "CS-01" : id == "fm6" ? "FM-6" : id == "ob8" ? "OB-8" : id == "polymemory" ? "PM-6" : id == "sfx" ? "SFX" : id == "thunder" ? "DS-4" : id == "latinws" ? "LX-8"
                         : id.startsWith ("dm") ? id.substring (2) : id;
        name = tag + ": " + ps->presetName;
    }
    else if (name.startsWith ("VSTi: ")) name = name.substring (6) + " (VST3)";
    return String (channel) + " " + name;
}

void CreateView::showProgramBrowser()
{
    if (formats == nullptr) return;
    ToolWindow::show ("Programas de la MPC", new ProgramBrowser (engine, *this, *formats), this);
}

void CreateView::showStyles()
{
    ToolWindow::show ("ESTILOS: beat completo por genero", new StylesWindow (engine, *this), this);
}

void CreateView::showLoopResynth()
{
    if (formats == nullptr) return;
    ToolWindow::show ("Clonar loop completo (resintesis por canales)", new LoopResynthWindow (engine, *this, *formats), this);
}

void CreateView::showKitBuilder()
{
    if (formats == nullptr) return;
    for (auto* w : ToolWindow::openWindows())
        if (dynamic_cast<KitBuilder*> (w->getContentComponent()) != nullptr) { w->toFront (true); return; }
    // si el navegador de samples esta oculto, se muestra: de ahi se arrastran los sonidos
    setBrowserDocked (true);
    auto* w = ToolWindow::show ("CREAR KIT - tus kits para los pads", new KitBuilder (engine, *this, *formats), this);
    // a la derecha del navegador, para poder arrastrar los samples a los pads
    if (auto* host = w->getParentComponent(); host != nullptr && dockedBrowser != nullptr && dockedBrowser->isShowing())
    {
        const auto tl = host->getLocalPoint (dockedBrowser.get(), Point<int> (dockedBrowser->getWidth() + 6, 0));
        w->setBounds (tl.x, jmax (0, tl.y - 40), jmin (w->getWidth(), host->getWidth() - tl.x - 6), jmin (w->getHeight(), host->getHeight() - jmax (0, tl.y - 40) - 4));
    }
}

void CreateView::showSampleRecorder()
{
    ToolWindow::show ("SAMPLEAR - grabar en un pad", new SampleRecorder (engine, *this), this);
}

void CreateView::openPadEditor (int pad)
{
    for (auto* w : ToolWindow::openWindows())
            if (auto* ps = dynamic_cast<PadSettings*> (w->getContentComponent()); ps != nullptr && ps->getPad() == pad)
            {
                delete w;   // segundo clic: se cierra (como FL)
                return;
            }
    ToolWindow::show ("Pad " + padLabel (pad) + " - " + engine.getDrumSampler().getPad (pad).name, new PadSettings (engine, *this, pad), this, false);
}

void CreateView::openChannelEditor (int channel)
{
    // como FL Studio: el boton del canal abre (o cierra) su ventana de ajustes con el instrumento
    for (auto* w : ToolWindow::openWindows())
            if (auto* cs = dynamic_cast<ChannelSettings*> (w->getContentComponent()); cs != nullptr && cs->getChannel() == channel)
            {
                delete w;
                return;
            }
    auto* inst = engine.getInstrument (channel);
    if (inst == nullptr) return;
    ToolWindow::show ("Ajustes del canal - " + channelName (channel), new ChannelSettings (engine, *this, channel), this, false);
    if (auto* pi = dynamic_cast<PluginInstrument*> (inst)) pi->showEditor();
}

void CreateView::stepPreset (int channel, int delta, int absoluteIndex)
{
    auto* inst = engine.getInstrument (channel);
    if (auto* ps = dynamic_cast<ParamInstrument*> (inst))
    {
        const auto pr = ps->allPresets();
        if (pr.empty()) return;
        int cur = 0;
        for (int i = 0; i < (int) pr.size(); ++i)
            if (pr[(size_t) i].name == ps->presetName) cur = i;
        const int n = absoluteIndex >= 0 ? absoluteIndex % (int) pr.size() : (cur + delta + (int) pr.size()) % (int) pr.size();
        ps->applyPreset (pr[(size_t) n].name);
        lcd.flash ("CANAL " + String (channel) + ": " + pr[(size_t) n].name.toUpperCase());
    }
    else if (auto* sub = dynamic_cast<SubSynth*> (inst))
    {
        const auto& pr = synthPresets();
        if (pr.empty()) return;
        int cur = 0;
        for (int i = 0; i < (int) pr.size(); ++i)
            if (pr[(size_t) i].name == sub->presetName) cur = i;
        const int n = absoluteIndex >= 0 ? absoluteIndex % (int) pr.size() : (cur + delta + (int) pr.size()) % (int) pr.size();
        sub->setParams (pr[(size_t) n].p);
        sub->presetName = pr[(size_t) n].name;
        lcd.flash ("CANAL " + String (channel) + ": " + pr[(size_t) n].name.toUpperCase());
    }
    rack.repaint();
    playlist.repaint();
}

void CreateView::controllerTransport (int button)
{
    const bool song = playlist.isShowing();
    auto click = [] (Button& b) { b.triggerClick(); };
    switch (button)
    {
        case 3: // PLAY: alterna reproducir / parar
            if (engine.isPlaying()) { if (onStop) onStop(); }
            else if (song) click (playlist.playSongButton());
            else click (playBtn);
            lcd.flash (engine.isPlaying() ? "MPK: STOP" : "MPK: PLAY");
            break;
        case 2:
            if (onStop) onStop();
            lcd.flash ("MPK: STOP");
            break;
        case 4:
            click (song ? playlist.recSongButton() : recBtn);
            lcd.flash ("MPK: REC");
            break;
        case 0: // << : desde el principio (o patron anterior si esta parado)
        case 1: // >> : patron siguiente
            if (button == 0 && engine.isPlaying()) { if (onPlayStart) onPlayStart(); lcd.flash ("MPK: DESDE EL PRINCIPIO"); }
            else if (seqBox.getNumItems() > 0)
            {
                const int idx = jlimit (0, seqBox.getNumItems() - 1, seqBox.getSelectedItemIndex() + (button == 0 ? -1 : 1));
                seqBox.setSelectedItemIndex (idx, sendNotification);
                lcd.flash ("MPK: " + seqBox.getText().toUpperCase());
            }
            break;
        default: break;
    }
}

void CreateView::controllerProgram (int program)
{
    const int ch = engine.selectedChannel.load();
    if (ch > 0) stepPreset (ch, 0, program);
    else
    {
        // canal de pads: PROG CH 1-4 elige el banco A-D
        engine.padBank = jlimit (0, 3, program % 4);
        lcd.flash ("BANCO " + String::charToString ((juce_wchar) ('A' + engine.padBank.load())));
        pads.repaint();
    }
}

void CreateView::showInstrumentPicker (int channel)
{
    // channel < 1: canal nuevo; si no, se cambia el instrumento de ese canal (conserva sus notas)
    auto place = [this, channel] (std::unique_ptr<Instrument> inst, const String& label) {
        int c = channel;
        if (c >= 1) engine.replaceInstrument (c, std::move (inst));
        else { c = engine.addInstrument (std::move (inst)); engine.ensureTracks(); engine.commit(); }
        selectChannel (c);
        refreshAll();
        revealChannel (c);
        lcd.flash ("CANAL " + String (c) + ": " + label.toUpperCase());
    };
    PopupMenu m;
    m.addSectionHeader (channel >= 1 ? "Cambiar el instrumento del canal " + String (channel) : "Nuevo canal");
    m.addSectionHeader ("Instrumentos nativos de XStudio Suite");
    for (auto& id : nativeSynthIds())
    {
        PopupMenu sub;
        auto proto = createNativeSynth (id);
        for (auto& pr : proto->allPresets())
            sub.addItem (pr.name, [place, id, name = pr.name] {
                auto inst = createNativeSynth (id);
                inst->applyPreset (name);
                place (std::move (inst), name);
            });
        m.addSubMenu (nativeSynthName (id), sub);
    }
    {
        PopupMenu synth;
        for (auto& p : synthPresets())
            synth.addItem (p.name, [place, p] {
                auto s = std::make_unique<SubSynth>();
                s->setParams (p.p);
                s->presetName = p.name;
                place (std::move (s), p.name);
            });
        m.addSubMenu ("Sintetizador sustractivo", synth);
    }
    m.addSeparator();
    m.addSectionHeader ("Plugins");
    if (machineMenu) m.addSubMenu ("Maquinas de estudio (VST3)", machineMenu (channel));
    m.addItem ("Instrumento VST3 (VSTi)...", [this, channel] {
        if (channel >= 1) { if (onReplaceWithVsti) onReplaceWithVsti (channel); }
        else if (onAddVsti) onAddVsti();
    });
    m.showMenuAsync ({});
}

void CreateView::setBottomOpen (bool open)
{
    bottomOpen = open;
    if (! open)
    {
        if (! isDetached (1)) rollPanel.setVisible (false);
        if (! isDetached (2)) playlist.setVisible (false);
        rollTab.setToggleState (false, dontSendNotification);
        playlistTab.setToggleState (false, dontSendNotification);
    }
    resized();
}

void CreateView::showQuantizeWindow()
{
    struct Q : public Component
    {
        Q (CreateView& o) : cv (o)
        {
            auto& eng = cv.engine;
            const int ch = eng.selectedChannel.load();
            for (auto* c : { (Component*) &scope, (Component*) &grid, (Component*) &noteBox, (Component*) &strength, (Component*) &swing,
                             (Component*) &window, (Component*) &shift, (Component*) &starts, (Component*) &ends, (Component*) &apply, (Component*) &info })
                addAndMakeVisible (c);
            scope.addItem ("Pista seleccionada: " + cv.channelName (ch), 1);
            scope.addItem ("Todas las pistas", 2);
            scope.setSelectedId (1);
            const char* gn[] = { "1/4", "1/8", "1/8 T (tresillo)", "1/16", "1/16 T", "1/32", "1/32 T", "1/64" };
            for (int i = 0; i < 8; ++i) grid.addItem (gn[i], i + 2);   // id = Division + 1
            grid.setSelectedId (eng.timingCorrect.division == Division::off ? (int) Division::q16 + 1 : (int) eng.timingCorrect.division + 1);
            // notas presentes en la pista (para cuantizar solo una: p. ej. solo el charles)
            noteBox.addItem ("Todas las notas", 1);
            std::set<int> present;
            eng.ensureTracks();
            for (auto& n : eng.currentSequence().tracks[(size_t) jlimit (0, (int) eng.currentSequence().tracks.size() - 1, ch)].notes) present.insert (n.note);
            for (int nn : present)
            {
                const bool isPad = ch == 0 && nn >= PadSampler::baseNote && nn < PadSampler::baseNote + 64;
                noteBox.addItem (isPad ? padLabel (nn - PadSampler::baseNote) + "  " + eng.getDrumSampler().getPad (nn - PadSampler::baseNote).name
                                       : MidiMessage::getMidiNoteName (nn, true, true, 3), nn + 10);
            }
            noteBox.setSelectedId (1);
            auto setup = [] (Slider& s2, double a, double b, double v, const String& suf) {
                s2.setSliderStyle (Slider::LinearHorizontal);
                s2.setTextBoxStyle (Slider::TextBoxRight, false, 70, 22);
                s2.setRange (a, b, 1.0);
                s2.setValue (v, dontSendNotification);
                s2.setTextValueSuffix (suf);
            };
            setup (strength, 0, 100, 100, " %");
            setup (swing, 50, 75, eng.timingCorrect.swing, " %");
            setup (window, 5, 100, 100, " %");
            setup (shift, -12, 12, 0, " ticks");
            starts.setToggleState (true, dontSendNotification);
            apply.onClick = [this] {
                SequencerEngine::QuantizeOptions o;
                o.division = (Division) (grid.getSelectedId() - 1);
                o.strength = (int) strength.getValue();
                o.swing = (int) swing.getValue();
                o.window = (int) window.getValue();
                o.shiftTicks = (int) shift.getValue();
                o.starts = starts.getToggleState();
                o.ends = ends.getToggleState();
                o.onlyNote = noteBox.getSelectedId() > 1 ? noteBox.getSelectedId() - 10 : -1;
                const int moved = cv.engine.quantizeNotes (scope.getSelectedId() == 2 ? -1 : cv.engine.selectedChannel.load(), o);
                cv.edited();
                cv.roll.repaint();
                cv.rack.repaint();
                info.setText ("Cuantizadas " + String (moved) + " notas. (Ctrl+Z para deshacer)", dontSendNotification);
            };
            setSize (520, 330);
        }
        void paint (Graphics& g) override
        {
            g.fillAll (theme::panel);
            g.setColour (theme::text);
            g.setFont (theme::uiFont (12.0f, true));
            const char* labels[] = { "Alcance", "Rejilla", "Solo la nota", "Fuerza", "Swing", "Ventana", "Desplazar" };
            for (int i = 0; i < 7; ++i) g.drawText (labels[i], 12, 12 + i * 32, 100, 24, Justification::centredLeft);
        }
        void resized() override
        {
            Component* rows[] = { &scope, &grid, &noteBox, &strength, &swing, &window, &shift };
            for (int i = 0; i < 7; ++i) rows[i]->setBounds (116, 12 + i * 32, getWidth() - 128, 24);
            starts.setBounds (116, 240, 150, 24);
            ends.setBounds (270, 240, 150, 24);
            info.setBounds (12, 290, getWidth() - 160, 24);
            apply.setBounds (getWidth() - 140, 284, 128, 32);
        }
        CreateView& cv;
        ComboBox scope, grid, noteBox;
        Slider strength, swing, window, shift;
        ToggleButton starts { "Inicio de las notas" }, ends { "Final de las notas" };
        TextButton apply { "CUANTIZAR" };
        Label info;
    };
    auto* q = new Q (*this);
    q->strength.setTooltip ("100 % = justo en la rejilla; menos = acerca las notas conservando parte del toque humano");
    q->window.setTooltip ("Solo se mueven las notas que estan cerca de la rejilla (100 % = todas)");
    ToolWindow::show ("Cuantizar", q, this);
}

void CreateView::showCalibration()
{
    struct Cal : public Component, private Timer
    {
        Cal (CreateView& o) : cv (o)
        {
            addAndMakeVisible (startBtn);
            addAndMakeVisible (applyBtn);
            applyBtn.setEnabled (false);
            startBtn.onClick = [this] {
                cv.engine.calibCount = 0;
                cv.engine.metronome = true;
                cv.engine.calibrating = true;
                if (! cv.engine.isPlaying() && cv.onPlay) cv.onPlay();
                result = 0;
                applyBtn.setEnabled (false);
                startTimerHz (10);
            };
            applyBtn.onClick = [this] {
                if (cv.onCalibrated) cv.onCalibrated (result);
                cv.lcd.flash ("CALIBRADO: " + String (result, 1) + " MS");
                InAppWindow::closeWindowContaining (this);
            };
            setSize (460, 220);
        }
        ~Cal() override { cv.engine.calibrating = false; }
        void timerCallback() override
        {
            const int c = cv.engine.calibCount.load();
            if (c >= 8)
            {
                stopTimer();
                cv.engine.calibrating = false;
                if (cv.onStop) cv.onStop();
                std::vector<float> v;
                for (int i = 1; i < c; ++i) v.push_back (cv.engine.calibOffsetsMs[(size_t) i].load());   // el primero se descarta
                std::sort (v.begin(), v.end());
                result = v[v.size() / 2];   // mediana: ignora un golpe fallido
                applyBtn.setEnabled (true);
            }
            repaint();
        }
        void paint (Graphics& g) override
        {
            g.fillAll (theme::panel);
            g.setColour (theme::text);
            g.setFont (theme::uiFont (13.0f));
            g.drawFittedText ("1. Pulsa EMPEZAR: suena el metronomo.\n2. Toca un pad del controlador justo con cada clic (8 veces).\n"
                              "3. Pulsa APLICAR: las notas grabadas quedaran en su sitio.", 14, 10, getWidth() - 28, 70, Justification::topLeft, 4);
            const int c = cv.engine.calibCount.load();
            g.setFont (theme::monoFont (16.0f, true));
            g.setColour (Colour (0xff7dff9a));
            String st = cv.engine.calibrating.load() ? "Golpes: " + String (jmin (8, c)) + " / 8" : c >= 8 ? "Desfase medido: " + String (result, 1) + " ms" : "Listo";
            g.drawText (st, 14, 90, getWidth() - 28, 30, Justification::centredLeft);
        }
        void resized() override
        {
            startBtn.setBounds (14, 160, 140, 34);
            applyBtn.setBounds (getWidth() - 154, 160, 140, 34);
        }
        CreateView& cv;
        TextButton startBtn { "EMPEZAR" }, applyBtn { "APLICAR" };
        float result = 0;
    };
    ToolWindow::show ("Calibrar latencia de grabacion", new Cal (*this), this);
}

void CreateView::applyNoteVariation()
{
    const int pad = jlimit (0, 63, engine.sixteenLevelsPad.load());
    auto& d = engine.getDrumSampler();
    const int mode = engine.noteVarMode.load();
    if (mode == 0)
    {
        const float semis = d.liveTune[(size_t) pad].load();
        if (std::abs (semis) < 0.01f) { lcd.flash ("FADER EN EL CENTRO: NADA QUE APLICAR"); return; }
        // la afinacion del fader pasa a las notas grabadas de este pad (en todas las pistas de la secuencia)
        int count = 0;
        auto& sq = engine.currentSequence();
        const int note = PadSampler::baseNote + pad;
        for (auto& t : sq.tracks)
            for (auto& n : t.notes)
                if (n.note == note) { n.tune = jlimit (-48, 48, n.tune + roundToInt (semis)); ++count; }
        // y se quita la automatizacion del fader: ya quedo escrita en las notas
        sq.automation.erase (std::remove_if (sq.automation.begin(), sq.automation.end(), [] (const SeqAutomation& a) { return a.param == "nvar"; }), sq.automation.end());
        d.liveTune[(size_t) pad] = 0.0f;
        engine.noteVar = 0.5f;
        noteVar.setValue (0.5, dontSendNotification);
        edited();
        lcd.flash ("APLICADO: " + String (roundToInt (semis)) + " ST EN " + String (count) + " NOTAS DE " + padLabel (pad));
    }
    else
    {
        // decay / attack / filtro: quedan fijos en el pad (se guardan con el programa)
        lcd.flash ("APLICADO AL PAD " + padLabel (pad));
    }
    roll.repaint();
    rack.repaint();
}

void CreateView::openInPianoRoll (int channel, bool bigWindow)
{
    selectChannel (channel);
    if (bigWindow)
    {
        // el piano roll del canal en su propia ventana a tamano completo
        if (! isDetached (1)) detachPanel (1);
        roll.focusNotes();
        roll.repaint();
        return;
    }
    if (! bottomOpen) setBottomOpen (true);
    if (! rollPanel.isVisible()) { rollPanel.setVisible (true); if (! isDetached (2)) playlist.setVisible (false); }
    rollTab.setToggleState (true, dontSendNotification);
    playlistTab.setToggleState (false, dontSendNotification);
    roll.focusNotes();
    roll.repaint();
}

void CreateView::loadKitToPads (const String& typeId, const String& preset, int bank)
{
    MouseCursor::showWaitCursor();
    BeatProject::loadDrumKitToPads (engine, typeId, preset, jlimit (0, 3, bank) * 16);
    MouseCursor::hideWaitCursor();
    lcd.flash (preset.toUpperCase() + " EN BANCO " + String::charToString ((juce_wchar) ('A' + jlimit (0, 3, bank))));
    pads.repaint();
    rack.repaint();
}

void CreateView::showGrooveWindow()
{
    if (formats == nullptr) return;
    ToolWindow::show ("Groove - analizador y plantillas", new GrooveWindow (engine, *this, *formats), this);
}

PopupMenu CreateView::grooveMenuForChannel (int channel)
{
    PopupMenu m;
    if (! isPositiveAndBelow (channel, SequencerEngine::maxChannels)) return m;
    const int cur = engine.channelGroove[(size_t) channel].groove;
    m.addItem ("Sin groove", true, cur < 0, [this, channel] { engine.channelGroove[(size_t) channel].groove = -1; engine.commit(); edited(); rack.repaint(); });
    m.addSeparator();
    for (int i = 0; i < (int) engine.grooves.size(); ++i)
        m.addItem (engine.grooves[(size_t) i].name, true, cur == i, [this, channel, i] {
            auto& s = engine.channelGroove[(size_t) channel];
            s.groove = i;
            if (s.amount <= 0.0f) s.amount = 1.0f;
            engine.commit();
            edited();
            rack.repaint();
        });
    m.addSeparator();
    PopupMenu amt;
    for (int a : { 25, 50, 75, 100 })
        amt.addItem (String (a) + " %", true, roundToInt (engine.channelGroove[(size_t) channel].amount * 100) == a,
                     [this, channel, a] { engine.channelGroove[(size_t) channel].amount = a / 100.0f; engine.commit(); edited(); });
    m.addSubMenu ("Cantidad", amt);
    m.addItem ("Analizar un loop / mas opciones...", [this] { showGrooveWindow(); });
    return m;
}

void CreateView::showMpcMixer()
{
    ToolWindow::show ("Consola de Crear", new MpcMixer (engine, *this), this);
}

void CreateView::notify (const String& text)
{
    lcd.flash (text.toUpperCase());
}

void CreateView::showTrackCopy()
{
    ToolWindow::show ("Copiar pistas", new TrackCopyDialog (engine, *this), this);
}
}
