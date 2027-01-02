#include "../../../common/SpInput.h"
#include "plugin/Sp12Processor.h"
#include "plugin/Sp12Editor.h"

juce::AudioProcessor::BusesProperties Sp12Processor::makeBuses()
{
    auto b = BusesProperties()
                 .withInput ("Sample In", juce::AudioChannelSet::stereo(), true)
                 .withOutput ("Mix Out", juce::AudioChannelSet::stereo(), true);
    for (int ch = 1; ch <= 8; ++ch)
        b = b.withOutput ("Channel " + juce::String (ch), juce::AudioChannelSet::mono(), false);
    return b;
}

Sp12Processor::Sp12Processor (const juce::String& tag) : AudioProcessor (makeBuses()), memoryTag (tag)
{
    juce::PropertiesFile::Options o;
    o.applicationName = "XS-12 Turbo";
    o.filenameSuffix = ".settings";
    o.folderName = "XS-12 Turbo";
    o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);
    if (const auto env = juce::SystemStats::getEnvironmentVariable ("SP12_ROMS", {}); env.isNotEmpty())
        settings->setValue ("romFolder", env);

    findAndKeepRoms();
    loadMachine();
}

Sp12Processor::~Sp12Processor()
{
    saveMemoryToDisk();
}

void Sp12Processor::setPowered (bool on)
{
    if (on == poweredOn.load()) return;
    if (! on)
    {
        saveMemoryToDisk();
        recorder.stopWav();
        {
            const juce::ScopedLock sl (machineLock);
            poweredOn = false;
            machineReady = false;
            statusText = "Apagada: pulsa el boton de encendido";
        }
        const juce::SpinLock::ScopedLockType pl (panelLock);
        panelCopy = Panel {};
        return;
    }
    poweredOn = true;
    loadMachine();
}

juce::File Sp12Processor::romFolder() const { return juce::File (settings->getValue ("romFolder")); }

juce::File Sp12Processor::privateRomFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XS-12 Turbo").getChildFile ("roms");
}

// Busca las EPROM del usuario y deja una copia privada en %APPDATA%\XS-12 Turbo\roms: desde entonces el XS-12
// arranca solo aunque la carpeta original se mueva o se borre. Nunca se distribuyen con el programa.
void Sp12Processor::findAndKeepRoms()
{
    const auto priv = privateRomFolder();
    auto complete = [] (const juce::File& d) { const auto r = Sp12RomSet::scan (d); return r.systemOk() && r.soundsOk(); };
    auto bootable = [] (const juce::File& d) { return Sp12RomSet::scan (d).systemOk(); };

    juce::File found;
    if (romFolder().isDirectory() && bootable (romFolder())) found = romFolder();
    if (found == juce::File() && complete (priv)) found = priv;
    if (found == juce::File())
    {
        // junto al programa (carpeta roms), y en Escritorio, Documentos, Descargas, Musica y OneDrive (hasta 3 niveles)
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        const auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        juce::Array<juce::File> roots { exeDir.getChildFile ("roms"), exeDir.getParentDirectory().getChildFile ("roms"),
                                        juce::File::getSpecialLocation (juce::File::userDesktopDirectory),
                                        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                        home.getChildFile ("Downloads"), juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                        home.getChildFile ("OneDrive").getChildFile ("Desktop"), home.getChildFile ("OneDrive").getChildFile ("Documents") };
        std::function<bool (const juce::File&, int)> walk = [&] (const juce::File& d, int depth) -> bool
        {
            if (! d.isDirectory()) return false;
            // una carpeta sirve si tiene directamente (o en zip) las EPROM del sistema
            bool hasCandidates = false;
            for (const auto& e : juce::RangedDirectoryIterator (d, false, "*", juce::File::findFiles))
            {
                const auto n = e.getFile().getFileName().toUpperCase();
                if (n.startsWith ("SP12") || (e.getFile().hasFileExtension ("zip") && (n.contains ("SP12") || n.contains ("SP-12") || n.contains ("EMU") || n.contains ("E-MU"))))
                { hasCandidates = true; break; }
            }
            if (hasCandidates && bootable (d)) { found = d; return true; }
            if (depth <= 0) return false;
            for (const auto& e : juce::RangedDirectoryIterator (d, false, "*", juce::File::findDirectories))
            {
                const auto n = e.getFile().getFileName();
                if (n.startsWith (".") || n.equalsIgnoreCase ("node_modules") || n.equalsIgnoreCase ("AppData")) continue;
                if (walk (e.getFile(), depth - 1)) return true;
            }
            return false;
        };
        for (auto& r : roots)
            if (walk (r, 3)) break;
    }
    if (found == juce::File()) return;

    // copia privada (si no es ya la privada)
    if (found != priv)
    {
        const auto set = Sp12RomSet::scan (found);
        if (set.systemOk() && priv.createDirectory())
        {
            auto put = [&] (const char* name, const std::vector<uint8_t>& v)
            {
                if (! v.empty()) priv.getChildFile (name).replaceWithData (v.data(), v.size());
            };
            put ("SP12A26.bin", set.a); put ("SP12B26.bin", set.b);
            const char* ms[4] = { "SP12MS1.bin", "SP12MS2.bin", "SP12MS3.bin", "SP12MS4.bin" };
            for (int i = 0; i < 4; ++i) put (ms[i], set.ms[(size_t) i]);
            put ("SP12LS12.bin", set.ls[0]); put ("SP12LS34.bin", set.ls[1]);
            if (complete (priv) || ! set.soundsOk()) found = priv;
        }
    }
    settings->setValue ("romFolder", found.getFullPathName());
    settings->saveIfNeeded();
}

void Sp12Processor::setRomFolder (const juce::File& f)
{
    saveMemoryToDisk();
    settings->setValue ("romFolder", f.getFullPathName());
    findAndKeepRoms();   // deja tambien la copia privada para los proximos arranques
    settings->saveIfNeeded();
    loadMachine();
}

juce::File Sp12Processor::memoryFile (bool main) const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XS-12 Turbo").getChildFile (main || memoryTag.isEmpty() ? juce::String ("memoria.bin") : "memoria-" + memoryTag + ".bin");
}

void Sp12Processor::saveMemoryToDisk()
{
    if (! machineReady.load()) return;
    std::vector<uint8_t> mem;
    {
        const juce::ScopedLock sl (machineLock);
        mem = machine.saveMemory();
    }
    memoryFile().getParentDirectory().createDirectory();
    memoryFile().replaceWithData (mem.data(), mem.size());
}

void Sp12Processor::loadMachine()
{
    if (! poweredOn.load()) { statusText = "Apagada: pulsa el boton de encendido"; return; }
    const juce::ScopedLock sl (machineLock);
    machineReady = false;
    const auto roms = Sp12RomSet::scan (romFolder());
    if (! roms.systemOk())
    {
        statusText = romFolder().isDirectory() ? roms.report() : juce::String ("Elige la carpeta con las EPROM de la SP-12 Turbo");
        return;
    }
    machine.loadRoms (roms.a, roms.b);
    if (roms.soundsOk())
    {
        std::vector<uint8_t> ms[4] = { roms.ms[0], roms.ms[1], roms.ms[2], roms.ms[3] };
        std::vector<uint8_t> ls[2] = { roms.ls[0], roms.ls[1] };
        machine.loadSoundRoms (ms, ls);
    }
    machine.reset();
    machine.sliders.fill (200);
    machineTime = 0.0;
    lastMacroAt = 0.0;
    macro.clear();
    juce::MemoryBlock mb;
    bool restored = false;
    if (memoryFile (! memoryFile().existsAsFile()).loadFileAsData (mb))
    {
        std::vector<uint8_t> v (static_cast<const uint8_t*> (mb.getData()), static_cast<const uint8_t*> (mb.getData()) + mb.getSize());
        restored = machine.loadMemory (v);
    }
    if (! restored)
    {
        // memoria sin inicializar (como una maquina con la pila nueva): Set-up 23 > 12 Clear All Mem > YES
        double t = 2.8;
        for (auto k : { sp12keys::setup, sp12keys::digits[2], sp12keys::digits[3], sp12keys::digits[1], sp12keys::digits[2], sp12keys::digits[9] })
        {
            macro.push_back ({ t, k, true });
            macro.push_back ({ t + 0.08, k, false });
            t += 0.25;
        }
    }
    loadImported();
    wantSegmentMode = true;
    statusText = roms.soundsOk() ? "SP-12 Turbo 2.6 con sus sonidos de fabrica" : "Sistema cargado; faltan ROM de sonidos: " + roms.missing.joinIntoString (", ");
    machineReady = true;
}

juce::String Sp12Processor::status() const { return statusText; }

//==============================================================================
// Sonidos importados
std::shared_ptr<const std::vector<float>> Sp12Processor::decodeSample (const juce::File& f, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->sampleRate <= 0) { error = "No pude leer " + f.getFileName() + " (usa WAV, MP3, AIFF, FLAC u OGG)."; return {}; }
    const int nIn = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 20.0));   // hasta 20 s
    if (nIn <= 0) { error = f.getFileName() + " esta vacio."; return {}; }
    juce::AudioBuffer<float> buf ((int) std::max (1u, r->numChannels), nIn);
    r->read (&buf, 0, nIn, 0, true, true);
    std::vector<float> mono ((size_t) nIn + 64, 0.0f);
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        for (int i = 0; i < nIn; ++i) mono[(size_t) i] += buf.getSample (ch, i) / (float) buf.getNumChannels();
    mono.resize ((size_t) nIn); auto out = std::make_shared<std::vector<float>> (xstudio::sampledBySp1200 (mono, r->sampleRate, sp12::Sp12Machine::kSampleRate)); if (out->empty()) out->push_back (0.0f);
    float peak = 0.0f;
    for (auto v : *out) peak = std::max (peak, std::abs (v));
    // normalizado y cuantizado a 12 bits, como lo guardaria la maquina
    const float g = peak > 1.0e-6f ? 0.97f / peak : 1.0f;
    for (auto& v : *out) v = std::round (v * g * 2047.0f) / 2048.0f;
    return out;
}

int Sp12Processor::currentBank() const
{
    const auto p = panel();
    for (int b = 0; b < 4; ++b)
        if (! ((p.led90 >> (2 + b)) & 1)) return b;
    return 0;
}

juce::String Sp12Processor::dropSample (int pad, const juce::File& file)
{
    if (! machineReady.load()) return "Primero elige la carpeta con las EPROM de la SP-12 Turbo";
    juce::String err;
    auto data = decodeSample (file, err);
    if (data == nullptr) return err;
    const int bank = currentBank();
    {
        const juce::ScopedLock sl (machineLock);
        machine.pendingCapture = std::move (data);
        machine.lastCapturedKey = 0xffffffff;
        pendingDrop = { bank, pad, file.getFullPathName() };
        // toca el pad una vez en la maquina: el sonido que dispare es el que queda sustituido
        // (se suelta antes, por si el raton lo tenia aun pulsado)
        macro.push_back ({ machineTime + 0.01, sp12keys::pads[pad & 7], false });
        macro.push_back ({ machineTime + 0.08, sp12keys::pads[pad & 7], true });
        macro.push_back ({ machineTime + 0.16, sp12keys::pads[pad & 7], false });
    }
    return file.getFileName() + " -> pad " + juce::String (pad + 1);
}

void Sp12Processor::sampleToPad (int pad)
{
    if (sampling()) { grabState = grabState.load() == 2 ? 3 : 0; return; }
    if (! machineReady.load()) return; grab.assign ((size_t) (hostRate * 20), 0.0f); grabAt = 0; grabQuiet = 0; grabPad = pad & 7; grabState = 1;
}
void Sp12Processor::sampleIn (const float* l, const float* r, int n)
{
    for (int i = 0; i < n; ++i)
    {
        const float x = 0.5f * (l[i] + r[i]); int s = grabState.load(); if (s == 1 && std::abs (x) > 0.008f) grabState = s = 2; if (s != 2) continue;
        const int at = grabAt.load(); if (at >= (int) grab.size()) { grabState = 3; return; } grab[(size_t) at] = x; grabAt = at + 1;
        grabQuiet = std::abs (x) > 0.001f ? 0 : grabQuiet + 1; if (grabQuiet > (int) (hostRate * 0.6)) { grabState = 3; return; }      // el sonido se apago: ya esta entero
    }
}
void Sp12Processor::finishSample()
{
    grabState = 0; const int n = juce::jmax (0, grabAt.load() - juce::jmax (0, grabQuiet - 200)); if (n < 64) { statusText = "No entro sonido"; return; }
    const auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("XStudio").getChildFile ("XS-12").getChildFile ("Muestras"); dir.createDirectory();
    const auto f = dir.getNonexistentChildFile ("Muestra", ".wav"); auto o = std::make_unique<juce::FileOutputStream> (f); if (! o->openedOk()) { statusText = "No pude guardar la muestra"; return; }
    { juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (o.get(), hostRate, 1, 16, {}, 0)); if (wr == nullptr) return; o.release(); const float* ch[1] { grab.data() }; wr->writeFromFloatArrays (ch, 1, n); }
    statusText = dropSample (grabPad, f);
}
void Sp12Processor::transport (bool play, bool record)
{
    const juce::ScopedLock sl (machineLock); const double t = machineTime + 0.01; const bool rec = record && play;      // RECORD se mantiene mientras se pulsa RUN
    if (rec) macro.push_back ({ t, sp12keys::record, true }); macro.push_back ({ t + 0.1, sp12keys::run, true }); macro.push_back ({ t + 0.18, sp12keys::run, false }); if (rec) macro.push_back ({ t + 0.26, sp12keys::record, false });
}

void Sp12Processor::pollCapture()
{
    if (grabState.load() == 3) finishSample();
    if (pendingDrop.pad < 0) return;
    uint32_t key;
    {
        const juce::ScopedLock sl (machineLock);
        key = machine.lastCapturedKey;
        if (key == 0xffffffff) return;
        machine.lastCapturedKey = 0xffffffff;
    }
    imported.erase (std::remove_if (imported.begin(), imported.end(), [&] (const Imported& i)
                    { return i.key == key || (i.bank == pendingDrop.bank && i.pad == pendingDrop.pad); }), imported.end());
    imported.push_back ({ pendingDrop.bank, pendingDrop.pad, key, pendingDrop.path });
    pendingDrop = {};
    saveImported();
}

void Sp12Processor::restorePad (int pad)
{
    const int bank = currentBank();
    const juce::ScopedLock sl (machineLock);
    for (auto it = imported.begin(); it != imported.end();)
    {
        if (it->bank == bank && it->pad == pad) { machine.replacements.erase (it->key); it = imported.erase (it); }
        else ++it;
    }
    saveImported();
}

juce::String Sp12Processor::importedName (int pad) const
{
    const int bank = currentBank();
    for (const auto& i : imported)
        if (i.bank == bank && i.pad == pad) return juce::File (i.path).getFileNameWithoutExtension();
    return {};
}

void Sp12Processor::saveImported()
{
    juce::StringArray lines;
    for (const auto& i : imported) lines.add (juce::String (i.bank) + "|" + juce::String (i.pad) + "|" + juce::String ((juce::int64) i.key) + "|" + i.path);
    settings->setValue ("importedSounds", lines.joinIntoString ("\n"));
    settings->saveIfNeeded();
}

void Sp12Processor::loadImported()
{
    imported.clear();
    machine.replacements.clear();
    for (const auto& line : juce::StringArray::fromLines (settings->getValue ("importedSounds")))
    {
        const auto parts = juce::StringArray::fromTokens (line, "|", "");
        if (parts.size() < 4) continue;
        Imported i { parts[0].getIntValue(), parts[1].getIntValue(), (uint32_t) parts[2].getLargeIntValue(),
                     parts.joinIntoString ("|", 3) };
        juce::String err;
        if (auto d = decodeSample (juce::File (i.path), err))
        {
            machine.replacements[i.key] = d;
            imported.push_back (i);
        }
    }
}

void Sp12Processor::prepareToPlay (double sr, int)
{
    hostRate = sr > 0 ? sr : 44100.0;
    recorder.prepare (hostRate);
    resample.prepare (sp12::Sp12Machine::kSampleRate * 4, hostRate);
    quarter = 0; for (auto& b : board) b.reset();
}

bool Sp12Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i)
        if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::mono()) return false;
    return true;
}

void Sp12Processor::pushUi (UiEvent e)
{
    const auto scope = uiFifo.write (1);
    if (scope.blockSize1 > 0) uiEvents[(size_t) scope.startIndex1] = e;
    else if (scope.blockSize2 > 0) uiEvents[(size_t) scope.startIndex2] = e;
}

void Sp12Processor::keyDown (Sp12Key k) { pushUi ({ 0, uint8_t (k.row * 8 + k.bit), 0.0f }); }
void Sp12Processor::keyUp (Sp12Key k) { pushUi ({ 1, uint8_t (k.row * 8 + k.bit), 0.0f }); }
void Sp12Processor::setSlider (int i, float v) { pushUi ({ 2, uint8_t (i), v }); }

void Sp12Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    if (grabState.load() != 0 && getTotalNumInputChannels() > 0) sampleIn (buffer.getReadPointer (0), buffer.getReadPointer (juce::jmin (1, getTotalNumInputChannels() - 1)), buffer.getNumSamples());
    buffer.clear();
    const juce::ScopedTryLock stl (machineLock);
    if (! stl.isLocked() || ! machineReady.load()) { midi.clear(); return; }

    // MIDI del host / controlador -> MIDI IN de la maquina (lo interpreta el propio sistema)
    for (const auto meta : midi)
    {
        // MPK mini (y controladores parecidos): sus pads (notas 36-43, o 44-51 por el canal 10) pulsan los pads 1-8 del panel
        // en el banco elegido con SELECT, como si se tocaran con la mano (sirve para grabar); sus 8 perillas
        // (CC 70-77 en la MK3, CC 1-8 en la MK2) mueven los 8 faders. El resto (teclado, etc.) entra por el MIDI IN.
        const auto m = meta.getMessage();
        // pads 1-8 = notas 36-43 en cualquier canal (la MPK puede tener los pads en el canal 1 o el 10);
        // banco B de la MPK (44-51) solo por el canal 10, para no robar las teclas graves del teclado
        const int nn = m.getNoteNumber();
        if ((m.isNoteOn() || m.isNoteOff()) && ((nn >= 36 && nn <= 43) || (m.getChannel() == 10 && nn >= 44 && nn <= 51)))
        {
            const int pad = (m.getNoteNumber() - 36) & 7;
            const auto k = sp12keys::pads[pad];
            if (m.isNoteOn()) marks.on (0, pad, nn); else marks.off (nn);
            if (m.isNoteOn()) { machine.keyRows[k.row] |= uint8_t (1 << k.bit); padDownAt[(size_t) pad] = machineTime; padUpAt[(size_t) pad] = -1.0; }
            else padUpAt[(size_t) pad] = padDownAt[(size_t) pad] + 0.03;   // al menos 30 ms pulsado: el sistema barre el teclado cada 1,2 ms
            continue;
        }
        if (m.isController())
        {
            const int cc = m.getControllerNumber();
            const int f = (cc >= 70 && cc <= 77) ? cc - 70 : (cc >= 1 && cc <= 8) ? cc - 1 : -1;
            if (f >= 0)
            {
                machine.sliders[(size_t) f] = (uint8_t) juce::jlimit (0, 255, m.getControllerValue() * 2);
                midiFader[(size_t) f] = photoFader[(size_t) f] = (float) m.getControllerValue() / 127.0f;
                continue;
            }
        }
        for (int i = 0; i < meta.numBytes; ++i)
            machine.sio.receive (0, meta.data[i]);
    }
    midi.clear();
    machine.sio.txA.clear();

    {
        const auto scope = uiFifo.read (uiFifo.getNumReady());
        auto apply = [this] (const UiEvent& e)
        {
            if (e.type == 2) { machine.sliders[(size_t) (e.a & 7)] = (uint8_t) juce::jlimit (0, 255, (int) std::lround (e.v * 255.0f)); return; }
            const int row = e.a / 8, bit = e.a % 8;
            if (e.type == 0) machine.keyRows[(size_t) row] |= uint8_t (1 << bit);
            else machine.keyRows[(size_t) row] &= uint8_t (~(1 << bit));
        };
        for (int i = 0; i < scope.blockSize1; ++i) apply (uiEvents[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) apply (uiEvents[(size_t) (scope.startIndex2 + i)]);
    }

    const int n = buffer.getNumSamples();
    auto mixBus = getBusBuffer (buffer, false, 0);
    const float master = mixVolume.load() * mixVolume.load() * 0.6f;
    const float metro = metronomeVolume.load() * metronomeVolume.load() * 0.5f;
    float* chOut[8] {};
    for (int c = 0; c < 8; ++c)
        if (1 + c < getBusCount (false) && getBus (false, 1 + c)->isEnabled())
            chOut[c] = getBusBuffer (buffer, false, 1 + c).getWritePointer (0);

    for (int i = 0; i < n; ++i)
    {
        float o[9];
        resample.next (o, [&] (float* y)
        {
            if (quarter == 0) {
            prev = next;
            metPrev = metNext;
            while (! macro.empty() && machineTime >= macro.front().at)
            {
                const auto m = macro.front();
                macro.pop_front();
                lastMacroAt = machineTime;
                if (m.down) machine.keyRows[m.key.row] |= uint8_t (1 << m.key.bit);
                else machine.keyRows[m.key.row] &= uint8_t (~(1 << m.key.bit));
            }
            for (size_t p = 0; p < 8; ++p)
                if (padUpAt[p] >= 0.0 && machineTime >= padUpAt[p])
                {
                    padUpAt[p] = -1.0;
                    machine.keyRows[sp12keys::pads[p].row] &= uint8_t (~(1 << sp12keys::pads[p].bit));
                }
            machine.step (next.data());
            if (machine.newStarts != 0)
            {
                if (recorder.midiActive())
                    for (int v = 0; v < 8; ++v) if ((machine.newStarts >> v) & 1) recorder.note (36 + v, 100, i);
                machine.newStarts = 0;
            }
            metNext = machine.metronome;
            // al encender: deja la maquina en modo SEGMENT, que es donde se graba (RECORD/EDIT + RUN/STOP)
            if (wantSegmentMode && macro.empty() && machineTime > lastMacroAt + 4.0
                && (int (machineTime * 1000.0) % 100) == 0)
            {
                const auto l0 = machine.lcd.line (0);
                if (l0.rfind ("Seg", 0) == 0) wantSegmentMode = false;
                else if (l0.rfind ("Song", 0) == 0)
                {
                    macro.push_back ({ machineTime + 0.01, sp12keys::songSeg, true });
                    macro.push_back ({ machineTime + 0.09, sp12keys::songSeg, false });
                    lastMacroAt = machineTime + 0.09;
                }
            }
            machineTime += 1.0 / sp12::Sp12Machine::kSampleRate;
            }
            quarter = (quarter + 1) & 3;
            constexpr float kFast = (float) (sp12::Sp12Machine::kSampleRate * 4); static const xstudio::SpFixed fixed (kFast); for (int c = 0; c < 8; ++c) y[c] = board[(size_t) c].run (c, next[(size_t) c], machine.triggerLow (c), fixed, kFast);      // los filtros de su placa
            y[8] = metNext;
        });
        float mix = 0.0f;
        for (int c = 0; c < 8; ++c)
        {
            const float x = o[c];
            mix += x;
            if (chOut[c] != nullptr) chOut[c][i] = x;
        }
        const float click = o[8] * metro;
        mixBus.setSample (0, i, mix * master + click);
        if (mixBus.getNumChannels() > 1) mixBus.setSample (1, i, mix * master + click);
    }
    for (auto b : machine.sio.txA) outBytes.push (b, midi, n - 1);      // su MIDI OUT
    machine.sio.txA.clear();
    recorder.process (mixBus);

    const juce::SpinLock::ScopedLockType pl (panelLock);
    panelCopy.ddram = machine.lcd.ddram;
    panelCopy.cgram = machine.lcd.cgram;
    panelCopy.displayOn = machine.lcd.displayOn();
    panelCopy.led8c = machine.led8c;
    panelCopy.led90 = machine.led90;
    panelCopy.serial = machine.lcd.serial;
}

Sp12Processor::Panel Sp12Processor::panel() const
{
    const juce::SpinLock::ScopedLockType pl (panelLock);
    return panelCopy;
}

void Sp12Processor::getStateInformation (juce::MemoryBlock& dest)
{
    if (! machineReady.load()) return;
    const juce::ScopedLock sl (machineLock);
    const auto mem = machine.saveMemory();
    dest.append (mem.data(), mem.size());
    // y los sonidos puestos en los pads, con su audio: el proyecto vale en otra computadora
    juce::MemoryOutputStream o (dest, true); o.writeInt (0x31425358); o.writeInt ((int) imported.size());
    for (const auto& i : imported)
    {
        const auto it = machine.replacements.find (i.key); const size_t n = it != machine.replacements.end() && it->second != nullptr ? it->second->size() : 0;
        o.writeInt (i.bank); o.writeInt (i.pad); o.writeInt ((int) i.key); o.writeString (i.path); o.writeInt ((int) n);
        for (size_t k = 0; k < n; ++k) o.writeShort ((short) juce::roundToInt ((*it->second)[k] * 2048.0f));
    }
}

void Sp12Processor::setStateInformation (const void* data, int size)
{
    const juce::ScopedLock sl (machineLock);
    if (! machineReady.load() || size <= 0) return;
    const int core = (int) machine.saveMemory().size();
    std::vector<uint8_t> v (static_cast<const uint8_t*> (data), static_cast<const uint8_t*> (data) + juce::jmin (size, core));
    if (size > core)
    {
        juce::MemoryInputStream in (static_cast<const uint8_t*> (data) + core, (size_t) (size - core), false);
        if (in.readInt() == 0x31425358)
        {
            imported.clear(); machine.replacements.clear(); const auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("XStudio").getChildFile ("XS-12").getChildFile ("Sonidos de proyectos");
            for (int n = in.readInt(); n > 0 && ! in.isExhausted(); --n)
            {
                Imported i; i.bank = in.readInt(); i.pad = in.readInt(); i.key = (uint32_t) in.readInt(); i.path = in.readString(); const int len = in.readInt(); if (len < 0 || len > (1 << 22)) break;
                auto d = std::make_shared<std::vector<float>> ((size_t) len); for (auto& x : *d) x = (float) in.readShort() / 2048.0f; if (len == 0) continue;
                machine.replacements[i.key] = d;
                if (! juce::File (i.path).existsAsFile())      // viene de otra computadora: su WAV se guarda aqui para la proxima vez
                {
                    folder.createDirectory(); const auto f = folder.getChildFile (juce::File::createLegalFileName (juce::File (i.path.replaceCharacter ('\\', '/')).getFileNameWithoutExtension()) + ".wav"); auto o = std::make_unique<juce::FileOutputStream> (f);
                    if (o->openedOk()) { o->setPosition (0); o->truncate(); juce::WavAudioFormat w; std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (o.get(), sp12::Sp12Machine::kSampleRate, 1, 16, {}, 0)); if (wr != nullptr) { o.release(); const float* ch[1] { d->data() }; wr->writeFromFloatArrays (ch, 1, len); i.path = f.getFullPathName(); } }
                }
                imported.push_back (i);
            }
            saveImported();
        }
    }
    if (machine.loadMemory (v)) { machine.reset(); macro.clear(); machineTime = 0.0; }
}

bool Sp12Processor::snapshot (std::vector<uint16_t>& sound, std::vector<uint8_t>& memory)
{
    if (! machineReady.load()) return false; const juce::ScopedLock sl (machineLock); sound.assign (machine.soundMem.begin(), machine.soundMem.begin() + 0x20000); memory = machine.saveMemory(); return true;
}
void Sp12Processor::putMemory (const std::vector<uint8_t>& v, const juce::String& text)
{
    {
        const juce::ScopedLock sl (machineLock); if (! machineReady.load() || ! machine.loadMemory (v)) return;
        // los sonidos de usuario son ahora los del riddim: fuera los WAV que se soltaron en ese banco
        for (auto i = machine.replacements.begin(); i != machine.replacements.end();) i = (i->first >> 16) >= 6 ? machine.replacements.erase (i) : std::next (i);
        machine.reset(); macro.clear(); machineTime = 0.0; statusText = text;
    }
    imported.erase (std::remove_if (imported.begin(), imported.end(), [] (const Imported& i) { return (i.key >> 16) >= 6; }), imported.end()); saveImported(); saveMemoryToDisk();
}

juce::AudioProcessorEditor* Sp12Processor::createEditor() { return makeSp12Editor (*this); }

#if ! defined (XS12_EMBEDDED)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Sp12Processor(); }
#endif
