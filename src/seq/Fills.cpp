#include "seq/Fills.h"

namespace syntri::seq
{
using namespace juce;

StringArray drumRoleNames()
{
    return { "Bombo", "Caja", "Aro", "Palmada", "Charles cerrado", "Charles abierto", "Tom grave", "Tom medio", "Tom agudo", "Crash", "Ride" };
}

int noteForRole (DrumRole r, DrumMap m)
{
    static const int pads[] = { 36, 37, 41, 40, 38, 39, 42, 43, 44, 45, 46 };      // A01 Bombo, A02 Caja, A03 CH, A04 OH, A05 Palmada, A06 Aro...
    static const int native[] = { 36, 38, 37, 39, 40, 42, 41, 43, 45, 46, 47 };    // un kit por octava (C bombo, D caja, E CH, F# OH...)
    static const int gm[] = { 36, 38, 37, 39, 42, 46, 45, 47, 50, 49, 51 };
    const int i = jlimit (0, (int) DrumRole::numRoles - 1, (int) r);
    return m == DrumMap::mpcPads ? pads[i] : m == DrumMap::nativeDrumMachine ? native[i] : gm[i];
}

int roleForNote (int note, DrumMap m)
{
    for (int r = 0; r < (int) DrumRole::numRoles; ++r)
        if (noteForRole ((DrumRole) r, m) == note) return r;
    if (m == DrumMap::nativeDrumMachine) // otras octavas del mismo kit
        for (int r = 0; r < (int) DrumRole::numRoles; ++r)
            if (noteForRole ((DrumRole) r, m) % 12 == note % 12) return r;
    return -1;
}

String FillPattern::toString() const
{
    XmlElement x ("FILL");
    x.setAttribute ("name", name);
    x.setAttribute ("style", style);
    x.setAttribute ("spb", stepsPerBeat);
    x.setAttribute ("beats", beats);
    String h;
    for (auto& hit : hits) h << hit.step << ":" << (int) hit.role << ":" << hit.velocity << ";";
    x.setAttribute ("hits", h);
    return x.toString (XmlElement::TextFormat().singleLine().withoutHeader());
}

FillPattern FillPattern::fromString (const String& s)
{
    FillPattern p;
    p.factory = false;
    auto x = parseXML (s);
    if (x == nullptr || ! x->hasTagName ("FILL")) return p;
    p.name = x->getStringAttribute ("name", "Fill");
    p.style = x->getStringAttribute ("style", "Propios");
    p.stepsPerBeat = jlimit (1, 24, x->getIntAttribute ("spb", 4));
    p.beats = jlimit (1, 16, x->getIntAttribute ("beats", 4));
    StringArray items;
    items.addTokens (x->getStringAttribute ("hits"), ";", {});
    for (auto& it : items)
    {
        StringArray f;
        f.addTokens (it, ":", {});
        if (f.size() < 3) continue;
        FillHit h { f[0].getIntValue(), (DrumRole) jlimit (0, (int) DrumRole::numRoles - 1, f[1].getIntValue()), jlimit (1, 127, f[2].getIntValue()) };
        if (h.step >= 0 && h.step < p.numSteps()) p.hits.push_back (h);
    }
    return p;
}

std::vector<Note> renderFill (const FillPattern& p, const FillOptions& o, int64 start, DrumMap map, int64 crashTick)
{
    std::vector<Note> out;
    Random rng (o.seed);
    const int stepTicks = jmax (1, PPQ / jmax (1, p.stepsPerBeat));
    const int n = jmax (1, p.numSteps());
    for (auto& h : p.hits)
    {
        const float pos = (float) h.step / (float) jmax (1, n - 1);
        float v = (float) h.velocity * o.velocityScale * (1.0f - o.crescendo * 0.55f * (1.0f - pos));
        v += (rng.nextFloat() * 2.0f - 1.0f) * o.humanize * 14.0f;
        int64 t = start + (int64) h.step * stepTicks;
        if (o.humanize > 0.0f && h.step > 0)
            t += (int64) std::lround ((rng.nextFloat() * 2.0f - 1.0f) * o.humanize * stepTicks * 0.2f);
        Note nt;
        nt.tick = jmax ((int64) 0, t);
        nt.length = stepTicks;
        nt.note = noteForRole (h.role, map);
        nt.velocity = jlimit (1, 127, (int) std::lround (v));
        out.push_back (nt);
    }
    if (o.crashAfter && crashTick >= 0)
    {
        Note c;
        c.tick = crashTick;
        c.length = PPQ;
        c.note = noteForRole (DrumRole::crash, map);
        c.velocity = jlimit (1, 127, (int) std::lround (112 * o.velocityScale));
        out.push_back (c);
        Note k = c;
        k.note = noteForRole (DrumRole::kick, map);
        out.push_back (k);
    }
    std::sort (out.begin(), out.end(), [] (const Note& a, const Note& b) { return a.tick < b.tick; });
    return out;
}

FillPattern captureFill (const std::vector<Note>& notes, int64 start, int beats, int spb, DrumMap map, const String& name)
{
    FillPattern p;
    p.name = name;
    p.style = "Propios";
    p.factory = false;
    p.stepsPerBeat = jmax (1, spb);
    p.beats = jmax (1, beats);
    const int stepTicks = jmax (1, PPQ / p.stepsPerBeat);
    const int64 end = start + (int64) beats * PPQ;
    for (auto& nt : notes)
    {
        if (nt.tick < start || nt.tick >= end) continue;
        const int role = roleForNote (nt.note, map);
        if (role < 0) continue;
        const int step = (int) jlimit ((int64) 0, (int64) p.numSteps() - 1, (nt.tick - start + stepTicks / 2) / stepTicks);
        bool dup = false;
        for (auto& h : p.hits) if (h.step == step && (int) h.role == role) dup = true;
        if (! dup) p.hits.push_back ({ step, (DrumRole) role, nt.velocity });
    }
    return p;
}

StringArray generatorStyles() { return { "Redoble de caja", "Bajada de toms", "Mixto (caja, toms y bombo)", "Trap (rafagas de charles)", "Latino (toms y timbal)" }; }

FillPattern generateFill (int style, int beats, int spb, float density, int seed)
{
    FillPattern p;
    p.name = "Generado: " + generatorStyles()[jlimit (0, 4, style)];
    p.style = "Generados";
    p.factory = false;
    p.stepsPerBeat = jmax (1, spb);
    p.beats = jmax (1, beats);
    Random rng (seed);
    const int n = p.numSteps();
    density = jlimit (0.05f, 1.0f, density);
    for (int s = 0; s < n; ++s)
    {
        const float pos = (float) s / (float) jmax (1, n - 1);
        const bool onBeat = s % p.stepsPerBeat == 0;
        const bool last = s == n - 1;
        float prob = density * (0.35f + 0.65f * pos);
        if (onBeat) prob += 0.25f;
        if (! last && rng.nextFloat() > prob) continue;
        DrumRole role = DrumRole::snare;
        switch (style)
        {
            case 1: role = pos < 0.34f ? DrumRole::tomHigh : pos < 0.67f ? DrumRole::tomMid : DrumRole::tomLow; break;
            case 2:
            {
                const float r = rng.nextFloat();
                role = (onBeat && r < 0.3f) ? DrumRole::kick : r < 0.65f ? DrumRole::snare
                       : (pos < 0.5f ? DrumRole::tomHigh : pos < 0.8f ? DrumRole::tomMid : DrumRole::tomLow);
                break;
            }
            case 3: role = (last && rng.nextBool()) ? DrumRole::openHat : DrumRole::closedHat; break;
            case 4: role = rng.nextFloat() < 0.25f ? DrumRole::rim : (pos < 0.5f ? DrumRole::tomHigh : DrumRole::tomLow); break;
            default: break;
        }
        int vel = (int) (70 + 45 * pos + rng.nextInt (12));
        if (onBeat) vel += 8;
        if (last) vel = 125;
        p.hits.push_back ({ s, role, jlimit (1, 127, vel) });
        if (style == 2 && onBeat && role != DrumRole::kick && rng.nextFloat() < 0.35f)
            p.hits.push_back ({ s, DrumRole::kick, 100 });
    }
    return p;
}

namespace
{
    /** Patron desde lineas de texto: "S:x.x.XXXX" (X acento, x normal, g nota fantasma, . nada). */
    FillPattern pat (const String& name, const String& style, int spb, int beats, std::initializer_list<std::pair<DrumRole, const char*>> rows)
    {
        FillPattern p;
        p.name = name;
        p.style = style;
        p.stepsPerBeat = spb;
        p.beats = beats;
        for (auto& [role, line] : rows)
        {
            const String s (line);
            for (int i = 0; i < jmin (s.length(), p.numSteps()); ++i)
            {
                const auto c = s[i];
                if (c == '.' || c == ' ') continue;
                p.hits.push_back ({ i, role, c == 'X' ? 124 : c == 'g' ? 45 : 96 });
            }
        }
        return p;
    }
}

std::vector<FillPattern> factoryFills()
{
    using R = DrumRole;
    return {
        pat ("Redoble 1/16 - 1 tiempo", "Redobles", 4, 1, { { R::snare, "xxxX" } }),
        pat ("Redoble 1/16 - 2 tiempos", "Redobles", 4, 2, { { R::snare, "xxxxxxXX" } }),
        pat ("Redoble 1/32 - 1 tiempo", "Redobles", 8, 1, { { R::snare, "xxxxxxxX" } }),
        pat ("Redoble que acelera - 1 compas", "Redobles", 8, 4, { { R::snare, "x...x...x.x.x.x.xxxxxxxxXXXXXXXX" } }),
        pat ("Build-up house/EDM - 2 compases", "Electronica", 4, 8, { { R::snare, "x...x...x...x...x.x.x.x.xxxxXXXX" }, { R::kick, "x...x...x...x...x...x...x...x..." } }),
        pat ("Pre-drop (redoble y corte)", "Electronica", 4, 4, { { R::snare, "x.x.xxxxXXXX...." } }),
        pat ("Bajada de toms - 2 tiempos", "Rock / Pop", 4, 2, { { R::tomHigh, "xx......" }, { R::tomMid, "..xx...." }, { R::tomLow, "....xxXX" } }),
        pat ("Rock - 1 compas", "Rock / Pop", 4, 4, { { R::kick, "x.......x......." }, { R::snare, "x.x.xx.........." },
                                                   { R::tomHigh, "........xx......" }, { R::tomMid, "..........xx...." }, { R::tomLow, "............xxXX" } }),
        pat ("Pop - remate de caja y bombo", "Rock / Pop", 4, 2, { { R::kick, "x..x..x." }, { R::snare, "....x.xX" } }),
        pat ("Reggaeton - remate dembow", "Reggaeton / Urbano", 4, 4, { { R::kick, "x...x...x...x..." }, { R::snare, "...x..x....x...." },
                                                                      { R::tomHigh, "............x..." }, { R::tomMid, ".............x.." }, { R::tomLow, "..............xX" } }),
        pat ("Reggaeton - redoble de timbal", "Reggaeton / Urbano", 4, 2, { { R::kick, "x...x..." }, { R::rim, "...x..x." }, { R::tomHigh, "....xxxX" } }),
        pat ("Trap - rafaga de charles 1/32", "Trap / Hip hop", 8, 1, { { R::closedHat, "xxxxxxxX" } }),
        pat ("Trap - charles en tresillos", "Trap / Hip hop", 6, 2, { { R::closedHat, "xxxxxxxxxxxX" } }),
        pat ("Trap - rafaga + caja", "Trap / Hip hop", 8, 2, { { R::closedHat, "x.x.x.x.xxxxxxxx" }, { R::snare, "....x..........X" } }),
        pat ("Boom bap - remate", "Trap / Hip hop", 4, 2, { { R::kick, "x..x..x." }, { R::snare, "....x.gX" }, { R::openHat, ".......x" } }),
        pat ("Funk - notas fantasma", "Funk / Soul", 4, 4, { { R::kick, "x.....x...x....." }, { R::snare, "g.gxg.gg.gx.gxgX" } }),
        pat ("Drum & bass - remate", "Electronica", 4, 2, { { R::kick, "x.....x." }, { R::snare, "xgx.xxgX" } }),
        pat ("Salsa - cascara y timbal", "Latino / Tropical", 6, 2, { { R::tomHigh, "xxx........." }, { R::tomMid, "...xxx......" }, { R::tomLow, "......xxxxxX" } }),
        pat ("Merengue - tambora", "Latino / Tropical", 4, 2, { { R::tomLow, "x.xxx.xx" }, { R::tomMid, "..x...xX" } }),
        pat ("Bachata - bongo y guira", "Latino / Tropical", 4, 2, { { R::tomHigh, "x.xx.x.x" }, { R::closedHat, "xxxxxxxx" }, { R::tomLow, ".......X" } }),
        pat ("Afrobeats - remate de toms", "Afro / Dancehall", 4, 2, { { R::kick, "x..x...." }, { R::tomMid, "..x..x.." }, { R::tomLow, "....x.xX" }, { R::rim, ".x..x..." } }),
        pat ("Dancehall - remate", "Afro / Dancehall", 4, 2, { { R::kick, "x..x...." }, { R::snare, "...x..xX" }, { R::clap, "......xX" } }),
    };
}

File& fillRootOverride() { static File f; return f; }

File userFillDir()
{
    auto root = fillRootOverride() != File() ? fillRootOverride()
                                             : File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("Presets");
    return root.getChildFile ("Fills");
}

std::vector<FillPattern> allFills()
{
    auto v = factoryFills();
    std::vector<FillPattern> mine;
    for (auto& f : userFillDir().findChildFiles (File::findFiles, false, "*.scfill"))
    {
        auto p = FillPattern::fromString (f.loadFileAsString());
        if (p.name.isNotEmpty()) mine.push_back (p);
    }
    std::sort (mine.begin(), mine.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    v.insert (v.end(), mine.begin(), mine.end());
    return v;
}

bool saveUserFill (FillPattern p)
{
    p.factory = false;
    if (p.name.trim().isEmpty()) p.name = "Mi fill";
    if (p.style.isEmpty() || p.style == "Generados") p.style = "Propios";
    const auto dir = userFillDir();
    if (! dir.createDirectory()) return false;
    return dir.getChildFile (File::createLegalFileName (p.name) + ".scfill").replaceWithText (p.toString());
}

bool deleteUserFill (const String& name)
{
    return userFillDir().getChildFile (File::createLegalFileName (name) + ".scfill").deleteFile();
}
}
