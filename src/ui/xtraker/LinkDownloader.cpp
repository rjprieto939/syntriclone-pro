#include "ui/xtraker/LinkDownloader.h"
#include "core/XtrakerEngine.h"
#include "ui/UiPrefs.h"
#include "ui/Theme.h"

namespace syntri
{
using namespace juce;

LinkDownloader::LinkDownloader()
{
    for (Component* c : { (Component*) &url, (Component*) &pasteBtn, (Component*) &folderBtn, (Component*) &downloadBtn, (Component*) &cancelBtn,
                          (Component*) &waveBtn, (Component*) &xtrakerBtn, (Component*) &showBtn, (Component*) &format, (Component*) &sponsor,
                          (Component*) &autoOpen, (Component*) &status, (Component*) &folderLabel })
        addAndMakeVisible (c);
    url.setTextToShowWhenEmpty ("Pega aqui el enlace del video o la cancion (YouTube, SoundCloud, Bandcamp...)", Colours::grey);
    url.onReturnKey = [this] { downloadBtn.triggerClick(); };
    format.addItem ("WAV (sin perdida, recomendado para editar)", 1);
    format.addItem ("FLAC (sin perdida, comprimido)", 2);
    format.addItem ("MP3 320 kbps", 3);
    format.addItem ("M4A (AAC) 256 kbps", 4);
    format.setSelectedId (UiPrefs::get().getIntValue ("dlFormat", 1), dontSendNotification);
    format.onChange = [this] { UiPrefs::set ("dlFormat", format.getSelectedId()); };
    sponsor.setToggleState (UiPrefs::get().getBoolValue ("dlSponsor", true), dontSendNotification);
    sponsor.onClick = [this] { UiPrefs::set ("dlSponsor", sponsor.getToggleState()); };
    autoOpen.setToggleState (UiPrefs::get().getBoolValue ("dlAutoOpen", true), dontSendNotification);
    autoOpen.onClick = [this] { UiPrefs::set ("dlAutoOpen", autoOpen.getToggleState()); };
    folder = File (UiPrefs::get().getValue ("dlFolder", File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads").getFullPathName()));
    folderLabel.setText ("Guardar en: " + folder.getFullPathName(), dontSendNotification);
    folderLabel.setColour (Label::textColourId, Colours::white.withAlpha (0.6f));
    status.setColour (Label::textColourId, Colours::white);
    status.setText ("Descarga solo audio que tengas derecho a usar.", dontSendNotification);
    downloadBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a8a));
    waveBtn.setColour (TextButton::buttonColourId, Colour (0xff1e5a2a));
    xtrakerBtn.setColour (TextButton::buttonColourId, Colour (0xff0e5a6a));
    pasteBtn.onClick = [this] { url.setText (SystemClipboard::getTextFromClipboard().trim()); };
    folderBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Carpeta de destino", folder);
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c) {
            if (! c.getResult().isDirectory()) return;
            folder = c.getResult();
            UiPrefs::set ("dlFolder", folder.getFullPathName());
            folderLabel.setText ("Guardar en: " + folder.getFullPathName(), dontSendNotification);
        });
    };
    downloadBtn.onClick = [this] { start (url.getText()); };
    cancelBtn.onClick = [this] { if (callId > 0) xtk::Engine::get().cancel (callId); };
    waveBtn.onClick = [this] { if (result.existsAsFile() && onOpenInWave) onOpenInWave (result); };
    xtrakerBtn.onClick = [this] { if (result.existsAsFile() && onOpenInXtraker) onOpenInXtraker (result); };
    showBtn.onClick = [this] { if (result.existsAsFile()) result.revealToUser(); };
    setBusy (false);
    setSize (720, 250);
    startTimerHz (10);
}

LinkDownloader::~LinkDownloader()
{
    if (callId > 0) xtk::Engine::get().cancel (callId);
}

void LinkDownloader::setBusy (bool b)
{
    downloadBtn.setEnabled (! b);
    cancelBtn.setEnabled (b);
    waveBtn.setEnabled (! b && result.existsAsFile());
    xtrakerBtn.setEnabled (! b && result.existsAsFile());
    showBtn.setEnabled (! b && result.existsAsFile());
}

void LinkDownloader::start (const String& link)
{
    const auto u = link.trim();
    if (! (u.startsWithIgnoreCase ("http://") || u.startsWithIgnoreCase ("https://"))) { status.setText ("Pega un enlace que empiece por http:// o https://", dontSendNotification); return; }
    url.setText (u, dontSendNotification);
    const StringArray fmts { "wav", "flac", "mp3", "m4a" };
    auto* p = new DynamicObject();
    p->setProperty ("url", u);
    p->setProperty ("outDir", folder.getFullPathName());
    p->setProperty ("format", fmts[jlimit (0, 3, format.getSelectedId() - 1)]);
    p->setProperty ("quality", format.getSelectedId() == 4 ? "256" : "320");
    p->setProperty ("sponsorblock", sponsor.getToggleState());
    result = File();
    pct = 0;
    SafePointer<LinkDownloader> sp (this);
    callId = xtk::Engine::get().call ("xs.download", var (p),
        [sp] (const var& r, const String& err) {
            if (sp == nullptr) return;
            sp->callId = -1;
            if (err.isNotEmpty())
            {
                sp->status.setText (err.contains ("Cancelled") ? String ("Descarga cancelada") : err.contains ("Unknown method")
                                    ? String ("Este motor no incluye el descargador: usa el motor incluido con XStudio") : "ERROR: " + err, dontSendNotification);
                sp->setBusy (false);
                return;
            }
            sp->result = File (r["path"].toString());
            sp->pct = 100;
            sp->status.setText ("Listo: " + sp->result.getFileName(), dontSendNotification);
            sp->setBusy (false);
            if (sp->autoOpen.getToggleState() && sp->onOpenInWave) sp->onOpenInWave (sp->result);
        },
        [sp] (const var& d) {
            if (sp == nullptr) return;
            if (! d["pct"].isVoid()) sp->pct = (float) (double) d["pct"];
            if (d["message"].toString().isNotEmpty()) sp->status.setText (d["message"].toString(), dontSendNotification);
        });
    if (callId > 0) { status.setText ("Iniciando...", dontSendNotification); setBusy (true); }
    else status.setText ("ERROR: " + xtk::Engine::get().getLastError(), dontSendNotification);
}

void LinkDownloader::paint (Graphics& g)
{
    g.fillAll (theme::background);
    auto bar = Rectangle<float> (12.0f, 150.0f, (float) getWidth() - 24.0f, 14.0f);
    g.setColour (Colour (0xff1d2530));
    g.fillRoundedRectangle (bar, 4.0f);
    g.setColour (Colour (0xff3b82f6));
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jlimit (0.0f, 1.0f, pct / 100.0f)), 4.0f);
}

void LinkDownloader::resized()
{
    auto r = getLocalBounds().reduced (12);
    auto row = r.removeFromTop (28);
    pasteBtn.setBounds (row.removeFromRight (70));
    row.removeFromRight (6);
    url.setBounds (row);
    r.removeFromTop (8);
    row = r.removeFromTop (26);
    format.setBounds (row.removeFromLeft (320));
    row.removeFromLeft (8);
    folderBtn.setBounds (row.removeFromLeft (100));
    row.removeFromLeft (8);
    folderLabel.setBounds (row);
    r.removeFromTop (6);
    row = r.removeFromTop (24);
    sponsor.setBounds (row.removeFromLeft (380));
    autoOpen.setBounds (row);
    r.removeFromTop (8);
    row = r.removeFromTop (30);
    downloadBtn.setBounds (row.removeFromLeft (150));
    row.removeFromLeft (6);
    cancelBtn.setBounds (row.removeFromLeft (90));
    r.removeFromTop (28);
    status.setBounds (r.removeFromTop (22));
    r.removeFromTop (4);
    row = r.removeFromTop (28);
    waveBtn.setBounds (row.removeFromLeft (160));
    row.removeFromLeft (6);
    xtrakerBtn.setBounds (row.removeFromLeft (170));
    row.removeFromLeft (6);
    showBtn.setBounds (row.removeFromLeft (130));
}
}
