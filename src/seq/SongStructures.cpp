#include "seq/SongStructures.h"

namespace syntri::seq
{
using namespace juce;

std::vector<StructurePreset> factoryStructures()
{
    return {
        { "Reggaeton", { { "Intro", 4 }, { "Coro", 8 }, { "Verso 1", 16 }, { "Pre-coro", 4 }, { "Coro", 8 }, { "Verso 2", 16 }, { "Pre-coro", 4 },
                         { "Coro", 8 }, { "Puente", 8 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "Dembow", { { "Intro", 4 }, { "Coro", 8 }, { "Verso 1", 8 }, { "Coro", 8 }, { "Verso 2", 8 }, { "Mambo", 8 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "Trap", { { "Intro", 4 }, { "Coro (hook)", 8 }, { "Verso 1", 16 }, { "Coro (hook)", 8 }, { "Verso 2", 16 }, { "Coro (hook)", 8 }, { "Outro", 4 } } },
        { "Drill", { { "Intro", 4 }, { "Coro (hook)", 8 }, { "Verso 1", 16 }, { "Coro (hook)", 8 }, { "Verso 2", 16 }, { "Coro (hook)", 8 }, { "Outro", 4 } } },
        { "Hip hop / Boom bap", { { "Intro", 4 }, { "Verso 1", 16 }, { "Coro", 8 }, { "Verso 2", 16 }, { "Coro", 8 }, { "Verso 3", 16 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "R&B", { { "Intro", 4 }, { "Verso 1", 8 }, { "Pre-coro", 4 }, { "Coro", 8 }, { "Verso 2", 8 }, { "Pre-coro", 4 }, { "Coro", 8 }, { "Puente", 8 },
                   { "Coro", 8 }, { "Outro", 4 } } },
        { "Pop", { { "Intro", 4 }, { "Verso 1", 8 }, { "Pre-coro", 4 }, { "Coro", 8 }, { "Verso 2", 8 }, { "Pre-coro", 4 }, { "Coro", 8 }, { "Puente", 8 },
                   { "Coro", 8 }, { "Coro final", 8 }, { "Outro", 4 } } },
        { "Balada", { { "Intro", 4 }, { "Verso 1", 8 }, { "Verso 2", 8 }, { "Coro", 8 }, { "Verso 3", 8 }, { "Coro", 8 }, { "Puente", 8 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "Rock", { { "Intro", 4 }, { "Verso 1", 8 }, { "Coro", 8 }, { "Verso 2", 8 }, { "Coro", 8 }, { "Solo", 8 }, { "Puente", 4 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "EDM / House", { { "Intro", 16 }, { "Build-up", 8 }, { "Drop", 16 }, { "Break", 16 }, { "Build-up", 8 }, { "Drop", 16 }, { "Outro", 16 } } },
        { "Techno", { { "Intro", 32 }, { "Desarrollo", 32 }, { "Break", 16 }, { "Climax", 32 }, { "Outro", 32 } } },
        { "Afrobeats", { { "Intro", 4 }, { "Verso 1", 8 }, { "Coro", 8 }, { "Verso 2", 8 }, { "Coro", 8 }, { "Puente", 8 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "Dancehall", { { "Intro", 4 }, { "Coro", 8 }, { "Verso 1", 16 }, { "Coro", 8 }, { "Verso 2", 16 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "Bachata", { { "Intro", 8 }, { "Verso 1", 16 }, { "Coro", 8 }, { "Verso 2", 16 }, { "Coro", 8 }, { "Mambo (majao)", 8 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "Salsa", { { "Intro", 8 }, { "Tema (verso)", 16 }, { "Montuno (coro-pregon)", 16 }, { "Mambo", 8 }, { "Montuno", 16 }, { "Mona", 8 }, { "Coda", 4 } } },
        { "Merengue", { { "Intro", 8 }, { "Merengue (verso)", 16 }, { "Jaleo", 16 }, { "Mambo", 8 }, { "Jaleo", 16 }, { "Final", 4 } } },
        { "Cumbia", { { "Intro", 8 }, { "Verso 1", 16 }, { "Coro", 8 }, { "Instrumental", 8 }, { "Verso 2", 16 }, { "Coro", 8 }, { "Outro", 4 } } },
        { "Lo-fi", { { "Intro", 4 }, { "A", 8 }, { "B", 8 }, { "A", 8 }, { "B", 8 }, { "Outro", 4 } } },
    };
}

File& structureRootOverride() { static File f; return f; }

File userStructureDir()
{
    auto root = structureRootOverride() != File() ? structureRootOverride()
                                                  : File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("Presets");
    return root.getChildFile ("Structures");
}

std::vector<StructurePreset> allStructures()
{
    auto v = factoryStructures();
    for (auto& f : userStructureDir().findChildFiles (File::findFiles, false, "*.scstruct"))
        if (auto x = parseXML (f))
        {
            StructurePreset p;
            p.name = x->getStringAttribute ("name", f.getFileNameWithoutExtension());
            p.factory = false;
            for (auto* s : x->getChildWithTagNameIterator ("SECTION"))
                p.parts.push_back ({ s->getStringAttribute ("name"), jmax (1, s->getIntAttribute ("bars", 8)) });
            if (! p.parts.empty()) v.push_back (p);
        }
    return v;
}

bool saveUserStructure (const String& name, const std::vector<SongSection>& sections)
{
    if (sections.empty()) return false;
    XmlElement x ("STRUCTURE");
    x.setAttribute ("name", name);
    auto sorted = sections;
    std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return a.startBar < b.startBar; });
    for (auto& s : sorted)
    {
        auto* e = x.createNewChildElement ("SECTION");
        e->setAttribute ("name", s.name);
        e->setAttribute ("bars", s.bars);
    }
    const auto dir = userStructureDir();
    return dir.createDirectory() && x.writeTo (dir.getChildFile (File::createLegalFileName (name) + ".scstruct"));
}

bool deleteUserStructure (const String& name)
{
    return userStructureDir().getChildFile (File::createLegalFileName (name) + ".scstruct").deleteFile();
}

void applyStructure (Song& song, const StructurePreset& p, int startBar)
{
    song.sections.clear();
    int bar = jmax (0, startBar);
    for (auto& [name, bars] : p.parts)
    {
        song.sections.push_back ({ name, bar, jmax (1, bars) });
        bar += jmax (1, bars);
    }
    song.structure = p.name;
    song.showSections = true;
}

void relayoutSections (Song& song)
{
    if (song.sections.empty()) return;
    std::stable_sort (song.sections.begin(), song.sections.end(), [] (auto& a, auto& b) { return a.startBar < b.startBar; });
    int bar = song.sections.front().startBar;
    for (auto& s : song.sections)
    {
        s.bars = jmax (1, s.bars);
        s.startBar = bar;
        bar += s.bars;
    }
}

int sectionAtBar (const Song& song, int bar)
{
    for (int i = 0; i < (int) song.sections.size(); ++i)
    {
        const auto& s = song.sections[(size_t) i];
        if (bar >= s.startBar && bar < s.startBar + s.bars) return i;
    }
    return -1;
}

Colour sectionColour (const String& n)
{
    const auto s = n.toLowerCase();
    if (s.startsWith ("intro")) return Colour (0xff5b7c99);
    if (s.startsWith ("pre")) return Colour (0xffc9a227);
    if (s.contains ("coro") || s.contains ("hook") || s.contains ("montuno") || s.contains ("jaleo")) return Colour (0xffd2603a);
    if (s.startsWith ("verso") || s.startsWith ("tema") || s.startsWith ("merengue") || s == "a") return Colour (0xff3f9a5a);
    if (s.startsWith ("puente") || s == "b" || s.startsWith ("break")) return Colour (0xff8a5bb5);
    if (s.startsWith ("drop") || s.startsWith ("climax")) return Colour (0xffc23b4b);
    if (s.startsWith ("build")) return Colour (0xff2f9c9c);
    if (s.startsWith ("mambo") || s.startsWith ("mona") || s.startsWith ("solo") || s.startsWith ("instrumental")) return Colour (0xffb5784a);
    if (s.startsWith ("outro") || s.startsWith ("coda") || s.startsWith ("final")) return Colour (0xff6b6f75);
    return Colour::fromHSV ((float) (s.hashCode() & 0xff) / 255.0f, 0.4f, 0.7f, 1.0f);
}
}
