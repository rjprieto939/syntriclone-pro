#include <set>
#include "seq/KitImport.h"
#include "seq/BeatProject.h"
#include "seq/NativeSynths2.h"

namespace syntri::seq
{
using namespace juce;

int roleFromName (const String& fileName)
{
    const auto n = " " + fileName.toLowerCase().replaceCharacters ("_-.()[]", "       ") + " ";
    auto has = [&n] (std::initializer_list<const char*> words) {
        for (auto* w : words) if (n.contains (w)) return true;
        return false;
    };
    if (has ({ "808 bass", "808bass", " sub ", "bass 808", " 808 " }) && ! has ({ "kick", "snare", "clap", "hat" })) return 14;
    if (has ({ "kick", " kik", " kck", " bd ", "bassdrum", "bass drum", " bd", "bombo" })) return 0;
    if (has ({ "snare", " snr", " sd ", "caja" })) return 1;
    if (has ({ "clap", " clp", "palma" })) return 4;
    if (has ({ "open hat", "openhat", "open hh", " ohh", " oh ", "hat open", "hh open", "hihat open", "hi hat open" })) return 3;
    if (has ({ "hat", " hh", "hihat", "charles" })) return 2;
    if (has ({ "rim", "side stick", "sidestick", "stick" })) return 5;
    if (has ({ "tom low", "low tom", "lo tom", "tom lo", "floor tom", "tom 3", "tom3" })) return 6;
    if (has ({ "tom hi", "hi tom", "high tom", "tom 1", "tom1" })) return 8;
    if (has ({ "tom" })) return 7;
    if (has ({ "crash", "cymbal", "cym" })) return 9;
    if (has ({ "ride" })) return 10;
    if (has ({ "shaker", "shk", "maraca" })) return 12;
    if (has ({ "cowbell", "cencerro", " cb " })) return 13;
    if (has ({ "perc", "conga", "bongo", "tamb", "timbal", "clave", "block", "guira" })) return 11;
    if (has ({ "fx", "vox", "vocal", "chant", "riser", "impact", "sweep" })) return 15;
    return -1;
}

namespace
{
    bool loadFileToPad (SequencerEngine& eng, int pad, const File& f, AudioFormatManager& fm, const String& name)
    {
        String err;
        if (! BeatProject::loadPadSample (eng, pad, f, fm, err)) return false;
        auto p = eng.getDrumSampler().getPad (pad);
        if (name.isNotEmpty()) p.name = name;
        eng.getDrumSampler().setPad (pad, p);
        return true;
    }

    /** Busca el archivo de una muestra por nombre (con o sin extension) junto al programa y en carpetas cercanas. */
    File findSample (const File& programDir, const String& sampleName, const String& sampleFile)
    {
        if (sampleFile.isNotEmpty())
        {
            const File direct = File::isAbsolutePath (sampleFile) ? File (sampleFile) : programDir.getChildFile (sampleFile);
            if (direct.existsAsFile()) return direct;
        }
        const String base = sampleName.isNotEmpty() ? sampleName : File (sampleFile).getFileNameWithoutExtension();
        if (base.isEmpty()) return {};
        for (auto ext : { ".wav", ".WAV", ".aif", ".aiff", ".flac" })
            if (auto f = programDir.getChildFile (base + ext); f.existsAsFile()) return f;
        // carpetas de la expansion (Samples, [ProjectData], un nivel arriba...)
        // (la carpeta del programa y, sin pasar de 4000 archivos, la de la expansion que la contiene)
        File dirs[] = { programDir, programDir.getParentDirectory() };
        for (auto& d : dirs)
        {
            if (d.isRoot() || d == File::getSpecialLocation (File::userHomeDirectory) || d == File::getSpecialLocation (File::tempDirectory)) continue;
            int seen = 0;
            for (const auto& e : RangedDirectoryIterator (d, true, "*", File::findFiles))
            {
                if (++seen > 4000) break;
                const auto f = e.getFile();
                if (f.getFileNameWithoutExtension().equalsIgnoreCase (base) && f.hasFileExtension ("wav;aif;aiff;flac")) return f;
            }
        }
        return {};
    }

    struct PadEntry { String sample, file; float level = 1, pan = 0, tune = 0; int mute = 0; bool oneShot = true, poly = true; };

    String text (const XmlElement* x, const char* tag)
    {
        if (x == nullptr) return {};
        if (auto* c = x->getChildByName (tag)) return c->getAllSubText().trim();
        return {};
    }

    std::vector<std::pair<int, PadEntry>> parseXpmXml (const XmlElement& root)
    {
        std::vector<std::pair<int, PadEntry>> out;
        const XmlElement* program = root.hasTagName ("Program") ? &root : root.getChildByName ("Program");
        if (program == nullptr) return out;
        auto* instruments = program->getChildByName ("Instruments");
        if (instruments == nullptr) return out;
        for (auto* ins : instruments->getChildWithTagNameIterator ("Instrument"))
        {
            PadEntry e;
            if (auto* layers = ins->getChildByName ("Layers"))
                for (auto* layer : layers->getChildWithTagNameIterator ("Layer"))
                {
                    const auto nm = text (layer, "SampleName");
                    if (nm.isEmpty()) continue;
                    e.sample = nm;
                    e.file = text (layer, "SampleFile");
                    const auto vol = text (layer, "Volume"), pan = text (layer, "Pan");
                    if (vol.isNotEmpty()) e.level = jlimit (0.0f, 2.0f, vol.getFloatValue());
                    if (pan.isNotEmpty()) e.pan = jlimit (-1.0f, 1.0f, pan.getFloatValue() * 2.0f - 1.0f);
                    e.tune = text (layer, "TuneCoarse").getFloatValue() + text (layer, "TuneFine").getFloatValue() / 100.0f;
                    break;
                }
            if (e.sample.isEmpty()) continue;
            e.tune += text (ins, "TuneCoarse").getFloatValue();
            e.mute = text (ins, "MuteGroup").getIntValue();
            const auto os = text (ins, "OneShot");
            if (os.isNotEmpty()) e.oneShot = os.equalsIgnoreCase ("True") || os == "1";
            const auto mono = text (ins, "Mono");
            if (mono.isNotEmpty()) e.poly = ! (mono.equalsIgnoreCase ("True") || mono == "1");
            out.push_back ({ ins->getIntAttribute ("number", (int) out.size() + 1) - 1, e });
        }
        return out;
    }

    /** MPC 3.9+: programas en JSON. Se recorren los objetos buscando nombres de muestra. */
    void collectJson (const var& v, std::vector<std::pair<int, PadEntry>>& out)
    {
        if (auto* obj = v.getDynamicObject())
        {
            for (auto key : { "sampleName", "SampleName", "sample", "samplePath" })
                if (obj->hasProperty (key) && obj->getProperty (key).isString() && obj->getProperty (key).toString().isNotEmpty())
                {
                    PadEntry e;
                    e.sample = File::createFileWithoutCheckingPath (obj->getProperty (key).toString()).getFileNameWithoutExtension();
                    if (String (key) == "samplePath") e.file = obj->getProperty (key).toString();
                    out.push_back ({ (int) out.size(), e });
                    return;
                }
            for (auto& p : obj->getProperties()) collectJson (p.value, out);
        }
        else if (auto* arr = v.getArray())
            for (auto& x : *arr) collectJson (x, out);
    }
}

KitImportResult importMpcProgram (SequencerEngine& eng, const File& xpm, AudioFormatManager& fm, int firstPad)
{
    KitImportResult r;
    r.name = xpm.getFileNameWithoutExtension();
    std::vector<std::pair<int, PadEntry>> entries;
    const auto content = xpm.loadFileAsString();
    if (content.trimStart().startsWith ("{"))
        collectJson (JSON::parse (content), entries);
    else if (auto x = parseXML (content))
        entries = parseXpmXml (*x);
    // los pads del programa (1..128) se colocan desde firstPad; si hay huecos se compactan
    std::sort (entries.begin(), entries.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    int pad = firstPad;
    for (auto& [index, e] : entries)
    {
        if (pad >= PadSampler::numPads) break;
        const int target = index >= 0 && firstPad + index < PadSampler::numPads && index < 64 ? jmax (pad, firstPad + index) : pad;
        const auto f = findSample (xpm.getParentDirectory(), e.sample, e.file);
        if (! f.existsAsFile()) { r.missing.add (e.sample); continue; }
        if (loadFileToPad (eng, target, f, fm, e.sample.substring (0, 16)))
        {
            auto p = eng.getDrumSampler().getPad (target);
            p.level = jlimit (0.0f, 1.0f, e.level); p.pan = e.pan; p.tune = e.tune; p.muteGroup = jlimit (0, 32, e.mute);
            p.oneShot = e.oneShot; p.poly = e.poly;
            eng.getDrumSampler().setPad (target, p);
            ++r.loaded;
        }
        pad = target + 1;
    }
    return r;
}

KitImportResult importFolderKit (SequencerEngine& eng, const File& folder, AudioFormatManager& fm, int firstPad)
{
    KitImportResult r;
    r.name = folder.getFileName();
    Array<File> files;
    for (const auto& e : RangedDirectoryIterator (folder, true, "*", File::findFiles))
        if (e.getFile().hasFileExtension ("wav;aif;aiff;flac;mp3;ogg") && files.size() < 2000) files.add (e.getFile());
    files.sort();
    // orden de los pads como el kit por defecto: A01 bombo, A02 caja, A03 CH, A04 OH, A05 palmada, A06 aro,
    // A07-A09 toms, A10 crash, A11 ride, A12 percusion, A13 shaker, A14 cencerro, A15 bajo 808, A16 fx
    std::array<File, 16> chosen;
    std::vector<File> rest;
    for (auto& f : files)
    {
        const int role = roleFromName (f.getFileNameWithoutExtension() + " " + f.getParentDirectory().getFileName());
        if (role >= 0 && role < 16 && chosen[(size_t) role] == File()) chosen[(size_t) role] = f;
        else rest.push_back (f);
    }
    size_t next = 0;
    for (auto& c : chosen)
        if (c == File() && next < rest.size()) c = rest[next++];
    for (int i = 0; i < 16 && firstPad + i < PadSampler::numPads; ++i)
        if (chosen[(size_t) i] != File() && loadFileToPad (eng, firstPad + i, chosen[(size_t) i], fm, chosen[(size_t) i].getFileNameWithoutExtension().substring (0, 16)))
        {
            if (i == 2 || i == 3) { auto p = eng.getDrumSampler().getPad (firstPad + i); p.muteGroup = 1; eng.getDrumSampler().setPad (firstPad + i, p); }
            ++r.loaded;
        }
    return r;
}

namespace
{
    struct ClassicKit { const char* name; const char* model; float srate; int bits; float tune; float decayMs; float reverb; };
    const ClassicKit classicKits[] = {
        { "LinnDrum (estilo: 8 bits, 28 kHz)", "dm707", 28000.0f, 8, 0.0f, 0.0f, 0.0f },
        { "Oberheim DX (estilo: 8 bits)", "dm707", 25000.0f, 8, -1.0f, 0.0f, 0.0f },
        { "E-mu Drumulator (estilo: 8 bits, 27 kHz)", "dm707", 27000.0f, 8, -2.0f, 0.0f, 0.0f },
        { "E-mu SP-12 (estilo: 12 bits, 27,5 kHz)", "dm909", 27500.0f, 12, -1.0f, 0.0f, 0.0f },
        { "E-mu SP-1200 (estilo: 12 bits, 26 kHz)", "dm909", 26040.0f, 12, -2.0f, 0.0f, 0.0f },
        { "Alesis SR-16 (estilo: 16 bits con ambiente)", "dm909", 0.0f, 16, 0.0f, 0.0f, 0.18f },
        { "Roland R-8 (estilo 90s)", "dm909", 0.0f, 16, 0.0f, 0.0f, 0.12f },
        { "Roland R-5 (estilo)", "dm707", 32000.0f, 16, 0.0f, 0.0f, 0.08f },
        { "Roland R-70 (estilo)", "dm909", 0.0f, 16, 1.0f, 0.0f, 0.1f },
        { "TR-7 modo 808 (estilo)", "dm808", 0.0f, 0, 0.0f, 0.0f, 0.0f },
        { "TR-7 modo 909 (estilo)", "dm909", 0.0f, 0, 0.0f, 0.0f, 0.0f },
    };
}

StringArray classicKitNames()
{
    StringArray s;
    for (auto& k : classicKits) s.add (k.name);
    return s;
}

void loadClassicKit (SequencerEngine& eng, int index, int firstPad)
{
    const auto& k = classicKits[(size_t) jlimit (0, (int) std::size (classicKits) - 1, index)];
    DrumMachine dm (String (k.model) == "dm808" ? DrumMachine::m808 : String (k.model) == "dm909" ? DrumMachine::m909 : DrumMachine::m707);
    const auto presets = dm.getPresets();
    BeatProject::loadDrumKitToPads (eng, k.model, presets.empty() ? String() : presets.front().name, firstPad);
    auto& s = eng.getDrumSampler();
    for (int i = 0; i < 16 && firstPad + i < PadSampler::numPads; ++i)
    {
        auto p = s.getPad (firstPad + i);
        p.sampleRateHz = k.srate; p.bits = k.bits; p.tune += k.tune; p.reverbSend = k.reverb;
        p.name = String (k.name).upToFirstOccurrenceOf (" (", false, false).substring (0, 8) + " " + p.name.fromFirstOccurrenceOf (" ", false, false);
        s.setPad (firstPad + i, p);
    }
}

File expansionFoldersFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("CarpetasDeExpansiones.txt");
}

Array<File> expansionFolders()
{
    Array<File> out;
    StringArray user;
    user.addLines (expansionFoldersFile().loadFileAsString());
    user.removeEmptyStrings();
    for (auto& u : user) if (File (u.trim()).isDirectory()) out.addIfNotAlreadyThere (File (u.trim()));
    const auto docs = File::getSpecialLocation (File::userDocumentsDirectory);
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    out.addIfNotAlreadyThere (userExpansionsDir());
    const auto pub = File ("C:\\Users\\Public\\Documents");
    for (auto f : { docs.getChildFile ("MPC").getChildFile ("Content"), docs.getChildFile ("Akai").getChildFile ("MPC"), docs.getChildFile ("MPC Beats"),
                    pub.getChildFile ("Akai"), pub.getChildFile ("MPC"), File ("C:\\ProgramData\\Akai"), File ("C:\\ProgramData\\Akai Pro"),
                    home.getChildFile ("Music").getChildFile ("MPC"), File ("/Library/Application Support/Akai/MPC"), home.getChildFile ("Documents/MPC"),
                    docs.getChildFile ("MPC").getChildFile ("Expansions"), docs.getChildFile ("Akai").getChildFile ("Expansions"),
                    docs.getChildFile ("MPC Beats").getChildFile ("Expansions"), home.getChildFile ("Music").getChildFile ("Akai"),
                    docs.getChildFile ("Native Instruments"), File ("C:\\Users\\Public\\Documents\\Native Instruments"),
                    File ("C:\\Program Files\\Akai Pro\\MPC\\Expansions"), File ("C:\\ProgramData\\Akai Pro\\MPC\\Expansions") })
        if (f.isDirectory()) out.addIfNotAlreadyThere (f);
    return out;
}

Array<File> findMpcPrograms (int limit)
{
    Array<File> out;
    for (auto& d : expansionFolders())
        for (const auto& e : RangedDirectoryIterator (d, true, "*.xpm", File::findFiles))
        {
            out.add (e.getFile());
            if (out.size() >= limit) return out;
        }
    return out;
}

File userExpansionsDir()
{
    return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("XStudio").getChildFile ("Expansiones");
}

String expansionNameFor (const File& f)
{
    auto d = f.isDirectory() ? f : f.getParentDirectory();
    for (int up = 0; up < 5 && d.exists() && d != d.getParentDirectory(); ++up, d = d.getParentDirectory())
    {
        for (auto* nm : { "Expansion.xml", "expansion.xml", "EXPANSION.XML" })
        {
            const auto x = d.getChildFile (nm);
            if (! x.existsAsFile()) continue;
            if (auto xml = parseXML (x))
            {
                for (auto* tag : { "title", "local_title", "name", "Title", "Name" })
                    if (auto* e = xml->getChildByName (tag); e != nullptr && e->getAllSubText().trim().isNotEmpty())
                        return e->getAllSubText().trim();
                if (xml->hasAttribute ("name")) return xml->getStringAttribute ("name");
            }
            return d.getFileName();
        }
    }
    return f.getParentDirectory().getFileName();
}

Array<File> discoverExpansionRoots (std::atomic<bool>* cancel, std::atomic<int>* progress, const Array<File>& rootsIn, int maxDepth)
{
    Array<File> found;
    Array<File> roots = rootsIn;
    if (roots.isEmpty())
    {
        File::findFileSystemRoots (roots);
        roots.addIfNotAlreadyThere (File::getSpecialLocation (File::userHomeDirectory));
    }
    static const StringArray skip { "windows", "$recycle.bin", "system volume information", "winsxs", "node_modules", ".git", "proc", "sys", "dev",
                                    "msocache", "perflogs", "recovery", "boot", "drivers", "temp", "tmp", "cache", "caches", "steamapps" };
    int visited = 0;
    struct Item { File dir; int depth; };
    std::vector<Item> stack;
    for (auto& r : roots) if (r.isDirectory()) stack.push_back ({ r, 0 });
    std::set<String> seen;
    while (! stack.empty())
    {
        if (cancel != nullptr && cancel->load()) break;
        const auto it = stack.back();
        stack.pop_back();
        if (! seen.insert (it.dir.getFullPathName()).second) continue;
        if (progress != nullptr && (++visited % 32) == 0) *progress = visited;
        const auto name = it.dir.getFileName().toLowerCase();
        // carpeta de expansiones o una expansion
        if (name == "expansions" || name == "expansiones" || it.dir.getChildFile ("Expansion.xml").existsAsFile())
        {
            found.addIfNotAlreadyThere (name == "expansions" || name == "expansiones" ? it.dir : it.dir.getParentDirectory());
            continue;   // el escaner normal entra en ella
        }
        bool hasProgram = false;
        Array<File> subdirs;
        for (const auto& e : RangedDirectoryIterator (it.dir, false, "*", File::findFilesAndDirectories | File::ignoreHiddenFiles))
        {
            const auto f = e.getFile();
            if (e.isDirectory()) subdirs.add (f);
            else if (f.hasFileExtension ("xpm;xpn")) hasProgram = true;
        }
        if (hasProgram)
        {
            // carpeta con programas: su expansion (o la carpeta) entra en la lista
            found.addIfNotAlreadyThere (it.dir.getParentDirectory().getFileName().equalsIgnoreCase ("Expansions") ? it.dir.getParentDirectory() : it.dir);
            continue;
        }
        if (it.depth >= maxDepth) continue;
        for (auto& sd : subdirs)
            if (! skip.contains (sd.getFileName().toLowerCase()) && ! sd.getFileName().startsWithChar ('.'))
                stack.push_back ({ sd, it.depth + 1 });
    }
    // sin repetir carpetas que ya estan dentro de otra encontrada
    Array<File> out;
    for (auto& f : found)
    {
        bool inside = false;
        for (auto& g : found) inside = inside || (g != f && f.isAChildOf (g));
        if (! inside) out.add (f);
    }
    return out;
}

bool installXpn (const File& xpn, File& installedTo, String& error)
{
    ZipFile zip (xpn);
    if (zip.getNumEntries() == 0) { error = "No se pudo abrir el paquete " + xpn.getFileName(); return false; }
    installedTo = userExpansionsDir().getChildFile (File::createLegalFileName (xpn.getFileNameWithoutExtension()));
    installedTo.createDirectory();
    const auto r = zip.uncompressTo (installedTo, true);
    if (r.failed()) { error = r.getErrorMessage(); return false; }
    return true;
}

void addExpansionFolders (const Array<File>& dirs)
{
    StringArray lines;
    lines.addLines (expansionFoldersFile().loadFileAsString());
    lines.removeEmptyStrings();
    for (auto& d : dirs) lines.addIfNotAlreadyThere (d.getFullPathName());
    expansionFoldersFile().getParentDirectory().createDirectory();
    expansionFoldersFile().replaceWithText (lines.joinIntoString ("\n"));
}
}
