#include "plugin/Xs81Roms.h"

namespace
{
    uint32_t crc32 (const uint8_t* d, size_t n)
    {
        uint32_t c = 0xffffffffu;
        for (size_t i = 0; i < n; ++i)
        {
            c ^= d[i];
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
        }
        return ~c;
    }

    // CRC32 de los sistemas conocidos (los mismos que documenta MAME para obdmx)
    struct Sys { uint32_t crc; int slot; const char* name; int rank; };
    constexpr Sys kSys[] = {
        { 0xa01e5e7d, 0, "2.21 (Rev F, 1982)", 3 }, { 0xb24d4040, 1, "2.21 (Rev F, 1982)", 3 },
        { 0x69116c5b, 0, "1.00 (Rev B, 1981)", 2 }, { 0x49084dee, 1, "1.00 (Rev B, 1981)", 2 },
        { 0xb3a24d64, 0, "firmware de prueba", 1 } };

    juce::String key (const juce::String& fileName)
    {
        return juce::File::createFileWithoutCheckingPath (fileName).getFileNameWithoutExtension().toUpperCase().removeCharacters (" ");
    }
}

juce::StringArray Xs81RomSet::defaultsFor (int voice)
{
    // Primero las ROM originales del DMX (si el usuario las tiene), despues las de las tarjetas Mark II / DX
    switch (voice)
    {
        case 0: return { "21KICK", "KICK64", "ELKICK3", "BEATKICK", "PUNCH" };
        case 1: return { "SNARE6", "REGSNAR", "FATSNARE", "ELECSNAR", "BEATSNAR", "ELSNAR3" };
        case 2: return { "HAT1A", "DXHATS", "LONGHAT0+LONGHAT1" };
        case 3: return { "STOM5", "DXTOM", "DXTOMA", "ELTOM3" };
        case 4: return { "SFLTOM2", "DXTOM", "DXTOMB", "ELTOM3" };
        case 5: return { "STIK", "TAMBRIM", "COWBCLAV" };
        case 6: return { "SHAKE6", "DXSHAKE", "CLIKCLAP" };
        case 7: return { "CRASH1+CRASH2+CRASH3+CRASH4+RIDE2A1+RIDE2A2+RIDE2A3+RIDE2A4",
                         "DXCR1F0+DXCR1F1+DXCR1F2+DXCR1F3+PERID50+PERID51+PERID52+PERID53" };
        default: return {};
    }
}

std::vector<uint8_t> Xs81RomSet::cardRom (int voice, const juce::String& choice, juce::String& usedName) const
{
    auto build = [this] (const juce::String& spec, std::vector<uint8_t>& out) -> bool
    {
        out.clear();
        for (const auto& part : juce::StringArray::fromTokens (spec, "+", ""))
        {
            const auto it = sounds.find (part.trim().toUpperCase());
            if (it == sounds.end()) return false;
            out.insert (out.end(), it->second.begin(), it->second.end());
        }
        return ! out.empty();
    };
    std::vector<uint8_t> r;
    if (choice.isNotEmpty() && build (choice, r)) { usedName = choice; return r; }
    for (const auto& d : defaultsFor (voice))
        if (build (d, r)) { usedName = d; return r; }
    usedName = {};
    return {};
}

juce::StringArray Xs81RomSet::soundNames() const
{
    juce::StringArray s;
    for (const auto& [n, d] : sounds)
    {
        // fuera los sistemas (de esta y de las otras maquinas Oberheim) y los archivos de relleno
        const bool system = n.startsWith ("SYSTEM_") || n.startsWith ("DMX") || n.startsWith ("DSX") || n.startsWith ("DX1")
                            || n.startsWith ("DX2") || n.startsWith ("DX3") || n.startsWith ("OBERHEIM");
        if (d.size() >= 1024 && d.size() <= 16384 && ! n.startsWith ("SILENT") && ! system) s.add (n);
    }
    return s;
}

Xs81RomSet Xs81RomSet::scan (const juce::File& folder)
{
    Xs81RomSet s;
    if (! folder.isDirectory()) return s;
    int best[2] = { 0, 0 };
    auto offer = [&] (const juce::String& name, const juce::MemoryBlock& mb)
    {
        const auto* d = static_cast<const uint8_t*> (mb.getData());
        const size_t n = mb.getSize();
        if (n == 0 || n > 65536) return;
        if (n == 4096)
        {
            const uint32_t c = crc32 (d, n);
            for (const auto& k : kSys)
                if (k.crc == c && k.rank > best[k.slot])
                {
                    best[k.slot] = k.rank;
                    (k.slot == 0 ? s.u18 : s.u17).assign (d, d + n);
                    if (k.slot == 0) s.systemName = k.name;
                }
        }
        if (n >= 1024 && n <= 16384 && n % 1024 == 0) s.sounds.emplace (key (name), std::vector<uint8_t> (d, d + n));
    };
    for (const auto& e : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
    {
        const auto f = e.getFile();
        if (f.getSize() > 8 * 1024 * 1024) continue;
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
                offer (juce::File::createFileWithoutCheckingPath (entry->filename).getFileName(), mb);
            }
        }
        else if (f.getSize() <= 65536 && (f.hasFileExtension ("bin;rom;u7;u5;u6;u8;u9;u10;u11;u12;u17;u18") || ! f.getFileName().containsChar ('.')))
        {
            juce::MemoryBlock mb;
            if (f.loadFileAsData (mb)) offer (f.getFileName(), mb);
        }
    }
    // el firmware de prueba solo ocupa U18
    if (best[0] == 1) s.u17.clear();
    return s;
}
