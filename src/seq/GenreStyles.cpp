#include "seq/GenreStyles.h"
#include "seq/AcousticKits.h"
#include "seq/BeatProject.h"
#include "seq/KitImport.h"
#include "seq/LatinKits.h"
#include "seq/NativeSynths2.h"

namespace syntri::seq
{
using namespace juce;

std::vector<GenreStyle> makeGenreStyles();   // GenreStylesData.cpp

const std::vector<GenreStyle>& genreStyles()
{
    static const std::vector<GenreStyle> v = makeGenreStyles();
    return v;
}

StringArray genreFamilies()
{
    StringArray f;
    for (auto& s : genreStyles()) f.addIfNotAlreadyThere (s.family);
    return f;
}

// ---------------------------------------------------------------------------------------------
std::vector<int> parseRomanChord (const String& tokenIn, int key, int& rootPc)
{
    auto t = tokenIn.trim();
    if (t.isEmpty()) return {};
    int acc = 0;
    while (t.startsWithChar ('b') || t.startsWithChar ('#'))
    {
        acc += t[0] == 'b' ? -1 : 1;
        t = t.substring (1);
    }
    static const char* romans[] = { "VII", "VI", "IV", "V", "III", "II", "I" };
    static const int degree[] = { 11, 9, 5, 7, 4, 2, 0 };
    int deg = -1;
    bool upper = false;
    for (int i = 0; i < 7; ++i)
    {
        const String r (romans[i]);
        if (t.substring (0, r.length()).equalsIgnoreCase (r))
        {
            deg = degree[i];
            upper = CharacterFunctions::isUpperCase (t[0]);
            t = t.substring (r.length());
            break;
        }
    }
    if (deg < 0) return {};
    rootPc = ((key + deg + acc) % 12 + 12) % 12;
    std::vector<int> iv = upper ? std::vector<int> { 0, 4, 7 } : std::vector<int> { 0, 3, 7 };
    const auto suf = t.toLowerCase();
    if (suf.startsWith ("dim") || t.startsWith (String (CharPointer_UTF8 ("\xc2\xb0"))) || suf.startsWith ("o")) iv = { 0, 3, 6 };
    if (suf.contains ("sus4")) iv = { 0, 5, 7 };
    else if (suf.contains ("sus2")) iv = { 0, 2, 7 };
    if (t.startsWith ("M7") || suf.startsWith ("maj7")) iv.push_back (11);
    else if (suf.contains ("7")) iv.push_back (iv[1] == 3 && iv[2] == 6 ? 9 : 10);
    if (suf.contains ("6") && ! suf.contains ("7")) iv.push_back (9);
    if (suf.contains ("9")) iv.push_back (14);
    return iv;
}

namespace
{
    struct Chord { int root = 0; std::vector<int> iv { 0, 4, 7 }; };

    /** Acorde de cada semicorchea del patron. */
    std::vector<Chord> chordTimeline (const String& chords, int key, int& barsOut)
    {
        StringArray bars;
        bars.addTokens (chords, " ", {});
        bars.removeEmptyStrings();
        if (bars.isEmpty()) bars.add ("I");
        barsOut = bars.size();
        std::vector<Chord> line;
        Chord last;
        last.root = key;
        for (auto& b : bars)
        {
            StringArray parts;
            parts.addTokens (b, "/", {});
            parts.removeEmptyStrings();
            if (parts.isEmpty()) parts.add ("I");
            for (int p = 0; p < parts.size(); ++p)
            {
                int root = key;
                auto iv = parseRomanChord (parts[p], key, root);
                Chord c = last;
                if (! iv.empty()) { c.root = root; c.iv = iv; }
                last = c;
                const int from = 16 * p / parts.size(), to = 16 * (p + 1) / parts.size();
                for (int s = from; s < to; ++s) line.push_back (c);
            }
        }
        return line;
    }

    /** Acorde abierto en la zona central (alrededor de Mi4) eligiendo la inversion mas cercana. */
    std::vector<int> voiceChord (const Chord& c, int octaveShift)
    {
        int base = 60 + c.root;
        if (base > 66) base -= 12;
        std::vector<int> v;
        for (int i : c.iv) v.push_back (base + i);
        std::sort (v.begin(), v.end());
        auto best = v;
        double bestD = 1.0e9;
        for (int r = 0; r < (int) v.size() + 1; ++r)
        {
            double mean = 0;
            for (int n : v) mean += n;
            mean /= (double) v.size();
            const double d = std::abs (mean - 65.0);
            if (d < bestD) { bestD = d; best = v; }
            v.front() += 12;
            std::sort (v.begin(), v.end());
        }
        for (auto& n : best) n += octaveShift * 12;
        return best;
    }

    int bassRoot (const Chord& c, int octaveShift) { return 28 + ((c.root - 4 + 12) % 12) + octaveShift * 12; }

    double stepToMs (const String& t, double bpm)
    {
        const double q = 60000.0 / jmax (30.0, bpm);
        if (t == "q" || t == "4") return q;
        if (t == "h" || t == "2") return q * 2;
        if (t == "8") return q / 2;
        if (t == "d8") return q * 0.75;
        if (t == "16") return q / 4;
        if (t == "d16") return q * 0.375;
        if (t == "t8") return q / 3;
        if (t == "dq") return q * 1.5;
        return t.getDoubleValue();
    }

    /** Sustituye los tiempos musicales ("d8", "q"...) de los delays por milisegundos. */
    String resolveFx (const String& fx, double bpm)
    {
        StringArray chain;
        chain.addTokens (fx, ";", {});
        chain.removeEmptyStrings();
        StringArray outChain;
        for (auto& e : chain)
        {
            const auto id = e.upToFirstOccurrenceOf (":", false, false).trim();
            StringArray kv;
            kv.addTokens (e.fromFirstOccurrenceOf (":", false, false), ",", {});
            kv.removeEmptyStrings();
            StringArray res;
            for (auto& p : kv)
            {
                const auto k = p.upToFirstOccurrenceOf ("=", false, false).trim();
                auto v = p.fromFirstOccurrenceOf ("=", false, false).trim();
                if (k.startsWith ("time") && ! v.containsOnly ("0123456789.")) v = String (jlimit (1.0, 2000.0, stepToMs (v, bpm)), 1);
                res.add (k + "=" + v);
            }
            outChain.add (id + (res.isEmpty() ? String() : ":" + res.joinIntoString (",")));
        }
        return outChain.joinIntoString (";");
    }

    /** Pad del kit cargado que hace de cada papel (por nombre del sonido). */
    int findPad (const SequencerEngine& eng, const String& role, int firstPad)
    {
        static const std::map<String, StringArray> cands = {
            { "kick", { "bombo", "kick" } }, { "snare", { "caja", "snare" } }, { "rim", { "cross", "rim", "aro" } },
            { "clap", { "palmada", "palmas", "clap" } }, { "ch", { "charles cerr", "charles" } }, { "oh", { "charles abierto", "charles ab" } },
            { "pedal", { "charles pedal", "charles cerr" } }, { "tomL", { "tom grave", "tumba", "tom" } }, { "tomM", { "tom medio", "tom" } },
            { "tomH", { "tom agudo", "timbal agudo", "tom" } }, { "crash", { "crash" } }, { "ride", { "ride", "campana timbal", "campana" } },
            { "bell", { "campana ride", "campana" } }, { "cowbell", { "cencerro", "campana mano", "campana" } }, { "clave", { "clave" } },
            { "shaker", { "shaker", "maracas", "chekere" } }, { "maracas", { "maracas", "shaker" } }, { "guiro", { "guiro", "shaker", "maracas" } },
            { "conga", { "conga abierta", "conga", "tumbadora" } }, { "slap", { "slap", "conga" } }, { "tumba", { "tumba", "conga grave", "tom grave" } },
            { "quinto", { "quinto", "conga aguda", "bongo" } }, { "bongo", { "bongo", "conga aguda" } },
            { "bongoL", { "bongo hembra", "bongo", "conga" } },
            { "timbal", { "timbal macho", "timbal agudo", "timbal", "tom agudo" } }, { "timbalL", { "timbal hembra", "timbal grave", "tom grave" } },
            { "cascara", { "cascara", "paila", "cross", "rim" } }, { "iron", { "hierro", "cencerro" } }, { "block", { "bloque", "clave" } },
            { "tamb", { "pandereta", "shaker" } }, { "chekere", { "chekere", "shaker", "maracas" } }, { "sub", { "808", "sub", "bajo" } },
            { "snare2", { "caja larga", "caja con eco", "caja rimshot", "snare", "caja" } },
        };
        const auto& s = const_cast<SequencerEngine&> (eng).getDrumSampler();
        StringArray names;
        for (int i = 0; i < 16; ++i) names.add (s.getPad (firstPad + i).name.toLowerCase());
        StringArray list;
        if (auto it = cands.find (role); it != cands.end()) list = it->second;
        else list.add (role.toLowerCase());
        for (auto& c : list)
            for (int i = 0; i < 16; ++i)
                if (names[i].contains (c) && (role != "kick" || ! names[i].contains ("808")))
                    return firstPad + i;
        return -1;
    }

    bool loadKit (SequencerEngine& eng, const String& kit, int firstPad)
    {
        const auto kind = kit.upToFirstOccurrenceOf (":", false, false);
        const auto arg = kit.fromFirstOccurrenceOf (":", false, false);
        if (kind == "latin") { loadLatinKit (eng, arg.getIntValue(), firstPad); return true; }
        if (kind == "acoustic") { loadAcousticKit (eng, arg.getIntValue(), firstPad); return true; }
        if (kind == "classic") { loadClassicKit (eng, arg.getIntValue(), firstPad); return true; }
        if (kind == "dm") { BeatProject::loadDrumKitToPads (eng, arg.upToFirstOccurrenceOf ("|", false, false), arg.fromFirstOccurrenceOf ("|", false, false), firstPad); return true; }
        return false;
    }

    std::unique_ptr<Instrument> makeInstrument (const String& spec, String& nameOut)
    {
        StringArray alts;
        alts.addTokens (spec, ";", {});
        alts.removeEmptyStrings();
        std::unique_ptr<ParamInstrument> fallback;
        for (auto& a : alts)
        {
            const auto id = a.upToFirstOccurrenceOf ("|", false, false).trim();
            const auto preset = a.fromFirstOccurrenceOf ("|", false, false).trim();
            auto inst = createExtraSynth (id);
            if (inst == nullptr) continue;
            if (preset.isEmpty() || inst->applyPreset (preset))
            {
                nameOut = preset;
                return inst;
            }
            if (fallback == nullptr) { fallback = std::move (inst); nameOut = preset; }
        }
        return fallback;
    }

    bool isLightRole (const String& r)
    {
        static const StringArray light { "ch", "oh", "pedal", "ride", "bell", "shaker", "maracas", "guiro", "cascara", "clave", "tamb", "cowbell",
                                         "chekere", "block", "iron", "bongo", "bongoL", "quinto", "conga", "slap" };
        return light.contains (r);
    }

    int velocityFor (juce_wchar c)
    {
        switch (c)
        {
            case 'X': case 'R': case 'A': return 118;
            case 'o': return 62;
            case 'O': return 80;
            default: return 96;
        }
    }

    enum Variant { vBase = 0, vIntro, vCoro, vBreak };
    const char variantLetter[] = { 'B', 'I', 'C', 'X' };

    Variant variantForSection (const String& name)
    {
        const auto s = name.toLowerCase();
        if (s.startsWith ("intro") || s.startsWith ("outro") || s.startsWith ("coda") || s.startsWith ("final")) return vIntro;
        if (s.contains ("coro") || s.contains ("hook") || s.startsWith ("drop") || s.startsWith ("climax") || s.contains ("montuno")
            || s.startsWith ("jaleo") || s.startsWith ("mambo") || s.startsWith ("mona") || s.contains ("estribillo") || s.startsWith ("perreo"))
            return vCoro;
        if (s.startsWith ("puente") || s.startsWith ("break") || s.startsWith ("build") || s.startsWith ("interludio") || s.startsWith ("desarrollo")
            || s == "b" || s.startsWith ("dub"))
            return vBreak;
        return vBase;
    }
}

GenreApplyResult applyGenreStyle (SequencerEngine& eng, const GenreStyle& st, const GenreApplyOptions& o)
{
    GenreApplyResult res;
    auto& seqs = eng.edit();
    if ((int) seqs.size() + 4 > 99) { res.error = "No caben mas patrones (maximo 99)"; return res; }
    const int key = ((st.key + o.transpose) % 12 + 12) % 12;
    const double bpm = st.bpm;
    const int firstPad = jlimit (0, 3, o.bank) * 16;

    // ---- kit y papeles de bateria
    std::vector<std::pair<int, String>> drumRows;   // pad, pasos
    std::vector<String> drumRoles;
    if (o.drums && st.kit.isNotEmpty() && loadKit (eng, st.kit, firstPad))
        for (auto& [role, steps] : st.drums)
        {
            const int pad = findPad (eng, role, firstPad);
            if (pad < 0) continue;
            drumRows.push_back ({ pad, steps });
            drumRoles.push_back (role);
        }
    const int crashPad = o.drums && st.kit.isNotEmpty() ? findPad (eng, "crash", firstPad) : -1;

    // ---- instrumentos
    struct Made { int channel; const GenrePart* part; };
    std::vector<Made> made;
    if (o.instruments)
        for (auto& p : st.parts)
        {
            if (eng.getNumInstruments() >= SequencerEngine::maxChannels) break;
            String presetName;
            auto inst = makeInstrument (p.instrument, presetName);
            if (inst == nullptr) continue;
            const int ch = eng.addInstrument (std::move (inst));
            if (ch < 0) continue;
            eng.channelVolume[(size_t) ch] = jlimit (0.0f, 2.0f, p.volume);
            eng.channelPan[(size_t) ch] = jlimit (-1.0f, 1.0f, p.pan);
            made.push_back ({ ch, &p });
            res.channels.push_back (ch);
            if (p.fx.isNotEmpty()) res.fx.push_back ({ ch, resolveFx (p.fx, bpm) });
        }
    if (st.drumFx.isNotEmpty() && ! drumRows.empty()) res.fx.push_back ({ 0, resolveFx (st.drumFx, bpm) });
    if (st.masterFx.isNotEmpty()) res.fx.push_back ({ 64, resolveFx (st.masterFx, bpm) });

    // ---- duracion del patron: el mayor de acordes / bateria / partes (en compases)
    int chordBars = 1;
    const auto chords = chordTimeline (st.chords, key, chordBars);
    int bars = chordBars;
    for (auto& r : drumRows) bars = jmax (bars, (r.second.length() + 15) / 16);
    for (auto& m : made) bars = jmax (bars, (m.part->pattern.length() + 15) / 16);
    bars = jlimit (1, 16, bars);
    const int total = bars * 16;
    const int stepTicks = PPQ / 4;
    const int swingTicks = roundToInt ((jlimit (50, 75, st.swing) - 50) / 50.0 * stepTicks);
    auto tickOf = [&] (int s) { return (int64) s * stepTicks + ((s & 1) ? swingTicks : 0); };
    auto chordAt = [&] (int s) { return chords[(size_t) (s % (int) chords.size())]; };

    // ---- un patron por variacion
    const String vNames[] = { "Verso", "Intro", "Coro", "Puente" };
    int vSeq[4] = { -1, -1, -1, -1 };
    for (int v = 0; v < 4; ++v)
    {
        Sequence sq;
        sq.bars = bars;
        sq.beatsPerBar = 4;
        sq.bpm = o.setTempo ? bpm : eng.getTempo();   // al elegir el patron el motor toma su tempo
        sq.name = (st.name.substring (0, 16) + " " + vNames[v]).trim();
        seqs.push_back (sq);
        vSeq[v] = (int) seqs.size() - 1;
        res.sequences.push_back (vSeq[v]);
    }
    eng.ensureTracks();

    for (int v = 0; v < 4; ++v)
    {
        auto& sq = seqs[(size_t) vSeq[v]];
        auto put = [&] (int ch, int64 tick, int len, int note, int vel) {
            if (! isPositiveAndBelow (ch, (int) sq.tracks.size()) || tick >= sq.lengthTicks()) return;
            Note n;
            n.tick = tick;
            n.length = jmax (6, len);
            n.note = jlimit (0, 127, note);
            n.velocity = jlimit (1, 127, vel);
            n.id = eng.nextNoteId();
            sq.tracks[(size_t) ch].notes.push_back (n);
        };
        // bateria
        for (size_t r = 0; r < drumRows.size(); ++r)
        {
            const auto& role = drumRoles[r];
            const bool light = isLightRole (role);
            if ((v == vIntro || v == vBreak) && ! light) continue;
            const auto& steps = drumRows[r].second;
            if (steps.isEmpty()) continue;
            for (int s = 0; s < total; ++s)
            {
                const auto c = steps[s % steps.length()];
                if (c == '.' || c == '-' || c == ' ') continue;
                int vel = velocityFor (c);
                if (v == vBreak) vel = vel * 3 / 4;
                put (0, tickOf (s), stepTicks, PadSampler::baseNote + drumRows[r].first, vel);
            }
        }
        if (v == vCoro && crashPad >= 0) put (0, 0, stepTicks, PadSampler::baseNote + crashPad, 110);
        // instrumentos
        for (auto& m : made)
        {
            const auto& p = *m.part;
            if (! p.sections.containsChar (variantLetter[v])) continue;
            const auto& pat = p.pattern;
            if (pat.isEmpty()) continue;
            int arp = 0;
            for (int s = 0; s < total; ++s)
            {
                const auto c = pat[s % pat.length()];
                if (c == '.' || c == '-' || c == ' ') continue;
                int e = s + 1;
                while (e < total && pat[e % pat.length()] == '-') ++e;
                const int len = (int) (tickOf (e) - tickOf (s)) - 3;
                const auto ch = chordAt (s);
                const int vel = velocityFor (c);
                const auto lc = CharacterFunctions::toLowerCase (c);
                const int br = bassRoot (ch, p.octave);
                auto third = [&] { return ch.iv.size() > 1 ? ch.iv[1] : 4; };
                auto fifth = [&] { return ch.iv.size() > 2 ? ch.iv[2] : 7; };
                switch (lc)
                {
                    // bajo / notas sueltas (relativas a la fundamental del acorde)
                    case 'x': if (p.name.startsWithIgnoreCase ("bajo") || p.name.startsWithIgnoreCase ("808")) put (m.channel, tickOf (s), len, br, vel);
                              else for (int n : voiceChord (ch, p.octave)) put (m.channel, tickOf (s), len, n, vel - 8);
                              break;
                    case '1': put (m.channel, tickOf (s), len, br, vel); break;
                    case '2': put (m.channel, tickOf (s), len, br + 2, vel); break;
                    case '3': put (m.channel, tickOf (s), len, br + third(), vel); break;
                    case '4': put (m.channel, tickOf (s), len, br + 5, vel); break;
                    case '5': put (m.channel, tickOf (s), len, br + fifth(), vel); break;
                    case '6': put (m.channel, tickOf (s), len, br + 9, vel); break;
                    case '7': put (m.channel, tickOf (s), len, br + 10, vel); break;
                    case '8': put (m.channel, tickOf (s), len, br + 12, vel); break;
                    case 'l': put (m.channel, tickOf (s), len, br - 12, vel); break;   // fundamental una octava abajo
                    case '<': { const auto nx = chordAt ((s / 16 + 1) * 16); put (m.channel, tickOf (s), len, bassRoot (nx, p.octave) - 1, vel); break; }
                    case '>': { const auto nx = chordAt ((s / 16 + 1) * 16); put (m.channel, tickOf (s), len, bassRoot (nx, p.octave) + 2, vel); break; }
                    // acordes
                    case 'c': for (int n : voiceChord (ch, p.octave)) put (m.channel, tickOf (s), len, n, vel - 8); break;
                    case 'h': for (int n : voiceChord (ch, p.octave + 1)) put (m.channel, tickOf (s), len, n, vel - 10); break;
                    case 'w': { // acorde con la fundamental abajo (piano a dos manos)
                        put (m.channel, tickOf (s), len, br + 24, vel - 4);
                        for (int n : voiceChord (ch, p.octave)) put (m.channel, tickOf (s), len, n, vel - 8);
                        break; }
                    case 'r': { // acorde de quinta (power chord) de guitarra
                        const int r0 = 40 + ((ch.root - 4 + 12) % 12) + p.octave * 12;
                        put (m.channel, tickOf (s), len, r0, vel); put (m.channel, tickOf (s), len, r0 + 7, vel); put (m.channel, tickOf (s), len, r0 + 12, vel - 6);
                        break; }
                    case 'm': { // nota de la melodia de montuno: octavas alternando fundamental / tercera / quinta
                        const int deg[] = { 0, third(), fifth(), third() };
                        const int b = voiceChord (ch, p.octave).front();
                        const int n = b - ((b - ch.root) % 12 + 12) % 12 + deg[arp++ % 4];
                        put (m.channel, tickOf (s), len, n + 12, vel); put (m.channel, tickOf (s), len, n, vel - 10);
                        break; }
                    case 'a': case 'd': { // arpegio ascendente / descendente
                        auto vc = voiceChord (ch, p.octave);
                        vc.push_back (vc.front() + 12);
                        const int i = arp++ % (int) vc.size();
                        put (m.channel, tickOf (s), len, lc == 'a' ? vc[(size_t) i] : vc[vc.size() - 1 - (size_t) i], vel);
                        break; }
                    // percusion (instrumento de percusion: cada nota es un golpe distinto)
                    case 'p': put (m.channel, tickOf (s), len, 60, vel); break;
                    case 'q': put (m.channel, tickOf (s), len, 62, vel); break;
                    case 'u': put (m.channel, tickOf (s), len, 64, vel); break;
                    case 'v': put (m.channel, tickOf (s), len, 65, vel); break;
                    case 't': { // tercera y quinta arriba (segunda voz de metales / coros)
                        auto vc = voiceChord (ch, p.octave + 1);
                        for (size_t i = 1; i < vc.size(); ++i) put (m.channel, tickOf (s), len, vc[i], vel - 6);
                        break; }
                    default: break;
                }
            }
        }
        for (auto& t : sq.tracks) t.sort();
    }

    if (o.setTempo) eng.setTempo (bpm);
    eng.setCurrentSequence (vSeq[vBase]);

    // ---- arreglo en la Playlist con la estructura del genero
    if (o.song)
    {
        StructurePreset sp;
        for (auto& f : allStructures()) if (f.name == st.structure) sp = f;
        if (sp.parts.empty()) sp = { st.name, { { "Intro", 4 }, { "Verso 1", 8 }, { "Coro", 8 }, { "Verso 2", 8 }, { "Coro", 8 }, { "Puente", 4 }, { "Coro", 8 }, { "Outro", 4 } } };
        auto& song = eng.editSong();
        int startBar = 0;
        if (o.replaceSong)
        {
            song.clips.clear();
            song.sections.clear();
        }
        else startBar = song.lengthBars();
        int bar = startBar;
        for (auto& [secName, secBars] : sp.parts)
        {
            const int b = jmax (1, secBars);
            song.sections.push_back ({ secName, bar, b });
            PlaylistClip c;
            c.sequence = vSeq[variantForSection (secName)];
            c.track = 0;
            c.start = bar * ticksPerBar4_4;
            c.length = b * ticksPerBar4_4;
            c.id = eng.nextClipId();
            song.clips.push_back (c);
            bar += b;
        }
        song.structure = sp.name;
        song.showSections = true;
        if (isPositiveAndBelow (0, (int) song.trackNames.size())) song.trackNames[0] = st.name;
        res.songBars = bar - startBar;
    }
    eng.commit();
    res.ok = true;
    return res;
}
}
