#include "ui/GrooveWindow.h"
#include "ui/InAppWindow.h"
#include "ui/CreateView.h"

namespace syntri
{
using namespace juce;
using namespace syntri::seq;

GrooveWindow::GrooveWindow (SequencerEngine& e, CreateView& o, AudioFormatManager& f) : engine (e), owner (o), formats (f)
{
    title.setText ("GROOVE: plantillas de tiempo y dinamica (opcionales, por canal y por bloque de la Playlist)", dontSendNotification);
    title.setFont (theme::uiFont (14.0f, true));
    info.setFont (theme::uiFont (12.0f));
    info.setJustificationType (Justification::topLeft);
    report.setFont (theme::monoFont (12.0f));
    report.setColour (Label::textColourId, Colour (0xff7dff9a));
    report.setJustificationType (Justification::topLeft);
    current.setFont (theme::uiFont (12.0f));
    current.setColour (Label::textColourId, theme::textDim);
    list.setRowHeight (20);
    list.setColour (ListBox::backgroundColourId, Colour (0xff1a1f25));
    for (Component* c : { (Component*) &title, (Component*) &list, (Component*) &info, (Component*) &report, (Component*) &analyzeBtn, (Component*) &bpmLbl,
                          (Component*) &bpmHint, (Component*) &gridLbl, (Component*) &gridBox, (Component*) &adoptTempo, (Component*) &chanLbl, (Component*) &chanBox,
                          (Component*) &amountLbl, (Component*) &amount, (Component*) &velLbl, (Component*) &velAmt, (Component*) &applyBtn, (Component*) &applyAllBtn,
                          (Component*) &removeBtn, (Component*) &removeAllBtn, (Component*) &deleteBtn, (Component*) &renameBtn, (Component*) &current })
        addAndMakeVisible (c);
    bpmHint.setRange (0.0, 250.0, 0.01);
    bpmHint.setValue (0.0, dontSendNotification);
    gridBox.addItemList ({ "Automatica", "Corcheas (1/8)", "Semicorcheas (1/16)", "Tresillos de 1/8", "Tresillos de 1/16" }, 1);
    gridBox.setSelectedItemIndex (0, dontSendNotification);
    adoptTempo.setToggleState (true, dontSendNotification);
    amount.setRange (0.0, 100.0, 1.0);
    amount.setValue (100.0, dontSendNotification);
    amount.setTextValueSuffix (" %");
    velAmt.setRange (0.0, 100.0, 1.0);
    velAmt.setValue (50.0, dontSendNotification);
    velAmt.setTextValueSuffix (" %");
    analyzeBtn.setColour (TextButton::buttonColourId, Colour (0xff2c5a3a));

    analyzeBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Loop de percusion a analizar", File(), formats.getWildcardForAllFormats());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc) {
            if (fc.getResult().existsAsFile()) analyzeFile (fc.getResult());
        });
    };
    applyBtn.onClick = [this] {
        const int ch = chosenChannel(), g = selected();
        if (! isPositiveAndBelow (ch, SequencerEngine::maxChannels) || ! isPositiveAndBelow (g, (int) engine.grooves.size())) return;
        engine.channelGroove[(size_t) ch] = { g, (float) amount.getValue() / 100.0f, (float) velAmt.getValue() / 100.0f };
        changed();
    };
    applyAllBtn.onClick = [this] {
        const int g = selected();
        if (! isPositiveAndBelow (g, (int) engine.grooves.size())) return;
        for (int c = 0; c < engine.getNumInstruments() && c < SequencerEngine::maxChannels; ++c)
            engine.channelGroove[(size_t) c] = { g, (float) amount.getValue() / 100.0f, (float) velAmt.getValue() / 100.0f };
        changed();
    };
    removeBtn.onClick = [this] {
        const int ch = chosenChannel();
        if (isPositiveAndBelow (ch, SequencerEngine::maxChannels)) engine.channelGroove[(size_t) ch].groove = -1;
        changed();
    };
    removeAllBtn.onClick = [this] { for (auto& g : engine.channelGroove) g.groove = -1; changed(); };
    deleteBtn.onClick = [this] {
        const int g = selected();
        if (! isPositiveAndBelow (g, (int) engine.grooves.size()) || engine.grooves[(size_t) g].factory) return;
        engine.grooves.erase (engine.grooves.begin() + g);
        // los indices posteriores bajan uno
        auto fix = [g] (int& idx) { if (idx == g) idx = -1; else if (idx > g) --idx; };
        for (auto& s : engine.channelGroove) fix (s.groove);
        for (auto& c : engine.editSong().clips) if (c.groove >= 0) { if (c.groove == g) c.groove = -2; else if (c.groove > g) --c.groove; }
        list.updateContent();
        changed();
    };
    renameBtn.onClick = [this] {
        const int g = selected();
        if (! isPositiveAndBelow (g, (int) engine.grooves.size())) return;
        auto* w = new InAppAlert ("Renombrar groove", {}, MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", engine.grooves[(size_t) g].name, "Nombre:");
        w->addButton ("Aceptar", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Cancelar", 0, KeyPress (KeyPress::escapeKey));
        w->enterModalState (true, ModalCallbackFunction::create ([this, w, g] (int r) {
            if (r == 1 && isPositiveAndBelow (g, (int) engine.grooves.size()))
            {
                engine.grooves[(size_t) g].name = w->getTextEditorContents ("name").trim();
                engine.grooves[(size_t) g].factory = false; // una plantilla renombrada se guarda con el proyecto
                list.repaint();
                changed();
            }
        }), true);
    };
    chanBox.onChange = [this] {
        const int ch = chosenChannel();
        if (isPositiveAndBelow (ch, SequencerEngine::maxChannels))
        {
            const auto& s = engine.channelGroove[(size_t) ch];
            if (s.groove >= 0) list.selectRow (s.groove);
            amount.setValue (s.amount * 100.0, dontSendNotification);
            velAmt.setValue (s.velAmount * 100.0, dontSendNotification);
        }
        refreshInfo();
    };
    refreshChannels();
    list.updateContent();
    list.selectRow (0);
    setSize (980, 640);
}

void GrooveWindow::refreshChannels()
{
    const int keep = chanBox.getSelectedId();
    chanBox.clear (dontSendNotification);
    for (int c = 0; c < engine.getNumInstruments() && c < SequencerEngine::maxChannels; ++c)
    {
        String nm = owner.channelName (c);
        const auto& s = engine.channelGroove[(size_t) c];
        if (isPositiveAndBelow (s.groove, (int) engine.grooves.size()))
            nm << "   [groove: " << engine.grooves[(size_t) s.groove].name << " " << roundToInt (s.amount * 100) << " %]";
        chanBox.addItem (nm, c + 1);
    }
    chanBox.setSelectedId (keep > 0 ? keep : jlimit (1, chanBox.getNumItems(), engine.selectedChannel.load() + 1), dontSendNotification);
}

void GrooveWindow::refreshInfo()
{
    const int g = selected();
    if (isPositiveAndBelow (g, (int) engine.grooves.size()))
    {
        const auto& gr = engine.grooves[(size_t) g];
        info.setText (gr.name + "\n" + gr.description + "\nRejilla: " + String (gr.stepsPerBar) + " pasos por compas x " + String (gr.bars)
                          + "   Swing equivalente: " + String (gr.swingPercent(), 1) + " %"
                          + (gr.machinePPQ > 0 ? "   Resolucion: " + String (gr.machinePPQ) + " PPQ" : String()),
                      dontSendNotification);
        deleteBtn.setEnabled (! gr.factory);
    }
    const int ch = chosenChannel();
    String cur;
    int using_ = 0;
    for (int c = 0; c < engine.getNumInstruments() && c < SequencerEngine::maxChannels; ++c)
        if (engine.channelGroove[(size_t) c].groove >= 0) ++using_;
    if (isPositiveAndBelow (ch, SequencerEngine::maxChannels))
    {
        const auto& s = engine.channelGroove[(size_t) ch];
        cur = "Canal elegido: " + (isPositiveAndBelow (s.groove, (int) engine.grooves.size()) ? engine.grooves[(size_t) s.groove].name + " (" + String (roundToInt (s.amount * 100)) + " %)"
                                                                                                : String ("sin groove"));
    }
    current.setText (cur + "     Canales con groove: " + String (using_) + "     En la Playlist: clic derecho en un bloque > Groove", dontSendNotification);
}

void GrooveWindow::changed()
{
    engine.commit();
    owner.edited();
    refreshChannels();
    refreshInfo();
    repaint();
}

void GrooveWindow::analyzeFile (const File& f)
{
    std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr) { report.setText ("No se pudo leer " + f.getFileName(), dontSendNotification); return; }
    const int len = (int) std::min<int64> (r->lengthInSamples, (int64) (r->sampleRate * 60.0));
    AudioBuffer<float> buf ((int) jlimit (1u, 2u, r->numChannels), len);
    r->read (&buf, 0, len, 0, true, true);
    static const int grids[] = { 0, 8, 16, 12, 24 };
    const auto a = analyzeLoop (buf, r->sampleRate, bpmHint.getValue(), grids[jlimit (0, 4, gridBox.getSelectedItemIndex())]);
    if (a.groove.offset.empty()) { report.setText (a.report, dontSendNotification); return; }
    auto g = a.groove;
    g.name = f.getFileNameWithoutExtension() + " (" + String (a.bpm, 1) + " BPM)";
    g.factory = false;
    engine.grooves.push_back (g);
    list.updateContent();
    list.selectRow ((int) engine.grooves.size() - 1);
    list.scrollToEnsureRowIsOnscreen ((int) engine.grooves.size() - 1);
    lastOnsets = a.onsetTimes;
    lastLoopSec = len / r->sampleRate;
    String rep = f.getFileName() + "\n" + a.report;
    if (adoptTempo.getToggleState())
    {
        engine.setTempo (std::round (a.bpm * 100.0) / 100.0);
        rep << "\nTempo del proyecto: " << String (a.bpm, 2) << " BPM";
    }
    rep << "\nPulsa 'Aplicar al canal' para usarlo.";
    report.setText (rep, dontSendNotification);
    changed();
    owner.refreshAll();
}

void GrooveWindow::paintListBoxItem (int row, Graphics& g, int w, int h, bool sel)
{
    if (! isPositiveAndBelow (row, (int) engine.grooves.size())) return;
    const auto& gr = engine.grooves[(size_t) row];
    if (sel) g.fillAll (Colour (0xff1e5a34));
    g.setColour (gr.factory ? theme::text : Colour (0xff7dff9a));
    g.setFont (theme::uiFont (12.0f, ! gr.factory));
    g.drawText (gr.name, 6, 0, w - 8, h, Justification::centredLeft, true);
}

void GrooveWindow::paint (Graphics& g)
{
    g.fillAll (theme::background);
    // grafico de la plantilla: desplazamiento de cada paso (arriba) y dinamica (abajo)
    const int gi = selected();
    auto r = graphArea;
    g.setColour (Colours::black);
    g.fillRect (r);
    if (! isPositiveAndBelow (gi, (int) engine.grooves.size())) return;
    const auto& gr = engine.grooves[(size_t) gi];
    const int N = gr.numSteps();
    if (N <= 0) return;
    auto top = r.removeFromTop (r.getHeight() * 2 / 3).reduced (8, 10);
    auto bottom = r.reduced (8, 6);
    const float stepW = (float) top.getWidth() / N;
    const double half = gr.gridTicks() * 0.5;
    g.setFont (theme::monoFont (9.0f));
    for (int k = 0; k <= N; ++k)
    {
        const float x = top.getX() + k * stepW;
        const bool beat = k % jmax (1, gr.stepsPerBar / 4) == 0;
        g.setColour (k % gr.stepsPerBar == 0 ? Colour (0xff4a5868) : beat ? Colour (0xff2e3844) : Colour (0xff1c232b));
        g.drawVerticalLine ((int) x, (float) top.getY(), (float) bottom.getBottom());
    }
    g.setColour (theme::textDim);
    g.drawText ("tarde", top.getX() + 2, top.getY(), 40, 12, Justification::left);
    g.drawText ("antes", top.getX() + 2, top.getBottom() - 12, 40, 12, Justification::left);
    g.drawHorizontalLine (top.getCentreY(), (float) top.getX(), (float) top.getRight());
    for (int k = 0; k < N; ++k)
    {
        const float off = k < (int) gr.offset.size() ? gr.offset[(size_t) k] : 0.0f;
        const float x = top.getX() + k * stepW;
        const float y = top.getCentreY() - (float) (off / half) * top.getHeight() * 0.5f;
        g.setColour (Colour (0xff00ff66));
        g.drawLine (x, (float) top.getCentreY(), x, y, 2.0f);
        g.fillEllipse (x - 4, y - 4, 8, 8);
        if (std::abs (off) > 0.05f)
        {
            g.setColour (theme::text);
            g.drawText (String (off, 1), (int) x - 16, off > 0 ? (int) y - 16 : (int) y + 4, 32, 12, Justification::centred);
        }
        const float vv = k < (int) gr.velocity.size() ? gr.velocity[(size_t) k] : 1.0f;
        const float bh = jlimit (0.0f, 1.0f, vv / 1.6f) * bottom.getHeight();
        g.setColour (Colour (0xffffa040));
        g.fillRect (x + 2, bottom.getBottom() - bh, jmax (2.0f, stepW - 4), bh);
    }
    g.setColour (theme::textDim);
    g.drawText ("Desplazamiento por paso (ticks de 96 PPQ)", top.getRight() - 260, top.getY(), 258, 12, Justification::right);
    g.drawText ("Dinamica", bottom.getRight() - 120, bottom.getY(), 118, 12, Justification::right);
}

void GrooveWindow::resized()
{
    auto r = getLocalBounds().reduced (10);
    title.setBounds (r.removeFromTop (24));
    auto left = r.removeFromLeft (280);
    list.setBounds (left.removeFromTop (left.getHeight() - 60));
    left.removeFromTop (6);
    auto lb = left.removeFromTop (26);
    renameBtn.setBounds (lb.removeFromLeft (130));
    lb.removeFromLeft (6);
    deleteBtn.setBounds (lb);
    r.removeFromLeft (10);
    info.setBounds (r.removeFromTop (54));
    graphArea = r.removeFromTop (190);
    r.removeFromTop (8);
    auto a1 = r.removeFromTop (28);
    analyzeBtn.setBounds (a1.removeFromLeft (330));
    a1.removeFromLeft (10);
    bpmLbl.setBounds (a1.removeFromLeft (150));
    bpmHint.setBounds (a1.removeFromLeft (130));
    auto a2 = r.removeFromTop (28);
    gridLbl.setBounds (a2.removeFromLeft (60));
    gridBox.setBounds (a2.removeFromLeft (190));
    a2.removeFromLeft (10);
    adoptTempo.setBounds (a2);
    report.setBounds (r.removeFromTop (78));
    r.removeFromTop (4);
    auto c1 = r.removeFromTop (28);
    chanLbl.setBounds (c1.removeFromLeft (50));
    chanBox.setBounds (c1);
    auto c2 = r.removeFromTop (28);
    amountLbl.setBounds (c2.removeFromLeft (120));
    amount.setBounds (c2.removeFromLeft (220));
    c2.removeFromLeft (10);
    velLbl.setBounds (c2.removeFromLeft (70));
    velAmt.setBounds (c2.removeFromLeft (220));
    r.removeFromTop (4);
    auto c3 = r.removeFromTop (28);
    for (auto* b : { &applyBtn, &applyAllBtn, &removeBtn, &removeAllBtn })
    {
        b->setBounds (c3.removeFromLeft (b == &applyAllBtn ? 190 : 140));
        c3.removeFromLeft (6);
    }
    current.setBounds (r.removeFromTop (24));
}
}
