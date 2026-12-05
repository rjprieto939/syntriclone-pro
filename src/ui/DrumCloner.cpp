#include "ui/DrumCloner.h"
#include "ui/CreateView.h"
#include "seq/NativeSynths2.h"
#include "seq/SampleChannel.h"
#include "seq/Chop.h"

namespace syntri
{
using namespace juce;
using namespace seq;

namespace
{
    const Colour roleColours[] = { Colour (0xffff5a3c), Colour (0xff3cc8ff), Colour (0xffb070ff), Colour (0xffffe14a),
                                   Colour (0xffffa63c), Colour (0xff5aff8c), Colour (0xffffffff), Colour (0xff9aa3ad) };
    // pad del kit / programa para cada papel (A01 bombo, A02 caja, A05 palmada, A03 CH, A04 OH, A08 tom, A10 crash, A12 percusion)
    const int rolePads[] = { 0, 1, 4, 2, 3, 7, 9, 11 };
    const int roleDrums[] = { DrumMachine::kick, DrumMachine::snare, DrumMachine::clap, DrumMachine::closedHat, DrumMachine::openHat,
                              DrumMachine::midTom, DrumMachine::crash, DrumMachine::congaHi };
}

DrumCloner::DrumCloner (SequencerEngine& e, CreateView& o, AudioFormatManager& fm) : engine (e), owner (o), formats (fm)
{
    for (Component* c : { (Component*) &loadBtn, (Component*) &playOrigBtn, (Component*) &playCloneBtn, (Component*) &stopBtn, (Component*) &createBtn, (Component*) &barsBox, (Component*) &quantBox,
                          (Component*) &destBox, (Component*) &sens, (Component*) &strength, (Component*) &layered, (Component*) &keepOrig,
                          (Component*) &setTempo, (Component*) &info })
        addAndMakeVisible (c);
    barsBox.addItem ("Compases: auto", 100);
    for (int b : { 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32 }) barsBox.addItem ("Loop de " + String (b) + (b == 1 ? " compas" : " compases"), b);
    barsBox.setSelectedId (100, dontSendNotification);
    quantBox.addItemList ({ "Groove exacto del loop (sin cuantizar)", "Cuantizar a 1/8", "Cuantizar a 1/16", "Cuantizar a 1/32", "Cuantizar a 1/16 tresillo" }, 1);
    quantBox.setSelectedItemIndex (0, dontSendNotification);
    destBox.addItemList ({ "Destino: canales del rack (uno por sonido)", "Destino: pads de la MPC (banco actual)" }, 1);
    destBox.setSelectedItemIndex (0, dontSendNotification);
    sens.setRange (0, 100, 1); sens.setValue (55, dontSendNotification); sens.setTextValueSuffix ("% sensibilidad");
    strength.setRange (0, 100, 1); strength.setValue (100, dontSendNotification); strength.setTextValueSuffix ("% fuerza de cuantizado");
    for (auto* s : { &sens, &strength }) s->setTextBoxStyle (Slider::TextBoxLeft, false, 0, 0);
    layered.setToggleState (true, dontSendNotification);
    keepOrig.setToggleState (true, dontSendNotification);
    setTempo.setToggleState (true, dontSendNotification);
    info.setFont (theme::monoFont (12.0f, true));
    info.setColour (Label::textColourId, Colour (0xff7dff9a));
    createBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));

    const auto names = cloneRoleNames();
    for (int r = 0; r < numRoles; ++r)
    {
        auto* l = roleLabels.add (new Label ({}, names[r]));
        l->setColour (Label::textColourId, roleColours[r]);
        l->setFont (theme::uiFont (12.0f, true));
        addAndMakeVisible (l);
        auto* cb = sourceBoxes.add (new ComboBox());
        cb->addItemList ({ "Mismo sonido del loop (separado)", "Programa de la MPC: pad " + padLabel (rolePads[r]), "Caja de ritmos 808", "Caja de ritmos 909",
                           "Caja de ritmos 707", "Archivo..." }, 1);
        cb->setSelectedItemIndex (0, dontSendNotification);   // por defecto: los mismos sonidos del loop (copia fiel)
        cb->onChange = [this, r, cb] {
            if (cb->getSelectedItemIndex() != 5) return;
            chooser = std::make_unique<FileChooser> ("Sonido para " + cloneRoleNames()[r], File(), formats.getWildcardForAllFormats());
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, r, cb] (const FileChooser& c) {
                if (c.getResult().existsAsFile()) { roleFiles[(size_t) r] = c.getResult(); cb->setText ("Archivo: " + c.getResult().getFileNameWithoutExtension(), dontSendNotification); }
                else cb->setSelectedItemIndex (0, dontSendNotification);
            });
        };
        addAndMakeVisible (cb);
        auto* lb = listenBtns.add (new TextButton ("Escuchar"));
        lb->onClick = [this, r] {
            double sr = 44100.0;
            auto b = replacementFor (r, sr);
            if (b.getNumSamples() > 0) engine.previewAudio (std::make_shared<const AudioBuffer<float>> (std::move (b)), sr);
        };
        addAndMakeVisible (lb);
    }

    addAndMakeVisible (bpmSlider);
    addAndMakeVisible (bpmAutoBtn);
    bpmSlider.setRange (40.0, 240.0, 0.01);
    bpmSlider.setValue (120.0, dontSendNotification);
    bpmSlider.setTextValueSuffix (" BPM");
    bpmSlider.setTooltip ("Tempo del loop: se detecta solo; si no es correcto, escribelo (o usa la mitad / el doble)");
    bpmSlider.onValueChange = [this] { manualBpm = bpmSlider.getValue(); barsBox.setSelectedId (100, dontSendNotification); analyse(); };
    addAndMakeVisible (bpmHalfBtn);
    addAndMakeVisible (bpmDoubleBtn);
    bpmHalfBtn.setTooltip ("Mitad del tempo (si lo detecto al doble)");
    bpmDoubleBtn.setTooltip ("Doble del tempo (si lo detecto a la mitad)");
    bpmHalfBtn.onClick = [this] { manualBpm = curBpm() / 2.0; barsBox.setSelectedId (100, dontSendNotification); analyse(); };
    bpmDoubleBtn.onClick = [this] { manualBpm = curBpm() * 2.0; barsBox.setSelectedId (100, dontSendNotification); analyse(); };
    bpmAutoBtn.setTooltip ("Vuelve al tempo detectado");
    bpmAutoBtn.onClick = [this] { manualBpm = 0.0; barsBox.setSelectedId (100, dontSendNotification); analyse(); };
    auto reanalyse = [this] { analyse(); };
    barsBox.onChange = reanalyse;
    quantBox.onChange = reanalyse;
    sens.onValueChange = reanalyse;
    strength.onValueChange = reanalyse;
    layered.onClick = reanalyse;
    loadBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Loop de bateria", File(), formats.getWildcardForAllFormats());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) {
            if (c.getResult().existsAsFile()) loadFile (c.getResult());
        });
    };
    playOrigBtn.onClick = [this] { if (loop.getNumSamples() > 0) engine.previewAudio (std::make_shared<const AudioBuffer<float>> (loop), rate); };
    playCloneBtn.setColour (TextButton::buttonColourId, Colour (0xff2a4f7a));
    playCloneBtn.setTooltip ("Escucha el loop clonado con los sonidos elegidos, antes de crearlo");
    playCloneBtn.onClick = [this] {
        if (hits.empty()) { info.setText ("Carga un loop primero.", dontSendNotification); return; }
        auto b = renderClone();
        if (b.getNumSamples() > 0) engine.previewAudio (std::make_shared<const AudioBuffer<float>> (std::move (b)), rate);
    };
    stopBtn.onClick = [this] { engine.stopPreview(); };
    createBtn.onClick = [this] {
        const int n = createClone();
        info.setText (n > 0 ? "Clon creado: " + String (n) + (destBox.getSelectedItemIndex() == 0 ? " canales en el rack" : " pads") + ". Pulsa PLAY para escucharlo."
                            : String ("Carga un loop primero."), dontSendNotification);
    };
    setSize (1000, 640);
    updateInfo();
}

bool DrumCloner::loadFile (const File& f)
{
    std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr)
    {
        info.setText ("No se pudo abrir " + f.getFileName() + " (formato no soportado).", dontSendNotification);
        return false;
    }
    const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 60.0));
    AudioBuffer<float> b ((int) jlimit (1u, 2u, r->numChannels), len);
    r->read (&b, 0, len, 0, true, true);
    setLoop (b, r->sampleRate, f.getFileNameWithoutExtension());
    return true;
}

void DrumCloner::setLoop (const AudioBuffer<float>& b, double sr, const String& name)
{
    loop.makeCopyOf (b);
    rate = sr;
    loopName = name;
    barsBox.setSelectedId (100, dontSendNotification);
    tempo = analyseLoopTempo (loop, rate);
    manualBpm = 0.0;
    analyse();
}

int DrumCloner::curBars() const
{
    if (barsBox.getSelectedId() != 100) return barsBox.getSelectedId();
    if (manualBpm > 0.0)
    {
        const double barLen = 4.0 * 60.0 * rate / manualBpm;
        return jmax (1, (int) std::ceil ((loop.getNumSamples() - tempo.startSample) / barLen - 0.15));
    }
    return jmax (1, tempo.bars);
}

double DrumCloner::curBpm() const
{
    if (manualBpm > 0.0) return manualBpm;
    if (barsBox.getSelectedId() != 100)
        return cloneLoopBpm (jmax (1, loop.getNumSamples() - tempo.startSample), rate, barsBox.getSelectedId());
    return tempo.bpm > 0.0 ? tempo.bpm : 120.0;
}

AudioBuffer<float> DrumCloner::alignedLoop() const
{
    const int len = (int) std::round (curBars() * 4 * PPQ * samplesPerTick());
    AudioBuffer<float> b (loop.getNumChannels(), jmax (1, len));
    b.clear();
    const int n = jmin (len, loop.getNumSamples() - tempo.startSample);
    for (int c = 0; c < loop.getNumChannels(); ++c) if (n > 0) b.copyFrom (c, 0, loop, c, tempo.startSample, n);
    return b;
}

void DrumCloner::analyse()
{
    hits.clear();
    if (loop.getNumSamples() > 0)
    {
        CloneSettings cs;
        cs.bars = curBars();
        cs.bpm = curBpm();
        cs.startSample = tempo.startSample;
        cs.sensitivity = (float) sens.getValue() / 100.0f;
        static const int q[] = { 0, PPQ / 2, PPQ / 4, PPQ / 8, PPQ / 6 };
        cs.quantize = q[jlimit (0, 4, quantBox.getSelectedItemIndex())];
        cs.quantizeStrength = (float) strength.getValue() / 100.0f;
        cs.layeredHats = layered.getToggleState();
        hits = cloneDrumLoop (loop, rate, cs);
        bpmSlider.setValue (curBpm(), dontSendNotification);
    }
    updateInfo();
    repaint();
}

void DrumCloner::updateInfo()
{
    if (loop.getNumSamples() == 0)
    {
        info.setText ("Carga o arrastra un loop de bateria (tambien desde el navegador de samples).", dontSendNotification);
        return;
    }
    const int bars = curBars();
    std::array<int, numRoles> count {};
    for (auto& h : hits) ++count[(size_t) h.role];
    String s = loopName + "  |  " + String (curBpm(), 2) + " BPM" + (manualBpm > 0 ? " (manual)" : tempo.fromLength ? " (exacto)" : " (detectado)") + ", " + String (bars) + (bars == 1 ? " compas" : " compases") + "  |  " + String ((int) hits.size()) + " golpes: ";
    for (int r = 0; r < numRoles; ++r) if (count[(size_t) r] > 0) s << cloneRoleNames()[r] << " " << count[(size_t) r] << "  ";
    info.setText (s + "  (clic en un golpe: cambiar su sonido o quitarlo)", dontSendNotification);
}

Rectangle<int> DrumCloner::waveArea() const { return getLocalBounds().reduced (10).withTrimmedTop (76).withHeight (200); }

void DrumCloner::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto r = waveArea();
    g.setColour (theme::waveBg);
    g.fillRect (r);
    if (loop.getNumSamples() > 0)
    {
        const float mid = (float) r.getCentreY(), h = r.getHeight() * 0.46f;
        const int len = loop.getNumSamples();
        g.setColour (theme::wave.withAlpha (0.7f));
        for (int x = 0; x < r.getWidth(); ++x)
        {
            const int s0 = (int) ((int64) x * len / r.getWidth()), s1 = jmax (s0 + 1, (int) ((int64) (x + 1) * len / r.getWidth()));
            float mn = 0, mx = 0;
            for (int c = 0; c < loop.getNumChannels(); ++c)
            {
                auto rg = FloatVectorOperations::findMinAndMax (loop.getReadPointer (c, s0), jmin (s1, len) - s0);
                mn = jmin (mn, rg.getStart()); mx = jmax (mx, rg.getEnd());
            }
            g.drawVerticalLine (r.getX() + x, mid - mx * h, mid - mn * h + 1.0f);
        }
        // rejilla de semicorcheas
        const int bars = curBars();
        const double sp16 = samplesPerTick() * PPQ / 4.0;
        for (int st = 0; st <= bars * 16; ++st)
        {
            const double smp = tempo.startSample + st * sp16;
            if (smp > len) break;
            const float x = r.getX() + (float) (smp / len) * r.getWidth();
            g.setColour (Colours::white.withAlpha (st % 16 == 0 ? 0.3f : st % 4 == 0 ? 0.14f : 0.05f));
            g.drawVerticalLine ((int) x, (float) r.getY(), (float) r.getBottom());
        }
        // golpes: una fila por papel debajo de la onda y una linea sobre ella
        for (auto& hit : hits)
        {
            const float x = r.getX() + (float) hit.sample / len * r.getWidth();
            const auto col = roleColours[(int) hit.role];
            g.setColour (col.withAlpha (0.8f));
            g.drawVerticalLine ((int) x, (float) r.getY(), (float) r.getBottom());
            const int row = (int) hit.role;
            const float y = (float) r.getBottom() + 6 + row * 13;
            g.fillEllipse (x - 4, y, 9, 9 * (0.5f + 0.5f * hit.velocity / 127.0f));
        }
    }
    else
    {
        g.setColour (theme::textDim);
        g.drawText ("Arrastra aqui un loop de bateria", r, Justification::centred);
    }
    theme::drawBevel (g, r.expanded (1), true);
    // leyenda de filas
    g.setFont (theme::uiFont (10.0f));
    for (int row = 0; row < numRoles; ++row)
    {
        g.setColour (roleColours[row].withAlpha (0.25f));
        g.drawHorizontalLine (r.getBottom() + 10 + row * 13, (float) r.getX(), (float) r.getRight());
    }
}

void DrumCloner::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto t1 = r.removeFromTop (30);
    loadBtn.setBounds (t1.removeFromLeft (120)); t1.removeFromLeft (6);
    playOrigBtn.setBounds (t1.removeFromLeft (130)); t1.removeFromLeft (6);
    barsBox.setBounds (t1.removeFromLeft (170)); t1.removeFromLeft (6);
    sens.setBounds (t1.removeFromLeft (170)); t1.removeFromLeft (6);
    layered.setBounds (t1);
    r.removeFromTop (6);
    auto t2 = r.removeFromTop (30);
    quantBox.setBounds (t2.removeFromLeft (300)); t2.removeFromLeft (6);
    strength.setBounds (t2.removeFromLeft (200)); t2.removeFromLeft (6);
    bpmSlider.setBounds (t2.removeFromLeft (150)); t2.removeFromLeft (4);
    bpmHalfBtn.setBounds (t2.removeFromLeft (30)); t2.removeFromLeft (2);
    bpmDoubleBtn.setBounds (t2.removeFromLeft (30)); t2.removeFromLeft (2);
    bpmAutoBtn.setBounds (t2.removeFromLeft (70));
    stopBtn.setBounds (t2.removeFromRight (70)); t2.removeFromRight (6);
    playCloneBtn.setBounds (t2.removeFromRight (150));
    r.removeFromTop (210 + numRoles * 13 + 8);
    info.setBounds (r.removeFromTop (24));
    r.removeFromTop (4);
    auto bottom = r.removeFromBottom (34);
    createBtn.setBounds (bottom.removeFromRight (180));
    bottom.removeFromRight (8);
    destBox.setBounds (bottom.removeFromLeft (300)); bottom.removeFromLeft (8);
    keepOrig.setBounds (bottom.removeFromLeft (300));
    setTempo.setBounds (bottom);
    r.removeFromBottom (6);
    const int cols = 2, rowH = 28;
    const int cw = r.getWidth() / cols;
    for (int i = 0; i < numRoles; ++i)
    {
        Rectangle<int> cell (r.getX() + (i % cols) * cw, r.getY() + (i / cols) * (rowH + 4), cw - 10, rowH);
        roleLabels[i]->setBounds (cell.removeFromLeft (110));
        listenBtns[i]->setBounds (cell.removeFromRight (80));
        cell.removeFromRight (4);
        sourceBoxes[i]->setBounds (cell);
    }
}

void DrumCloner::mouseDown (const MouseEvent& e)
{
    const auto r = waveArea().withBottom (waveArea().getBottom() + 6 + numRoles * 13);
    if (! r.contains (e.getPosition()) || hits.empty()) return;
    const int len = loop.getNumSamples();
    int best = -1;
    float bestD = 8.0f;
    for (int i = 0; i < (int) hits.size(); ++i)
    {
        const float x = waveArea().getX() + (float) hits[(size_t) i].sample / len * waveArea().getWidth();
        if (std::abs (x - e.position.x) < bestD) { bestD = std::abs (x - e.position.x); best = i; }
    }
    if (best < 0) return;
    engine.previewAudio (std::make_shared<const AudioBuffer<float>> (hitSlice (hits[(size_t) best])), rate);
    PopupMenu m;
    m.addSectionHeader ("Golpe " + String (best + 1) + ": " + cloneRoleNames()[(int) hits[(size_t) best].role]);
    for (int role = 0; role < numRoles; ++role)
        m.addItem ("Es: " + cloneRoleNames()[role], true, role == (int) hits[(size_t) best].role, [this, best, role] {
            if (isPositiveAndBelow (best, (int) hits.size())) { hits[(size_t) best].role = (CloneRole) role; updateInfo(); repaint(); }
        });
    m.addSeparator();
    m.addItem ("Quitar este golpe", [this, best] { if (isPositiveAndBelow (best, (int) hits.size())) { hits.erase (hits.begin() + best); updateInfo(); repaint(); } });
    m.showMenuAsync (PopupMenu::Options().withMousePosition());
}

AudioBuffer<float> DrumCloner::hitSlice (const ClonedHit& h) const
{
    // desde el golpe hasta el siguiente golpe (de cualquier papel), como maximo 1,5 s
    int end = loop.getNumSamples();
    for (auto& o : hits) if (o.sample > h.sample + 32) end = jmin (end, o.sample);
    end = jmin (end, h.sample + (int) (rate * 1.5));
    return chop::slice (loop, h.sample, jmax (h.sample + 64, end), rate);
}

AudioBuffer<float> DrumCloner::replacementFor (int role, double& outRate)
{
    outRate = 44100.0;
    const int src = sourceBoxes[role]->getSelectedItemIndex();
    if (sourceBoxes[role]->getText().startsWith ("Archivo: ") && roleFiles[(size_t) role].existsAsFile())
    {
        std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (roleFiles[(size_t) role]));
        if (r != nullptr)
        {
            const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 20.0));
            AudioBuffer<float> b ((int) jlimit (1u, 2u, r->numChannels), len);
            r->read (&b, 0, len, 0, true, true);
            outRate = r->sampleRate;
            return b;
        }
    }
    if (src == 0)
    {
        // el golpe mas fuerte de ese papel en el loop
        const ClonedHit* best = nullptr;
        for (auto& h : hits) if ((int) h.role == role && (best == nullptr || h.velocity > best->velocity)) best = &h;
        if (best != nullptr) { outRate = rate; return hitSlice (*best); }
        return {};
    }
    if (src == 1)
    {
        const auto p = engine.getDrumSampler().getPad (engine.padBank.load() * 16 + rolePads[role]);
        if (p.original == nullptr) return {};
        outRate = p.originalRate;
        return AudioBuffer<float> (*p.original);
    }
    if (src >= 2 && src <= 4)
    {
        DrumMachine dm (src == 2 ? DrumMachine::m808 : src == 3 ? DrumMachine::m909 : DrumMachine::m707);
        const auto pr = dm.getPresets();
        if (! pr.empty()) dm.applyPreset (pr.front().name);
        return dm.renderHit (roleDrums[role], 44100.0);
    }
    return {};
}

int DrumCloner::createClone()
{
    if (loop.getNumSamples() == 0 || hits.empty()) return 0;
    const int bars = curBars();
    const bool toRack = destBox.getSelectedItemIndex() == 0;
    std::array<bool, numRoles> used {};
    for (auto& h : hits) used[(size_t) h.role] = true;
    const int seqBefore = (int) engine.edit().size();
    owner.newSequence (false);
    if ((int) engine.edit().size() == seqBefore) return 0;   // limite de 99 secuencias
    auto& sq = engine.currentSequence();
    sq.bars = bars;
    sq.beatsPerBar = 4;
    sq.name = "Clon " + loopName.substring (0, 14);
    engine.ensureTracks();
    int made = 0;
    if (toRack)
    {
        std::array<int, numRoles> chanOf;
        chanOf.fill (-1);
        for (int role = 0; role < numRoles; ++role)
        {
            if (! used[(size_t) role] || engine.getNumInstruments() >= SequencerEngine::maxChannels) continue;
            double sr = 44100.0;
            auto b = replacementFor (role, sr);
            if (b.getNumSamples() == 0) continue;
            auto sc = std::make_unique<SampleChannel>();
            sc->set ("poly", role == (int) CloneRole::closedHat || role == (int) CloneRole::openHat ? 1.0f : 8.0f);
            sc->set ("release", 120.0f);
            sc->set ("sustain", 1.0f);
            sc->setSample (std::move (b), sr, cloneRoleNames()[role] + " (clon)");
            chanOf[(size_t) role] = engine.addInstrument (std::move (sc));
            ++made;
        }
        int origChan = -1;
        if (keepOrig.getToggleState() && engine.getNumInstruments() < SequencerEngine::maxChannels)
        {
            auto sc = std::make_unique<SampleChannel>();
            sc->setSample (alignedLoop(), rate, "Loop original: " + loopName.substring (0, 12));
            origChan = engine.addInstrument (std::move (sc));
            engine.channelMute[(size_t) origChan] = true;   // silenciado: activalo para comparar
        }
        engine.ensureTracks();
        auto& sq2 = engine.currentSequence();
        for (auto& h : hits)
        {
            const int ch = chanOf[(size_t) h.role];
            if (! isPositiveAndBelow (ch, (int) sq2.tracks.size())) continue;
            Note n;
            n.tick = h.tick; n.length = noteLengthFor ((size_t) (&h - hits.data())); n.note = 60; n.velocity = h.velocity; n.id = engine.nextNoteId();
            sq2.tracks[(size_t) ch].notes.push_back (n);
        }
        if (isPositiveAndBelow (origChan, (int) sq2.tracks.size()))
        {
            Note n;
            n.tick = 0; n.length = (int) sq2.lengthTicks(); n.note = 60; n.velocity = 100; n.id = engine.nextNoteId();
            sq2.tracks[(size_t) origChan].notes.push_back (n);
        }
        for (auto& t : sq2.tracks) t.sort();
    }
    else
    {
        auto& smp = engine.getDrumSampler();
        const int base = engine.padBank.load() * 16;
        for (int role = 0; role < numRoles; ++role)
        {
            if (! used[(size_t) role]) continue;
            double sr = 44100.0;
            auto b = replacementFor (role, sr);
            if (b.getNumSamples() == 0) continue;
            smp.setPadSample (base + role, std::move (b), sr, cloneRoleNames()[role].substring (0, 10));
            if (role == (int) CloneRole::closedHat || role == (int) CloneRole::openHat)
            {
                auto p = smp.getPad (base + role); p.muteGroup = 1; smp.setPad (base + role, p);
            }
            ++made;
        }
        if (keepOrig.getToggleState())
        {
            smp.setPadSample (base + 15, alignedLoop(), rate, "Loop orig");
            smp.padMute[(size_t) (base + 15)] = true;
        }
        auto& sq2 = engine.currentSequence();
        for (auto& h : hits)
        {
            Note n;
            n.tick = h.tick; n.length = PPQ / 4; n.note = PadSampler::baseNote + base + (int) h.role; n.velocity = h.velocity; n.id = engine.nextNoteId();
            sq2.tracks[0].notes.push_back (n);
        }
        if (keepOrig.getToggleState())
        {
            Note n;
            n.tick = 0; n.length = (int) sq2.lengthTicks(); n.note = PadSampler::baseNote + base + 15; n.velocity = 100; n.id = engine.nextNoteId();
            sq2.tracks[0].notes.push_back (n);
        }
        sq2.tracks[0].sort();
    }
    if (setTempo.getToggleState()) engine.setTempo (curBpm());
    engine.commit();
    owner.edited();
    owner.refreshAll();
    return made;
}
}

namespace syntri
{
int DrumCloner::noteLengthFor (size_t i) const
{
    // la nota dura hasta el siguiente golpe del mismo sonido (asi el sample suena entero), entre 1/16 y 2 tiempos
    const auto& h = hits[i];
    int64 next = -1;
    for (auto& o : hits)
        if (o.role == h.role && o.tick > h.tick && (next < 0 || o.tick < next)) next = o.tick;
    const int64 len = next > 0 ? next - h.tick : PPQ * 2;
    return (int) jlimit ((int64) (PPQ / 4), (int64) (PPQ * 2), len);
}

AudioBuffer<float> DrumCloner::renderClone()
{
    const int len = loop.getNumSamples();
    if (len == 0) return {};
    const int bars = curBars();
    const double samplesPerTick = this->samplesPerTick();
    AudioBuffer<float> out (2, (int) std::round (bars * 4 * PPQ * samplesPerTick) + (int) (rate * 1.0));
    out.clear();
    std::array<AudioBuffer<float>, numRoles> sounds;
    for (int role = 0; role < numRoles; ++role)
    {
        double sr = rate;
        auto b = replacementFor (role, sr);
        if (b.getNumSamples() == 0) continue;
        if (std::abs (sr - rate) > 1.0)
        {
            // conversion de frecuencia lineal al ritmo del loop
            const double ratio = sr / rate;
            AudioBuffer<float> rs (b.getNumChannels(), jmax (1, (int) (b.getNumSamples() / ratio)));
            for (int c = 0; c < b.getNumChannels(); ++c)
                for (int i = 0; i < rs.getNumSamples(); ++i)
                {
                    const double p = i * ratio;
                    const int k = (int) p;
                    const float f = (float) (p - k);
                    const float a = b.getSample (c, jmin (k, b.getNumSamples() - 1)), z = b.getSample (c, jmin (k + 1, b.getNumSamples() - 1));
                    rs.setSample (c, i, a + (z - a) * f);
                }
            b = std::move (rs);
        }
        sounds[(size_t) role] = std::move (b);
    }
    for (size_t i = 0; i < hits.size(); ++i)
    {
        const auto& h = hits[i];
        const auto& snd = sounds[(size_t) h.role];
        if (snd.getNumSamples() == 0) continue;
        const int at = (int) std::round (h.tick * samplesPerTick);
        const int maxLen = (int) (noteLengthFor (i) * samplesPerTick + rate * 0.12);   // como en el rack: hasta el siguiente golpe + liberacion
        const int n = jmin (snd.getNumSamples(), maxLen, out.getNumSamples() - at);
        if (n <= 0 || at < 0) continue;
        const float g = 0.25f + 0.75f * h.velocity / 127.0f;
        for (int c = 0; c < 2; ++c)
        {
            const int sc = jmin (c, snd.getNumChannels() - 1);
            out.addFrom (c, at, snd, sc, 0, n, g);
            // fundido final corto para no chasquear
            const int fade = jmin (n, (int) (rate * 0.01));
            for (int k = 0; k < fade; ++k)
                out.addSample (c, at + n - fade + k, -snd.getSample (sc, n - fade + k) * g * (float) k / fade);
        }
    }
    const float pk = out.getMagnitude (0, out.getNumSamples());
    if (pk > 0.98f) out.applyGain (0.98f / pk);
    return out;
}
}
