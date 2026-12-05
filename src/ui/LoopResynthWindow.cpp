#include "ui/LoopResynthWindow.h"
#include "ui/CreateView.h"
#include "seq/LatinWavetable.h"
#include "seq/SampleChannel.h"
#include "seq/NativeSynths2.h"
#include "seq/LatinKits.h"
#include "seq/Chop.h"

namespace syntri
{
using namespace juce;
using namespace seq;

namespace
{
    const int roleDrums[] = { DrumMachine::kick, DrumMachine::snare, DrumMachine::clap, DrumMachine::closedHat, DrumMachine::openHat,
                              DrumMachine::midTom, DrumMachine::crash, DrumMachine::congaHi };
    const int roleLatin[] = { 0, 5, 4, 2, 3, 7, 14, 8 };   // papel -> sonido del kit latino
    const Colour kindColours[] = { Colour (0xffff7a5c), Colour (0xff5fb3ff), Colour (0xff7ee07a), Colour (0xffffc94a) };
    const char* noteNames[] = { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
}

class LoopResynthWindow::Analyser : public Thread
{
public:
    Analyser (AudioBuffer<float> l, double r, ResynthSettings s) : Thread ("Resintesis"), loop (std::move (l)), rate (r), set (s) {}
    void run() override { result = resynthAnalyse (loop, rate, set); done = true; }
    AudioBuffer<float> loop;
    double rate;
    ResynthSettings set;
    ResynthResult result;
    std::atomic<bool> done { false };
};

LoopResynthWindow::LoopResynthWindow (SequencerEngine& e, CreateView& o, AudioFormatManager& fm) : engine (e), owner (o), formats (fm)
{
    for (Component* c : { (Component*) &loadBtn, (Component*) &analyseBtn, (Component*) &playOrig, (Component*) &playAll, (Component*) &stopBtn,
                          (Component*) &createBtn, (Component*) &barsBox, (Component*) &sens, (Component*) &keepOrig, (Component*) &setTempo,
                          (Component*) &addReverb, (Component*) &status })
        addAndMakeVisible (c);
    barsBox.addItem ("Compases: auto", 100);
    for (int b : { 1, 2, 4, 8, 16 }) barsBox.addItem ("Loop de " + String (b) + (b == 1 ? " compas" : " compases"), b);
    barsBox.setSelectedId (100, dontSendNotification);
    sens.setRange (0, 100, 1);
    sens.setValue (50, dontSendNotification);
    sens.setTextValueSuffix ("% sensibilidad de notas");
    sens.setTextBoxStyle (Slider::TextBoxLeft, false, 0, 0);
    keepOrig.setToggleState (true, dontSendNotification);
    setTempo.setToggleState (true, dontSendNotification);
    addReverb.setToggleState (true, dontSendNotification);
    status.setFont (theme::monoFont (12.0f, true));
    status.setColour (Label::textColourId, Colour (0xff7dff9a));
    status.setText ("Carga o arrastra un loop (mezcla completa: bateria, bajo, acordes, melodia).", dontSendNotification);
    analyseBtn.setColour (TextButton::buttonColourId, Colour (0xff2a4f7a));
    playAll.setColour (TextButton::buttonColourId, Colour (0xff2a4f7a));
    createBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    loadBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Loop a clonar", File(), formats.getWildcardForAllFormats());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) {
            if (c.getResult().existsAsFile()) loadFile (c.getResult());
        });
    };
    analyseBtn.onClick = [this] { analyse(); };
    playOrig.onClick = [this] { if (loop.getNumSamples() > 0) engine.previewAudio (std::make_shared<const AudioBuffer<float>> (loop), rate); };
    playAll.onClick = [this] {
        auto b = renderRecreated (-1);
        if (b.getNumSamples() > 0) engine.previewAudio (std::make_shared<const AudioBuffer<float>> (std::move (b)), rate);
    };
    stopBtn.onClick = [this] { engine.stopPreview(); };
    createBtn.onClick = [this] {
        const int n = createInRack();
        status.setText (n > 0 ? "Creados " + String (n) + " canales en el rack con sus notas. Pulsa PLAY." : String ("Analiza un loop primero."), dontSendNotification);
    };
    setSize (980, 600);
    startTimerHz (5);
}

LoopResynthWindow::~LoopResynthWindow()
{
    if (analyser != nullptr) analyser->stopThread (10000);
}

bool LoopResynthWindow::loadFile (const File& f)
{
    std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr) { status.setText ("No se pudo abrir " + f.getFileName(), dontSendNotification); return false; }
    const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 40.0));
    loop.setSize ((int) jlimit (1u, 2u, r->numChannels), len);
    r->read (&loop, 0, len, 0, true, true);
    rate = r->sampleRate;
    loopName = f.getFileNameWithoutExtension();
    analyse();
    return true;
}

void LoopResynthWindow::analyse()
{
    if (loop.getNumSamples() == 0 || analyser != nullptr) return;
    ResynthSettings s;
    s.bars = barsBox.getSelectedId() == 100 ? 0 : barsBox.getSelectedId();
    s.sensitivity = (float) sens.getValue() / 100.0f;
    analyser = std::make_unique<Analyser> (AudioBuffer<float> (loop), rate, s);
    analyser->startThread();
    status.setText ("Analizando " + loopName + " (separando partes y buscando notas)...", dontSendNotification);
    analyseBtn.setEnabled (false);
}

void LoopResynthWindow::timerCallback()
{
    if (analyser == nullptr || ! analyser->done.load()) return;
    analyser->stopThread (1000);
    result = std::move (analyser->result);
    analyser.reset();
    analyseBtn.setEnabled (true);
    rebuildRows();
    String s = loopName + "  |  " + String (result.bpm, 1) + " BPM, " + String (result.bars) + " compases";
    if (result.key >= 0) s << "  |  tonalidad " << noteNames[result.key] << (result.minor ? " menor" : " mayor");
    s << "  |  " << (int) result.parts.size() << " partes";
    status.setText (s, dontSendNotification);
    repaint();
}

void LoopResynthWindow::rebuildRows()
{
    rows.clear();
    const auto presets = LatinWavetable().getPresets();
    for (int i = 0; i < (int) result.parts.size(); ++i)
    {
        const auto& p = result.parts[(size_t) i];
        auto* r = rows.add (new Row());
        r->use.setToggleState (true, dontSendNotification);
        r->use.setButtonText (p.name);
        r->use.setColour (ToggleButton::textColourId, kindColours[(int) p.kind]);
        if (p.kind == ResynthPart::drums)
        {
            r->instrument.addItemList ({ "Sonidos del propio loop (separados)", "Caja de ritmos 808", "Caja de ritmos 909", "Caja de ritmos 707", "Kit latino (dembow)" }, 1);
            r->instrument.setSelectedId (1, dontSendNotification);
            r->info.setText (String ((int) result.drumHits.size()) + " golpes", dontSendNotification);
        }
        else
        {
            r->instrument.addItem ("Automatico: " + p.suggestedPreset.fromFirstOccurrenceOf (" - ", false, false) + " (" + p.instrumentFamily + ")", 1);
            r->instrument.addItem ("Sonido del propio loop (Sampler, mismo tono)", 2);
            r->instrument.addSeparator();
            for (int k = 0; k < (int) presets.size(); ++k) r->instrument.addItem ("LX-8: " + presets[(size_t) k].name, 100 + k);
            r->instrument.setSelectedId (1, dontSendNotification);
            const auto& ft = p.features;
            r->info.setText (String ((int) p.notes.size()) + " notas  |  brillo " + String (roundToInt (ft.brightness)) + " Hz, ataque " + String (roundToInt (ft.attackMs))
                                 + " ms, caida " + String (roundToInt (ft.decayMs)) + " ms" + (ft.reverb > 0.3f ? ", con reverb" : ""), dontSendNotification);
        }
        r->info.setFont (theme::uiFont (11.0f));
        r->info.setColour (Label::textColourId, Colours::white.withAlpha (0.7f));
        r->origBtn.onClick = [this, i] {
            if (! isPositiveAndBelow (i, (int) result.parts.size())) return;
            engine.previewAudio (std::make_shared<const AudioBuffer<float>> (result.parts[(size_t) i].audio), rate);
        };
        r->recBtn.onClick = [this, i] {
            auto b = renderRecreated (i);
            if (b.getNumSamples() > 0) engine.previewAudio (std::make_shared<const AudioBuffer<float>> (std::move (b)), rate);
        };
        for (Component* c : { (Component*) &r->use, (Component*) &r->instrument, (Component*) &r->origBtn, (Component*) &r->recBtn, (Component*) &r->info })
            addAndMakeVisible (c);
    }
    resized();
}

std::unique_ptr<Instrument> LoopResynthWindow::makeInstrument (int i) const
{
    const auto& p = result.parts[(size_t) i];
    const int sel = rows[i]->instrument.getSelectedId();
    if (sel == 2 && p.sampleEnd > p.sampleStart)
    {
        // el propio sonido del loop, afinado en su nota, tocado por todas las notas
        auto sc = std::make_unique<SampleChannel>();
        auto slice = chop::slice (p.audio, p.sampleStart, p.sampleEnd, rate);
        sc->setSample (std::move (slice), rate, p.name + " (del loop)");
        sc->set ("root", (float) p.sampleRoot);
        sc->set ("release", 80.0f);
        return sc;
    }
    auto lx = std::make_unique<LatinWavetable>();
    const auto presets = lx->getPresets();
    const String name = sel >= 100 && sel - 100 < (int) presets.size() ? presets[(size_t) (sel - 100)].name : p.suggestedPreset;
    lx->applyPreset (name);
    return lx;
}

AudioBuffer<float> LoopResynthWindow::renderRecreated (int which, float* gainOut)
{
    const int len = loop.getNumSamples();
    if (len == 0 || result.parts.empty()) return {};
    const double spt = (double) len / (double) (result.bars * 4 * PPQ);
    AudioBuffer<float> mix (2, len + (int) rate);
    mix.clear();
    for (int i = 0; i < (int) result.parts.size(); ++i)
    {
        if (which >= 0 && i != which) continue;
        if (which < 0 && ! rows[i]->use.getToggleState()) continue;
        const auto& p = result.parts[(size_t) i];
        AudioBuffer<float> part (2, mix.getNumSamples());
        part.clear();
        if (p.kind == ResynthPart::drums)
        {
            const int src = rows[i]->instrument.getSelectedId();
            std::array<AudioBuffer<float>, 8> sounds;
            for (int role = 0; role < 8; ++role)
            {
                if (src == 1)
                {
                    // golpe mas fuerte de ese papel, recortado del audio percusivo
                    const ClonedHit* best = nullptr;
                    for (auto& h : result.drumHits) if ((int) h.role == role && (best == nullptr || h.velocity > best->velocity)) best = &h;
                    if (best == nullptr) continue;
                    int end = jmin (len, best->sample + (int) (rate * 0.8));
                    for (auto& h : result.drumHits) if (h.sample > best->sample + 64) end = jmin (end, h.sample);
                    sounds[(size_t) role] = chop::slice (p.audio, best->sample, jmax (best->sample + 64, end), rate);
                }
                else if (src >= 2 && src <= 4)
                {
                    DrumMachine dm (src == 2 ? DrumMachine::m808 : src == 3 ? DrumMachine::m909 : DrumMachine::m707);
                    sounds[(size_t) role] = dm.renderHit (roleDrums[role], rate);
                }
                else sounds[(size_t) role] = renderLatinSound (0, roleLatin[role], rate);
            }
            for (auto& h : result.drumHits)
            {
                const auto& snd = sounds[(size_t) h.role];
                if (snd.getNumSamples() == 0) continue;
                const int at = (int) std::round (h.tick * spt);
                const int n = jmin (snd.getNumSamples(), part.getNumSamples() - at);
                if (n <= 0 || at < 0) continue;
                for (int c = 0; c < 2; ++c) part.addFrom (c, at, snd, jmin (c, snd.getNumChannels() - 1), 0, n, 0.25f + 0.75f * h.velocity / 127.0f);
            }
        }
        else
        {
            auto inst = makeInstrument (i);
            inst->prepare (rate, 256);
            struct Ev { int at; bool on; int note; int vel; };
            std::vector<Ev> evs;
            for (auto& n : p.notes)
            {
                evs.push_back ({ (int) std::round (n.tick * spt), true, n.note, n.velocity });
                evs.push_back ({ (int) std::round ((n.tick + n.length) * spt), false, n.note, 0 });
            }
            std::sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.at != b.at ? a.at < b.at : (! a.on && b.on); });
            size_t e = 0;
            for (int pos = 0; pos < part.getNumSamples(); pos += 256)
            {
                const int blk = jmin (256, part.getNumSamples() - pos);
                while (e < evs.size() && evs[e].at < pos + blk)
                {
                    if (evs[e].on) inst->noteOn (evs[e].note, evs[e].vel); else inst->noteOff (evs[e].note);
                    ++e;
                }
                inst->render (part, pos, blk);
            }
        }
        // nivel igualado al de la parte original
        const float rr = part.getRMSLevel (0, 0, len);
        const float g = rr > 1.0e-6f ? jlimit (0.05f, 8.0f, p.level / rr) : 1.0f;
        if (gainOut != nullptr) *gainOut = g;
        for (int c = 0; c < 2; ++c) mix.addFrom (c, 0, part, c, 0, mix.getNumSamples(), g);
    }
    const float pk = mix.getMagnitude (0, mix.getNumSamples());
    if (pk > 0.98f) mix.applyGain (0.98f / pk);
    return mix;
}

int LoopResynthWindow::createInRack()
{
    if (result.parts.empty()) return 0;
    const int seqBefore = (int) engine.edit().size();
    owner.newSequence (false);
    if ((int) engine.edit().size() == seqBefore) return 0;
    auto& sq = engine.currentSequence();
    sq.bars = result.bars;
    sq.beatsPerBar = 4;
    sq.name = "Clon " + loopName.substring (0, 14);
    const int len = loop.getNumSamples();
    int made = 0;
    struct Pending { int channel; std::vector<Note> notes; };
    std::vector<Pending> pend;
    for (int i = 0; i < (int) result.parts.size(); ++i)
    {
        if (! rows[i]->use.getToggleState()) continue;
        const auto& p = result.parts[(size_t) i];
        if (p.kind == ResynthPart::drums)
        {
            // un canal por sonido (bombo, caja, charles...) con los golpes del loop
            const int src = rows[i]->instrument.getSelectedId();
            const auto names = cloneRoleNames();
            std::array<int, 8> chanOf;
            chanOf.fill (-1);
            for (int role = 0; role < 8; ++role)
            {
                bool used = false;
                for (auto& h : result.drumHits) used = used || (int) h.role == role;
                if (! used || engine.getNumInstruments() >= SequencerEngine::maxChannels) continue;
                AudioBuffer<float> snd;
                if (src == 1)
                {
                    const ClonedHit* best = nullptr;
                    for (auto& h : result.drumHits) if ((int) h.role == role && (best == nullptr || h.velocity > best->velocity)) best = &h;
                    int end = jmin (len, best->sample + (int) (rate * 0.8));
                    for (auto& h : result.drumHits) if (h.sample > best->sample + 64) end = jmin (end, h.sample);
                    snd = chop::slice (p.audio, best->sample, jmax (best->sample + 64, end), rate);
                }
                else if (src >= 2 && src <= 4)
                {
                    DrumMachine dm (src == 2 ? DrumMachine::m808 : src == 3 ? DrumMachine::m909 : DrumMachine::m707);
                    snd = dm.renderHit (roleDrums[role], rate);
                }
                else snd = renderLatinSound (0, roleLatin[role], rate);
                auto sc = std::make_unique<SampleChannel>();
                sc->set ("release", 120.0f);
                sc->setSample (std::move (snd), rate, names[role] + " (clon)");
                chanOf[(size_t) role] = engine.addInstrument (std::move (sc));
                ++made;
            }
            for (int role = 0; role < 8; ++role)
            {
                if (chanOf[(size_t) role] < 0) continue;
                Pending pd { chanOf[(size_t) role], {} };
                for (auto& h : result.drumHits)
                    if ((int) h.role == role)
                    {
                        Note n; n.tick = h.tick; n.length = PPQ / 2; n.note = 60; n.velocity = h.velocity;
                        pd.notes.push_back (n);
                    }
                pend.push_back (std::move (pd));
            }
            continue;
        }
        if (engine.getNumInstruments() >= SequencerEngine::maxChannels) break;
        const int ch = engine.addInstrument (makeInstrument (i));
        pend.push_back ({ ch, p.notes });
        {
            // volumen del canal igualado al de la parte en el loop
            float g = 1.0f;
            renderRecreated (i, &g);
            if (ch < SequencerEngine::maxChannels) engine.channelVolume[(size_t) ch] = jlimit (0.05f, 2.0f, g);
        }
        // reverb como en el loop
        if (addReverb.getToggleState() && p.features.reverb > 0.3f && owner.onAddChannelInsert)
            owner.onAddChannelInsert (ch, "reverb");
        ++made;
    }
    int origChan = -1;
    if (keepOrig.getToggleState() && engine.getNumInstruments() < SequencerEngine::maxChannels)
    {
        auto sc = std::make_unique<SampleChannel>();
        AudioBuffer<float> al (loop.getNumChannels(), jmax (1, loop.getNumSamples() - result.startSample));
        for (int c = 0; c < loop.getNumChannels(); ++c) al.copyFrom (c, 0, loop, c, result.startSample, al.getNumSamples());
        sc->setSample (std::move (al), rate, "Loop original: " + loopName.substring (0, 12));
        origChan = engine.addInstrument (std::move (sc));
        engine.channelMute[(size_t) origChan] = true;
    }
    engine.ensureTracks();
    auto& sq2 = engine.currentSequence();
    for (auto& pd : pend)
    {
        if (! isPositiveAndBelow (pd.channel, (int) sq2.tracks.size())) continue;
        for (auto n : pd.notes) { n.id = engine.nextNoteId(); sq2.tracks[(size_t) pd.channel].notes.push_back (n); }
        sq2.tracks[(size_t) pd.channel].sort();
    }
    if (isPositiveAndBelow (origChan, (int) sq2.tracks.size()))
    {
        Note n; n.tick = 0; n.length = (int) sq2.lengthTicks(); n.note = 60; n.velocity = 100; n.id = engine.nextNoteId();
        sq2.tracks[(size_t) origChan].notes.push_back (n);
    }
    if (setTempo.getToggleState()) engine.setTempo (result.bpm);
    engine.commit();
    owner.edited();
    owner.refreshAll();
    return made;
}

void LoopResynthWindow::paint (Graphics& g)
{
    g.fillAll (theme::background);
    // mini mapa de notas de cada parte (piano roll en miniatura)
    auto area = getLocalBounds().reduced (10).withTrimmedTop (76).withHeight (150);
    g.setColour (Colour (0xff0b1014));
    g.fillRect (area);
    if (result.parts.empty()) return;
    const int64 total = (int64) result.bars * 4 * PPQ;
    int lo = 127, hi = 0;
    for (auto& p : result.parts) if (p.kind != ResynthPart::drums) for (auto& n : p.notes) { lo = jmin (lo, n.note); hi = jmax (hi, n.note); }
    if (hi < lo) { lo = 36; hi = 84; }
    lo -= 2; hi += 2;
    for (int b = 0; b <= result.bars * 4; ++b)
    {
        const float x = area.getX() + (float) b / (result.bars * 4) * area.getWidth();
        g.setColour (Colours::white.withAlpha (b % 4 == 0 ? 0.25f : 0.08f));
        g.drawVerticalLine ((int) x, (float) area.getY(), (float) area.getBottom());
    }
    for (auto& p : result.parts)
    {
        const auto col = kindColours[(int) p.kind];
        for (auto& n : p.notes)
        {
            const float x = area.getX() + (float) n.tick / total * area.getWidth();
            const float w = jmax (2.0f, (float) n.length / total * area.getWidth());
            if (p.kind == ResynthPart::drums)
            {
                g.setColour (col.withAlpha (0.6f));
                g.fillRect (x, (float) area.getBottom() - 6 - (n.note - 36) * 3.0f, 3.0f, 3.0f);
                continue;
            }
            const float y = area.getBottom() - (float) (n.note - lo) / (hi - lo) * area.getHeight();
            g.setColour (col.withAlpha (0.4f + 0.6f * n.velocity / 127.0f));
            g.fillRect (x, y - 2.0f, w, 4.0f);
        }
    }
}

void LoopResynthWindow::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto t1 = r.removeFromTop (30);
    loadBtn.setBounds (t1.removeFromLeft (120)); t1.removeFromLeft (6);
    playOrig.setBounds (t1.removeFromLeft (120)); t1.removeFromLeft (6);
    barsBox.setBounds (t1.removeFromLeft (150)); t1.removeFromLeft (6);
    sens.setBounds (t1.removeFromLeft (220)); t1.removeFromLeft (6);
    analyseBtn.setBounds (t1.removeFromLeft (110));
    r.removeFromTop (6);
    status.setBounds (r.removeFromTop (24));
    r.removeFromTop (6);
    r.removeFromTop (150);   // mapa de notas
    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (34);
    createBtn.setBounds (bottom.removeFromRight (180)); bottom.removeFromRight (8);
    playAll.setBounds (bottom.removeFromRight (170)); bottom.removeFromRight (6);
    stopBtn.setBounds (bottom.removeFromRight (70)); bottom.removeFromRight (8);
    keepOrig.setBounds (bottom.removeFromLeft (270));
    setTempo.setBounds (bottom.removeFromLeft (130));
    addReverb.setBounds (bottom);
    r.removeFromBottom (6);
    for (auto* row : rows)
    {
        auto line = r.removeFromTop (30);
        row->use.setBounds (line.removeFromLeft (170));
        row->recBtn.setBounds (line.removeFromRight (90).reduced (2, 2));
        row->origBtn.setBounds (line.removeFromRight (90).reduced (2, 2));
        row->instrument.setBounds (line.removeFromLeft (340).reduced (2, 2));
        row->info.setBounds (line.reduced (6, 0));
        r.removeFromTop (4);
    }
}
}
