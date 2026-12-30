#include "plugin/Xs81Processor.h"
#include "plugin/Xs81Editor.h"

namespace
{
    // MIDI (GM y los pads de la MPK mini: banco A 36-43, banco B 44-51) -> tecla de instrumento (fila, columna)
    struct NoteKey { int note, row, col; };
    constexpr NoteKey kNotes[] = {
        { 36, 0, 0 }, { 35, 1, 0 }, { 34, 2, 0 },                 // bombo 1-3
        { 38, 0, 1 }, { 40, 1, 1 }, { 33, 2, 1 },                 // caja 1-3
        { 42, 0, 2 }, { 44, 1, 2 }, { 46, 2, 2 },                 // charles cerrado, acento, abierto
        { 50, 0, 3 }, { 48, 1, 3 }, { 47, 2, 3 },                 // toms 1-3
        { 45, 0, 4 }, { 43, 1, 4 }, { 41, 2, 4 },                 // toms 4-6
        { 51, 0, 5 }, { 53, 1, 5 }, { 49, 2, 5 },                 // ride 1, ride 2, crash
        { 54, 0, 6 }, { 55, 1, 6 }, { 37, 2, 6 },                 // pandereta 1-2, rimshot
        { 70, 0, 7 }, { 69, 1, 7 }, { 39, 2, 7 } };               // shaker 1-2, palmas
}

Xs81Processor::BusesProperties Xs81Processor::makeBuses()
{
    BusesProperties b;
    b = b.withOutput ("Mix Out", juce::AudioChannelSet::stereo(), true);
    for (int v = 0; v < xs81::DmxMachine::numVoices; ++v)
        b = b.withOutput (xs81::DmxMachine::voiceName (v), juce::AudioChannelSet::mono(), false);
    return b;
}

Xs81Processor::Xs81Processor (const juce::String& tag) : AudioProcessor (makeBuses()), memoryTag (tag)
{
    for (auto& f : faderPos) f = 1.0f;
    faderPos[8] = 0.6f;                      // metronomo
    for (auto& p : pitchPos) p = 0.5f;
    juce::PropertiesFile::Options o;
    o.applicationName = "XS-81";
    o.filenameSuffix = ".settings";
    o.folderName = "XS-81";
    o.osxLibrarySubFolder = "Application Support";
    settings = std::make_unique<juce::PropertiesFile> (o);
    if (const auto env = juce::SystemStats::getEnvironmentVariable ("XS81_ROMS", {}); env.isNotEmpty())
        settings->setValue ("romFolder", env);
    for (int v = 0; v < 8; ++v) cardNames[(size_t) v] = settings->getValue ("card" + juce::String (v));
    findAndKeepRoms();
    loadMachine();
    keyMacro.startTimer (20);
}

Xs81Processor::~Xs81Processor() { keyMacro.stopTimer(); saveMemoryToDisk(); }

void Xs81Processor::setPowered (bool on)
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
        panelCopy.text.fill (' ');
        ++panelCopy.serial;
        return;
    }
    poweredOn = true;
    loadMachine();
}

void Xs81Processor::typeTempo (int bpm)
{
    bpm = juce::jlimit (20, 250, bpm);
    auto& s = keyMacro.steps;
    double t = keyMacro.clock + 0.05;
    auto tap = [&] (Xs81Key k) { s.push_back ({ t, k, true }); s.push_back ({ t + 0.08, k, false }); t += 0.28; };
    tap (xs81keys::tempo);
    const auto digits = juce::String (bpm).paddedLeft ('0', 3);
    for (auto ch : digits) tap (xs81keys::digit (ch - '0'));
    tap (xs81keys::tempo);
    keyMacro.lastTyped = bpm;
}

void Xs81Processor::KeyMacro::timerCallback()
{
    clock += 0.02;
    while (! steps.empty() && clock >= steps.front().at)
    {
        const auto st = steps.front();
        steps.erase (steps.begin());
        st.down ? proc.keyDown (st.key) : proc.keyUp (st.key);
    }
    // seguir el tempo de XStudio / del DAW: se escribe cuando la maquina esta parada (SELECT SEQ)
    if (steps.empty() && proc.followHostTempo.load() && proc.running())
    {
        const int want = (int) std::lround (proc.hostBpm.load());
        if (want >= 20 && want <= 250 && want != lastTyped && juce::String (proc.panel().text.data(), 16).contains ("SELECT"))
            proc.typeTempo (want);
    }
}

juce::File Xs81Processor::romFolder() const { return juce::File (settings->getValue ("romFolder")); }

juce::File Xs81Processor::privateRomFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XS-81").getChildFile ("roms");
}

// Busca el sistema y las ROM del usuario y deja una copia privada en %APPDATA%\XS-81\roms: desde entonces el
// XS-81 arranca solo aunque la carpeta original se mueva. Nunca se distribuyen con el programa.
void Xs81Processor::findAndKeepRoms()
{
    const auto priv = privateRomFolder();
    juce::File found;
    if (romFolder().isDirectory() && Xs81RomSet::scan (romFolder()).systemOk()) found = romFolder();
    if (found == juce::File() && Xs81RomSet::scan (priv).systemOk()) found = priv;
    if (found == juce::File())
    {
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
            const auto n = d.getFileName().toUpperCase();
            if ((n.contains ("DMX") || n.contains ("OBERHEIM") || n.contains ("OBDMX") || n.contains ("XS-81") || n == "ROMS")
                && Xs81RomSet::scan (d).systemOk()) { found = d; return true; }
            if (depth <= 0) return false;
            for (const auto& e : juce::RangedDirectoryIterator (d, false, "*", juce::File::findDirectories))
            {
                const auto sub = e.getFile().getFileName();
                if (sub.startsWith (".") || sub.equalsIgnoreCase ("AppData") || sub.equalsIgnoreCase ("node_modules")) continue;
                if (walk (e.getFile(), depth - 1)) return true;
            }
            return false;
        };
        for (auto& r : roots)
            if (walk (r, 3)) break;
    }
    if (found == juce::File()) return;
    if (found != priv)
    {
        const auto set = Xs81RomSet::scan (found);
        if (set.systemOk() && priv.createDirectory())
        {
            priv.getChildFile ("SYSTEM_U18.BIN").replaceWithData (set.u18.data(), set.u18.size());
            if (! set.u17.empty()) priv.getChildFile ("SYSTEM_U17.BIN").replaceWithData (set.u17.data(), set.u17.size());
            for (const auto& [n, d] : set.sounds)
                if (! n.startsWith ("SYSTEM_")) priv.getChildFile (n + ".BIN").replaceWithData (d.data(), d.size());
            found = priv;
        }
    }
    settings->setValue ("romFolder", found.getFullPathName());
    settings->saveIfNeeded();
}

void Xs81Processor::setRomFolder (const juce::File& f)
{
    saveMemoryToDisk();
    settings->setValue ("romFolder", f.getFullPathName());
    // la carpeta elegida manda: se rehace la copia privada a partir de ella
    privateRomFolder().deleteRecursively();
    findAndKeepRoms();
    settings->saveIfNeeded();
    loadMachine();
}

void Xs81Processor::chooseCardRom (int voice, const juce::String& spec)
{
    settings->setValue ("card" + juce::String (voice), spec);
    settings->saveIfNeeded();
    const juce::ScopedLock sl (machineLock);
    juce::String used;
    machine.loadVoiceRom (voice, roms.cardRom (voice, spec, used));
    cardNames[(size_t) voice] = used;
}

juce::File Xs81Processor::memoryFile (bool main) const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XS-81").getChildFile (main || memoryTag.isEmpty() ? juce::String ("memoria.bin") : "memoria-" + memoryTag + ".bin");
}

void Xs81Processor::saveMemoryToDisk()
{
    if (! machineReady.load()) return;
    const juce::ScopedLock sl (machineLock);
    const auto f = memoryFile();
    f.getParentDirectory().createDirectory();
    f.replaceWithData (machine.ram.data(), machine.ram.size());
}

void Xs81Processor::loadMachine()
{
    if (! poweredOn.load()) { statusText = "Apagada: pulsa el boton de encendido"; return; }
    const juce::ScopedLock sl (machineLock);
    machineReady = false;
    roms = Xs81RomSet::scan (romFolder());
    if (! roms.systemOk())
    {
        statusText = "Elige la carpeta con el sistema (DMX F0/F1 o B0/B1) y las ROM de sonido";
        return;
    }
    machine.loadSystem (roms.u18, roms.u17);
    juce::StringArray missing;
    for (int v = 0; v < xs81::DmxMachine::numVoices; ++v)
    {
        juce::String used;
        machine.loadVoiceRom (v, roms.cardRom (v, settings->getValue ("card" + juce::String (v)), used));
        cardNames[(size_t) v] = used;
        if (used.isEmpty()) missing.add (xs81::DmxMachine::voiceName (v));
    }
    juce::MemoryBlock mb;
    if (memoryFile (! memoryFile().existsAsFile()).loadFileAsData (mb) && mb.getSize() == machine.ram.size())
        std::memcpy (machine.ram.data(), mb.getData(), mb.getSize());
    for (int p = 0; p < 10; ++p) machine.faders[(size_t) p] = (int) std::lround (faderPos[(size_t) p].load() * 100.0f);
    for (int v = 0; v < 8; ++v) machine.pitchAdj[(size_t) v] = (int) std::lround (pitchPos[(size_t) v].load() * 100.0f);
    machine.reset();
    machineTime = 0.0;
    held.fill (0);
    feeder.reset();
    midiUpAt.fill (-1.0);
    statusText = "Sistema " + roms.systemName + (missing.isEmpty() ? juce::String() : "  -  sin ROM: " + missing.joinIntoString (", "));
    machineReady = true;
}

void Xs81Processor::prepareToPlay (double sr, int) { hostRate = sr > 0 ? sr : 44100.0; recorder.prepare (hostRate); resample.prepare (xs81::DmxMachine::kRate, hostRate); }

bool Xs81Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (l.getMainOutputChannelSet() != juce::AudioChannelSet::stereo() && l.getMainOutputChannelSet() != juce::AudioChannelSet::mono()) return false;
    for (int i = 1; i < l.outputBuses.size(); ++i)
        if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != juce::AudioChannelSet::mono()) return false;
    return true;
}

void Xs81Processor::pushUi (UiEvent e)
{
    const auto scope = uiFifo.write (1);
    if (scope.blockSize1 > 0) uiEvents[(size_t) scope.startIndex1] = e;
    else if (scope.blockSize2 > 0) uiEvents[(size_t) scope.startIndex2] = e;
}

void Xs81Processor::keyDown (Xs81Key k) { pushUi ({ 0, k.port, k.bit, 0.0f }); }
void Xs81Processor::keyUp (Xs81Key k) { pushUi ({ 1, k.port, k.bit, 0.0f }); }
void Xs81Processor::setFader (int p, float v) { faderPos[(size_t) p] = juce::jlimit (0.0f, 1.0f, v); pushUi ({ 2, (uint8_t) p, 0, v }); }
void Xs81Processor::setPitch (int voice, float v) { pitchPos[(size_t) voice] = juce::jlimit (0.0f, 1.0f, v); pushUi ({ 3, (uint8_t) voice, 0, v }); }

Xs81Processor::Panel Xs81Processor::panel() const
{
    const juce::SpinLock::ScopedLockType pl (panelLock);
    return panelCopy;
}

void Xs81Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    buffer.clear();
    const juce::ScopedTryLock stl (machineLock);
    if (! stl.isLocked() || ! machineReady.load()) { midi.clear(); return; }

    // MIDI exacto a la muestra: cada evento se aplica justo cuando le toca dentro del bloque (asi el
    // secuenciador lo graba en su sitio aunque la cuantizacion este apagada)
    auto applyMidi = [this] (const juce::MidiMessage& m)
    {
        if (m.isNoteOnOrOff())
        {
            for (int i = 0; i < (int) std::size (kNotes); ++i)
                if (kNotes[i].note == m.getNoteNumber())
                {
                    const auto k = xs81keys::drum (kNotes[i].row, kNotes[i].col);
                    const int at = kNotes[i].row * 8 + kNotes[i].col; if (m.isNoteOn()) marks.on (at / 16, at % 16, m.getNoteNumber()); else marks.off (m.getNoteNumber());
                    if (m.isNoteOn()) { held[k.port] |= uint8_t (1 << k.bit); midiDownAt[(size_t) i] = machineTime; midiUpAt[(size_t) i] = -1.0; }
                    else midiUpAt[(size_t) i] = midiDownAt[(size_t) i] + 0.06;
                    break;
                }
        }
        else if (m.isController())
        {
            // perillas de la MPK mini (CC 70-77; MK2: CC 1-8) = faders de las 8 voces; CC 7 = VOLUME
            const int cc = m.getControllerNumber();
            const int f = (cc >= 70 && cc <= 77) ? cc - 70 : (cc >= 1 && cc <= 8) ? cc - 1 : cc == 7 ? 9 : -1;
            if (f >= 0)
            {
                const float v = (float) m.getControllerValue() / 127.0f;
                faderPos[(size_t) f] = v;
                faderMovedByMidi[(size_t) f] = true;
                machine.setFader (f, (int) std::lround (v * 100.0f));
            }
        }
    };
    auto midiIt = midi.begin();

    {
        const auto scope = uiFifo.read (uiFifo.getNumReady());
        auto apply = [this] (const UiEvent& e)
        {
            switch (e.type)
            {
                case 0: held[e.a] |= uint8_t (1 << e.b); break;
                case 1: held[e.a] &= uint8_t (~(1 << e.b)); break;
                case 2: machine.setFader (e.a, (int) std::lround (e.v * 100.0f)); break;
                case 3: machine.setPitch (e.a, (int) std::lround (e.v * 100.0f)); break;
                default: break;
            }
        };
        for (int i = 0; i < scope.blockSize1; ++i) apply (uiEvents[(size_t) (scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) apply (uiEvents[(size_t) (scope.startIndex2 + i)]);
    }

    const int n = buffer.getNumSamples();
    auto mixBus = getBusBuffer (buffer, false, 0);
    float* chOut[8] {};
    for (int c = 0; c < 8; ++c)
        if (1 + c < getBusCount (false) && getBus (false, 1 + c)->isEnabled())
            chOut[c] = getBusBuffer (buffer, false, 1 + c).getWritePointer (0);

    for (int i = 0; i < n; ++i)
    {
        while (midiIt != midi.end() && (*midiIt).samplePosition <= i) { applyMidi ((*midiIt).getMessage()); ++midiIt; }
        float o[10];
        resample.next (o, [&] (float* y)
        {
            for (size_t k = 0; k < midiUpAt.size(); ++k)
                if (midiUpAt[k] >= 0.0 && machineTime >= midiUpAt[k])
                {
                    midiUpAt[k] = -1.0;
                    const auto key = xs81keys::drum (kNotes[k].row, kNotes[k].col);
                    held[key.port] &= uint8_t (~(1 << key.bit));
                }
            feeder.beforeStep (machine, held, machineTime);
            machine.step (y);
            const uint8_t trig = machine.newTriggers;
            machine.newTriggers = 0;
            feeder.afterStep (trig, held, machineTime);
            if (trig != 0 && recorder.midiActive())
            {
                static constexpr int kVoiceCol[8] = { 0, 1, 2, 3, 4, 6, 7, 5 };
                for (int v = 0; v < 8; ++v)
                    if ((trig >> v) & 1)
                    {
                        const int row = juce::jlimit (0, 2, (int) machine.lastVariant[(size_t) v] - 1);
                        recorder.note (kNotes[kVoiceCol[v] * 3 + row].note, 100, i);
                    }
            }
            machineTime += 1.0 / xs81::DmxMachine::kRate;
        });
        auto at = [&] (int c) { return o[c]; };
        mixBus.setSample (0, i, at (0) * 0.5f);
        if (mixBus.getNumChannels() > 1) mixBus.setSample (1, i, at (1) * 0.5f);
        for (int c = 0; c < 8; ++c)
            if (chOut[c] != nullptr) chOut[c][i] = at (2 + c);
    }

    while (midiIt != midi.end()) { applyMidi ((*midiIt).getMessage()); ++midiIt; }
    midi.clear();
    recorder.process (mixBus);
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
            if (const auto bpm = pos->getBpm()) hostBpm = *bpm;
    const juce::SpinLock::ScopedLockType pl (panelLock);
    panelCopy.text = machine.display;
    panelCopy.serial = machine.displaySerial;
    panelCopy.triggers = machine.triggerCount;
}

void Xs81Processor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree t ("XS81");
    for (int p = 0; p < 10; ++p) t.setProperty ("f" + juce::String (p), faderPos[(size_t) p].load(), nullptr);
    for (int v = 0; v < 8; ++v) t.setProperty ("p" + juce::String (v), pitchPos[(size_t) v].load(), nullptr);
    if (machineReady.load())
    {
        const juce::ScopedLock sl (machineLock);
        t.setProperty ("ram", juce::Base64::toBase64 (machine.ram.data(), machine.ram.size()), nullptr);
    }
    juce::MemoryOutputStream os (dest, false);
    t.writeToStream (os);
}

void Xs81Processor::setStateInformation (const void* data, int size)
{
    const auto t = juce::ValueTree::readFromData (data, (size_t) size);
    if (! t.hasType ("XS81")) return;
    for (int p = 0; p < 10; ++p) if (t.hasProperty ("f" + juce::String (p))) setFader (p, (float) t["f" + juce::String (p)]);
    for (int v = 0; v < 8; ++v) if (t.hasProperty ("p" + juce::String (v))) setPitch (v, (float) t["p" + juce::String (v)]);
    juce::MemoryOutputStream mo;
    if (juce::Base64::convertFromBase64 (mo, t["ram"].toString()) && mo.getDataSize() == machine.ram.size())
    {
        const juce::ScopedLock sl (machineLock);
        std::memcpy (machine.ram.data(), mo.getData(), mo.getDataSize());
    }
}

juce::AudioProcessorEditor* Xs81Processor::createEditor() { return makeXs81Editor (*this); }

#if ! defined (XS81_EMBEDDED)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Xs81Processor(); }
#endif
