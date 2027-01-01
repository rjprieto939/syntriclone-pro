#include "ui/KitBuilder.h"
#include "ui/CreateView.h"
#include "ui/InAppWindow.h"
#include "seq/BeatProject.h"
#include "seq/KitImport.h"

namespace syntri
{
using namespace juce;
using namespace seq;

File KitBuilder::kitsDir() { return BeatProject::programDir(); }

KitBuilder::KitBuilder (SequencerEngine& e, CreateView& o, AudioFormatManager& fm) : engine (e), owner (o), formats (fm)
{
    for (Component* c : { (Component*) &kitName, (Component*) &newBtn, (Component*) &saveBtn, (Component*) &folderBtn, (Component*) &loadSampleBtn,
                          (Component*) &clearPadBtn, (Component*) &deleteKitBtn, (Component*) &loadKitBtn, (Component*) &kitList, (Component*) &level,
                          (Component*) &tune, (Component*) &pan, (Component*) &muteGroup, (Component*) &oneShot, (Component*) &levelLbl,
                          (Component*) &tuneLbl, (Component*) &panLbl, (Component*) &groupLbl, (Component*) &status })
        addAndMakeVisible (c);
    kitName.setText ("Mi kit");
    kitName.setTooltip ("Nombre del kit");
    saveBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    status.setColour (Label::textColourId, theme::lcdText);
    status.setFont (theme::uiFont (12.0f, true));
    for (int b = 0; b < 4; ++b)
    {
        auto& bb = bankBtns[(size_t) b];
        bb.setButtonText (String::charToString ((juce_wchar) ('A' + b)));
        bb.setTooltip ("Banco " + String::charToString ((juce_wchar) ('A' + b)) + " (pads " + String::charToString ((juce_wchar) ('A' + b)) + "01-16)");
        bb.setRadioGroupId (771);
        bb.setClickingTogglesState (true);
        bb.onClick = [this, b] { bank = b; selectPad (b * 16 + selected % 16); repaint(); };
        addAndMakeVisible (bb);
    }
    bank = jlimit (0, 3, engine.padBank.load());
    bankBtns[(size_t) bank].setToggleState (true, dontSendNotification);
    selected = bank * 16;

    level.setRange (0.0, 1.0, 0.01);
    tune.setRange (-24.0, 24.0, 0.01);
    tune.setTextValueSuffix (" st");
    pan.setRange (-1.0, 1.0, 0.01);
    muteGroup.addItem ("Ninguno", 1);
    for (int g = 1; g <= 32; ++g) muteGroup.addItem ("Grupo " + String (g), g + 1);
    for (auto* s : { &level, &tune, &pan }) s->onValueChange = [this] { applyControls(); };
    muteGroup.onChange = [this] { applyControls(); };
    oneShot.onClick = [this] { applyControls(); };

    newBtn.setTooltip ("Vacia los 64 pads para empezar un kit desde cero");
    newBtn.onClick = [this] {
        auto& smp = engine.getDrumSampler();
        for (int p = 0; p < PadSampler::numPads; ++p) smp.setPad (p, Pad());
        kitName.setText ("Kit nuevo");
        status.setText ("Kit vacio: arrastra samples a los pads", dontSendNotification);
        owner.refreshAll();
        syncControls();
        repaint();
    };
    saveBtn.onClick = [this] {
        const auto n = kitName.getText().trim();
        if (n.isEmpty()) { status.setText ("Ponle nombre al kit", dontSendNotification); return; }
        if (saveKit (n)) status.setText ("Kit guardado: " + n, dontSendNotification);
    };
    folderBtn.setTooltip ("Elige una carpeta: los samples se reparten solos en los pads del banco (bombo, caja, charles...)");
    folderBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Carpeta de samples para el kit", File(), "*");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c) {
            if (! c.getResult().isDirectory()) return;
            const auto r = importFolderKit (engine, c.getResult(), formats, bank * 16);
            kitName.setText (c.getResult().getFileName());
            status.setText (String (r.loaded) + " samples asignados al banco " + String::charToString ((juce_wchar) ('A' + bank)), dontSendNotification);
            owner.refreshAll();
            syncControls();
            repaint();
        });
    };
    loadSampleBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Sample para el pad " + padLabel (selected), File(), formats.getWildcardForAllFormats());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& c) {
            if (c.getResult().existsAsFile()) assign (selected, c.getResult());
        });
    };
    clearPadBtn.onClick = [this] {
        engine.getDrumSampler().setPad (selected, Pad());
        owner.refreshAll();
        syncControls();
        repaint();
    };
    loadKitBtn.onClick = [this] { loadKit (kitList.getSelectedRow()); };
    deleteKitBtn.onClick = [this] {
        const int row = kitList.getSelectedRow();
        if (! isPositiveAndBelow (row, kits.size())) return;
        const auto f = kits[row];
        if (f.isAChildOf (BeatProject::kitLibraryDir())) { status.setText ("Los kits XStudio no se borran desde aqui: guarda tu version con otro nombre", dontSendNotification); return; }
        f.getSiblingFile (f.getFileNameWithoutExtension() + " - muestras").deleteRecursively();
        f.deleteFile();
        status.setText ("Kit borrado: " + f.getFileNameWithoutExtension(), dontSendNotification);
        refreshKits();
    };
    kitList.setRowHeight (24);
    kitList.setColour (ListBox::backgroundColourId, Colour (0xff10151b));
    refreshKits();
    syncControls();
    setSize (1000, 620);
    startTimerHz (15);
}

KitBuilder::~KitBuilder() = default;

void KitBuilder::refreshKits()
{
    kits = kitsDir().findChildFiles (File::findFiles, false, "*.xsprog");
    std::sort (kits.begin(), kits.end(), [] (const File& a, const File& b) { return a.getFileName().compareIgnoreCase (b.getFileName()) < 0; });
    kits.addArray (BeatProject::kitLibraryPrograms());      // y los kits XStudio, detras de los propios
    kitList.updateContent();
    kitList.repaint();
}

void KitBuilder::loadKit (int row)
{
    if (! isPositiveAndBelow (row, kits.size())) return;
    String err;
    if (BeatProject::loadProgram (engine, kits[row], formats, err))
    {
        kitName.setText (kits[row].getFileNameWithoutExtension());
        status.setText ("Kit cargado: " + kits[row].getFileNameWithoutExtension() + (err.isNotEmpty() ? " (faltan muestras)" : ""), dontSendNotification);
        owner.refreshAll();
        syncControls();
        repaint();
    }
    else status.setText (err, dontSendNotification);
}

bool KitBuilder::saveKit (const String& name)
{
    kitsDir().createDirectory();
    String err;
    const auto f = kitsDir().getChildFile (File::createLegalFileName (name) + ".xsprog");
    if (! BeatProject::saveProgram (engine, f, err)) { status.setText (err, dontSendNotification); return false; }
    refreshKits();
    for (int i = 0; i < kits.size(); ++i) if (kits[i] == f) kitList.selectRow (i);
    return true;
}

bool KitBuilder::assign (int pad, const File& f)
{
    if (! isPositiveAndBelow (pad, PadSampler::numPads)) return false;
    String err;
    if (! BeatProject::loadPadSample (engine, pad, f, formats, err)) { status.setText (err, dontSendNotification); return false; }
    status.setText (padLabel (pad) + ": " + f.getFileNameWithoutExtension(), dontSendNotification);
    owner.refreshAll();
    selectPad (pad);
    repaint();
    return true;
}

void KitBuilder::itemDropped (const SourceDetails& d)
{
    const int p = padAt (d.localPosition);
    hoverPad = -1;
    if (p >= 0) assign (p, File (d.description.toString().fromFirstOccurrenceOf ("sample:", false, false)));
    repaint();
}

void KitBuilder::filesDropped (const StringArray& files, int x, int y)
{
    hoverPad = -1;
    int p = padAt ({ x, y });
    if (p < 0) return;
    // varios archivos: se reparten desde el pad donde se soltaron
    for (auto& path : files)
    {
        if (p >= (bank + 1) * 16) break;
        if (File (path).existsAsFile() && assign (p, File (path))) ++p;
    }
    repaint();
}

Rectangle<int> KitBuilder::padRect (int i) const
{
    const int local = i % 16, row = 3 - local / 4, col = local % 4;   // A01 abajo a la izquierda, como la MPC
    const int w = gridArea.getWidth() / 4, h = gridArea.getHeight() / 4;
    return { gridArea.getX() + col * w + 3, gridArea.getY() + row * h + 3, w - 6, h - 6 };
}

int KitBuilder::padAt (Point<int> p) const
{
    for (int i = bank * 16; i < bank * 16 + 16; ++i)
        if (padRect (i).contains (p)) return i;
    return -1;
}

void KitBuilder::selectPad (int pad)
{
    selected = jlimit (0, PadSampler::numPads - 1, pad);
    syncControls();
    repaint();
}

void KitBuilder::syncControls()
{
    const auto p = engine.getDrumSampler().getPad (selected);
    level.setValue (p.level, dontSendNotification);
    tune.setValue (p.tune, dontSendNotification);
    pan.setValue (p.pan, dontSendNotification);
    muteGroup.setSelectedId (p.muteGroup + 1, dontSendNotification);
    oneShot.setToggleState (p.oneShot, dontSendNotification);
}

void KitBuilder::applyControls()
{
    auto& smp = engine.getDrumSampler();
    auto p = smp.getPad (selected);
    p.level = (float) level.getValue();
    p.tune = (float) tune.getValue();
    p.pan = (float) pan.getValue();
    p.muteGroup = jmax (0, muteGroup.getSelectedId() - 1);
    p.oneShot = oneShot.getToggleState();
    smp.setPad (selected, p);
}

void KitBuilder::mouseDown (const MouseEvent& e)
{
    const int p = padAt (e.getPosition());
    if (p < 0) return;
    selectPad (p);
    const auto pad = engine.getDrumSampler().getPad (p);
    if (e.mods.isPopupMenu())
    {
        PopupMenu m;
        m.addSectionHeader ("Pad " + padLabel (p) + (pad.name.isNotEmpty() ? " - " + pad.name : String()));
        m.addItem ("Sample al pad...", [this] { loadSampleBtn.triggerClick(); });
        m.addItem ("Vaciar pad", pad.hasSound(), false, [this] { clearPadBtn.triggerClick(); });
        m.addItem ("Copiar a todos los pads vacios del banco (afinado en escala)", pad.hasSound(), false, [this, p] {
            auto& smp = engine.getDrumSampler();
            const auto src = smp.getPad (p);
            int semis = 1;
            for (int i = bank * 16; i < bank * 16 + 16; ++i)
                if (! smp.getPad (i).hasSound() && src.original != nullptr)
                {
                    smp.setPadSample (i, AudioBuffer<float> (*src.original), src.originalRate, src.name.substring (0, 8) + " +" + String (semis));
                    auto np = smp.getPad (i); np.tune = src.tune + (float) semis++; smp.setPad (i, np);
                }
            owner.refreshAll();
            repaint();
        });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition());
        return;
    }
    // clic: escucha el pad
    if (pad.original != nullptr) engine.previewAudio (pad.original, pad.originalRate);
}

void KitBuilder::paint (Graphics& g)
{
    g.fillAll (theme::background);
    g.setColour (theme::textDim);
    g.setFont (theme::uiFont (11.5f));
    g.drawText ("Arrastra samples desde el navegador (izquierda de CREAR) o desde Windows a un pad.  Clic: escuchar  -  clic derecho: opciones",
                gridArea.getX(), gridArea.getBottom() + 4, gridArea.getWidth(), 16, Justification::centredLeft);
    g.setColour (theme::text);
    g.setFont (theme::uiFont (13.0f, true));
    g.drawText ("MIS KITS", 10, 50, 260, 18, Justification::centredLeft);
    const auto& smp = engine.getDrumSampler();
    for (int i = bank * 16; i < bank * 16 + 16; ++i)
    {
        auto r = padRect (i).toFloat();
        const auto p = smp.getPad (i);
        const bool has = p.hasSound();
        ColourGradient gr (has ? Colour (0xff3a3f46) : Colour (0xff23272c), r.getX(), r.getY(), has ? Colour (0xff23262b) : Colour (0xff181b1f), r.getX(), r.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (r, 6.0f);
        if (i == hoverPad) { g.setColour (Colour (0xffffd21f).withAlpha (0.35f)); g.fillRoundedRectangle (r, 6.0f); }
        g.setColour (i == selected ? theme::wave : Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (r, 6.0f, i == selected ? 2.5f : 1.0f);
        // onda en miniatura
        if (has && p.original != nullptr && p.original->getNumSamples() > 0)
        {
            auto wr = r.reduced (8.0f).withTrimmedTop (22.0f).withTrimmedBottom (18.0f);
            const auto& b = *p.original;
            const int n = b.getNumSamples();
            g.setColour (theme::wave.withAlpha (0.55f));
            for (int x = 0; x < (int) wr.getWidth(); ++x)
            {
                const int s0 = (int) ((int64) x * n / (int) wr.getWidth()), s1 = jmax (s0 + 1, (int) ((int64) (x + 1) * n / (int) wr.getWidth()));
                const float m = b.getMagnitude (0, s0, jmin (s1, n) - s0);
                g.drawVerticalLine ((int) wr.getX() + x, wr.getCentreY() - m * wr.getHeight() * 0.5f, wr.getCentreY() + m * wr.getHeight() * 0.5f);
            }
        }
        g.setColour (theme::text);
        g.setFont (theme::monoFont (12.0f, true));
        g.drawText (padLabel (i), r.reduced (8.0f, 4.0f).removeFromTop (16.0f), Justification::topLeft);
        g.setFont (theme::uiFont (11.0f));
        g.setColour (has ? theme::text : theme::textDim);
        g.drawFittedText (has ? p.name : String ("(vacio)"), r.reduced (6.0f, 3.0f).removeFromBottom (16.0f).toNearestInt(), Justification::centred, 1);
        if (p.muteGroup > 0)
        {
            g.setColour (Colour (0xffff9a2e));
            g.setFont (theme::uiFont (9.5f, true));
            g.drawText ("G" + String (p.muteGroup), r.reduced (8.0f, 4.0f).removeFromTop (16.0f), Justification::topRight);
        }
    }
    g.setColour (theme::text);
    g.setFont (theme::uiFont (12.5f, true));
    const auto sp = smp.getPad (selected);
    g.drawText ("PAD " + padLabel (selected) + (sp.hasSound() ? "  -  " + sp.name : String ("  -  vacio")), level.getX() - 70, level.getY() - 24, 420, 18, Justification::centredLeft);
}

void KitBuilder::paintListBoxItem (int row, Graphics& g, int w, int h, bool sel)
{
    if (sel) g.fillAll (theme::wave.withAlpha (0.25f));
    g.setColour (theme::text);
    g.setFont (theme::uiFont (12.5f));
    if (isPositiveAndBelow (row, kits.size())) g.drawText (kits[row].getFileNameWithoutExtension(), 8, 0, w - 10, h, Justification::centredLeft);
}

void KitBuilder::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (30);
    kitName.setBounds (top.removeFromLeft (220)); top.removeFromLeft (6);
    saveBtn.setBounds (top.removeFromLeft (130)); top.removeFromLeft (6);
    newBtn.setBounds (top.removeFromLeft (140)); top.removeFromLeft (6);
    folderBtn.setBounds (top.removeFromLeft (180)); top.removeFromLeft (12);
    const int bw = top.getWidth() / 4;
    for (auto& b : bankBtns) b.setBounds (top.removeFromLeft (bw).reduced (1, 0));
    r.removeFromTop (30);
    auto left = r.removeFromLeft (260);
    auto lb = left.removeFromBottom (28);
    loadKitBtn.setBounds (lb.removeFromLeft (lb.getWidth() / 2).reduced (1, 0));
    deleteKitBtn.setBounds (lb.reduced (1, 0));
    left.removeFromBottom (4);
    kitList.setBounds (left);
    r.removeFromLeft (12);
    auto bottom = r.removeFromBottom (128);
    status.setBounds (bottom.removeFromBottom (22));
    bottom.removeFromTop (30);
    auto row1 = bottom.removeFromTop (28);
    auto row2 = bottom.removeFromTop (28);
    auto row3 = bottom.removeFromTop (28);
    auto half = [] (Rectangle<int>& row) { return row.removeFromLeft (row.getWidth() / 2); };
    auto a = half (row1); levelLbl.setBounds (a.removeFromLeft (70)); level.setBounds (a.reduced (2, 2));
    tuneLbl.setBounds (row1.removeFromLeft (70)); tune.setBounds (row1.reduced (2, 2));
    auto b = half (row2); panLbl.setBounds (b.removeFromLeft (70)); pan.setBounds (b.reduced (2, 2));
    groupLbl.setBounds (row2.removeFromLeft (80)); muteGroup.setBounds (row2.removeFromLeft (130).reduced (2, 2)); oneShot.setBounds (row2.reduced (6, 2));
    loadSampleBtn.setBounds (row3.removeFromLeft (150).reduced (2, 1));
    clearPadBtn.setBounds (row3.removeFromLeft (110).reduced (2, 1));
    gridArea = r.withTrimmedBottom (20);
}
}
