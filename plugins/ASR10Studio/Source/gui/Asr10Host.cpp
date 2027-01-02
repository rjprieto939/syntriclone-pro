#include "gui/Asr10Sampler.h"
#include "../../../common/PadLibrary.h"
#include <cstring>
#include "gui/Asr10Host.h"
#include "core/DiskBuilder.h"
#if JUCE_WINDOWS
 #pragma comment (lib, "winmm.lib")
 extern "C" __declspec (dllimport) unsigned int __stdcall timeBeginPeriod (unsigned int);
 extern "C" __declspec (dllimport) unsigned int __stdcall timeEndPeriod (unsigned int);
#endif

namespace asr10
{
using namespace juce;

Asr10Host::Asr10Host() : Thread ("ASR10 CPU")
{
    loadKnobMap();
    m.onMidiOut = [this] (uint8_t b, uint64_t cyc) {
        {
            const ScopedLock sl (midiRecLock);
            if (midiRecording) midiRec.push_back ({ b, cyc });
        }
        const SpinLock::ScopedLockType sl (midiOutLock);
        if (midiOutPending.size() < 8192) midiOutPending.push_back (b);
    };
}

Asr10Host::~Asr10Host()
{
    if (diskBuildThread != nullptr) diskBuildThread->stopThread (20000);
    stopThread (3000);
    stopWavRecording();
    wavThread.stopThread (2000);
}

File Asr10Host::settingsFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("ASR10-Studio").getChildFile ("settings.xml");
}

File Asr10Host::savedFolder()
{
    if (auto x = parseXML (settingsFile()))
        return File (x->getStringAttribute ("romFolder"));
    return {};
}

void Asr10Host::saveFolder (const File& f)
{
    XmlElement x ("ASR10STUDIO");
    if (auto old = parseXML (settingsFile())) x = *old;
    x.setAttribute ("romFolder", f.getFullPathName());
    settingsFile().getParentDirectory().createDirectory();
    x.writeTo (settingsFile());
}

bool Asr10Host::attachScsi (int id, const File& image, bool cdRom, String& message)
{
    if (! isPositiveAndBelow (id, 8) || id == 3) { message = "El ID 3 es el propio ASR-10: usa 0-2 o 4-6."; return false; }
    std::string err;
    auto t = ScsiTarget::open (image.getFullPathName().toStdString(), cdRom ? ScsiTarget::CdRom : ScsiTarget::Disk, err);
    if (t == nullptr) { message = String (err); return false; }
    const auto mb = (double) t->bytes / 1048576.0;
    {
        const ScopedLock sl (machineLock);
        m.scsi.target[(size_t) id] = std::move (t);
    }
    scsiFiles[(size_t) id] = image; scsiCd[(size_t) id] = cdRom;
    saveScsiSettings();
    message = "SCSI " + String (id) + ": " + image.getFileName() + " (" + String (mb, 0) + " MB" + (cdRom ? ", CD-ROM)" : ")");
    return true;
}

void Asr10Host::detachScsi (int id)
{
    if (! isPositiveAndBelow (id, 8)) return;
    { const ScopedLock sl (machineLock); m.scsi.target[(size_t) id].reset(); }
    scsiFiles[(size_t) id] = File(); scsiCd[(size_t) id] = false;
    saveScsiSettings();
}

bool Asr10Host::createScsiImage (const File& f, int megabytes, String& message)
{
    FileOutputStream os (f);
    if (! os.openedOk()) { message = "No se puede crear " + f.getFullPathName(); return false; }
    os.setPosition (0); os.truncate();
    HeapBlock<char> zeros (1 << 20, true);
    for (int i = 0; i < megabytes; ++i) if (! os.write (zeros, 1 << 20)) { message = "No hay espacio para " + String (megabytes) + " MB"; return false; }
    message = f.getFileName() + " (" + String (megabytes) + " MB): formatealo con COMMAND + SYSTEM > FORMAT SCSI DRIVE";
    return true;
}

void Asr10Host::saveScsiSettings()
{
    XmlElement x ("ASR10STUDIO");
    if (auto old = parseXML (settingsFile())) x = *old;
    for (int i = 0; i < 8; ++i)
    {
        x.setAttribute ("scsi" + String (i), scsiFiles[(size_t) i].getFullPathName());
        x.setAttribute ("scsiCd" + String (i), scsiCd[(size_t) i]);
    }
    settingsFile().getParentDirectory().createDirectory();
    x.writeTo (settingsFile());
}

void Asr10Host::restoreScsiFromSettings()
{
    if (auto x = parseXML (settingsFile()))
        for (int i = 0; i < 8; ++i)
        {
            const File f (x->getStringAttribute ("scsi" + String (i)));
            if (f.existsAsFile() && ! scsiFiles[(size_t) i].existsAsFile())
            {
                std::string err;
                auto t = ScsiTarget::open (f.getFullPathName().toStdString(), x->getBoolAttribute ("scsiCd" + String (i)) ? ScsiTarget::CdRom : ScsiTarget::Disk, err);
                if (t == nullptr) continue;
                const ScopedLock sl (machineLock);
                m.scsi.target[(size_t) i] = std::move (t);
                scsiFiles[(size_t) i] = f; scsiCd[(size_t) i] = x->getBoolAttribute ("scsiCd" + String (i));
            }
        }
}

RomSet Asr10Host::scanFolder (const File& folder)
{
    RomSet r;
    if (! folder.isDirectory()) return r;
    for (const auto& e : RangedDirectoryIterator (folder, true, "*", File::findFiles))
    {
        const auto f = e.getFile();
        const auto n = f.getFileName().toLowerCase();
        const auto ext = f.getFileExtension().toLowerCase();
        if ((ext == ".bin" || ext == ".rom") && f.getSize() > 0 && f.getSize() <= 0x80000)
        {
            const bool isHi = n.contains ("hi") || n.contains ("upper") || n.contains ("_u") || n.contains ("even");
            const bool isLo = n.contains ("lo") || n.contains ("lower") || n.contains ("_l") || n.contains ("odd");
            if (isHi && ! r.hi.existsAsFile()) r.hi = f;
            else if (isLo && ! r.lo.existsAsFile()) r.lo = f;
            if (n.contains ("1.5")) r.romVersion = "1.5";
            else if (n.contains ("1.0")) r.romVersion = "1.0";
        }
        else if (ext == ".img" || ext == ".hfe" || ext == ".eda" || ext == ".efe" || ext == ".ede")
            r.osImages.add (f);
    }
    // si los nombres no lo dicen: dos .bin del mismo tamano
    if (! r.complete())
    {
        Array<File> bins;
        for (const auto& e : RangedDirectoryIterator (folder, true, "*.bin", File::findFiles)) bins.add (e.getFile());
        if (bins.size() == 2 && bins[0].getSize() == bins[1].getSize()) { r.hi = bins[0]; r.lo = bins[1]; }
    }
    return r;
}

bool Asr10Host::insertDisk (const File& image, String& message)
{
    MemoryBlock mb;
    if (! image.loadFileAsData (mb)) { message = "No se pudo leer " + image.getFullPathName(); return false; }
    std::vector<uint8_t> d ((const uint8_t*) mb.getData(), (const uint8_t*) mb.getData() + mb.getSize());
    std::string err;
    const ScopedLock sl (machineLock);
    const bool hfe = d.size() >= 512 && std::equal (d.begin(), d.begin() + 8, "HXCPICFE");
    const bool ok = hfe ? m.fdc.disk.loadHfe (d, err, image.getFileName().toStdString())
                        : m.fdc.disk.loadBytes (std::move (d), err, image.getFileName().toStdString());
    if (! ok) { message = String (err); return false; }
    m.fdc.disk.fromHfe = hfe;
    insertedFile = image;
    message = "Disco: " + image.getFileName();
    return true;
}

void Asr10Host::ejectDisk()
{
    String msg;
    if (m.fdc.disk.dirty) saveDisk (msg);   // lo que la maquina grabo en el disquete no se pierde
    const ScopedLock sl (machineLock);
    m.fdc.disk.eject();
    insertedFile = File();
}

bool Asr10Host::saveDisk (String& message)
{
    const ScopedLock sl (machineLock);
    if (! m.fdc.disk.inserted() || insertedFile == File()) { message = "No hay disco en la disquetera."; return false; }
    // los discos de sistema de la carpeta del usuario no se tocan: lo grabado va a una copia "(XS10)"
    File target = insertedFile;
    if (romSet.osImages.contains (insertedFile))
        target = insertedFile.getSiblingFile (insertedFile.getFileNameWithoutExtension() + " (XS10)" + insertedFile.getFileExtension());
    const bool ok = m.fdc.disk.fromHfe ? m.fdc.disk.saveHfe (target.getFullPathName().toStdString())
                                       : m.fdc.disk.save (target.getFullPathName().toStdString());
    if (! ok) { message = "No se pudo guardar " + target.getFullPathName(); return false; }
    m.fdc.disk.dirty = false;
    message = "Disco guardado: " + target.getFileName();
    return true;
}

bool Asr10Host::createBlankDisk (const File& f, String& message)
{
    // disquete HD en blanco (1,6 MB): se formatea desde la maquina (COMMAND + SYSTEM: FORMAT FLOPPY DISK)
    MemoryBlock blank ((size_t) 80 * 2 * 20 * 512, true);
    if (! f.replaceWithData (blank.getData(), blank.getSize())) { message = "No se pudo crear " + f.getFullPathName(); return false; }
    return insertDisk (f, message) && (message = "Disco nuevo: " + f.getFileName() + " (formatealo con FORMAT FLOPPY DISK)", true);
}

// ---------------------------------------------------------------- Studio Bridge: archivo -> entrada de sampleo
bool Asr10Host::loadFileForInput (const File& f, String& message)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { message = "No pude leer " + f.getFileName() + " (WAV, AIFF, FLAC, OGG o MP3)."; return false; }
    if (r->lengthInSamples > (int64) r->sampleRate * 600) { message = "El archivo dura mas de 10 minutos."; return false; }
    AudioBuffer<float> b (2, (int) r->lengthInSamples);
    r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
    if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    const SpinLock::ScopedLockType sl (fileLock);
    fileBuf = std::move (b);
    fileRate = r->sampleRate;
    filePos = 0.0;
    filePlaying = false;
    fileName = f.getFileName();
    message = "Listo para samplear: " + fileName + " (" + String (fileBuf.getNumSamples() / fileRate, 1) + " s). Arma el sampleo en el XS-10 y pulsa Reproducir.";
    return true;
}

void Asr10Host::playFileToInput (bool play)
{
    const SpinLock::ScopedLockType sl (fileLock);
    if (play && fileBuf.getNumSamples() > 0) { filePos = 0.0; filePlaying = true; }
    else filePlaying = false;
}

double Asr10Host::fileInputProgress() const
{
    return fileBuf.getNumSamples() > 0 ? filePos / fileBuf.getNumSamples() : 0.0;
}

void Asr10Host::pumpFileToInput (double ms)
{
    // se llama desde el hilo de la maquina: entrega el archivo al A/D a su ritmo real
    const SpinLock::ScopedTryLockType sl (fileLock);
    if (! sl.isLocked() || ! filePlaying) return;
    const double adc = m.adcRate();
    fileAcc += adc * ms / 1000.0;
    const int n = (int) fileAcc;
    fileAcc -= n;
    if (n <= 0) return;
    const double step = fileRate / adc; fileBand.set (fileRate, adc);
    std::vector<float> l ((size_t) n), r ((size_t) n);
    const int len = fileBuf.getNumSamples();
    for (int i = 0; i < n; ++i)
    {
        const int i0 = (int) filePos;
        if (i0 + 1 >= len) { filePlaying = false; l.resize ((size_t) i); r.resize ((size_t) i); break; }
        l[(size_t) i] = fileBand.at (fileBuf.getReadPointer (0), (size_t) len, filePos);
        r[(size_t) i] = fileBand.at (fileBuf.getReadPointer (1), (size_t) len, filePos);
        filePos += step;
    }
    const SpinLock::ScopedLockType il (inputLock);
    m.pushInput (l.data(), r.data(), (int) l.size());
}

// ---------------------------------------------------------------- Studio Bridge: grabar la salida en WAV
bool Asr10Host::startWavRecording (const File& f, String& message)
{
    stopWavRecording();
    f.deleteFile();
    auto stream = f.createOutputStream();
    if (stream == nullptr) { message = "No se pudo crear " + f.getFullPathName(); return false; }
    WavAudioFormat wav;
    const double rate = lastHostRate.load() > 0 ? lastHostRate.load() : 44100.0;
    std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (stream.release(), rate, 2, 24, {}, 0));
    if (w == nullptr) { message = "No se pudo crear el WAV."; return false; }
    if (! wavThread.isThreadRunning()) wavThread.startThread();
    auto tw = std::make_unique<AudioFormatWriter::ThreadedWriter> (w.release(), wavThread, 1 << 16);
    {
        const SpinLock::ScopedLockType sl (wavLock);
        wavWriter = std::move (tw);
    }
    wavFile = f;
    message = "Grabando la salida en " + f.getFileName() + " (" + String (rate, 0) + " Hz, 24 bits)";
    return true;
}

void Asr10Host::stopWavRecording()
{
    std::unique_ptr<AudioFormatWriter::ThreadedWriter> old;
    {
        const SpinLock::ScopedLockType sl (wavLock);
        old = std::move (wavWriter);
    }
    old.reset();   // vacia y cierra el archivo
}

// ---------------------------------------------------------------- Studio Bridge: MIDI
void Asr10Host::midiFromHost (const MidiMessage& msg, int source)
{
    if (msg.isActiveSense() || msg.isMidiClock()) return;   // el MIDI IN del ASR no necesita el reloj del controlador
    const auto now = Time::getMillisecondCounter();
    // el mismo controlador puede llegar por dos caminos en el .exe (Options de JUCE y los puertos del XS-10):
    // un mensaje igual que llego por el otro camino hace menos de 60 ms es la misma pulsacion
    if (! msg.isSysEx() && msg.getRawDataSize() <= 3)
    {
        const SpinLock::ScopedLockType l (recentLock);
        for (auto& r : recentMidi)
            if (r.len == msg.getRawDataSize() && r.source != source && now - r.ms < 60 && std::memcmp (r.b, msg.getRawData(), (size_t) r.len) == 0)
            { r.len = 0; return; }
        auto& r = recentMidi[(size_t) recentPos];
        recentPos = (recentPos + 1) % (int) recentMidi.size();
        r.len = msg.getRawDataSize(); r.source = source; r.ms = now;
        std::memcpy (r.b, msg.getRawData(), (size_t) r.len);
    }
    midiInCount.fetch_add (1);
    lastMidiInMs = now;
    // teclas pulsadas en el controlador (cualquier canal) para verlas en el teclado de pantalla
    if (msg.isNoteOn()) { midiHeld[(size_t) msg.getNoteNumber()].fetch_add (1); ++midiKeysVer; }
    else if (msg.isNoteOff()) { auto& h = midiHeld[(size_t) msg.getNoteNumber()]; if (h.load() > 0) h.fetch_sub (1); ++midiKeysVer; }
    else if (msg.isAllNotesOff() || msg.isAllSoundOff()) { for (auto& h : midiHeld) h = 0; ++midiKeysVer; }
    {
        String src;
        { const SpinLock::ScopedLockType l (infoLock); src = source == 0 ? String ("Options/DAW") : lastSourceName; }
        String t = msg.getDescription() + "  <- " + src;
        const SpinLock::ScopedLockType l (infoLock);
        lastMidiText = t;
        if (midiLogLines.size() < 400) midiLogLines.add (Time::getCurrentTime().toString (false, true, true, true) + "  " + t);
    }
    // perillas asignadas al DATA ENTRY / VOLUME: mueven el deslizador del panel y no van al MIDI IN
    if (msg.isController())
    {
        const int cc = msg.getControllerNumber();
        if (const int t = knobLearn.exchange (-1); t >= 0) { setKnobCc (t, cc); return; }
        for (int t = 0; t < numKnobTargets; ++t)
            if (knobCcs[(size_t) t].load() == cc) { knobValue[(size_t) t] = (float) msg.getControllerValue() / 127.0f; return; }
    }
    if (! running.load()) return;   // apagada: no se encola nada que llegue de golpe al arrancar
    if (msg.isSysEx())
    {
        std::vector<uint8_t> d { 0xF0 };
        d.insert (d.end(), msg.getSysExData(), msg.getSysExData() + msg.getSysExDataSize());
        d.push_back (0xF7);
        m.midiIn (d.data(), (int) d.size());
    }
    else if (msg.getRawDataSize() > 0 && ! msg.isMetaEvent())
    {
        // MPK mini: los pads mandan por el canal 10; el ASR escucha en su canal base (1), asi que se pasan
        // al canal 1 para que toquen el instrumento elegido igual que las teclas
        if (msg.getChannel() == 10 && msg.getRawDataSize() <= 3 && (msg.isNoteOnOrOff() || msg.isAftertouch()))
        {
            uint8_t d[3] = {};
            std::memcpy (d, msg.getRawData(), (size_t) msg.getRawDataSize());
            d[0] = uint8_t (d[0] & 0xf0);
            m.midiIn (d, msg.getRawDataSize());
        }
        else
            m.midiIn (msg.getRawData(), msg.getRawDataSize());
    }
}

String Asr10Host::midiDiagnostics() const
{
    String last;
    { const SpinLock::ScopedLockType l (infoLock); last = lastMidiText; }
    return "mensajes " + String ((int) midiInCount.load()) + ", ultimo: " + (last.isEmpty() ? String ("ninguno") : last)
         + " | DUART MIDI: receptor " + (m.duart.receiverOn (0) ? "activo" : "APAGADO") + ", en cola " + String ((int) m.duart.receiveQueued (0))
         + ", leidos por el OS " + String ((int64) m.duart.rxDelivered[0]) + ", perdidos " + String ((int64) m.duart.midiDropped)
         + " | CPU " + String (speed() * 100.0, 0) + " %";
}

void Asr10Host::writeMidiLog (bool force)
{
    // diagnostico del MIDI en la carpeta de las EPROM: XS10-MIDI.txt (los primeros 400 mensajes y el estado)
    const auto now = Time::getMillisecondCounter();
    if (! force && now - midiLogLastWrite < 3000) return;
    midiLogLastWrite = now;
    const auto folder = savedFolder();
    if (! folder.isDirectory()) return;
    String devs; StringArray lines;
    { const SpinLock::ScopedLockType l (infoLock); devs = midiDevices; lines = midiLogLines; }
    String txt = "XS-10 diagnostico MIDI - " + Time::getCurrentTime().toString (true, true) + "\r\n"
               + "Puertos: " + devs + "\r\n" + midiDiagnostics() + "\r\n\r\n" + lines.joinIntoString ("\r\n") + "\r\n";
    folder.getChildFile ("XS10-MIDI.txt").replaceWithText (txt);
}

void Asr10Host::startMidiRecording()
{
    const ScopedLock sl (midiRecLock);
    midiRec.clear();
    midiRecStart = m.totalCycles();
    midiRecording = true;
}

bool Asr10Host::stopMidiRecording (const File& f, String& message)
{
    std::vector<std::pair<uint8_t, uint64_t>> bytes;
    {
        const ScopedLock sl (midiRecLock);
        midiRecording = false;
        bytes.swap (midiRec);
    }
    // bytes del cable -> mensajes (con estado corrido) -> archivo MIDI de un tiempo a 120 bpm, 960 ppq
    MidiMessageSequence seq;
    uint8_t status = 0; std::vector<uint8_t> msgBytes; int need = 0;
    auto lengthFor = [] (uint8_t st) { const int hi = st & 0xF0; return (hi == 0xC0 || hi == 0xD0) ? 1 : 2; };
    for (auto& [b, cyc] : bytes)
    {
        if (b >= 0xF8) continue;   // reloj / active sensing en tiempo real
        const double sec = (double) (cyc - midiRecStart) / Mc68302::clockHz;
        if (b & 0x80)
        {
            if (b >= 0xF0) { status = 0; continue; }   // SysEx y comunes del sistema: no se guardan
            status = b; msgBytes.clear(); need = lengthFor (b); continue;
        }
        if (status == 0) continue;
        msgBytes.push_back (b);
        if ((int) msgBytes.size() == need)
        {
            MidiMessage mm = need == 1 ? MidiMessage (status, msgBytes[0]) : MidiMessage (status, msgBytes[0], msgBytes[1]);
            mm.setTimeStamp (sec * 1920.0);   // 120 bpm, 960 ppq -> 1920 ticks por segundo
            seq.addEvent (mm);
            msgBytes.clear();
        }
    }
    seq.updateMatchedPairs();
    MidiFile mf;
    mf.setTicksPerQuarterNote (960);
    mf.addTrack (seq);
    f.deleteFile();
    FileOutputStream out (f);
    if (! out.openedOk() || ! mf.writeTo (out)) { message = "No se pudo escribir " + f.getFullPathName(); return false; }
    message = "MIDI guardado: " + f.getFileName() + " (" + String (seq.getNumEvents()) + " eventos)";
    return true;
}

void Asr10Host::popMidiOut (MidiBuffer& out, int sampleOffset)
{
    std::vector<uint8_t> b;
    {
        const SpinLock::ScopedTryLockType sl (midiOutLock);
        if (! sl.isLocked()) return;
        b.swap (midiOutPending);
    }
    for (auto byte : b)
    {
        if (byte >= 0xF8) { out.addEvent (MidiMessage (byte), sampleOffset); continue; }
        if (byte & 0x80) { if (byte >= 0xF0) { outStatus = 0; continue; } outStatus = byte; outData.clear(); continue; }
        if (outStatus == 0) continue;
        outData.push_back (byte);
        const int need = ((outStatus & 0xF0) == 0xC0 || (outStatus & 0xF0) == 0xD0) ? 1 : 2;
        if ((int) outData.size() == need)
        {
            out.addEvent (need == 1 ? MidiMessage (outStatus, outData[0]) : MidiMessage (outStatus, outData[0], outData[1]), sampleOffset);
            outData.clear();
        }
    }
}

String Asr10Host::diskName() const
{
    return m.fdc.disk.inserted() ? String (m.fdc.disk.name) : String();
}

bool Asr10Host::prepareFolder (const File& folder, String& message)
{
    auto set = scanFolder (folder);
    if (! set.complete())
    {
        message = "No encontre las dos EPROM (alta y baja) en " + folder.getFullPathName()
                + ".\nNombres esperados como asr-65e0-hi-1.5b.bin y asr-648c-lo-1.5b.bin.";
        return false;
    }
    MemoryBlock hb, lb;
    set.hi.loadFileAsData (hb);
    set.lo.loadFileAsData (lb);
    std::vector<uint8_t> hi ((const uint8_t*) hb.getData(), (const uint8_t*) hb.getData() + hb.getSize());
    std::vector<uint8_t> lo ((const uint8_t*) lb.getData(), (const uint8_t*) lb.getData() + lb.getSize());
    stopTimer();
    bootMenu = false;
    stopThread (3000);
    running = false;
    {
        const ScopedLock sl (machineLock);
        std::string err;
        if (! m.loadRoms (hi, lo, err))
        {
            message = String (err);
            return false;
        }
        m.traceUnknown = false;
        m.reset();
        m.kpc.reset();
    }
    romSet = set;
    saveFolder (folder);
    restoreScsiFromSettings();
    // sistema de arranque: el ultimo elegido en el menu; si no, el 3.53
    if (! bootDisk.existsAsFile() || ! set.osImages.contains (bootDisk))
    {
        bootDisk = File();
        if (auto x = parseXML (settingsFile()))
        {
            const File last (x->getStringAttribute ("bootOs"));
            if (set.osImages.contains (last)) bootDisk = last;
        }
        if (bootDisk == File())
            for (auto& f : set.osImages)
                if (f.hasFileExtension ("img") && (f.getFileName().contains ("3.5") || bootDisk == File())) bootDisk = f;
    }
    message = "EPROM " + set.hi.getFileName() + " + " + set.lo.getFileName()
            + (set.osImages.isEmpty() ? String() : String (CharPointer_UTF8 ("  \xc2\xb7  ")) + String (bootChoices().size()) + " sistemas");
    return true;
}

bool Asr10Host::loadFolder (const File& folder, String& message)
{
    if (! prepareFolder (folder, message)) return false;
    startMachine();
    return true;
}

void Asr10Host::startMachine()
{
    stopTimer();
    bootMenu = false;
    stopThread (3000);
    {
        const ScopedLock sl (machineLock);
        m.fdc.disk.eject();
        insertedFile = File();
        m.reset();
        m.kpc.reset();
    }
    bootInsertAt = 2600.0;   // ms de maquina: el disco entra cuando ya pide "INSERT DISK"
    running = true;
    startThread (Priority::high);
}

void Asr10Host::powerCycle()
{
    if (! romSet.complete()) return;
    startMachine();
}

// ---------------------------------------------------------------- interruptor POWER y menu de arranque
String Asr10Host::osLabel (const File& f)
{
    // "Ensoniq ASR-10 OS v3.53 (for ROM v1.5 machines).img" -> "3.53"
    const auto n = f.getFileNameWithoutExtension();
    const auto lower = n.toLowerCase();
    int p = lower.indexOf ("os v");
    if (p < 0) p = lower.indexOf ("os ");
    String v = p >= 0 ? n.substring (p + 3).trimStart().trimCharactersAtStart ("vV") : n;
    v = v.initialSectionContainingOnly ("0123456789.");
    return v.isNotEmpty() ? v : n.substring (0, 12).toUpperCase();
}

Array<File> Asr10Host::bootChoices() const
{
    Array<File> out;
    StringArray labels;
    auto add = [&] (const File& f) {
        const auto l = osLabel (f);
        const int i = labels.indexOf (l);
        if (i < 0) { labels.add (l); out.add (f); }
        else if (f.hasFileExtension ("img") && ! out[i].hasFileExtension ("img")) out.set (i, f);
    };
    for (auto& f : romSet.osImages)
        if (! f.getFileName().contains ("(XS10)")) add (f);
    // en orden de version
    struct Cmp { static int compareElements (const File& a, const File& b) { return osLabel (a).compareNatural (osLabel (b)); } } cmp;
    out.sort (cmp);
    return out;
}

void Asr10Host::showBootMenu()
{
    const auto choices = bootChoices();
    if (choices.isEmpty()) return;
    menuIndex = jlimit (0, choices.size() - 1, menuIndex);
    const auto& f = choices[menuIndex];
    String v = osLabel (f);
    // un sistema para EPROM 1.0 no arranca en una maquina con EPROM 1.5 (y al reves): se avisa
    const auto fn = f.getFileName().toLowerCase();
    const bool forV10 = fn.contains ("rom v1.0"), forV15 = fn.contains ("rom v1.5");
    const bool mismatch = (forV10 && romSet.romVersion == "1.5") || (forV15 && romSet.romVersion == "1.0");
    String line = "BOOT OS=" + v;
    const String tail = mismatch ? "ROM1.0" : String (menuIndex + 1) + "/" + String (choices.size());
    line = line.paddedRight (' ', Kpc::cols - tail.length()) + tail;
    m.kpc.hostScreen (line.toStdString(), 8, 8 + v.length());
}

void Asr10Host::powerOn (bool withMenu)
{
    if (! romSet.complete() || isPoweredOn()) return;
    const auto choices = bootChoices();
    if (! withMenu || choices.size() <= 1)
    {
        if (choices.size() == 1) bootDisk = choices[0];
        startMachine();
        return;
    }
    menuIndex = 0;
    for (int i = 0; i < choices.size(); ++i)
        if (osLabel (choices[i]) == osLabel (bootDisk)) menuIndex = i;
    {
        const ScopedLock sl (machineLock);
        m.kpc.reset();
    }
    bootMenu = true;
    menuDeadline = Time::getMillisecondCounterHiRes() + 6000.0;
    showBootMenu();
    startTimer (100);
}

void Asr10Host::powerOff()
{
    stopTimer();
    bootMenu = false;
    String msg;
    if (m.fdc.disk.inserted() && m.fdc.disk.dirty) saveDisk (msg);   // lo grabado en el disquete no se pierde
    stopThread (3000);
    running = false;
    const ScopedLock sl (machineLock);
    m.fdc.disk.eject();
    insertedFile = File();
    m.kpc.reset();
}

void Asr10Host::button (int code, bool down)
{
    if (running.load()) { m.kpc.button (code, down); return; }
    if (! bootMenu.load() || ! down) return;
    const auto choices = bootChoices();
    menuDeadline = Time::getMillisecondCounterHiRes() + 6000.0;
    if (code == 0x0a || code == 0x10) { menuIndex = (menuIndex + 1) % jmax (1, choices.size()); showBootMenu(); }        // arriba / derecha
    else if (code == 0x0b || code == 0x11) { menuIndex = (menuIndex + choices.size() - 1) % jmax (1, choices.size()); showBootMenu(); }   // abajo / izquierda
    else if (code == 0x23) bootSelected();                        // ENTER: arranca ya
    else if (code == 0x21) { powerOff(); }                        // CANCEL: se queda apagado
}

void Asr10Host::timerCallback()
{
    if (! bootMenu.load()) { stopTimer(); return; }
    if (Time::getMillisecondCounterHiRes() >= menuDeadline) bootSelected();
}

void Asr10Host::bootSelected()
{
    if (! bootMenu.load()) return;
    const auto choices = bootChoices();
    if (isPositiveAndBelow (menuIndex, choices.size()))
    {
        bootDisk = choices[menuIndex];
        XmlElement x ("ASR10STUDIO");
        if (auto old = parseXML (settingsFile())) x = *old;
        x.setAttribute ("bootOs", bootDisk.getFullPathName());
        settingsFile().getParentDirectory().createDirectory();
        x.writeTo (settingsFile());
    }
    startMachine();
}

File Asr10Host::findRomFolder()
{
    auto ok = [] (const File& d) { return d.isDirectory() && scanFolder (d).complete(); };
    if (const auto saved = savedFolder(); ok (saved)) return saved;
    const auto exeDir = File::getSpecialLocation (File::currentExecutableFile).getParentDirectory();
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    Array<File> direct { exeDir.getChildFile ("ROM"), exeDir.getChildFile ("ROMs"), exeDir.getParentDirectory().getChildFile ("ROM"),
                         File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("ASR10-Studio").getChildFile ("ROM") };
    for (auto& d : direct) if (ok (d)) return d;
    // busqueda corta (3 niveles) de una EPROM alta del ASR-10 en las carpetas habituales del usuario
    Array<File> roots { File::getSpecialLocation (File::userDesktopDirectory), File::getSpecialLocation (File::userDocumentsDirectory),
                        home.getChildFile ("Downloads"), File::getSpecialLocation (File::userMusicDirectory),
                        home.getChildFile ("OneDrive").getChildFile ("Desktop"), home.getChildFile ("OneDrive").getChildFile ("Documents"),
                        home.getChildFile ("OneDrive").getChildFile ("Escritorio"), home.getChildFile ("OneDrive").getChildFile ("Documentos") };
    int visited = 0;
    std::function<File (const File&, int)> walk = [&] (const File& dir, int depth) -> File {
        if (++visited > 3000 || ! dir.isDirectory()) return {};
        for (auto& f : dir.findChildFiles (File::findFiles, false, "*.bin"))
        {
            const auto n = f.getFileName().toLowerCase();
            if (n.startsWith ("asr") && n.contains ("hi") && f.getSize() == 131072 && ok (dir)) return dir;
        }
        if (depth >= 3) return {};
        for (auto& sub : dir.findChildFiles (File::findDirectories, false))
            if (! sub.getFileName().startsWithChar ('.'))
                if (auto r = walk (sub, depth + 1); r != File()) return r;
        return {};
    };
    for (auto& r : roots)
        if (auto found = walk (r, 0); found != File()) return found;
    return {};
}

bool Asr10Host::startDiskBuild (const Array<File>& audio, const File& outImage, String& message)
{
    if (! romSet.complete()) { message = "Primero elige la carpeta con tus EPROM."; return false; }
    if (diskBuildRunning()) { message = "Ya se esta creando un disco."; return false; }
    File osFile = bootDisk.existsAsFile() ? bootDisk : File();
    if (osFile == File()) for (auto& f : bootChoices()) if (osLabel (f) == "3.53") osFile = f;
    if (osFile == File()) { message = "No encuentro el disco del sistema."; return false; }
    // los sonidos, en mono y recortados a 30 s
    AudioFormatManager fm; fm.registerBasicFormats();
    std::vector<DiskBuilder::Sound> sounds;
    StringArray bad;
    for (auto& f : audio)
    {
        std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples <= 0) { bad.add (f.getFileName()); continue; }
        const int n = (int) std::min<long long> ((long long) r->lengthInSamples, (long long) (r->sampleRate * DiskBuilder::maxSecondsPerSound));
        AudioBuffer<float> b ((int) jmax (1u, r->numChannels), n);
        r->read (&b, 0, n, 0, true, true);
        DiskBuilder::Sound snd;
        snd.name = f.getFileName().toStdString();
        snd.rate = r->sampleRate;
        snd.mono.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            float v = 0; for (int c = 0; c < b.getNumChannels(); ++c) v += b.getSample (c, i);
            snd.mono[(size_t) i] = v / (float) b.getNumChannels();
        }
        sounds.push_back (std::move (snd));
    }
    if (sounds.empty()) { message = "No pude leer ninguno de los archivos (WAV, AIFF, FLAC, OGG o MP3)."; return false; }
    // reparto en disquetes: un HD (1,6 MB) guarda unos 24 s de sonido a la frecuencia del ASR, y 8 instrumentos
    std::vector<std::vector<DiskBuilder::Sound>> disks (1);
    double secs = 0;
    for (auto& snd : sounds)
    {
        const double len = (double) snd.mono.size() / snd.rate;
        if (! disks.back().empty() && (secs + len > 24.0 || (int) disks.back().size() >= DiskBuilder::maxSounds)) { disks.emplace_back(); secs = 0; }
        disks.back().push_back (snd);
        secs += len;
    }
    MemoryBlock hb, lb, ob;
    romSet.hi.loadFileAsData (hb); romSet.lo.loadFileAsData (lb); osFile.loadFileAsData (ob);
    auto toVec = [] (const MemoryBlock& m) { return std::vector<uint8_t> ((const uint8_t*) m.getData(), (const uint8_t*) m.getData() + m.getSize()); };
    struct Job : Thread
    {
        Job (Asr10Host& h) : Thread ("XS10 disk builder"), host (h) {}
        Asr10Host& host;
        std::vector<uint8_t> hi, lo, os;
        std::vector<std::vector<DiskBuilder::Sound>> disks;
        File out;
        StringArray bad;
        void say (const String& t) { const SpinLock::ScopedLockType l (host.infoLock); host.diskBuildText = t; }
        void run() override
        {
            StringArray made, errors;
            for (size_t d = 0; d < disks.size() && ! threadShouldExit(); ++d)
            {
                const File target = disks.size() == 1 ? out : out.getSiblingFile (out.getFileNameWithoutExtension() + "-" + String ((int) d + 1) + out.getFileExtension());
                std::vector<uint8_t> img; std::string rep;
                const String prefix = disks.size() > 1 ? "Disco " + String ((int) d + 1) + "/" + String ((int) disks.size()) + ": " : String();
                const bool ok = DiskBuilder::build (hi, lo, os, disks[d], img, rep,
                    [this, prefix] (const std::string& t, double f) { say (prefix + String (t) + " " + String (roundToInt (f * 100)) + " %"); return ! threadShouldExit(); });
                if (ok && target.replaceWithData (img.data(), img.size())) made.add (target.getFileName() + " (" + String (rep) + ")");
                else errors.add (prefix + String (rep));
            }
            String msg = made.isEmpty() ? String ("No se pudo crear el disco: ") + errors.joinIntoString ("; ")
                                        : "Disco creado: " + made.joinIntoString (", ") + (errors.isEmpty() ? String() : "  -  errores: " + errors.joinIntoString ("; "));
            if (! bad.isEmpty()) msg << "  -  no se pudieron leer: " << bad.joinIntoString (", ");
            if (! made.isEmpty())
            {
                const File first = disks.size() == 1 ? out : out.getSiblingFile (out.getFileNameWithoutExtension() + "-1" + out.getFileExtension());
                String m2;
                if (host.isRunning() && host.insertDisk (first, m2)) msg << "  -  ya esta en la disquetera (LOAD para verlo)";
            }
            say (msg);
        }
    };
    auto job = std::make_unique<Job> (*this);
    job->hi = toVec (hb); job->lo = toVec (lb); job->os = toVec (ob);
    job->disks = std::move (disks); job->out = outImage.withFileExtension ("img"); job->bad = bad;
    diskBuildThread = std::move (job);
    diskBuildThread->startThread (Thread::Priority::low);
    message = "Creando el disco con " + String ((int) sounds.size()) + " sonido(s)...";
    return true;
}

String Asr10Host::status() const
{
    if (! romSet.complete()) return "Sin EPROM: elige la carpeta con tus EPROM y discos del sistema";
    const bool midiRecent = midiInCount.load() > 0 && Time::getMillisecondCounter() - lastMidiInMs.load() < 1500;
    String devs;
    { const SpinLock::ScopedLockType l (infoLock); devs = midiDevices; }
    const String midi = String (CharPointer_UTF8 ("  \xc2\xb7  MIDI IN ")) + (midiRecent ? String (CharPointer_UTF8 ("\xe2\x97\x8f")) : midiInCount.load() > 0 ? String ("ok") : String ("sin datos"))
                      + (devs.isNotEmpty() ? " [" + devs + "]" : String());
    if (! isPoweredOn()) return "Apagada: pulsa POWER en el panel" + midi;
    return midi.substring (5) + "  -  " + String (CharPointer_UTF8 ("ROM ")) + (romSet.romVersion.isNotEmpty() ? romSet.romVersion : String ("?"))
         + String (CharPointer_UTF8 ("  \xc2\xb7  CPU 68302 a ")) + String (speed() * 100.0, 0) + " %";
}

void Asr10Host::run()
{
   #if JUCE_WINDOWS
    timeBeginPeriod (1);   // Sleep(1) de 1 ms y no de 15,6: si no, la placa produce el audio a rafagas
   #endif
    // La placa corre a 16 MHz. Con audio en marcha el ritmo lo marca la tarjeta de sonido: se emula lo justo
    // para tener ~40 ms de audio esperando (sin huecos ni desbordes, asi no hay chasquidos ni desafinacion
    // por desfase entre los dos relojes). Sin audio (sin tarjeta, pruebas) se sigue al reloj del sistema.
    constexpr int sliceMs = 1;
    constexpr int cyclesPerSlice = (int) (Mc68302::clockHz / 1000 * sliceMs);
    auto next = Time::getMillisecondCounterHiRes();
    double windowStart = next, emulated = 0.0;
    while (! threadShouldExit())
    {
        const double now0 = Time::getMillisecondCounterHiRes();
        static const bool forceWall = SystemStats::getEnvironmentVariable ("XS10_WALLCLOCK", {}).isNotEmpty();
        const bool audioDriven = ! forceWall && now0 - lastRenderMs.load() < 250.0;
        if (audioDriven)
        {
            const int target = audioTarget.load();
            int burst = 0;
            while (m.audioAvailable() < target && burst++ < 60 && ! threadShouldExit())
            {
                {
                    const ScopedLock sl (machineLock);
                    m.run (cyclesPerSlice);
                }
                pumpFileToInput (sliceMs);
                emulated += sliceMs;
            }
            next = Time::getMillisecondCounterHiRes();
            Thread::sleep (1);
        }
        else if (pauseWithoutAudio.load() && lastRenderMs.load() > 0.0)
        {
            // sala oculta en XStudio: nadie escucha, la placa espera sin gastar CPU (sigue al volver)
            Thread::sleep (20);
            next = Time::getMillisecondCounterHiRes();
            windowStart = next; emulated = 0.0;
            continue;
        }
        else
        {
            {
                const ScopedLock sl (machineLock);
                m.run (cyclesPerSlice * 2);
            }
            pumpFileToInput (sliceMs * 2);
            emulated += sliceMs * 2;
            next += sliceMs * 2;
            const double now = Time::getMillisecondCounterHiRes();
            const double wait = next - now;
            if (wait >= 1.0) Thread::sleep ((int) wait);
            else if (wait < -100.0) next = now;   // si se atrasa mucho no intenta recuperar
        }
        if (bootInsertAt >= 0.0 && (double) m.totalCycles() / (Mc68302::clockHz / 1000.0) >= bootInsertAt)
        {
            bootInsertAt = -1.0;
            String msg;
            if (bootDisk.existsAsFile() && ! m.fdc.disk.inserted()) insertDisk (bootDisk, msg);
        }
        const double now = Time::getMillisecondCounterHiRes();
        if (now - windowStart >= 500.0)
        {
            speedRatio = jmin (1.0, emulated / (now - windowStart));   // 1.0 = tiempo real
            windowStart = now;
            emulated = 0.0;
        }
    }
   #if JUCE_WINDOWS
    timeEndPeriod (1);
   #endif
    running = false;
}

void Asr10Host::renderAudio (float* left, float* right, int numFrames, double hostRate)
{
    float* outs[2] = { left, right };
    renderAudioMulti (outs, 2, numFrames, hostRate);
    if (hostRate > 0) playLibrary (outs, 2, numFrames, hostRate);
}

void Asr10Host::renderAudioMulti (float* const* outs, int numOuts, int numFrames, double hostRate)
{
    numOuts = jlimit (0, Asr10Machine::frameStride, numOuts);
    // las AUX que el anfitrion no recibe van sumadas a la principal
    for (int a = 0; a < 3; ++a) m.auxSeparate[a] = numOuts >= 4 + a * 2 && outs[2 + a * 2] != nullptr;
    auto clearAll = [&] { for (int c = 0; c < numOuts; ++c) if (outs[c] != nullptr) std::fill (outs[c], outs[c] + numFrames, 0.0f); };
    if (! running.load() || hostRate <= 0) { clearAll(); return; }
    // el hilo de la placa mantiene por delante un bloque del anfitrion mas un margen: ese margen es la
    // latencia que se suma al tocar (MIDI o teclado), asi que empieza pequeno (8 ms) y solo crece si hay
    // huecos (+4 ms cada vez, hasta 40 ms); tras 10 s sin huecos baja 1 ms
    const double rate = (double) m.audioRate();
    const double nowMs = Time::getMillisecondCounterHiRes();
    lastRenderMs = nowMs;
    {
        const auto u = underruns.load();
        if (u != lastUnderrunSeen) { lastUnderrunSeen = u; marginMs = jmin (40.0, marginMs + 4.0); lastMarginChange = nowMs; }
        else if (nowMs - lastMarginChange > 10000.0 && marginMs > 8.0) { marginMs -= 1.0; lastMarginChange = nowMs; }
    }
    audioTarget = (int) (numFrames * rate / hostRate + rate * marginMs / 1000.0) + 16;
    constexpr int NC = Asr10Machine::frameStride;
    if (priming)
    {
        if (m.audioAvailable() < audioTarget.load())   // esperando a llenar: silencio que se desvanece
        {
            for (int i = 0; i < numFrames; ++i)
                for (int c = 0; c < NC; ++c)
                {
                    hist[c][3] *= 0.995f;
                    if (c < numOuts && outs[c] != nullptr) outs[c][i] = hist[c][3];
                }
            for (int c = 0; c < NC; ++c) for (int k = 0; k < 3; ++k) hist[c][k] = hist[c][3];
            lastHostRate = hostRate;
            return;
        }
        priming = false;
    }
    // interpolacion cubica (Catmull-Rom) entre muestras del OTTO (su frecuencia depende de las voces activas)
    const double step = rate / hostRate;
    for (int i = 0; i < numFrames; ++i)
    {
        while (resPos >= 1.0)
        {
            float fr[NC];
            if (! m.readFrame (fr)) { for (int c = 0; c < NC; ++c) fr[c] = hist[c][3]; priming = true; ++underruns; }   // hueco: se rellena otra vez
            for (int c = 0; c < NC; ++c) { hist[c][0] = hist[c][1]; hist[c][1] = hist[c][2]; hist[c][2] = hist[c][3]; hist[c][3] = fr[c]; }
            resPos -= 1.0;
        }
        const float t = (float) resPos;
        auto cr = [t] (const float* y) {
            return y[1] + 0.5f * t * (y[2] - y[0] + t * (2.0f * y[0] - 5.0f * y[1] + 4.0f * y[2] - y[3] + t * (3.0f * (y[1] - y[2]) + y[3] - y[0])));
        };
        for (int c = 0; c < numOuts; ++c) if (outs[c] != nullptr) outs[c][i] = cr (hist[c]);
        resPos += step;
    }
    // si se acumula demasiado (la tarjeta va algo mas lenta que la placa) se descarta lo sobrante
    if (m.audioAvailable() > audioTarget.load() * 4)
    {
        float fr[NC];
        while (m.audioAvailable() > audioTarget.load() * 2 && m.readFrame (fr)) ++dropped;
    }
    lastHostRate = hostRate;
    const SpinLock::ScopedTryLockType sl (wavLock);
    if (sl.isLocked() && wavWriter != nullptr && numOuts >= 2)
    {
        const float* ch[2] = { outs[0], outs[1] };
        wavWriter->write (ch, numFrames);
    }
}

void Asr10Host::feedInput (const float* left, const float* right, int numFrames, double hostRate) { { const SpinLock::ScopedTryLockType l (libraryLock); if (! l.isLocked() || ! library.empty()) return; } feedNow (left, right, numFrames, hostRate); }
void Asr10Host::soundToInstrument (int n, const File& f)
{
    if (sampler != nullptr && sampler->busy()) { setNews ("Espera: la XS-10 aun esta sampleando el sonido anterior"); return; } xstudio::SoundLibrary::Item i; i.file = f; std::vector<float> d; double r = 44100; if (! xstudio::SoundLibrary::load (i, d, r)) { setNews ("No pude leer " + f.getFileName()); return; }
    sampler.reset(); sampler = std::make_shared<InstrumentSampler> (*this, n, std::move (d), r, f.getFileNameWithoutExtension());
}
// el sonido de la libreria: por la entrada de sampleo, o solo para escucharlo
void Asr10Host::playLibrary (float* const* outs, int numOuts, int numFrames, double hostRate)
{
    const SpinLock::ScopedTryLockType l (libraryLock); if (! l.isLocked()) return;
    auto at = [] (const std::vector<float>& v, double p) { const auto k = (size_t) p; if (k + 1 >= v.size()) return 0.0f; const float t = (float) (p - (double) k); return v[k] + (v[k + 1] - v[k]) * t; };
    if (! library.empty()) { libraryBlock.resize ((size_t) numFrames); for (auto& x : libraryBlock) { x = at (library, libraryAt); libraryAt += libraryRate / hostRate; } feedNow (libraryBlock.data(), libraryBlock.data(), numFrames, hostRate); if (libraryAt > (double) library.size() + hostRate) library.clear(); }
    if (! heard.empty()) { for (int i = 0; i < numFrames; ++i) { const float x = at (heard, heardAt) * 0.6f; heardAt += heardRate / hostRate; for (int c = 0; c < jmin (2, numOuts); ++c) if (outs[c] != nullptr) outs[c][i] += x; } if (heardAt >= (double) heard.size()) heardAt = 1.0e12; }
}
void Asr10Host::feedNow (const float* left, const float* right, int numFrames, double hostRate)
{
    if (! running.load() || hostRate <= 0 || numFrames <= 0) return;
    const double step = hostRate / m.adcRate();
    inTmpL.clear(); inTmpR.clear();
    // el convertidor de la maquina: inPos recorre la entrada (lo pendiente y el bloque nuevo) en pasos de 1/adcRate s
    inBand.set (hostRate, m.adcRate()); const int reach = inBand.reach(); inHistL.insert (inHistL.end(), left, left + numFrames); inHistR.insert (inHistR.end(), right, right + numFrames);
    while (inPos + reach + 1 < (double) inHistL.size())
    {
        inTmpL.push_back (inBand.at (inHistL.data(), inHistL.size(), inPos)); inTmpR.push_back (inBand.at (inHistR.data(), inHistR.size(), inPos)); inPos += step;
    }
    const int drop = std::min ((int) inHistL.size(), std::max (0, (int) inPos - reach)); inHistL.erase (inHistL.begin(), inHistL.begin() + drop); inHistR.erase (inHistR.begin(), inHistR.begin() + drop); inPos -= drop;
    const SpinLock::ScopedLockType il (inputLock);
    m.pushInput (inTmpL.data(), inTmpR.data(), (int) inTmpL.size());
}

// ---------------------------------------------------------------- proyectos (.xs10)
namespace
{
    int64 romHash (const std::vector<uint8_t>& rom)   // FNV-1a de 64 bits
    {
        uint64 h = 1469598103934665603ull;
        for (auto b : rom) { h ^= b; h *= 1099511628211ull; }
        return (int64) h;
    }
}

bool Asr10Host::saveProject (MemoryBlock& out, String& message)
{
    if (! running.load() && ! romSet.complete()) { message = "La maquina no esta encendida."; return false; }
    std::vector<uint8_t> st;
    {
        const ScopedLock sl (machineLock);   // entre dos trozos de 2 ms: estado coherente
        st = m.saveState();
    }
    out.reset();
    MemoryOutputStream mo (out, false);
    mo.write ("XS10PROJ", 8);
    mo.writeInt (1);
    mo.writeInt64 (romHash (m.rom));
    mo.writeString (insertedFile.getFullPathName());
    MemoryBlock packed;
    {
        MemoryOutputStream po (packed, false);
        GZIPCompressorOutputStream gz (po, 6);
        gz.write (st.data(), st.size());
    }
    mo.writeInt64 ((int64) st.size());
    mo.writeInt64 ((int64) packed.getSize());
    mo.write (packed.getData(), packed.getSize());
    mo.flush();
    message = "Proyecto guardado (" + String ((double) out.getSize() / 1048576.0, 1) + " MB)";
    return true;
}

File Asr10Host::systemDisk() const
{
    for (auto& f : bootChoices()) if (osLabel (f) == "3.53") return f; return bootDisk;
}
bool Asr10Host::openState (const std::vector<uint8_t>& state, String& message)
{
    stopTimer();
    bootMenu = false;
    stopThread (3000);
    bool ok;
    {
        const ScopedLock sl (machineLock);
        ok = m.loadState (state);
    }
    bootInsertAt = -1.0;
    running = true;
    startThread (Priority::high);
    message = ok ? String ("Proyecto abierto") : String ("No se pudo abrir el proyecto (version distinta).");
    return ok;
}

bool Asr10Host::loadProject (const MemoryBlock& in, String& message)
{
    MemoryInputStream mi (in, false);
    char magic[8] {};
    if (mi.read (magic, 8) != 8 || std::memcmp (magic, "XS10PROJ", 8) != 0 || mi.readInt() != 1) { message = "No es un proyecto del XS-10."; return false; }
    const int64 hash = mi.readInt64();
    const String diskPath = mi.readString();
    const int64 rawSize = mi.readInt64(), packedSize = mi.readInt64();
    if (! romSet.complete() || m.rom.empty()) { message = "Primero elige la carpeta con tus EPROM."; return false; }
    if (hash != romHash (m.rom)) { message = "El proyecto se hizo con otras EPROM: carga la misma carpeta."; return false; }
    if (packedSize <= 0 || packedSize > mi.getNumBytesRemaining() || rawSize <= 0 || rawSize > (int64) 256 * 1048576) { message = "Proyecto danado."; return false; }
    MemoryInputStream pin ((const char*) in.getData() + mi.getPosition(), (size_t) packedSize, false);
    GZIPDecompressorInputStream gz (pin);
    std::vector<uint8_t> st ((size_t) rawSize);
    if (gz.read (st.data(), (int) rawSize) != (int) rawSize) { message = "Proyecto danado."; return false; }
    insertedFile = File (diskPath);
    return openState (st, message);
}

bool Asr10Host::saveProjectFile (const File& f, String& message)
{
    MemoryBlock mb;
    if (! saveProject (mb, message)) return false;
    if (! f.replaceWithData (mb.getData(), mb.getSize())) { message = "No se pudo escribir " + f.getFullPathName(); return false; }
    message = "Proyecto guardado: " + f.getFileName() + " (" + String ((double) mb.getSize() / 1048576.0, 1) + " MB)";
    return true;
}

bool Asr10Host::loadProjectFile (const File& f, String& message)
{
    MemoryBlock mb;
    if (! f.loadFileAsData (mb)) { message = "No se pudo leer " + f.getFullPathName(); return false; }
    if (! loadProject (mb, message)) return false;
    message = "Proyecto abierto: " + f.getFileName();
    return true;
}

//==============================================================================
// Asignacion de perillas (se guarda en XS10-perillas.txt, en la carpeta del XS-10)
void Asr10Host::setKnobCc (int target, int cc)
{
    if (! juce::isPositiveAndBelow (target, (int) numKnobTargets)) return;
    for (int t = 0; t < numKnobTargets; ++t)          // una perilla solo puede mover un destino
        if (t != target && cc >= 0 && knobCcs[(size_t) t].load() == cc) knobCcs[(size_t) t] = -1;
    knobCcs[(size_t) target] = cc;
    const auto f = savedFolder().getChildFile ("XS10-perillas.txt");
    f.getParentDirectory().createDirectory();
    f.replaceWithText ("dataentry=" + String (knobCcs[0].load()) + "\nvolume=" + String (knobCcs[1].load()) + "\n");
}

void Asr10Host::loadKnobMap()
{
    const auto f = savedFolder().getChildFile ("XS10-perillas.txt");
    if (! f.existsAsFile()) return;
    for (auto& line : StringArray::fromLines (f.loadFileAsString()))
    {
        const auto k = line.upToFirstOccurrenceOf ("=", false, false).trim();
        const int v = line.fromFirstOccurrenceOf ("=", false, false).trim().getIntValue();
        if (k == "dataentry") knobCcs[0] = juce::jlimit (-1, 127, v);
        if (k == "volume")    knobCcs[1] = juce::jlimit (-1, 127, v);
    }
}
} // namespace asr10
