#include "gui/Asr10Studio.h"

namespace asr10
{
using namespace juce;

Asr10Studio::Asr10Studio (Asr10Host& h) : host (h), panel (h)
{
    addAndMakeVisible (panel);
    for (auto* b : { &folderBtn, &powerBtn }) addAndMakeVisible (b);
    addAndMakeVisible (diskBox);
    addAndMakeVisible (status);
    addAndMakeVisible (hint);
    folderBtn.setTooltip ("Elige la carpeta con tus EPROM (alta y baja) y los discos del sistema. Se guarda en AppData; nunca se copia ni se sube a ningun sitio.");
    folderBtn.onClick = [this] { chooseFolder(); };
    powerBtn.onClick = [this] { host.powerCycle(); refresh(); };
    diskBox.setTextWhenNothingSelected ("Disquetera: elige un disco");
    diskBox.setTooltip ("Discos (.img) de tu carpeta: el elegido entra en la disquetera virtual; al encender se mete solo el del sistema.");
    diskBox.onChange = [this] {
        const int i = diskBox.getSelectedId() - 1;
        if (! isPositiveAndBelow (i, host.roms().osImages.size())) return;
        const auto f = host.roms().osImages[i];
        host.setBootDisk (f);
        String msg;
        if (! host.insertDisk (f, msg)) AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Disquetera", msg, {}, this);
        else status.setText (msg, dontSendNotification);
    };
    status.setFont (FontOptions (13.0f, Font::bold));
    status.setColour (Label::textColourId, Colour (0xff7cf5e1));
    hint.setFont (FontOptions (12.0f));
    hint.setColour (Label::textColourId, Colour (0xff9a958b));
    hint.setText ("Tus EPROM + el sistema del disco corren en el 68000: pantalla, indicadores, botones, teclado, disquetera, OTTO y ESP. Sampleo e importacion WAV en camino.", dontSendNotification);
    refresh();
    startTimerHz (2);
}

Asr10Studio::~Asr10Studio() = default;

void Asr10Studio::autoStart()
{
    if (host.isRunning()) return;
    const auto f = Asr10Host::savedFolder();
    if (f.isDirectory())
    {
        String msg;
        host.loadFolder (f, msg);
        status.setText (msg, dontSendNotification);
    }
    refresh();
}

void Asr10Studio::chooseFolder()
{
    chooser = std::make_unique<FileChooser> ("Select EPROM & OS Folder", Asr10Host::savedFolder().isDirectory() ? Asr10Host::savedFolder()
                                                                                                               : File::getSpecialLocation (File::userDesktopDirectory));
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& fc) {
        const auto f = fc.getResult();
        if (! f.isDirectory()) return;
        String msg;
        if (! host.loadFolder (f, msg))
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "ASR10-Studio", msg, {}, this);
        status.setText (msg, dontSendNotification);
        refresh();
    });
}

void Asr10Studio::refresh()
{
    diskBox.clear (dontSendNotification);
    int id = 1;
    for (auto& f : host.roms().osImages) diskBox.addItem (f.getFileName(), id++);
    for (int i = 0; i < host.roms().osImages.size(); ++i)
        if (host.roms().osImages[i].getFileName().contains ("3.53") && host.roms().osImages[i].hasFileExtension ("img"))
            diskBox.setSelectedId (i + 1, dontSendNotification);
    powerBtn.setEnabled (host.roms().complete());
    if (! host.roms().complete()) status.setText (host.status(), dontSendNotification);
}

void Asr10Studio::timerCallback()
{
    if (host.roms().complete()) status.setText (host.status(), dontSendNotification);
}

void Asr10Studio::paint (Graphics& g)
{
    g.fillAll (Colour (0xff101113));
    auto bar = getLocalBounds().removeFromTop (40).toFloat();
    g.setGradientFill (ColourGradient (Colour (0xff24262a), 0, 0, Colour (0xff17181b), 0, bar.getBottom(), false));
    g.fillRect (bar);
    g.setColour (Colours::black);
    g.drawHorizontalLine (39, 0, (float) getWidth());
    g.setColour (Colour (0xffcfa968));
    g.setFont (FontOptions (14.0f, Font::bold));
    g.drawText ("STUDIO BRIDGE", 12, 0, 130, 40, Justification::centredLeft);
}

void Asr10Studio::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (40).reduced (6, 7);
    bar.removeFromLeft (136);
    folderBtn.setBounds (bar.removeFromLeft (170)); bar.removeFromLeft (6);
    powerBtn.setBounds (bar.removeFromLeft (150)); bar.removeFromLeft (6);
    diskBox.setBounds (bar.removeFromLeft (330)); bar.removeFromLeft (10);
    status.setBounds (bar.removeFromLeft (jmin (420, bar.getWidth() / 2)));
    hint.setBounds (bar);
    panel.setBounds (r);
}
}
