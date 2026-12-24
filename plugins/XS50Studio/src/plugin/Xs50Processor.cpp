#include "plugin/Xs50Processor.h"
#include "../../../common/MachineFiles.h"
#include "plugin/Xs50Editor.h"

using namespace xs50;

namespace
{
    juce::File settingsFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XS-50").getChildFile ("ajustes.xml");
    }

    struct Found { std::vector<uint8_t> program, pcmA, pcmB; };

    void consider (const juce::String& name, std::vector<uint8_t>&& data, Found& f, std::vector<std::vector<uint8_t>>& pcms)
    {
        const auto sz = data.size();
        if (sz == 65536)
        {
            static const char* k = "MarmbaVibes";
            if (std::search (data.begin(), data.end(), k, k + 11) != data.end())
            {
                // preferimos la version original (1.06) a la "CFW"
                if (f.program.empty() || ! name.containsIgnoreCase ("CFW")) f.program = std::move (data);
            }
        }
        else if (sz == 262144 || sz == 524288)
            pcms.push_back (std::move (data));
    }

    // las ROM de PCM se distinguen solas: en la A empiezan los sonidos 1-28 y en la B el resto, y cada sonido
    // empieza con una muestra a cero
    int zeroStarts (const std::vector<uint8_t>& r, const PcmRom& tableRom, bool asA)
    {
        int n = 0;
        for (int i = 0; i < 100; ++i)
        {
            const auto& w = tableRom.wave (i);
            const uint32_t s = w.start;
            if (asA != (s < 131072)) continue;
            const size_t off = (size_t) (s % 131072) * 2;
            if (off + 1 < r.size() && (r[off] & 0x7f) == 0 && (r[off + 1] & 0x7f) == 0) ++n;
        }
        return n;
    }
}

Xs50Processor::Xs50Processor()
    : AudioProcessor (BusesProperties().withOutput ("Salida", juce::AudioChannelSet::stereo(), true))
{
    memory = factoryBank();
    // banco guardado del usuario
    {
        juce::String info;
        const auto f = privateFolder().getChildFile ("banco.syx");
        if (f.existsAsFile())
        {
            juce::MemoryBlock mb;
            f.loadFileAsData (mb);
            std::string inf;
            auto pats = parseSysex (std::vector<uint8_t> ((const uint8_t*) mb.getData(), (const uint8_t*) mb.getData() + mb.getSize()), inf);
            if (pats.size() == 64) memory = pats;
        }
        // sin banco del usuario (o con el que trae el programa): los 64 patches originales, si estan en su carpeta
        const auto own = factoryBank(); bool untouched = memory.size() == own.size(); for (size_t i = 0; untouched && i < own.size(); ++i) untouched = std::string (memory[i].name()) == std::string (own[i].name());
if (memory.size() == 64 && std::string (memory[0].name()).rfind ("D-Anapad", 0) == 0) untouched = true;      // el banco analogico que venia como "FactoryPatches" tampoco es el de fabrica
        if (std::vector<uint8_t> d; untouched && ! privateFolder().getChildFile ("banco-propio").existsAsFile() && (xstudio::MachineFiles::d50Factory (d) || xstudio::MachineFiles::rom (0x8aa59cc1, { "d50", "d-50" }, d))) { std::string inf; auto pats = parseSysex (d, inf); if (pats.size() == 64) memory = pats; }
    }
    if (auto xml = juce::XmlDocument::parse (settingsFile()))
        folderSetting = juce::File (xml->getStringAttribute ("carpeta"));
    uiEdit = savedCopy = memory[0];
    synth.setPatch (uiEdit);
    findAndKeepRoms();
}

Xs50Processor::~Xs50Processor()
{
    saveBankToDisk();
}

juce::File Xs50Processor::privateFolder() const
{
    auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("XS-50");
    d.createDirectory();
    return d;
}

juce::File Xs50Processor::romFolder() const
{
    return folderSetting.isDirectory() ? folderSetting : privateFolder().getChildFile ("roms");
}

void Xs50Processor::setRomFolder (const juce::File& f)
{
    juce::String msg;
    if (loadRomsFrom (f, msg))
    {
        folderSetting = f;
        juce::XmlElement xml ("XS50");
        xml.setAttribute ("carpeta", f.getFullPathName());
        settingsFile().getParentDirectory().createDirectory();
        xml.writeTo (settingsFile());
    }
    statusText = msg;
}

juce::String Xs50Processor::status() const
{
    if (! poweredOn.load()) return "Apagado: pulsa el boton de encendido";
    return statusText;
}

bool Xs50Processor::loadRomsFrom (const juce::File& folder, juce::String& message)
{
    Found f;
    std::vector<std::vector<uint8_t>> pcms;
    auto readFile = [&] (const juce::File& file)
    {
        const auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".zip")
        {
            if (file.getSize() > 8 * 1024 * 1024) return;
            juce::ZipFile zip (file);
            for (int i = 0; i < zip.getNumEntries(); ++i)
            {
                const auto* e = zip.getEntry (i);
                if (e == nullptr || e->filename.endsWithChar ('/')) continue;
                if (e->uncompressedSize != 65536 && e->uncompressedSize != 262144 && e->uncompressedSize != 524288) continue;
                std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
                if (in == nullptr) continue;
                juce::MemoryBlock mb;
                in->readIntoMemoryBlock (mb);
                consider (e->filename, std::vector<uint8_t> ((const uint8_t*) mb.getData(), (const uint8_t*) mb.getData() + mb.getSize()), f, pcms);
            }
            return;
        }
        const auto sz = file.getSize();
        if (sz != 65536 && sz != 262144 && sz != 524288) return;
        juce::MemoryBlock mb;
        if (! file.loadFileAsData (mb)) return;
        consider (file.getFileName(), std::vector<uint8_t> ((const uint8_t*) mb.getData(), (const uint8_t*) mb.getData() + mb.getSize()), f, pcms);
    };
    for (const auto& e : juce::RangedDirectoryIterator (folder, false, "*", juce::File::findFiles))
        readFile (e.getFile());

    if (f.program.empty()) { message = "No encuentro el sistema del D-50 (64 KB) en " + folder.getFullPathName(); return false; }
    PcmRom r;
    std::string err;
    if (! r.loadProgram (f.program, err)) { message = err; return false; }
    // escoger A y B
    int bestA = -1, bestB = -1, scoreA = -1, scoreB = -1;
    for (int i = 0; i < (int) pcms.size(); ++i)
    {
        const int sa = zeroStarts (pcms[(size_t) i], r, true), sb = zeroStarts (pcms[(size_t) i], r, false);
        if (sa > scoreA) { scoreA = sa; bestA = i; }
        if (sb > scoreB && i != bestA) { scoreB = sb; bestB = i; }
    }
    if (bestA < 0 || bestB < 0 || bestA == bestB || scoreA < 10 || scoreB < 10)
    {
        // una sola ROM de 512 KB con todo
        bool single = false;
        for (auto& p : pcms)
            if (p.size() == 524288 && ! std::equal (p.begin(), p.begin() + 262144, p.begin() + 262144))
            {
                if (r.loadPcm (p, {}, err)) { single = true; f.pcmA = p; }
                break;
            }
        if (! single) { message = "No encuentro las 2 ROM de PCM (IC30 e IC29) en " + folder.getFullPathName(); return false; }
    }
    else
    {
        f.pcmA = pcms[(size_t) bestA];
        f.pcmB = pcms[(size_t) bestB];
        if (! r.loadPcm (f.pcmA, f.pcmB, err)) { message = err; return false; }
    }
    // copia privada
    const auto priv = privateFolder().getChildFile ("roms");
    if (folder != priv)
    {
        priv.createDirectory();
        priv.getChildFile ("sistema.bin").replaceWithData (f.program.data(), f.program.size());
        priv.getChildFile ("pcm_a.bin").replaceWithData (f.pcmA.data(), f.pcmA.size());
        if (! f.pcmB.empty()) priv.getChildFile ("pcm_b.bin").replaceWithData (f.pcmB.data(), f.pcmB.size());
    }
    {
        const juce::ScopedLock sl (getCallbackLock());
        rom = std::move (r);
        synth.setRom (&rom);
    }
    romOk = true;
    message = juce::String (rom.version) + " - 100 sonidos PCM listos";
    return true;
}

void Xs50Processor::findAndKeepRoms()
{
    juce::String msg;
    const auto envDir = juce::SystemStats::getEnvironmentVariable ("XS50_ROMS", {});
    if (envDir.isNotEmpty() && loadRomsFrom (juce::File (envDir), msg)) { statusText = msg; return; }
    if (folderSetting.isDirectory() && loadRomsFrom (folderSetting, msg)) { statusText = msg; return; }
    if (loadRomsFrom (privateFolder().getChildFile ("roms"), msg)) { statusText = msg; return; }
    // busqueda automatica (carpetas con "d50" / "roland" en el nombre, hasta 3 niveles)
    juce::Array<juce::File> roots;
    for (auto loc : { juce::File::userDesktopDirectory, juce::File::userDocumentsDirectory, juce::File::userMusicDirectory, juce::File::userHomeDirectory })
        roots.addIfNotAlreadyThere (juce::File::getSpecialLocation (loc));
    roots.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"));
    roots.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("OneDrive").getChildFile ("Desktop"));
    roots.add (juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getChildFile ("roms"));
    std::function<bool (const juce::File&, int)> scan = [&] (const juce::File& dir, int depth) -> bool
    {
        if (depth > 3 || ! dir.isDirectory()) return false;
        const auto n = dir.getFileName().toLowerCase();
        if (n.contains ("d50") || n.contains ("d-50") || n.contains ("d 50") || n.contains ("roland"))
            if (loadRomsFrom (dir, msg)) return true;
        for (const auto& e : juce::RangedDirectoryIterator (dir, false, "*", juce::File::findDirectories))
            if (scan (e.getFile(), depth + 1)) return true;
        return false;
    };
    for (const auto& r : roots)
        if (scan (r, 0)) { folderSetting = juce::File(); statusText = msg + " (encontradas solas)"; return; }
    statusText = "Faltan las ROM del D-50: elige su carpeta con \"Carpeta ROM...\" (sistema + PCM IC30/IC29)";
}

//==============================================================================
bool Xs50Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void Xs50Processor::prepareToPlay (double sr, int)
{
    hostRate = sr > 0 ? sr : 44100.0;
    synth.prepare (hostRate);
    recorder.prepare (hostRate);
}

const juce::String Xs50Processor::getProgramName (int i)
{
    if (i < 0 || i >= (int) memory.size()) return {};
    return juce::String (memory[(size_t) i].name()).trim();
}

void Xs50Processor::selectPatch (int index)
{
    index = juce::jlimit (0, 63, index);
    currentPatch = index;
    uiEdit = savedCopy = memory[(size_t) index];
    editedFlag = comparingFlag = false;
    setWholePatch (uiEdit);
}

void Xs50Processor::setWholePatch (const Patch& p)
{
    uiEdit = p;
    const juce::SpinLock::ScopedLockType sl (patchLock);
    pendingPatch = p;
    hasPending = true;
}

void Xs50Processor::setParam (int block, int offset, int value)
{
    value = juce::jlimit (0, paramMax (block, offset), value);
    uiEdit.at (block, offset) = (uint8_t) value;
    editedFlag = true;
    const auto w = paramFifo.write (1);
    if (w.blockSize1 > 0) paramEvents[(size_t) w.startIndex1] = { (int16_t) block, (int16_t) offset, (int16_t) value };
}

void Xs50Processor::writePatch (int index)
{
    index = juce::jlimit (0, 63, index);
    memory[(size_t) index] = uiEdit;
    currentPatch = index;
    savedCopy = uiEdit;
    editedFlag = false;
    saveBankToDisk();
}

void Xs50Processor::compare (bool on)
{
    comparingFlag = on;
    const juce::SpinLock::ScopedLockType sl (patchLock);
    pendingPatch = on ? savedCopy : uiEdit;
    hasPending = true;
}

void Xs50Processor::resetBank()
{
    privateFolder().getChildFile ("banco-propio").create();      // lo pidio el usuario: no volver a poner los originales
    memory = factoryBank();
    selectPatch (0);
    saveBankToDisk();
}

void Xs50Processor::saveBankToDisk()
{
    const auto syx = buildBankSysex (memory);
    privateFolder().getChildFile ("banco.syx").replaceWithData (syx.data(), syx.size());
}

juce::String Xs50Processor::loadSysexFile (const juce::File& f)
{
    juce::MemoryBlock mb;
    if (! f.loadFileAsData (mb)) return "No pude leer " + f.getFileName();
    std::string info;
    auto pats = parseSysex (std::vector<uint8_t> ((const uint8_t*) mb.getData(), (const uint8_t*) mb.getData() + mb.getSize()), info);
    if (pats.empty()) return f.getFileName() + ": no trae patches del D-50";
    if (pats.size() == 1) { setWholePatch (pats[0]); editedFlag = true; return "Patch cargado en edicion: " + juce::String (pats[0].name()).trim() + " (WRITE para guardarlo)"; }
    for (size_t i = 0; i < pats.size() && i < 64; ++i) memory[i] = pats[i];
    selectPatch (0);
    saveBankToDisk();
    return juce::String ((int) pats.size()) + " patches cargados de " + f.getFileName();
}

juce::String Xs50Processor::saveBankFile (const juce::File& f)
{
    const auto syx = buildBankSysex (memory);
    return f.replaceWithData (syx.data(), syx.size()) ? "Banco guardado: " + f.getFileName() : "No pude guardar " + f.getFileName();
}

juce::String Xs50Processor::savePatchFile (const juce::File& f)
{
    const auto syx = buildPatchSysex (uiEdit);
    return f.replaceWithData (syx.data(), syx.size()) ? "Patch guardado: " + f.getFileName() : "No pude guardar " + f.getFileName();
}

void Xs50Processor::setPowered (bool on)
{
    if (on == poweredOn.load()) return;
    poweredOn = on;
    if (! on) { recorder.stopWav(); saveBankToDisk(); keyboard.allNotesOff (0); }
}

//==============================================================================
void Xs50Processor::applyMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        synth.noteOn (m.getChannel(), m.getNoteNumber(), m.getVelocity());
        lastNote = m.getNoteNumber();
    }
    else if (m.isNoteOff()) synth.noteOff (m.getChannel(), m.getNoteNumber());
    else if (m.isPitchWheel()) synth.setBend ((float) (m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isChannelPressure()) synth.setAftertouch ((float) m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch()) synth.setAftertouch ((float) m.getAfterTouchValue() / 127.0f);
    else if (m.isProgramChange())
    {
        const int p = m.getProgramChangeNumber() % 64;
        const juce::SpinLock::ScopedLockType sl (patchLock);
        pendingPatch = memory[(size_t) p];
        hasPending = true;
        juce::MessageManager::callAsync ([this, p] { currentPatch = p; uiEdit = savedCopy = memory[(size_t) p]; editedFlag = false; });
    }
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (cc == 1) synth.setModWheel ((float) v / 127.0f);
        else if (cc == 64) synth.sustain (v >= 64);
        else if (cc == 7) volume = (float) v / 127.0f;
        else if (cc == 65) portamento = v >= 64;
        else if (cc == 123 || cc == 120) synth.allNotesOff();
        else
        {
            // perillas de la MPK mini (70-77) o 1-8 en otros controladores: corte, resonancia, ataque, caida,
            // reverb, chorus, balance de tonos y volumen del patch
            int k = -1;
            if (cc >= 70 && cc <= 77) k = cc - 70;
            else if (cc >= 21 && cc <= 28) k = cc - 21;
            if (k >= 0)
            {
                auto& P = synth.patch();
                const int val100 = v * 100 / 127;
                for (int b : { UP1, UP2, LP1, LP2 })
                {
                    if (k == 0) P.at (b, pp::tvfFreq) = (uint8_t) val100;
                    if (k == 1) P.at (b, pp::tvfReso) = (uint8_t) (v * 30 / 127);
                    if (k == 2) P.at (b, pp::tvaT1) = (uint8_t) val100;
                    if (k == 3) P.at (b, pp::tvaT5) = (uint8_t) val100;
                }
                if (k == 4) P.at (PATCH, pc::reverbBalance) = (uint8_t) val100;
                if (k == 5) { P.at (UCOM, tc::chorusBalance) = (uint8_t) val100; P.at (LCOM, tc::chorusBalance) = (uint8_t) val100; }
                if (k == 6) P.at (PATCH, pc::toneBalance) = (uint8_t) val100;
                if (k == 7) P.at (PATCH, pc::totalVolume) = (uint8_t) val100;
                const juce::SpinLock::ScopedTryLockType tl (audioCopyLock);
                if (tl.isLocked()) { audioCopy = P; audioEdited = true; }
            }
        }
    }
    else if (m.isSysEx())
    {
        // patch o banco del D-50 por MIDI: se carga en el hilo de mensajes
        std::vector<uint8_t> d { 0xF0 };
        d.insert (d.end(), m.getSysExData(), m.getSysExData() + m.getSysExDataSize());
        d.push_back (0xF7);
        juce::MessageManager::callAsync ([this, d]
        {
            std::string info;
            auto pats = parseSysex (d, info);
            if (pats.size() == 1) { setWholePatch (pats[0]); editedFlag = true; }
            else if (pats.size() > 1) { for (size_t i = 0; i < pats.size() && i < 64; ++i) memory[i] = pats[i]; selectPatch (0); }
        });
    }
}

void Xs50Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    buffer.clear();
    keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    if (! poweredOn.load()) { midi.clear(); return; }
    // cambios de la interfaz
    if (hasPending.load())
    {
        const juce::SpinLock::ScopedTryLockType tl (patchLock);
        if (tl.isLocked()) { synth.setPatch (pendingPatch); hasPending = false; }
    }
    {
        const auto r = paramFifo.read (paramFifo.getNumReady());
        auto apply = [this] (const ParamEv& e) { synth.patch().at (e.block, e.offset) = (uint8_t) e.value; };
        for (int i = 0; i < r.blockSize1; ++i) apply (paramEvents[(size_t) (r.startIndex1 + i)]);
        for (int i = 0; i < r.blockSize2; ++i) apply (paramEvents[(size_t) (r.startIndex2 + i)]);
    }
    synth.portamentoOn = portamento.load();
    synth.chaseOn = chase.load();
    synth.setVolume (volume.load());
    if (uiBend.load() != lastUiBend) { lastUiBend = uiBend.load(); synth.setBend (lastUiBend); }
    if (uiMod.load() != lastUiMod) { lastUiMod = uiMod.load(); synth.setModWheel (lastUiMod); }

    const int n = buffer.getNumSamples();
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : l;
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos) { synth.render (l + pos, r + pos, at - pos); pos = at; }
        const auto msg = meta.getMessage();
        if (msg.isNoteOn() && recorder.midiActive()) recorder.note (msg.getNoteNumber(), msg.getVelocity(), at);
        applyMidi (msg);
    }
    if (pos < n) synth.render (l + pos, r + pos, n - pos);
    midi.clear();
    recorder.process (buffer);
}

void Xs50Processor::pullUiChanges()
{
    if (! audioEdited.load()) return;
    const juce::SpinLock::ScopedLockType sl (audioCopyLock);
    uiEdit = audioCopy;
    editedFlag = true;
    audioEdited = false;
}

//==============================================================================
void Xs50Processor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("XS50");
    xml.setAttribute ("patch", currentPatch);
    xml.setAttribute ("volumen", (double) volume.load());
    xml.setAttribute ("portamento", portamento.load());
    xml.setAttribute ("chase", chase.load());
    const auto syx = buildBankSysex (memory);
    xml.setAttribute ("banco", juce::Base64::toBase64 (syx.data(), syx.size()));
    xml.setAttribute ("edicion", juce::Base64::toBase64 (uiEdit.d.data(), uiEdit.d.size()));
    xml.setAttribute ("editado", editedFlag);
    copyXmlToBinary (xml, dest);
}

void Xs50Processor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("XS50")) return;
    volume = (float) xml->getDoubleAttribute ("volumen", 0.85);
    portamento = xml->getBoolAttribute ("portamento");
    chase = xml->getBoolAttribute ("chase");
    juce::MemoryOutputStream bank;
    if (juce::Base64::convertFromBase64 (bank, xml->getStringAttribute ("banco")))
    {
        std::string info;
        auto pats = parseSysex (std::vector<uint8_t> ((const uint8_t*) bank.getData(), (const uint8_t*) bank.getData() + bank.getDataSize()), info);
        if (pats.size() == 64) memory = pats;
    }
    selectPatch (xml->getIntAttribute ("patch", 0));
    juce::MemoryOutputStream ed;
    if (xml->getBoolAttribute ("editado") && juce::Base64::convertFromBase64 (ed, xml->getStringAttribute ("edicion")) && ed.getDataSize() == 448)
    {
        Patch p;
        std::memcpy (p.d.data(), ed.getData(), 448);
        setWholePatch (p);
        editedFlag = true;
    }
}

#if ! defined (XS50_EMBEDDED)
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Xs50Processor(); }
#endif
