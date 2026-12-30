#include "Emulators.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "plugin/RomWaves.h"
using Mpk = xstudio::MpkMini; using MachineFiles = xstudio::MachineFiles;
//============================================================================== discos
bool EmulatorDisks::open (const juce::File& f, Volume& v)
{
    juce::FileInputStream in (f); if (! in.openedOk()) return false; emu::Disk d; if (! d.open ([&in] (uint64_t at, void* to, size_t n) { return in.setPosition ((juce::int64) at) && in.read (to, (int) n) == (int) n; })) return false; v.file = f; v.name = f.getFileNameWithoutExtension().trim(); v.banks = d.banks(); v.blocks = (uint64_t) f.getSize() / 512; return ! v.banks.empty();
}
std::vector<EmulatorDisks::Volume> EmulatorDisks::find (const juce::File& chosen)
{
    juce::Array<juce::File> files; const auto look = [&files] (const juce::File& d, bool deep) { if (d.existsAsFile()) { files.addIfNotAlreadyThere (d); return; } for (const auto& e : juce::RangedDirectoryIterator (d, deep, "*.iso;*.hda;*.emu;*.img;*.bin", juce::File::findFiles)) if (e.getFile().getSize() > 1500000 && (e.getFile().hasFileExtension ("iso;hda;emu") || deep)) files.addIfNotAlreadyThere (e.getFile()); };
    if (chosen.exists()) look (chosen, true); for (const auto& r : MachineFiles::roots()) { look (r, false); for (const auto& e : juce::RangedDirectoryIterator (r, false, "*", juce::File::findDirectories)) if (e.getFile().getFileName().toLowerCase().contains ("emulator")) look (e.getFile(), true); }
    std::vector<Volume> out; for (const auto& f : files) { bool twice = false; for (const auto& v : out) twice = twice || (v.file.getFileName() == f.getFileName() && v.file.getSize() == f.getSize()); Volume v; if (! twice && open (f, v)) out.push_back (std::move (v)); } std::sort (out.begin(), out.end(), [] (const Volume& a, const Volume& b) { return a.name.compareNatural (b.name) < 0; }); return out;
}
bool EmulatorDisks::bank (const Volume& v, const emu::Entry& e, emu::Bank& out)
{
    juce::FileInputStream in (v.file); if (! in.openedOk()) return false; emu::Disk d; if (! d.open ([&in] (uint64_t at, void* to, size_t n) { return in.setPosition ((juce::int64) at) && in.read (to, (int) n) == (int) n; })) return false; std::vector<uint8_t> x; return d.load (e, x) && emu::parse (x, out);
}
bool EmulatorDisks::sound (const juce::File& f, emu::Sample& s)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f)); if (r == nullptr || r->lengthInSamples < 16) return false; const int n = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 60)); juce::AudioBuffer<float> b (2, n); r->read (&b, 0, n, 0, true, r->numChannels > 1); if (r->numChannels < 2) b.copyFrom (1, 0, b, 0, 0, n);
    float peak = 0.0001f; for (int c = 0; c < 2; ++c) peak = juce::jmax (peak, b.getMagnitude (c, 0, n)); const float g = juce::jmin (4.0f, 0.98f / peak); s = {}; s.name = f.getFileNameWithoutExtension().toStdString(); s.rate = (int) r->sampleRate; s.stereo = r->numChannels > 1; s.l.resize ((size_t) n); if (s.stereo) s.r.resize ((size_t) n); for (int i = 0; i < n; ++i) { s.l[(size_t) i] = (int16_t) juce::roundToInt (b.getSample (0, i) * g * 32767); if (s.stereo) s.r[(size_t) i] = (int16_t) juce::roundToInt (b.getSample (1, i) * g * 32767); } return true;
}
int EmulatorDisks::exportWavs (const emu::Bank& b, const juce::File& folder)
{
    int n = 0; folder.createDirectory(); juce::WavAudioFormat w; for (size_t i = 1; i < b.samples.size(); ++i) { const auto& s = b.samples[i]; if (s.l.empty()) continue; const auto f = folder.getChildFile (juce::File::createLegalFileName (juce::String ((int) i).paddedLeft ('0', 3) + " " + juce::String (s.name).trim() + ".wav")); f.deleteFile(); const int ch = s.stereo && s.r.size() == s.l.size() ? 2 : 1; juce::AudioBuffer<float> a (ch, (int) s.l.size()); for (int k = 0; k < a.getNumSamples(); ++k) { a.setSample (0, k, (float) s.l[(size_t) k] / 32768); if (ch == 2) a.setSample (1, k, (float) s.r[(size_t) k] / 32768); }
        juce::StringPairArray meta; if (s.loop) { meta.set ("NumSampleLoops", "1"); meta.set ("Loop0Start", juce::String (s.loopStart)); meta.set ("Loop0End", juce::String (s.loopEnd)); } auto out = f.createOutputStream(); if (out == nullptr) continue; std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (out.get(), s.rate, (unsigned) ch, 16, meta, 0)); if (wr == nullptr) continue; out.release(); wr->writeFromAudioSampleBuffer (a, 0, a.getNumSamples()); ++n; } return n;
}
bool xstudio::userBank (const juce::String& name, emu::Bank& b)
{
    static juce::CriticalSection once; static std::vector<EmulatorDisks::Volume> all; static bool looked = false; { const juce::ScopedLock l (once); if (! looked) { all = EmulatorDisks::find(); looked = ! all.empty(); } } for (const auto& v : all) for (const auto& e : v.banks) if (juce::String (e.name).trim() == name) return EmulatorDisks::bank (v, e, b); return false;
}
//============================================================================== lo comun
EmulatorProcessor::EmulatorProcessor (const juce::String& n, const juce::StringArray& pairs) : RomProcessor (n, [&pairs] { auto b = BusesProperties().withOutput ("Mezcla", juce::AudioChannelSet::stereo(), true); for (const auto& p : pairs) b = b.withOutput (p, juce::AudioChannelSet::stereo(), false); return b; }()), outBytes (std::make_shared<xstudio::MidiBytes>()) {}
void EmulatorProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
{
    if (isNonRealtime()) for (int i = 0; i < 9000 && busy(); ++i) juce::Thread::sleep (10); std::array<float*, 10> to {}; for (int bus = 0; bus < juce::jmin (5, getBusCount (false)); ++bus) if (auto* q = getBus (false, bus); q != nullptr && q->isEnabled()) for (int c = 0; c < 2; ++c) if (const int ch = getChannelIndexInProcessBlockBuffer (false, bus, juce::jmin (c, q->getNumberOfChannels() - 1)); ch < b.getNumChannels()) to[(size_t) (bus * 2 + c)] = b.getWritePointer (ch);
    if (to[0] == nullptr || to[1] == nullptr) { b.clear(); midi.clear(); return; } const int frames = b.getNumSamples(); const bool mono = name == "EMULATOR II";      // como en las originales: el canal que sale por su par deja la mezcla
    render (b, midi, eight, [&to, mono] (float* o, int i, juce::AudioBuffer<float>&) { for (size_t k = 0; k < 8; ++k) { if (to[k + 2] != nullptr) to[k + 2][i] += o[k]; else if (mono) { to[0][i] += o[k]; to[1][i] += o[k]; } else to[k & 1][i] += o[k]; } }); for (int c = 0; c < 2; ++c) for (int i = 0; i < frames; ++i) { float& x = to[(size_t) c][i]; if (std::abs (x) > 0.85f) x = (x < 0 ? -1.0f : 1.0f) * (0.85f + 0.14f * std::tanh ((std::abs (x) - 0.85f) / 0.14f)); }
}
void EmulatorProcessor::midiOut (juce::MidiBuffer& out, int n) { auto& v = sent(); for (uint8_t b : v) if (b != 0xfe) outBytes->push (b, out, juce::jmax (0, n - 1)); v.clear(); }
void EmulatorProcessor::addDisk (const juce::File& f) { worker.add ([this, f] { EmulatorDisks::Volume v; if (! EmulatorDisks::open (f, v)) { say ("Ese archivo no es un disco de Emulator III"); return; } { const juce::ScopedLock l (listLock); for (const auto& x : list) if (x.file == f) return; list.push_back (v); } say (v.name + ": " + juce::String ((int) v.banks.size()) + " bancos"); }); }
int EmulatorProcessor::exportSamples (const juce::File& folder) { const auto b = bank(); return b == nullptr ? 0 : EmulatorDisks::exportWavs (*b, folder); }
juce::PopupMenu EmulatorProcessor::bankMenu()
{
    juce::PopupMenu q; const auto v = volumes(); auto* p = this; if (v.empty()) { q.addItem (busy() ? "Buscando tus discos..." : "No encuentro discos .iso de Emulator III (carpeta EMULATOR del escritorio)", false, false, [] {}); return q; }
    for (int i = 0; i < (int) v.size(); ++i) { juce::PopupMenu u; int count = 0; for (int e = 0; e < (int) v[(size_t) i].banks.size(); ++e) { const auto& b = v[(size_t) i].banks[(size_t) e]; if (b.bytes < 2048) continue; if (count > 0 && count % 34 == 0) u.addColumnBreak(); ++count; u.addItem (juce::String (b.number).paddedLeft ('0', 2) + "  " + juce::String (b.name).trim(), [p, i, e] { p->loadBank (i, e); }); } q.addSubMenu (v[(size_t) i].name + "  (" + juce::String (count) + ")", u); } return q;
}
bool EmulatorProcessor::findBank (const juce::String& name, emu::Bank& b) const { for (const auto& v : volumes()) for (const auto& e : v.banks) if (juce::String (e.name).trim() == name) return EmulatorDisks::bank (v, e, b); return false; }
juce::PopupMenu EmulatorProcessor::presetMenu() { juce::PopupMenu q; const auto s = presets(); auto* p = this; if (s.isEmpty()) q.addItem ("Carga antes un banco", false, false, [] {}); for (int i = 0; i < s.size(); ++i) { if (i > 0 && i % 30 == 0) q.addColumnBreak(); if (s[i].isNotEmpty()) q.addItem ("P" + juce::String (i).paddedLeft ('0', 2) + "  " + s[i], true, i == shown, [p, i] { p->preset (i); }); } return q; }
void EmulatorProcessor::pack (juce::ValueTree& t, const char* id, const std::vector<uint8_t>& v) { juce::MemoryBlock b; { juce::MemoryOutputStream o (b, false); juce::GZIPCompressorOutputStream z (o, 1); z.write (v.data(), v.size()); } t.setProperty (id, juce::var (b), nullptr); }
std::vector<uint8_t> EmulatorProcessor::unpack (const juce::ValueTree& t, const char* id) { const auto* b = t[id].getBinaryData(); if (b == nullptr) return {}; juce::MemoryInputStream in (*b, false); juce::GZIPDecompressorInputStream z (in); juce::MemoryBlock raw; z.readIntoMemoryBlock (raw); const auto* q = static_cast<const uint8_t*> (raw.getData()); return { q, q + raw.getSize() }; }
juce::ValueTree EmulatorProcessor::remembered() const { juce::MemoryBlock b; if (! memoryFile().loadFileAsData (b)) return {}; return juce::ValueTree::readFromData (b.getData(), b.getSize()); }
void EmulatorProcessor::saveMemory() { if (! ok.load()) return; juce::ValueTree t ("EMULATOR"); take (t); juce::MemoryBlock b; { juce::MemoryOutputStream o (b, false); t.writeToStream (o); } memoryFile().getParentDirectory().createDirectory(); memoryFile().replaceWithData (b.getData(), b.getSize()); }
void EmulatorProcessor::getStateInformation (juce::MemoryBlock& d) { juce::ValueTree t ("EMULATOR"); if (ok.load()) take (t); else if (pending.isValid()) t = pending.createCopy(); juce::MemoryOutputStream o (d, false); t.writeToStream (o); }
void EmulatorProcessor::setStateInformation (const void* d, int n) { auto t = juce::ValueTree::readFromData (d, (size_t) n); if (! t.hasType ("EMULATOR") || ! t.hasProperty ("maquina")) return; { const juce::ScopedLock l (lock); pending = t; } worker.add ([this] { usePending(); }); }
// el proyecto que espera: se abre en cuanto hay sistema (si aun faltan las ROM, sigue esperando)
bool EmulatorProcessor::usePending() { juce::ValueTree t; { const juce::ScopedLock l (lock); if (! pending.isValid() || ! hasRom()) return false; t = pending; pending = {}; } opened = true; restore (t); return ok.load(); }

//============================================================================== EMULATOR III
Emulator3Processor::Emulator3Processor() : EmulatorProcessor ("EMULATOR III", { "Canales 1-4", "Canales 5-8", "Canales 9-12", "Canales 13-16" }) { m.adc[5] = 0x7fff; m.adc[2] = 0x4000; load ({}); }
Emulator3Processor::~Emulator3Processor() { closing = true; worker.clear(); worker.stopThread (60000); saveMemory(); }
void Emulator3Processor::load (const juce::File& f)
{
    closing = true; worker.clear(); worker.stopThread (60000); closing = false; if (ok.load()) saveMemory(); { const juce::ScopedLock l (lock); ok = false; } const juce::StringArray h { "emulator" }; std::vector<uint8_t> low, high;
    if (! MachineFiles::rom (0x34e5283f, h, low, f) || ! MachineFiles::rom (0x1302c054, h, high, f)) { text = "Falta el arranque de la Emulator III (EIII_IP380A_R.Bin y EIII_IP381A_L.Bin): elige su carpeta en \"Carpeta ROM...\""; return; }
    if (! MachineFiles::rom (0x53c2bf59, h, os, f)) { text = "Falta el disquete del sistema de la Emulator III (EIIIOS242.img): elige su carpeta en \"Carpeta ROM...\""; return; }
    rom.resize (0x8000); for (size_t i = 0; i < 0x4000; ++i) { rom[i * 2] = low[i]; rom[i * 2 + 1] = high[i]; } { const juce::ScopedLock l (lock); m.loadBoot (rom); m.fdc.disk = os; m.scc.out.clear(); text = "Arrancando el sistema 2.42..."; }
    worker.add ([this, f] { auto v = EmulatorDisks::find (f); { const juce::ScopedLock l (listLock); list = std::move (v); } if (closing) return; juce::MemoryBlock b; if (written.empty() && diskFile().loadFileAsData (b)) { const auto* q = static_cast<const uint8_t*> (b.getData()); for (size_t i = 0; i + 520 <= b.getSize(); i += 520) { uint64_t k; std::memcpy (&k, q + i, 8); std::memcpy (written[k].data(), q + i + 8, 512); } } for (int s = 0; s < 4; ++s) slots[(size_t) s] = s < (int) list.size() ? s : -1; connect(); if (usePending()) return; if (const auto t = remembered(); t.isValid() && t.hasProperty ("maquina")) { restore (t); if (ok.load()) return; } boot (true); });
}
// los discos en el bus SCSI: los del usuario solo se leen; lo que la maquina escribe va aparte
void Emulator3Processor::connect()
{
    const juce::ScopedLock l (lock); for (int s = 0; s < 5; ++s)
    {
        auto& d = m.scsi.dev[(size_t) kIds[s]]; d = {}; streams[(size_t) s].reset(); slotNames[(size_t) s] = {}; std::shared_ptr<juce::FileInputStream> in; uint64_t tag = 0;
        if (s < 4) { const juce::ScopedLock k (listLock); const int v = slots[(size_t) s]; if (v < 0 || v >= (int) list.size()) continue; in = std::make_shared<juce::FileInputStream> (list[(size_t) v].file); if (! in->openedOk()) continue; d.blocks = list[(size_t) v].blocks; slotNames[(size_t) s] = list[(size_t) v].file.getFileName(); tag = (uint64_t) (uint32_t) slotNames[(size_t) s].hashCode() << 32; streams[(size_t) s] = in; }
        else { d.blocks = 131072; slotNames[4] = "XStudio"; tag = 1ull << 63 >> 1; }
        d.read = [this, in, tag] (uint64_t at, uint8_t* to, size_t n) { if (in != nullptr) { if (! in->setPosition ((juce::int64) at * 512) || in->read (to, (int) (n * 512)) != (int) (n * 512)) return false; } else std::fill (to, to + n * 512, (uint8_t) 0); if (! written.empty()) for (size_t i = 0; i < n; ++i) if (const auto it = written.find (tag | (at + i)); it != written.end()) std::copy (it->second.begin(), it->second.end(), to + i * 512); return true; };
        d.write = [this, tag] (uint64_t at, const uint8_t* from, size_t n) { for (size_t i = 0; i < n; ++i) std::copy (from + i * 512, from + i * 512 + 512, written[tag | (at + i)].begin()); dirty = true; return true; };
        if (s == 4) { auto& r = m.scsi.dev[7]; r = {}; if (riddimDisk.empty()) riddimDisk = rid::emu3Disk (rid::emu3Bank ("Elige un riddim", {}, {}, {}, 1), "Elige un riddim", 1); { r.blocks = 131072; r.read = [this] (uint64_t at, uint8_t* to, size_t n) { std::fill (to, to + n * 512, (uint8_t) 0); const size_t from = (size_t) at * 512; if (from < riddimDisk.size()) std::copy_n (riddimDisk.begin() + (std::ptrdiff_t) from, std::min (n * 512, riddimDisk.size() - from), to); return true; }; } }
        if (s == 4 && written.count (tag) == 0)      // disco propio ya con formato: lo que escribe FORMAT DISK en uno vacio de 64 MB
        {
            static constexpr uint16_t runs[][3] = { { 0, 1, 69 }, { 1, 1, 77 }, { 2, 1, 85 }, { 3, 1, 51 }, { 5, 1, 255 }, { 6, 1, 1 }, { 8, 1, 6 }, { 12, 1, 1 }, { 16, 1, 7 }, { 20, 1, 79 }, { 24, 1, 2 }, { 28, 1, 4 }, { 32, 1, 86 }, { 36, 1, 253 }, { 37, 1, 3 }, { 40, 2, 1 }, { 42, 2, 255 }, { 44, 1, 1 }, { 50, 1, 2 }, { 51, 1, 13 }, { 510, 1, 84 }, { 511, 1, 146 }, { 512, 1, 8 }, { 516, 508, 128 }, { 1025, 1, 128 }, { 1026, 1, 255 }, { 1027, 1, 127 }, { 3069, 1, 128 }, { 3071, 1, 128 }, { 3072, 1, 88 }, { 3073, 1, 83 }, { 3074, 1, 116 }, { 3075, 1, 117 }, { 3076, 1, 100 }, { 3077, 1, 105 }, { 3078, 1, 111 }, { 3079, 9, 32 }, { 3089, 1, 64 }, { 3090, 1, 7 }, { 3092, 12, 255 } };
            std::vector<uint8_t> x (8 * 512); for (const auto& r : runs) std::fill (x.begin() + r[0], x.begin() + r[0] + r[1], (uint8_t) r[2]); for (uint64_t i = 0; i < 8; ++i) std::copy (x.begin() + (std::ptrdiff_t) (i * 512), x.begin() + (std::ptrdiff_t) (i * 512 + 512), written[tag | i].begin());
        }
    }
}
void Emulator3Processor::boot (bool fresh)
{
    { const juce::ScopedLock l (lock); ok = false; m.loadBoot (rom); m.fdc.disk = os; m.reset(); m.lcd.dd.fill (32); m.stopTyping(); } for (int i = 0; i < 600 && ! closing && m.lcd.row (0).substr (0, 1) != "P"; ++i) m.run (1000000); if (closing) return; m.run (5000000); m.systemDrive (6); m.scc.out.clear(); const bool good = m.lcd.row (0).substr (0, 1) == "P"; { const juce::ScopedLock l (lock); ok = good; text = good ? "Sistema original 2.42" : "El sistema de la Emulator III no ha arrancado"; }
    if (good && fresh) { int e = -1; { const juce::ScopedLock l (listLock); if (! list.empty()) for (int i = 0; i < (int) list[0].banks.size(); ++i) if (list[0].banks[(size_t) i].number == 15 || (e < 0 && list[0].banks[(size_t) i].bytes > 100000)) e = i; } if (e >= 0) worker.add ([this, e] { if (! opened) loadBank (0, e); }); else say ("Sistema original 2.42. Pon tus discos .iso en la carpeta EMULATOR del escritorio para tener sonidos"); }
}
void Emulator3Processor::reset() { worker.add ([this] { boot (false); if (bankNumber >= 0) { const auto v = volumes(); for (int i = 0; i < (int) v.size(); ++i) if (v[(size_t) i].file.getFileName() == bankFile) for (int e = 0; e < (int) v[(size_t) i].banks.size(); ++e) if (v[(size_t) i].banks[(size_t) e].number == bankNumber) { loadBank (i, e); return; } } }); }
void Emulator3Processor::type (std::initializer_list<int> keys, int gap) { const juce::ScopedLock l (lock); for (int k : keys) m.type (k, gap); }
void Emulator3Processor::mount (int slot, int v) { worker.add ([this, slot, v] { slots[(size_t) slot] = v; connect(); type ({ Preset, Master, kDigit[5], kDigit[3], Enter }, 700); type ({ Preset }, 1500); say ("Unidad D" + juce::String (kIds[slot]) + ": " + slotNames[(size_t) slot]); }); }
void Emulator3Processor::loadBank (int v, int e, int)
{
    worker.add ([this, v, e]
    {
        EmulatorDisks::Volume vol; { const juce::ScopedLock l (listLock); if (v < 0 || v >= (int) list.size() || e < 0 || e >= (int) list[(size_t) v].banks.size()) return; vol = list[(size_t) v]; } int slot = -1; for (int s = 0; s < 4; ++s) if (slots[(size_t) s] == v) slot = s; const auto& b = vol.banks[(size_t) e];
        if (slot < 0) { slot = 3; slots[3] = v; connect(); type ({ Preset, Master, kDigit[5], kDigit[3], Enter }, 700); type ({ Preset }, 2500); }
        auto info = std::make_shared<emu::Bank>(); const bool known = EmulatorDisks::bank (vol, b, *info); loadFrom (kIds[slot], b.number, juce::String (b.name).trim());
        setBank (juce::String (b.name).trim() + "  -  " + vol.name, vol.file, b.number, known ? info : nullptr); shown = 0; if (info->presets.empty() || juce::String (info->presets[0].name).trim().isEmpty()) {} else type ({ Preset, kDigit[0], kDigit[0] }, 200); say ("Sistema original 2.42  -  " + juce::String (b.name).trim());
    });
}
// las teclas de LOAD BANK: unidad, banco y ENTER, y se espera a que termine
void Emulator3Processor::loadFrom (int id, int number, const juce::String& what)
{
    say ("Cargando " + what + "..."); const auto wait = [this] (int ms, const std::function<bool()>& ok2) { for (int i = 0; i < ms / 10 && ! closing; ++i) { juce::Thread::sleep (10); const juce::ScopedLock l (lock); if (! power.load() || (! m.typing() && ok2())) return true; } return false; }; const juce::String drive = "D" + juce::String (id);
    for (int turn = 0; turn < 3 && ! closing; ++turn)      // si la unidad no contesta a tiempo, se repite
    {
        { const juce::ScopedLock l (lock); m.type (Preset, 250); m.type (Load, 900); m.type (Up, 1100 + 500 * turn); m.type (kDigit[id], 900 + 500 * turn); } if (! wait (15000, [this, &drive] { return juce::String (m.lcd.row (1)).startsWith (drive); })) continue;
        { const juce::ScopedLock l (lock); m.type (Enter, 900); m.type (kDigit[number / 10 % 10], 200); m.type (kDigit[number % 10], 500); m.type (Enter, 1500); } if (wait (30000, [this] { return m.lcd.row (3).find ("Load") == std::string::npos && m.lcd.row (0).substr (0, 1) == "P"; })) break;
    }
}
// el riddim entero en su formato: 10 segmentos, la cancion, un preset y una pista por instrumento y la mezcla; entra por la unidad D7 con LOAD BANK
void Emulator3Processor::playRiddim (int i)
{
    worker.add ([this, i]
    {
        rid::Score s; if (! romwaves::riddim (i, s)) return; const juce::String n (juce::CharPointer_UTF8 (s.name.c_str())); say ("Preparando " + n + " con sonidos de tus discos..."); auto kit = romwaves::riddimKit (s, [this] (const juce::String& b, emu::Bank& to) { return findBank (b, to); }, 44100, 4.0, [this] (int) { return ! closing.load(); }); if (closing) return; rid::sustain (s, kit); const auto bytes = rid::emu3Riddim (s, kit); auto info = std::make_shared<emu::Bank>(); emu::parse (bytes, *info);
        { const juce::ScopedLock l (lock); riddimDisk = rid::emu3Disk (bytes, s.name, 1); } connect(); loadFrom (7, 1, n); if (lamp (3)) type ({ Song }, 300); setBank (n + "  -  Riddims", {}, -1, info); shown = 0; say ("Riddim " + n + ": PLAY toca la cancion; SONG/SEG y su numero, cada parte");
    });
}
juce::StringArray Emulator3Processor::presets() const { juce::StringArray s; if (const auto b = bank()) for (const auto& p : b->presets) s.add (juce::String (p.name).trim()); return s; }
void Emulator3Processor::preset (int n) { if (const int c = presets().size(); c > 0) n %= c; shown = juce::jlimit (0, 99, n); RomProcessor::press (102, shown, true); }
juce::String Emulator3Processor::sampleInput (const juce::File& f) { emu::Sample s; if (! EmulatorDisks::sound (f, s)) return "No puedo leer ese archivo"; const juce::ScopedLock l (lock); m.inL.resize (s.l.size()); m.inR.resize (s.r.size()); for (size_t i = 0; i < s.l.size(); ++i) m.inL[i] = (float) s.l[i] / 32768; for (size_t i = 0; i < s.r.size(); ++i) m.inR[i] = (float) s.r[i] / 32768; m.inRate = s.rate; return f.getFileName() + " esta en SAMPLE IN: pulsa SAMPLE y 8 (graba ya); ENTER para terminar"; }
bool Emulator3Processor::knob (int k, float v)      // volumen, DATA, modulacion, filtro, resonancia, presion, ataque del tono (rueda), preset
{
    switch (k) { case 0: slider (5, v); break; case 1: slider (3, v); break; case 2: mod (v); break; case 3: cut = v; break; case 4: reso = v; break; case 5: slider (4, v); break; case 6: bend (v); break; default: { const int c = juce::jmax (1, presets().size()), n = juce::jmin (c - 1, (int) (v * (float) c)); if (n != shown) preset (n); } } return true;
}
bool Emulator3Processor::button (int b)
{
    if (b == Mpk::Play) { if (! playing()) push (Play); } else if (b == Mpk::Stop) { if (playing()) push (Stop); } else if (b == Mpk::Rewind) push (playing() || lamp (3) ? Back : Left); else if (b == Mpk::Forward) push (playing() || lamp (3) ? Forward : Right); else if (b == Mpk::Record) worker.add ([this] { for (int k = 0; k < 3 && ! lamp (3) && ! closing; ++k) { type ({ Song }, 200); for (int i = 0; i < 60 && ! lamp (3); ++i) juce::Thread::sleep (10); } type ({ Rec }, 100); }); return true;
}
void Emulator3Processor::key (const Ev& e)
{
    if (e.row == 0) m.button (e.bit, e.down); else if (e.row == 101) m.type (e.bit, 60); else if (e.row == 102) { if (m.typing()) return; m.type (Preset, 120); m.type (kDigit[e.bit / 10 % 10], 90); m.type (kDigit[e.bit % 10], 90); } else if (e.row >= 110 && e.row < 119) m.adc[(size_t) (e.row - 110)] = (uint16_t) (e.bit * 32767 / 1000); else if (e.row == 120) m.adc[2] = (uint16_t) juce::jlimit (0, 0x7fff, 0x4000 + (e.bit - 500) * 32); else if (e.row == 121) m.adc[6] = (uint16_t) (e.bit * 32767 / 1000);
}
void Emulator3Processor::midiIn (const juce::MidiMessage& e, int at)
{
    if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.getRawDataSize() < 1 || e.isActiveSense() || e.isSysEx()) return;
    if (e.isNoteOnOrOff() && e.getNoteNumber() >= 36 && e.getNoteNumber() <= 96) { m.note (e.getNoteNumber() - 36, e.isNoteOn() ? e.getVelocity() : 0); return; } if (e.isPitchWheel()) { m.adc[2] = (uint16_t) juce::jlimit (0, 0x7fff, e.getPitchWheelValue() * 2); return; } if (e.isControllerOfType (1)) { m.adc[6] = (uint16_t) (e.getControllerValue() * 258); return; } if (e.isChannelPressure()) { m.adc[4] = (uint16_t) (e.getChannelPressureValue() * 258); return; }
    if (e.isProgramChange()) return; for (int i = 0; i < e.getRawDataSize(); ++i) m.scc.c[0].rx.push_back (i == 0 && e.getChannel() > 0 ? (uint8_t) (e.getRawData()[0] & 0xf0) : e.getRawData()[i]); m.scc.update();
}
void Emulator3Processor::tick8 (float* o)
{
    m.audio.cutShift = (cut.load() - 0.5f) * 8; m.audio.resShift = (reso.load() - 0.5f) * 1.8f; float c[M::kOut]; m.next (c); const float g = volume.load() * 0.62f; for (int i = 0; i < 8; ++i) { const float x = c[2 + 16 + i] * g; o[i] = std::abs (x) < 0.8f ? x : (x < 0 ? -1.0f : 1.0f) * (0.8f + 0.2f * std::tanh ((std::abs (x) - 0.8f) / 0.2f)); }
}
void Emulator3Processor::take (juce::ValueTree& t)
{
    std::vector<uint8_t> v; { const juce::ScopedLock l (lock); for (int i = 0; i < 400 && ! m.calm(); ++i) m.run (100000); m.save (v); t.setProperty ("volumen", volume.load(), nullptr); t.setProperty ("master", (int) m.adc[5], nullptr); t.setProperty ("corte", cut.load(), nullptr); t.setProperty ("resonancia", reso.load(), nullptr); for (int s = 0; s < 4; ++s) t.setProperty ("disco" + juce::String (s), slotNames[(size_t) s], nullptr); } pack (t, "maquina", v); t.setProperty ("preset", shown, nullptr); { const juce::ScopedLock l (listLock); t.setProperty ("banco", bankNumber, nullptr); t.setProperty ("archivo", bankFile, nullptr); t.setProperty ("titulo", title, nullptr); }
}
void Emulator3Processor::restore (const juce::ValueTree& t)
{
    const auto v = unpack (t, "maquina"); if (v.empty()) return; const auto files = volumes(); bool same = true; for (int s = 0; s < 4; ++s) { const auto n = t["disco" + juce::String (s)].toString(); int at = -1; for (int i = 0; i < (int) files.size(); ++i) if (files[(size_t) i].file.getFileName() == n) at = i; if (n.isNotEmpty() && at < 0) same = false; slots[(size_t) s] = at; } if (! same) for (int s = 0; s < 4; ++s) slots[(size_t) s] = s < (int) files.size() ? s : -1; connect();
    { const juce::ScopedLock l (lock); if (! ok.load()) { m.loadBoot (rom); m.fdc.disk = os; m.reset(); } if (! m.load (v)) { text = "No he podido abrir la memoria guardada de la Emulator III"; return; } volume = (float) t.getProperty ("volumen", 0.8); m.adc[5] = (uint16_t) (int) t.getProperty ("master", 0x7fff); cut = (float) t.getProperty ("corte", 0.5); reso = (float) t.getProperty ("resonancia", 0.5); m.adc[2] = 0x4000; m.adc[6] = 0; m.scc.out.clear(); m.systemDrive (6); text = "Sistema original 2.42"; }
    shown = t["preset"]; const auto file = t["archivo"].toString(); const int number = t.getProperty ("banco", -1); std::shared_ptr<emu::Bank> b; for (const auto& f : files) if (f.file.getFileName() == file) for (const auto& e : f.banks) if (e.number == number) { b = std::make_shared<emu::Bank>(); if (! EmulatorDisks::bank (f, e, *b)) b = nullptr; } setBank (t["titulo"].toString(), juce::File::getCurrentWorkingDirectory().getChildFile (file.isEmpty() ? "x" : file), number, b); const juce::ScopedLock l (lock); ok = true; if (title.isNotEmpty()) text = "Sistema original 2.42  -  " + title.upToFirstOccurrenceOf ("  -  ", false, false);
}
void Emulator3Processor::saveMemory()
{
    EmulatorProcessor::saveMemory(); std::vector<uint8_t> v; { const juce::ScopedLock l (lock); if (! dirty) return; dirty = false; v.reserve (written.size() * 520); for (const auto& [k, x] : written) { const auto* q = reinterpret_cast<const uint8_t*> (&k); v.insert (v.end(), q, q + 8); v.insert (v.end(), x.begin(), x.end()); } } diskFile().getParentDirectory().createDirectory(); diskFile().replaceWithData (v.data(), v.size());
}

//============================================================================== EMULATOR II
Emulator2Processor::Emulator2Processor() : EmulatorProcessor ("EMULATOR II", { "Canales 1/2", "Canales 3/4", "Canales 5/6", "Canales 7/8" }) { m.adc.fill (0); m.adc[2] = 128; load ({}); }
Emulator2Processor::~Emulator2Processor() { closing = true; worker.clear(); worker.stopThread (60000); saveMemory(); }
void Emulator2Processor::load (const juce::File& f)
{
    closing = true; worker.clear(); worker.stopThread (60000); closing = false; if (ok.load()) saveMemory(); { const juce::ScopedLock l (lock); ok = false; } const juce::StringArray h { "emulator" };
    if (! MachineFiles::rom (0x91e60278, h, romMain, f) || ! MachineFiles::rom (0x1544b11d, h, romScan, f)) { text = "Faltan las EPROM de la Emulator II (principal 2.1 y escaner 3.1): elige su carpeta en \"Carpeta ROM...\""; return; } if (! MachineFiles::rom (0x61138c59, h, os, f)) { text = "Falta el sistema de la Emulator II (EMUIIOS31.E2O): elige su carpeta en \"Carpeta ROM...\""; return; }
    { const juce::ScopedLock l (lock); m.loadRom (romMain, romScan); m.midiOut.clear(); text = "Arrancando el sistema 3.1..."; }
    worker.add ([this, f] { auto v = EmulatorDisks::find (f); { const juce::ScopedLock l (listLock); list = std::move (v); } if (closing) return; if (usePending()) return; if (const auto t = remembered(); t.isValid() && t.hasProperty ("maquina")) { restore (t); if (ok.load()) return; } int e = -1; { const juce::ScopedLock l (listLock); if (! list.empty()) for (int i = 0; i < (int) list[0].banks.size(); ++i) if (list[0].banks[(size_t) i].number == 7 || (e < 0 && list[0].banks[(size_t) i].bytes > 100000)) e = i; } if (e >= 0) worker.add ([this, e] { if (! opened) loadBank (0, e); }); else { auto d = os; d.resize (160 * 0xe00); insert (std::move (d), {}, false); say ("Sistema original 3.1. Pon tus discos .iso en la carpeta EMULATOR del escritorio, o mete tus WAV"); } });
}
// disco nuevo dentro y arranque desde el, como al encenderla con ese disquete puesto
void Emulator2Processor::insert (std::vector<uint8_t> d, const juce::String& what, bool first)
{
    const juce::ScopedLock l (lock); m.insert (std::move (d)); m.reset(); m.lcd.dd.fill (32); m.adc[2] = 128; for (int i = 0; i < 250 && m.row (0).substr (0, 3) != "P00" && m.row (0).substr (0, 3) != "P01"; ++i) m.run (40000); m.run (1200000); m.midiOut.clear(); if (first) { m.type (0, 60); m.type (1, 200); } shown = 0; waking = first ? 30 : 0; ok = true; text = "Sistema original 3.1" + (what.isEmpty() ? juce::String() : "  -  " + what);
}
void Emulator2Processor::reset() { std::vector<uint8_t> d = m.disk; if (d.empty()) { d = os; d.resize (160 * 0xe00); } worker.add ([this, d] { insert (d, bankTitle().upToFirstOccurrenceOf ("  -  ", false, false), names.size() > 0); }); }
void Emulator2Processor::loadBank (int v, int e, int which)
{
    worker.add ([this, v, e, which]
    {
        EmulatorDisks::Volume vol; { const juce::ScopedLock l (listLock); if (v < 0 || v >= (int) list.size() || e < 0 || e >= (int) list[(size_t) v].banks.size()) return; vol = list[(size_t) v]; } const auto& entry = vol.banks[(size_t) e]; const auto n = juce::String (entry.name).trim();
        if (v != volumeNow || e != entryNow || thin == nullptr) { say ("Pasando " + n + " al formato de la Emulator II..."); emu::Bank full; if (! EmulatorDisks::bank (vol, entry, full)) { say (n + ": no puedo leer ese banco"); return; } thin = std::make_shared<emu::Bank> (emu::vintage (full)); plan = e2::plan (*thin); volumeNow = v; entryNow = e; } if (plan.empty()) { say (n + ": ese banco no tiene sonidos"); return; }
        part = juce::jlimit (0, (int) plan.size() - 1, which); partCount = (int) plan.size(); const auto& q = plan[(size_t) part]; auto d = e2::makeDisk (os, *thin, q); { const juce::ScopedLock l (listLock); names.clear(); for (int i : q.presets) names.add (juce::String (thin->presets[(size_t) i].name).trim()); } const auto t = n + (plan.size() > 1 ? "  (disco " + juce::String (part + 1) + " de " + juce::String ((int) plan.size()) + ")" : juce::String()); setBank (t + "  -  " + vol.name, vol.file, entry.number, thin); insert (std::move (d), t, true);
    });
}
// el riddim en un disquete suyo: 8 bits y 27,7 kHz, 8 voces, 8 pistas a 24 tics por negra, y los segundos que caben en 512 KB
void Emulator2Processor::playRiddim (int i)
{
    worker.add ([this, i]
    {
        rid::Score s; if (! romwaves::riddim (i, s)) return; const juce::String n (juce::CharPointer_UTF8 (s.name.c_str())); say ("Preparando " + n + " con sonidos de tus discos, a 8 bits..."); rid::Kit kit; for (double longest : { 1.6, 1.1, 0.8, 0.55, 0.4 }) { kit = romwaves::riddimKit (s, [this] (const juce::String& b, emu::Bank& to) { return findBank (b, to); }, 27778, longest, [this] (int) { return ! closing.load(); }); if (closing) return; size_t all = 0; for (const auto& c : kit.v) for (const auto& x : c) all += x.s.l.size() + 8; if (all < 420000) break; }
        rid::sustain (s, kit); std::vector<std::string> p; auto d = rid::emu2Riddim (os, s, kit, p); auto info = std::make_shared<emu::Bank>(); info->samples.emplace_back(); for (auto& c : kit.v) for (auto& x : c) info->samples.push_back (x.s); { const juce::ScopedLock l (listLock); names.clear(); for (const auto& x : p) names.add (juce::String (x)); } partCount = 0; volumeNow = entryNow = -1; thin = nullptr; setBank (n + "  -  Riddims", {}, -1, info); insert (std::move (d), n, true);
        { const juce::ScopedLock l (lock); if (s.song.size() > 0) { const int k = (int) s.parts.size() + 1; m.type (Select, 300); m.type (k / 10, 90); m.type (k % 10, 300); m.type (Enter, 400); } } for (int k = 0; k < 400 && ! closing; ++k) { juce::Thread::sleep (10); const juce::ScopedLock l (lock); if (! power.load() || ! m.typing()) break; } say ("Riddim " + n + ": PLAY toca la cancion; SELECT y 01-" + juce::String ((int) s.parts.size()).paddedLeft ('0', 2) + ", cada parte");
    });
}
void Emulator2Processor::nextPart (int s) { if (volumeNow >= 0 && partCount.load() > 1) loadBank (volumeNow, entryNow, (part + s + partCount.load()) % partCount.load()); }
// sus propios sonidos: cada archivo, un preset tocable por todo el teclado con su tono en el do central
void Emulator2Processor::ownSounds (const juce::Array<juce::File>& files)
{
    worker.add ([this, files]
    {
        emu::Bank b; b.format = "EMULATOR THREE"; b.samples.emplace_back(); for (const auto& f : files) { emu::Sample s; if (! EmulatorDisks::sound (f, s)) continue; b.samples.push_back (std::move (s)); emu::Preset p; p.name = f.getFileNameWithoutExtension().toStdString(); emu::Zone z; z.sample = (int) b.samples.size() - 1; z.root = 60; z.track = 0; z.pan = 64; z.velLevel = 60; z.vca.r = 20; p.zones.push_back (z); p.pairs.push_back ({ 0, 0, 0, 255 }); p.map.fill (0); b.presets.push_back (std::move (p)); }
        if (b.presets.empty()) { say ("No he podido leer esos archivos"); return; } thin = std::make_shared<emu::Bank> (emu::vintage (b)); plan = e2::plan (*thin); volumeNow = entryNow = -1; part = 0; partCount = 1; auto d = e2::makeDisk (os, *thin, plan[0]); { const juce::ScopedLock l (listLock); names.clear(); for (int i : plan[0].presets) names.add (juce::String (thin->presets[(size_t) i].name).trim()); } const auto t = "Tus sonidos (" + juce::String (names.size()) + ")"; setBank (t, {}, -1, thin); insert (std::move (d), t + (plan.size() > 1 ? "; el resto no cabe en 512 KB" : ""), true);
    });
}
juce::String Emulator2Processor::insertImage (const juce::File& f) { juce::MemoryBlock b; if (! f.loadFileAsData (b) || b.getSize() < 70000 || b.getSize() > 2000000) return "Ese archivo no es un disquete de la Emulator II"; const auto* q = static_cast<const uint8_t*> (b.getData()); std::vector<uint8_t> d (q, q + b.getSize()); d.resize (160 * 0xe00); if (d[0] == 0) std::copy (os.begin(), os.end(), d.begin()); worker.add ([this, d, f] { { const juce::ScopedLock l (listLock); names.clear(); } partCount = 0; volumeNow = -1; thin = nullptr; setBank (f.getFileNameWithoutExtension(), f, -1, nullptr); insert (d, f.getFileNameWithoutExtension(), false); }); return "Disquete dentro: " + f.getFileName(); }
void Emulator2Processor::newDisk() { worker.add ([this] { auto d = os; d.resize (160 * 0xe00); { const juce::ScopedLock l (listLock); names.clear(); } partCount = 0; volumeNow = -1; thin = nullptr; setBank ("Disquete vacio", {}, -1, nullptr); insert (std::move (d), "disquete vacio", false); }); }
bool Emulator2Processor::saveImage (const juce::File& f) { std::vector<uint8_t> d; { const juce::ScopedLock l (lock); d = m.disk; } return ! d.empty() && f.replaceWithData (d.data(), d.size()); }
juce::StringArray Emulator2Processor::presets() const { const juce::ScopedLock l (listLock); return names; }
void Emulator2Processor::preset (int n) { if (const int c = presets().size(); c > 0) n %= c; shown = juce::jlimit (0, 98, n); RomProcessor::press (102, shown, true); }
juce::String Emulator2Processor::sampleInput (const juce::File& f) { emu::Sample s; if (! EmulatorDisks::sound (f, s)) return "No puedo leer ese archivo"; const juce::ScopedLock l (lock); m.in.resize (s.l.size()); for (size_t i = 0; i < s.l.size(); ++i) m.in[i] = (float) (s.stereo ? (s.l[i] + s.r[i]) / 2 : s.l[i]) / 32768; m.inRate = s.rate; return f.getFileName() + " esta en SAMPLE IN: pulsa SAMPLE, 5 (largo, slider A) y 9 (graba ya); luego 2 para colocarlo en las teclas"; }
bool Emulator2Processor::knob (int k, float v)      // volumen, sliders A B C D, modulacion, filtro, preset
{
    switch (k) { case 0: volume = v; break; case 1: case 2: case 3: case 4: slider (k - 1, v); break; case 5: mod (v); break; case 6: cut = v; break; default: { const int c = juce::jmax (1, presets().size()), n = juce::jmin (c - 1, (int) (v * (float) c)); if (n != shown) preset (n); } } return true;
}
bool Emulator2Processor::button (int b)
{
    const auto push = [this] (int k) { RomProcessor::press (101, k, true); }; const int c = presets().size();
    if (b == Mpk::Play) push (Play); else if (b == Mpk::Stop) push (Stop); else if (b == Mpk::Record) worker.add ([this] { record(); });
    else if (b == Mpk::Rewind) { if (shown > 0) preset (shown - 1); else if (partCount.load() > 1) nextPart (-1); else if (c > 1) preset (c - 1); } else if (b == Mpk::Forward) { if (shown + 1 < c) preset (shown + 1); else if (partCount.load() > 1) nextPart (1); else if (c > 1) preset (0); } return true;
}
// REC de la MPK: si el disquete no tiene ninguna secuencia, primero hace la 01 con sus propios menus (Define, 01, "Make Frm Scratch")
void Emulator2Processor::record()
{
    const auto step = [this] (int k, int ms) { { const juce::ScopedLock l (lock); m.type (k, 60); } for (int i = 0; i < ms / 10 && ! closing; ++i) juce::Thread::sleep (10); }; const auto low = [this] { const juce::ScopedLock l (lock); return juce::String (m.row (1)); };
    step (Rec, 350); if (low().contains ("No files")) { const auto a = [this] (int v) { const juce::ScopedLock l (lock); m.adc[4] = (uint8_t) v; }; a (192); step (Define, 350); step (0, 200); step (1, 350); step (Enter, 400); a (0); juce::Thread::sleep (350); step (Enter, 500); step (Rec, 350); } step (Play, 50);
}
void Emulator2Processor::key (const Ev& e)
{
    if (e.row == 0) m.button (e.bit, e.down); else if (e.row == 101) m.type (e.bit, 60); else if (e.row == 102) { if (m.typing()) return; m.type ((e.bit + 1) / 10, 60); m.type ((e.bit + 1) % 10, 60); } else if (e.row >= 110 && e.row < 118) m.adc[(size_t) (e.row - 110)] = (uint8_t) (e.bit * 255 / 1000); else if (e.row == 120) m.adc[2] = (uint8_t) juce::jlimit (0, 255, 128 + (e.bit - 500) * 127 / 500); else if (e.row == 121) m.adc[3] = (uint8_t) (e.bit * 255 / 1000);
}
void Emulator2Processor::midiIn (const juce::MidiMessage& e, int at)
{
    if (e.isNoteOn()) recorder.note (e.getNoteNumber(), e.getVelocity(), at); if (e.getRawDataSize() < 1 || e.isActiveSense() || e.isSysEx() || e.isProgramChange()) return; if (e.isPitchWheel()) { m.adc[2] = (uint8_t) (e.getPitchWheelValue() >> 6); return; } if (e.isControllerOfType (1)) { m.adc[3] = (uint8_t) (e.getControllerValue() * 2); return; }
    // en la pantalla de tocar, por MIDI (al momento); en los menus ("Play a Key"), por su propio teclado
    if (e.isNoteOnOrOff() && e.getNoteNumber() >= 36 && e.getNoteNumber() <= 96) { const int n = e.getNoteNumber(); const bool playing = m.row (0).substr (0, 1) == "P" && m.row (0).substr (0, 2) != "Pl" && m.row (0).substr (0, 2) != "Pr"; if (e.isNoteOn()) { local[n] = ! playing; if (local[n]) { m.key (n - 36, e.getVelocity()); return; } } else if (local[n]) { local[n] = false; m.key (n - 36, 0); return; } }
    for (int i = 0; i < e.getRawDataSize(); ++i) m.midiIn.push_back (i == 0 && e.getChannel() > 0 ? (uint8_t) (e.getRawData()[0] & 0xf0) : e.getRawData()[i]);
}
void Emulator2Processor::tick8 (float* o)
{
    // con un banco dentro no se queda en "P00 NULL PRESET", que no suena: elige el preset en cuanto la maquina atiende
    if (waking.load() > 0 && ++wakeAt > 50000) { wakeAt = 0; if (m.row (0).substr (0, 3) != "P00") waking = 0; else if (! m.typing()) { --waking; const int n = juce::jlimit (1, 99, shown + 1); m.type (n / 10, 60); m.type (n % 10, 60); } }
    m.cutShift = (cut.load() - 0.5f) * 8; float c[M::kOut]; m.next (c); const float g = volume.load() * 0.7f; for (int i = 0; i < 8; ++i) { const float x = c[2 + i] * g; o[i] = std::abs (x) < 0.8f ? x : (x < 0 ? -1.0f : 1.0f) * (0.8f + 0.2f * std::tanh ((std::abs (x) - 0.8f) / 0.2f)); } }
void Emulator2Processor::take (juce::ValueTree& t)
{
    std::vector<uint8_t> v; { const juce::ScopedLock l (lock); for (int i = 0; i < 400 && ! m.calm(); ++i) m.run (40000); m.save (v); t.setProperty ("volumen", volume.load(), nullptr); t.setProperty ("corte", cut.load(), nullptr); juce::Array<juce::var> a; for (auto x : m.adc) a.add ((int) x); t.setProperty ("mandos", juce::var (a), nullptr); } pack (t, "maquina", v); t.setProperty ("preset", shown, nullptr); const juce::ScopedLock l (listLock); t.setProperty ("banco", bankNumber, nullptr); t.setProperty ("archivo", bankFile, nullptr); t.setProperty ("titulo", title, nullptr); t.setProperty ("parte", part, nullptr); t.setProperty ("partes", partCount.load(), nullptr); t.setProperty ("nombres", names.joinIntoString ("\n"), nullptr);
}
void Emulator2Processor::restore (const juce::ValueTree& t)
{
    const auto v = unpack (t, "maquina"); if (v.empty()) return; { const juce::ScopedLock l (lock); if (! ok.load()) m.reset(); if (! m.load (v)) { text = "No he podido abrir la memoria guardada de la Emulator II"; return; } volume = (float) t.getProperty ("volumen", 0.8); cut = (float) t.getProperty ("corte", 0.5); if (const auto* a = t["mandos"].getArray(); a != nullptr && a->size() == 8) for (int i = 0; i < 8; ++i) m.adc[(size_t) i] = (uint8_t) (int) (*a)[i]; m.adc[2] = 128; m.adc[3] = 0; m.midiOut.clear(); }
    shown = t["preset"]; part = t["parte"]; partCount = (int) t["partes"]; const auto file = t["archivo"].toString(); const int number = t.getProperty ("banco", -1); { const juce::ScopedLock l (listLock); names = juce::StringArray::fromLines (t["nombres"].toString()); names.removeEmptyStrings(); volumeNow = entryNow = -1; thin = nullptr; for (int i = 0; i < (int) list.size(); ++i) if (list[(size_t) i].file.getFileName() == file) for (int e = 0; e < (int) list[(size_t) i].banks.size(); ++e) if (list[(size_t) i].banks[(size_t) e].number == number) { volumeNow = i; entryNow = e; } title = t["titulo"].toString(); bankFile = file; bankNumber = number; } if (volumeNow >= 0) { const auto vol = volumes()[(size_t) volumeNow]; auto b = std::make_shared<emu::Bank>(); if (EmulatorDisks::bank (vol, vol.banks[(size_t) entryNow], *b)) { const juce::ScopedLock l (listLock); bankNow = b; } }
    const juce::ScopedLock l (lock); waking = names.isEmpty() ? 0 : 30; ok = true; text = "Sistema original 3.1" + (title.isEmpty() ? juce::String() : "  -  " + title.upToFirstOccurrenceOf ("  -  ", false, false));
}
