#include "gui/Asr10Studio.h"

namespace asr10
{
using namespace juce;

Asr10Studio::Asr10Studio (Asr10Host& h) : host (h), panel (h)
{
    addAndMakeVisible (panel);
    stub = std::make_unique<Asr10Stub>(); photo = makeAsr10Photo (h, panel, *stub); if (photo) { addAndMakeVisible (*photo); panel.setVisible (false); }     // con la foto del usuario si esta
    for (auto* b : { &folderBtn, &powerBtn, &openDiskBtn, &saveDiskBtn, &newDiskBtn, &scsiBtn, &sampleFileBtn, &playFileBtn, &wavBtn, &midiBtn, &saveProjBtn, &openProjBtn, &midiDevBtn, &makeDiskBtn }) addAndMakeVisible (b);
    saveProjBtn.setTooltip ("Guarda TODO el estado de la maquina (instrumentos en memoria, secuencias, efecto, pantalla) en un archivo .xs10.");
    openProjBtn.setTooltip ("Vuelve exactamente al punto guardado en un .xs10 (necesita las mismas EPROM).");
    saveProjBtn.onClick = [this] {
        launchChooser ("Guardar proyecto", "*.xs10", true, [this] (const File& f) {
            String msg; host.saveProjectFile (f.withFileExtension ("xs10"), msg); status.setText (msg, dontSendNotification);
        });
    };
    openProjBtn.onClick = [this] {
        launchChooser ("Abrir proyecto", "*.xs10", false, [this] (const File& f) {
            String msg; if (! host.loadProjectFile (f, msg)) AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Proyecto", msg, {}, this);
            status.setText (msg, dontSendNotification);
        });
    };
    openDiskBtn.setTooltip ("Mete en la disquetera cualquier imagen .img o .hfe (discos de sonidos, de trabajo...).");
    saveDiskBtn.setTooltip ("Escribe en el archivo lo que el XS-10 grabo en el disquete (SAVE). Los discos del sistema se guardan como copia \"(XS10)\".");
    newDiskBtn.setTooltip ("Crea un disquete HD en blanco y lo mete; formatealo en la maquina con COMMAND + SYSTEM: FORMAT FLOPPY DISK.");
    sampleFileBtn.setTooltip ("Carga un WAV/AIFF/FLAC/OGG/MP3 para mandarlo a la entrada de sampleo, como si lo tocaras por un cable.");
    playFileBtn.setTooltip ("Arma el sampleo en el XS-10 (SAMPLE, instrumento, ENTER) y pulsa aqui: el archivo entra por el conversor A/D.");
    wavBtn.setTooltip ("Graba en WAV lo que suena por la salida del XS-10 (con efectos).");
    midiBtn.setTooltip ("Graba en un archivo .mid todo lo que sale por el MIDI OUT del XS-10 (secuenciador, teclado...).");
    openDiskBtn.onClick = [this] {
        launchChooser ("Abrir disco", "*.img;*.hfe", false, [this] (const File& f) {
            String msg; if (! host.insertDisk (f, msg)) AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Disquetera", msg, {}, this);
            status.setText (msg, dontSendNotification);
        });
    };
    saveDiskBtn.onClick = [this] { String msg; host.saveDisk (msg); status.setText (msg, dontSendNotification); };
    scsiBtn.setTooltip ("Discos SCSI (opcion SP-3): discos duros .img o CD-ROM .iso en los ID 0-2 y 4-6. El sistema los busca al encender; formatea un disco nuevo con COMMAND + SYSTEM > FORMAT SCSI DRIVE y elige el dispositivo con CHANGE STORAGE DEVICE.");
    scsiBtn.onClick = [this] { showScsiMenu(); };
    newDiskBtn.onClick = [this] {
        launchChooser ("Disco nuevo", "*.img", true, [this] (const File& f) {
            String msg; host.createBlankDisk (f.withFileExtension ("img"), msg); status.setText (msg, dontSendNotification);
        });
    };
    sampleFileBtn.onClick = [this] {
        launchChooser ("Samplear archivo", "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3", false, [this] (const File& f) {
            String msg; if (! host.loadFileForInput (f, msg)) AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Samplear archivo", msg, {}, this);
            status.setText (msg, dontSendNotification);
        });
    };
    playFileBtn.onClick = [this] { host.playFileToInput (! host.fileInputPlaying()); };
    wavBtn.onClick = [this] {
        if (host.isRecordingWav()) { host.stopWavRecording(); status.setText ("WAV guardado: " + host.wavRecordingFile().getFullPathName(), dontSendNotification); return; }
        launchChooser ("Grabar salida WAV", "*.wav", true, [this] (const File& f) {
            String msg; host.startWavRecording (f.withFileExtension ("wav"), msg); status.setText (msg, dontSendNotification);
        });
    };
    midiBtn.onClick = [this] {
        if (! host.isRecordingMidi()) { host.startMidiRecording(); status.setText ("Grabando el MIDI OUT del XS-10...", dontSendNotification); return; }
        launchChooser ("Guardar MIDI", "*.mid", true, [this] (const File& f) {
            String msg; host.stopMidiRecording (f.withFileExtension ("mid"), msg); status.setText (msg, dontSendNotification);
        });
    };
    addAndMakeVisible (diskBox);
    addAndMakeVisible (status);
    addAndMakeVisible (hint);
    folderBtn.setTooltip ("Elige la carpeta con tus EPROM (alta y baja) y los discos del sistema. Se guarda en AppData; nunca se copia ni se sube a ningun sitio.");
    folderBtn.onClick = [this] { chooseFolder(); };
    makeDiskBtn.setTooltip ("Crea un disquete del ASR-10 con tus WAV/MP3: el propio sistema del ASR samplea cada archivo y lo guarda como instrumento (con su nombre). Si no caben en uno, hace varios. Luego entra en la disquetera.");
    makeDiskBtn.onClick = [this] {
        chooser = std::make_unique<FileChooser> ("Sonidos para el disquete (hasta 8 por disco)", File::getSpecialLocation (File::userMusicDirectory), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems, [this] (const FileChooser& fc) {
            auto files = fc.getResults();
            if (files.isEmpty()) return;
            const File start = files[0].getSiblingFile (files[0].getFileNameWithoutExtension() + " XS10.img");
            chooser = std::make_unique<FileChooser> ("Guardar el disquete (.img)", start, "*.img");
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this, files] (const FileChooser& fc2) {
                const auto out = fc2.getResult();
                if (out == File()) return;
                String msg;
                host.startDiskBuild (files, out, msg);
                status.setText (msg, dontSendNotification);
            });
        });
    };
    midiDevBtn.setTooltip ("Elige que controladores MIDI tocan el XS-10. Los puertos virtuales o de red (Akai Network, loopMIDI...) vienen desactivados.");
    midiDevBtn.onClick = [this] {
        if (! host.midiDeviceNames) return;
        PopupMenu menu;
        const auto names = host.midiDeviceNames();
        if (names.isEmpty()) menu.addItem (-1, "Ningun dispositivo MIDI conectado", false);
        for (int i = 0; i < names.size(); ++i) menu.addItem (i + 1, names[i], true, host.midiDeviceOn (names[i]));
        menu.addSeparator();
        menu.addItem (1000, "Reconectar controladores", (bool) host.reconnectMidi);
        menu.addSeparator();
        auto knobText = [this] (int t, const char* what) {
            const int cc = host.knobCc (t);
            return String ("Perilla del controlador -> ") + what + ": " + (cc >= 0 ? "CC " + String (cc) : String ("sin asignar"))
                 + (host.learningKnob() == t ? "  (mueve la perilla...)" : "  (aprender)");
        };
        menu.addItem (1001, knobText (Asr10Host::knobDataEntry, "DATA ENTRY"));
        menu.addItem (1002, knobText (Asr10Host::knobVolume, "VOLUME"));
        menu.addItem (1003, "Perillas por defecto del MPK mini (K1 = DATA ENTRY, K2 = VOLUME)");
        menu.addItem (1004, "Quitar las asignaciones de perillas");
        menu.addItem (-2, "Ultimo MIDI: " + host.midiDiagnostics(), false);
        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&midiDevBtn), [this, names] (int r) {
            if (r == 1000) { if (host.reconnectMidi) host.reconnectMidi(); return; }
            if (r == 1001 || r == 1002)
            {
                host.learnKnob (r == 1001 ? Asr10Host::knobDataEntry : Asr10Host::knobVolume);
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "Asignar perilla",
                    String ("Mueve ahora la perilla del controlador que quieres usar para ") + (r == 1001 ? "el DATA ENTRY." : "el VOLUME.")
                    + "\nQueda asignada en cuanto se mueve (se guarda para la proxima vez).");
                return;
            }
            if (r == 1003) { host.setKnobCc (Asr10Host::knobDataEntry, 70); host.setKnobCc (Asr10Host::knobVolume, 71); return; }
            if (r == 1004) { host.setKnobCc (Asr10Host::knobDataEntry, -1); host.setKnobCc (Asr10Host::knobVolume, -1); return; }
            if (r > 0 && r <= names.size() && host.setMidiDeviceOn) host.setMidiDeviceOn (names[r - 1], ! host.midiDeviceOn (names[r - 1]));
        });
    };
    powerBtn.setTooltip ("Reinicia la maquina (como apagar y encender). El interruptor POWER del panel la enciende con el menu de sistemas.");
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
    hint.setText ("Tus EPROM + el sistema del disco corren en el 68000: pantalla, botones, teclado, disquetera (.img/.hfe), OTTO, ESP, MIDI y sampleo.", dontSendNotification);
    refresh();
    startTimerHz (2);
}

Asr10Studio::~Asr10Studio() = default;

void Asr10Studio::autoStart()
{
    // la maquina se queda APAGADA con tus EPROM y sistemas ya cargados: se enciende con POWER en el panel
    if (host.isPoweredOn() || host.roms().complete()) { refresh(); return; }
    const auto f = Asr10Host::findRomFolder();
    if (f.isDirectory())
    {
        String msg;
        if (host.prepareFolder (f, msg)) msg << String (CharPointer_UTF8 ("  \xc2\xb7  pulsa POWER en el panel"));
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
        if (! host.prepareFolder (f, msg))
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "ASR10-Studio", msg, {}, this);
        else host.powerOn();
        status.setText (msg, dontSendNotification);
        refresh();
    });
}

void Asr10Studio::launchChooser (const String& title, const String& patterns, bool save, std::function<void (const File&)> done)
{
    const auto start = host.insertedDiskFile() != File() ? host.insertedDiskFile().getParentDirectory()
                     : Asr10Host::savedFolder().isDirectory() ? Asr10Host::savedFolder() : File::getSpecialLocation (File::userDocumentsDirectory);
    chooser = std::make_unique<FileChooser> (title, start, patterns);
    const int flags = save ? (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting) : FileBrowserComponent::openMode;
    chooser->launchAsync (flags | FileBrowserComponent::canSelectFiles, [done] (const FileChooser& fc) {
        const auto f = fc.getResult();
        if (f != File()) done (f);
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
    playFileBtn.setButtonText (host.fileInputPlaying() ? String ("Parar (") + String (roundToInt (host.fileInputProgress() * 100)) + " %)"
                                                       : String ("Reproducir en la entrada"));
    playFileBtn.setEnabled (host.fileInputName().isNotEmpty());
    wavBtn.setButtonText (host.isRecordingWav() ? "Parar WAV" : "Grabar salida WAV");
    wavBtn.setColour (TextButton::buttonColourId, host.isRecordingWav() ? Colour (0xffa02020) : getLookAndFeel().findColour (TextButton::buttonColourId));
    midiBtn.setButtonText (host.isRecordingMidi() ? "Parar MIDI y guardar..." : "Grabar MIDI OUT");
    midiBtn.setColour (TextButton::buttonColourId, host.isRecordingMidi() ? Colour (0xffa02020) : getLookAndFeel().findColour (TextButton::buttonColourId));
    if (const auto db = host.diskBuildStatus(); db.isNotEmpty() && db != lastDiskBuild) { lastDiskBuild = db; status.setText (db, dontSendNotification); status.setTooltip (db); }
    makeDiskBtn.setEnabled (! host.diskBuildRunning() && host.roms().complete());
    hint.setTooltip (host.status());
    hint.setText (host.status() + (host.diskName().isNotEmpty() ? String (CharPointer_UTF8 ("  \xc2\xb7  disco: ")) + host.diskName() : String()), dontSendNotification);
}

void Asr10Studio::paint (Graphics& g)
{
    g.fillAll (Colour (0xff101113));
    auto bar = getLocalBounds().removeFromTop (barH).toFloat();
    g.setGradientFill (ColourGradient (Colour (0xff24262a), 0, 0, Colour (0xff17181b), 0, bar.getBottom(), false));
    g.fillRect (bar);
    g.setColour (Colours::black);
    g.drawHorizontalLine (barH - 1, 0, (float) getWidth());
    g.setColour (Colour (0xffcfa968));
    g.setFont (FontOptions (14.0f, Font::bold));
    g.drawText ("STUDIO BRIDGE", 12, 0, 130, barH, Justification::centredLeft);
}

void Asr10Studio::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (barH).reduced (6, 5);
    bar.removeFromLeft (136);
    auto row1 = bar.removeFromTop (bar.getHeight() / 2).reduced (0, 2), row2 = bar.reduced (0, 2);
    folderBtn.setBounds (row1.removeFromLeft (170)); row1.removeFromLeft (6);
    powerBtn.setBounds (row1.removeFromLeft (150)); row1.removeFromLeft (6);
    diskBox.setBounds (row1.removeFromLeft (300)); row1.removeFromLeft (6);
    openDiskBtn.setBounds (row1.removeFromLeft (110)); row1.removeFromLeft (4);
    saveDiskBtn.setBounds (row1.removeFromLeft (110)); row1.removeFromLeft (4);
    newDiskBtn.setBounds (row1.removeFromLeft (110)); row1.removeFromLeft (4);
    scsiBtn.setBounds (row1.removeFromLeft (70)); row1.removeFromLeft (10);
    hint.setBounds (row1);
    sampleFileBtn.setBounds (row2.removeFromLeft (130)); row2.removeFromLeft (4);
    playFileBtn.setBounds (row2.removeFromLeft (150)); row2.removeFromLeft (8);
    wavBtn.setBounds (row2.removeFromLeft (130)); row2.removeFromLeft (4);
    midiBtn.setBounds (row2.removeFromLeft (130)); row2.removeFromLeft (8);
    saveProjBtn.setBounds (row2.removeFromLeft (128)); row2.removeFromLeft (4);
    openProjBtn.setBounds (row2.removeFromLeft (118)); row2.removeFromLeft (8);
    midiDevBtn.setVisible ((bool) host.midiDeviceNames);
    if (midiDevBtn.isVisible()) { midiDevBtn.setBounds (row2.removeFromLeft (130)); row2.removeFromLeft (4); }
    makeDiskBtn.setBounds (row2.removeFromLeft (140));
    row2.removeFromLeft (8);
    status.setBounds (row2);
    panel.setBounds (r);
    if (photo) { const float k = jmin ((float) r.getWidth() / photo->aspect(), (float) r.getHeight()); photo->setBounds (r.withSizeKeepingCentre (roundToInt (k * photo->aspect()), roundToInt (k))); }
}

void Asr10Studio::showScsiMenu()
{
    PopupMenu menu;
    for (int id : { 0, 1, 2, 4, 5, 6 })
    {
        PopupMenu sub;
        const auto f = host.scsiImage (id);
        sub.addItem (id * 100 + 1, "Conectar disco duro (.img)...");
        sub.addItem (id * 100 + 2, "Conectar CD-ROM (.iso)...");
        PopupMenu sizes;
        for (int mb : { 100, 250, 500, 1000, 2000 }) sizes.addItem (id * 100 + 10 + mb / 100, String (mb) + " MB");
        sub.addSubMenu ("Crear disco duro nuevo", sizes);
        sub.addItem (id * 100 + 3, "Quitar", f != File());
        menu.addSubMenu ("ID " + String (id) + ":  " + (f == File() ? String ("(vacio)") : f.getFileName() + (host.scsiIsCd (id) ? " (CD)" : "")), sub);
    }
    menu.addSeparator();
    menu.addItem (-1, "El ASR-10 es el ID 3. Los cambios se ven al reiniciar (Reiniciar o POWER).", false);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&scsiBtn), [this] (int r) {
        if (r <= 0) return;
        const int id = r / 100, what = r % 100;
        if (what == 3) { host.detachScsi (id); status.setText ("SCSI " + String (id) + " quitado", dontSendNotification); return; }
        if (what == 1 || what == 2)
        {
            const bool cd = what == 2;
            chooser = std::make_unique<FileChooser> (cd ? "CD-ROM para el SCSI (.iso)" : "Disco duro para el SCSI (.img)", Asr10Host::savedFolder(), cd ? "*.iso;*.cdr;*.bin" : "*.img;*.hda;*.hds;*.iso");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, id, cd] (const FileChooser& fc) {
                if (fc.getResult() == File()) return;
                String msg; host.attachScsi (id, fc.getResult(), cd, msg);
                status.setText (msg, dontSendNotification);
            });
            return;
        }
        if (what >= 10)
        {
            const int mb = (what - 10) * 100;
            chooser = std::make_unique<FileChooser> ("Nuevo disco duro SCSI", Asr10Host::savedFolder().getChildFile ("HD" + String (id) + ".img"), "*.img");
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this, id, mb] (const FileChooser& fc) {
                const auto f = fc.getResult();
                if (f == File()) return;
                String msg;
                if (Asr10Host::createScsiImage (f, mb, msg)) { String m2; host.attachScsi (id, f, false, m2); }
                status.setText (msg, dontSendNotification);
            });
        }
    });
}
}
