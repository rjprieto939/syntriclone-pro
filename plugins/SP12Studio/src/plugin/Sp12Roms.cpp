#include "plugin/Sp12Roms.h"

namespace
{
    struct Want { const char* prefix; size_t size; int slot; };   // slot: 0 A, 1 B, 2-5 MS1-4, 6-7 LS12/LS34
    constexpr Want kWant[] = {
        { "SP12A", 16384, 0 }, { "SP12B", 8192, 1 },
        { "SP12MS1", 32768, 2 }, { "SP12MS2", 32768, 3 }, { "SP12MS3", 32768, 4 }, { "SP12MS4", 32768, 5 },
        { "SP12LS12", 32768, 6 }, { "SP12LS34", 32768, 7 } };
    const char* kNames[] = { "EPROM A (SP12A26)", "EPROM B (SP12B26)", "SP12MS1", "SP12MS2", "SP12MS3", "SP12MS4", "SP12LS12", "SP12LS34" };

    void offer (Sp12RomSet& s, const juce::String& name, const juce::MemoryBlock& data)
    {
        const auto n = name.toUpperCase().removeCharacters (" ");
        for (const auto& w : kWant)
        {
            if (! n.startsWith (w.prefix) || data.getSize() != w.size) continue;
            std::vector<uint8_t> v (static_cast<const uint8_t*> (data.getData()), static_cast<const uint8_t*> (data.getData()) + data.getSize());
            switch (w.slot)
            {
                case 0: if (s.a.empty()) s.a = v; break;
                case 1: if (s.b.empty()) s.b = v; break;
                default:
                    if (w.slot <= 5) { if (s.ms[(size_t) (w.slot - 2)].empty()) s.ms[(size_t) (w.slot - 2)] = v; }
                    else if (s.ls[(size_t) (w.slot - 6)].empty()) s.ls[(size_t) (w.slot - 6)] = v;
            }
            s.found.addIfNotAlreadyThere (kNames[w.slot]);
        }
    }
}

bool Sp12RomSet::soundsOk() const
{
    for (auto& m : ms) if (m.size() != 32768) return false;
    for (auto& l : ls) if (l.size() != 32768) return false;
    return true;
}

Sp12RomSet Sp12RomSet::scan (const juce::File& folder)
{
    Sp12RomSet s;
    if (! folder.isDirectory()) return s;
    for (const auto& e : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
    {
        const auto f = e.getFile();
        if (f.getSize() > 64 * 1024 * 1024) continue;
        if (f.hasFileExtension ("zip"))
        {
            juce::ZipFile zip (f);
            for (int i = 0; i < zip.getNumEntries(); ++i)
            {
                const auto* entry = zip.getEntry (i);
                if (entry == nullptr || entry->uncompressedSize > 65536) continue;
                std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
                if (in == nullptr) continue;
                juce::MemoryBlock mb;
                in->readIntoMemoryBlock (mb);
                offer (s, juce::File::createFileWithoutCheckingPath (entry->filename).getFileName(), mb);
            }
        }
        else if (f.getSize() <= 65536)
        {
            juce::MemoryBlock mb;
            if (f.loadFileAsData (mb)) offer (s, f.getFileName(), mb);
        }
    }
    for (int i = 0; i < 8; ++i)
        if (! s.found.contains (kNames[i])) s.missing.add (kNames[i]);
    return s;
}

juce::String Sp12RomSet::report() const
{
    if (systemOk() && soundsOk()) return "EPROM del sistema y ROM de sonidos encontradas";
    return "Faltan: " + missing.joinIntoString (", ");
}
