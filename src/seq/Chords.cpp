#include "seq/Chords.h"

namespace syntri::seq
{
using namespace juce;

const std::vector<ChordQuality>& chordQualities()
{
    static const std::vector<ChordQuality> q {
        { "Mayor", "", { 0, 4, 7 } },
        { "Menor", "m", { 0, 3, 7 } },
        { "Disminuido", "dim", { 0, 3, 6 } },
        { "Aumentado", "aug", { 0, 4, 8 } },
        { "Sus2", "sus2", { 0, 2, 7 } },
        { "Sus4", "sus4", { 0, 5, 7 } },
        { "Septima mayor", "maj7", { 0, 4, 7, 11 } },
        { "Menor septima", "m7", { 0, 3, 7, 10 } },
        { "Septima (dominante)", "7", { 0, 4, 7, 10 } },
        { "Semidisminuido", "m7b5", { 0, 3, 6, 10 } },
        { "Disminuido septima", "dim7", { 0, 3, 6, 9 } },
        { "Menor/septima mayor", "m(maj7)", { 0, 3, 7, 11 } },
        { "Sexta", "6", { 0, 4, 7, 9 } },
        { "Menor sexta", "m6", { 0, 3, 7, 9 } },
        { "Add9", "add9", { 0, 2, 4, 7 } },
        { "Novena mayor", "maj9", { 0, 2, 4, 7, 11 } },
        { "Menor novena", "m9", { 0, 2, 3, 7, 10 } },
        { "Novena", "9", { 0, 2, 4, 7, 10 } },
        { "Septima sus4", "7sus4", { 0, 5, 7, 10 } },
        { "Quinta (power)", "5", { 0, 7 } },
    };
    return q;
}

String ChordInfo::name() const
{
    if (! valid())
        return {};
    const auto names = noteNames();
    String s = names[root] + chordQualities()[(size_t) quality].suffix;
    if (bass >= 0 && bass != root)
        s << "/" << names[bass];
    return s;
}

namespace
{
    inline int pc (int n) { return ((n % 12) + 12) % 12; }

    // Coste de interpretar 'notes' como el acorde (root, quality):
    // notas fuera del acorde (por distancia) + tonos del acorde ausentes.
    float chordCost (const std::vector<int>& notes, int root, const std::vector<int>& iv)
    {
        bool present[12] {};
        float cost = 0.0f;
        for (int n : notes)
        {
            int best = 12;
            for (int i : iv)
            {
                const int d = std::abs (pc (n - root - i));
                best = jmin (best, jmin (d, 12 - d));
            }
            if (best == 0)
                present[pc (n - root)] = true;
            cost += (float) best * 1.5f;
        }
        int distinct = 0;
        {
            bool seen[12] {};
            for (int n : notes) if (! seen[pc (n)]) { seen[pc (n)] = true; ++distinct; }
        }
        // Cada tono que falta cuesta (menos si hay pocas notas: con 2 notas falta siempre algo)
        for (size_t k = 0; k < iv.size(); ++k)
            if (! present[pc (iv[k])])
                cost += (k == 0 ? 1.2f : (iv[k] == 7 ? 0.5f : 0.9f)) * (distinct >= (int) iv.size() ? 1.0f : 0.6f);
        // Preferir acordes sencillos (triadas) en igualdad de condiciones
        cost += 0.05f * (float) iv.size();
        return cost;
    }

    /** Mueve cada nota al tono mas cercano del acorde y procura que esten todos los tonos. */
    std::vector<int> voiceTo (const std::vector<int>& notes, int root, const std::vector<int>& iv)
    {
        std::vector<int> out;
        for (int n : notes)
        {
            int best = n, bestD = 99;
            for (int d = 0; d <= 6; ++d)
            {
                for (int cand : { n - d, n + d })
                    for (int i : iv)
                        if (pc (cand - root) == pc (i) && d < bestD)
                        {
                            bestD = d;
                            best = cand;
                        }
                if (bestD < 99) break;
            }
            out.push_back (jlimit (0, 127, best));
        }
        // Tonos ausentes: reutiliza notas duplicadas (misma clase de altura) para completarlos
        auto has = [&] (int tone) { for (int n : out) if (pc (n - root) == pc (tone)) return true; return false; };
        for (int tone : iv)
        {
            if (has (tone))
                continue;
            int dupIdx = -1;
            for (size_t a = 0; a < out.size() && dupIdx < 0; ++a)
                for (size_t b = 0; b < out.size(); ++b)
                    if (a != b && pc (out[a]) == pc (out[b]) && out[a] >= out[b])
                    {
                        // no tocar el bajo
                        const int lowest = *std::min_element (out.begin(), out.end());
                        if (out[a] != lowest || std::count (out.begin(), out.end(), lowest) > 1) { dupIdx = (int) a; break; }
                    }
            if (dupIdx < 0)
                break;
            int n = out[(size_t) dupIdx], best = n, bestD = 99;
            for (int d = -6; d <= 6; ++d)
                if (pc (n + d - root) == pc (tone) && std::abs (d) < bestD) { bestD = std::abs (d); best = n + d; }
            out[(size_t) dupIdx] = jlimit (0, 127, best);
        }
        // Elimina unisonos exactos (misma nota repetida)
        std::vector<int> uniq;
        for (int n : out) if (std::find (uniq.begin(), uniq.end(), n) == uniq.end()) uniq.push_back (n);
        return uniq;
    }

    std::vector<int> scaleFor7 (int scaleIndex)
    {
        const auto& sc = scales()[(size_t) jlimit (0, (int) scales().size() - 1, scaleIndex)].steps;
        if (sc.size() == 7)
            return sc;
        // Escalas no heptatonicas: armonizar con la mayor o la menor segun su tercera
        const bool major = std::find (sc.begin(), sc.end(), 4) != sc.end();
        return major ? std::vector<int> { 0, 2, 4, 5, 7, 9, 11 } : std::vector<int> { 0, 2, 3, 5, 7, 8, 10 };
    }

    int qualityFromPcs (const std::vector<int>& rel)
    {
        const auto& q = chordQualities();
        for (size_t i = 0; i < q.size(); ++i)
            if (q[i].intervals == rel)
                return (int) i;
        return -1;
    }
}

ChordInfo detectChord (const std::vector<int>& notes)
{
    ChordInfo best;
    if (notes.size() < 2)
        return best;
    best.cost = 1.0e9f;
    const int lowest = *std::min_element (notes.begin(), notes.end());
    const auto& q = chordQualities();
    for (int r = 0; r < 12; ++r)
        for (size_t k = 0; k < q.size(); ++k)
        {
            float c = chordCost (notes, r, q[k].intervals);
            if (r == pc (lowest)) c -= 0.3f; // la tonica en el bajo es lo mas habitual
            if (c < best.cost)
            {
                best.cost = c;
                best.root = r;
                best.quality = (int) k;
            }
        }
    best.bass = pc (lowest);
    return best;
}

StringArray chordFixNames()
{
    return { "Al acorde de la escala mas cercano (triadas)", "Al acorde de la escala mas cercano (septimas)",
             "Al acorde mas cercano (cualquier tonalidad)", "Limpiar notas falsas del acorde detectado" };
}

std::vector<int> correctChord (const std::vector<int>& notes, ChordFix mode, int keyRoot, int scaleIndex, ChordInfo* chosen)
{
    if (notes.empty())
        return notes;
    int root = 0;
    std::vector<int> iv;
    ChordInfo info;
    const int lowest = *std::min_element (notes.begin(), notes.end());
    if (mode == ChordFix::diatonicTriads || mode == ChordFix::diatonicSevenths)
    {
        const auto sc = scaleFor7 (scaleIndex);
        float bestCost = 1.0e9f;
        for (int deg = 0; deg < 7; ++deg)
        {
            const auto ch = diatonicChord (deg, keyRoot, scaleIndex, mode == ChordFix::diatonicSevenths ? 1 : 0, 4);
            std::vector<int> rel;
            for (int n : ch) rel.push_back (pc (n - ch[0]));
            float c = chordCost (notes, pc (ch[0]), rel);
            if (pc (ch[0]) == pc (lowest)) c -= 0.3f;
            if (c < bestCost)
            {
                bestCost = c;
                root = pc (ch[0]);
                iv = rel;
            }
        }
        info.root = root;
        info.quality = jmax (0, qualityFromPcs (iv));
        info.cost = bestCost;
    }
    else
    {
        info = detectChord (notes);
        if (! info.valid())
            return notes;
        root = info.root;
        iv = chordQualities()[(size_t) info.quality].intervals;
    }
    auto out = voiceTo (notes, root, iv);
    info.bass = pc (*std::min_element (out.begin(), out.end()));
    if (chosen != nullptr)
        *chosen = info;
    return out;
}

namespace
{
    template <typename Fn>
    void forEachGroup (std::vector<Note>& notes, int tol, Fn&& fn)
    {
        std::vector<size_t> order (notes.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::sort (order.begin(), order.end(), [&] (size_t a, size_t b) { return notes[a].tick < notes[b].tick; });
        size_t i = 0;
        while (i < order.size())
        {
            std::vector<size_t> grp { order[i] };
            const int64 t0 = notes[order[i]].tick;
            size_t j = i + 1;
            while (j < order.size() && notes[order[j]].tick - t0 <= tol)
                grp.push_back (order[j++]);
            fn (grp);
            i = j;
        }
    }
}

int correctChordsInTrack (std::vector<Note>& notes, ChordFix mode, int keyRoot, int scaleIndex, int tol,
                          const std::function<bool (const Note&)>& selected)
{
    int fixedChords = 0;
    forEachGroup (notes, tol, [&] (const std::vector<size_t>& grpAll) {
        std::vector<size_t> grp;
        for (auto k : grpAll)
            if (! selected || selected (notes[k]))
                grp.push_back (k);
        if (grp.empty())
            return;
        if (grp.size() == 1)
        {
            if (mode != ChordFix::nearestAny && mode != ChordFix::cleanDetected)
                notes[grp[0]].note = snapToScale (notes[grp[0]].note, keyRoot, scaleIndex);
            return;
        }
        std::vector<int> pitches;
        for (auto k : grp) pitches.push_back (notes[k].note);
        auto fixed = correctChord (pitches, mode, keyRoot, scaleIndex);
        // Asigna las alturas corregidas (ordenadas) a las notas del grupo ordenadas por altura
        std::vector<size_t> byPitch (grp);
        std::sort (byPitch.begin(), byPitch.end(), [&] (size_t a, size_t b) { return notes[a].note < notes[b].note; });
        std::sort (fixed.begin(), fixed.end());
        for (size_t k = 0; k < byPitch.size(); ++k)
            notes[byPitch[k]].note = k < fixed.size() ? fixed[k] : -1; // -1: unisono sobrante, se elimina
        ++fixedChords;
    });
    notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const Note& n) { return n.note < 0; }), notes.end());
    return fixedChords;
}

std::vector<std::pair<int64, ChordInfo>> chordsInTrack (const std::vector<Note>& notesIn, int tol)
{
    std::vector<std::pair<int64, ChordInfo>> out;
    auto notes = notesIn;
    forEachGroup (notes, tol, [&] (const std::vector<size_t>& grp) {
        if (grp.size() < 2) return;
        std::vector<int> p;
        for (auto k : grp) p.push_back (notes[k].note);
        auto c = detectChord (p);
        if (c.valid()) out.push_back ({ notes[grp[0]].tick, c });
    });
    return out;
}

// ============================================================================
// Generador
// ============================================================================
const std::vector<Progression>& progressions()
{
    // Grados 0-based de la escala (0 = I / i)
    static const std::vector<Progression> p {
        { "I - V - vi - IV (pop)", { 0, 4, 5, 3 }, false },
        { "vi - IV - I - V (pop emotivo)", { 5, 3, 0, 4 }, false },
        { "I - vi - IV - V (doo-wop)", { 0, 5, 3, 4 }, false },
        { "ii - V - I (jazz)", { 1, 4, 0, 0 }, false },
        { "I - vi - ii - V (turnaround)", { 0, 5, 1, 4 }, false },
        { "I - IV - V - IV (rock / salsa)", { 0, 3, 4, 3 }, false },
        { "Canon (I-V-vi-iii-IV-I-IV-V)", { 0, 4, 5, 2, 3, 0, 3, 4 }, false },
        { "Blues 12 compases (I-IV-V)", { 0, 0, 0, 0, 3, 3, 0, 0, 4, 3, 0, 4 }, false },
        { "i - VI - III - VII (reggaeton / trap)", { 0, 5, 2, 6 }, true },
        { "i - iv - v - i (menor clasico)", { 0, 3, 4, 0 }, true },
        { "i - VII - VI - V (cadencia andaluza)", { 0, 6, 5, 4 }, true },
        { "i - iv - VII - III (balada menor)", { 0, 3, 6, 2 }, true },
        { "i - VI - iv - v (bachata)", { 0, 5, 3, 4 }, true },
        { "i - iv (lo-fi / dembow simple)", { 0, 3, 0, 3 }, true },
        { "vi - V - IV - V (bolero / balada)", { 5, 4, 3, 4 }, false },
    };
    return p;
}

StringArray chordRhythmNames()
{
    return { "Sostenido (redonda)", "Blancas", "Negras", "Corcheas", "Sincopado pop (3-3-2)", "Dembow / reggaeton",
             "Charleston", "Off-beat (ska / house)", "Arpegio ascendente", "Montuno (salsa)" };
}

StringArray voicingNames() { return { "Cerrado", "Abierto", "Drop 2", "Amplio (2 octavas)" }; }

std::vector<int> diatonicChord (int degree, int keyRoot, int scaleIndex, int extension, int octave)
{
    const auto sc = scaleFor7 (scaleIndex);
    auto tone = [&] (int d) {
        const int oct = d / 7;
        return 12 * (octave + 1) + keyRoot + sc[(size_t) (d % 7)] + 12 * oct;
    };
    const int d = ((degree % 7) + 7) % 7;
    std::vector<int> ch;
    switch (extension)
    {
        case 1: ch = { tone (d), tone (d + 2), tone (d + 4), tone (d + 6) }; break;
        case 2: ch = { tone (d), tone (d + 2), tone (d + 4), tone (d + 6), tone (d + 8) }; break;
        case 3: ch = { tone (d), tone (d + 3), tone (d + 4) }; break;
        case 4: ch = { tone (d), tone (d + 4), tone (d) + 12 }; break;
        default: ch = { tone (d), tone (d + 2), tone (d + 4) }; break;
    }
    return ch;
}

std::vector<Note> generateChords (const ChordGenParams& p, int beatsPerBar)
{
    const auto& prog = progressions()[(size_t) jlimit (0, (int) progressions().size() - 1, p.progression)];
    // Si la progresion es menor y la escala elegida es mayor (o al reves), usa la escala adecuada
    int scaleIdx = p.scale;
    {
        const auto& st = scales()[(size_t) jlimit (0, (int) scales().size() - 1, p.scale)].steps;
        const bool isMinor = std::find (st.begin(), st.end(), 3) != st.end() && std::find (st.begin(), st.end(), 4) == st.end();
        if (prog.minorKey && ! isMinor) scaleIdx = 2;        // menor natural
        if (! prog.minorKey && isMinor) scaleIdx = 1;        // mayor
    }
    const int barTicks = PPQ * beatsPerBar;
    const int cpb = jlimit (1, 4, p.chordsPerBar);
    const int chordTicks = barTicks / cpb;
    const int total = jmax (1, p.bars) * cpb;
    std::vector<Note> out;
    std::vector<int> prev;
    for (int c = 0; c < total; ++c)
    {
        const int degree = prog.degrees[(size_t) (c % (int) prog.degrees.size())];
        auto ch = diatonicChord (degree, p.root, scaleIdx, p.extension, p.octave);
        // Conduccion de voces: elige la inversion mas cercana al acorde anterior
        if (p.voiceLeading && ! prev.empty() && p.extension != 4)
        {
            double prevC = 0; for (int n : prev) prevC += n; prevC /= prev.size();
            auto best = ch;
            double bestD = 1e9;
            auto cand = ch;
            for (int inv = 0; inv < (int) ch.size() * 2; ++inv)
            {
                double cc = 0; for (int n : cand) cc += n; cc /= cand.size();
                for (int shift : { -12, 0, 12 })
                {
                    const double dd = std::abs (cc + shift - prevC);
                    if (dd < bestD) { bestD = dd; best = cand; for (auto& n : best) n += shift; }
                }
                std::sort (cand.begin(), cand.end());
                cand.push_back (cand.front() + 12);
                cand.erase (cand.begin());
            }
            ch = best;
        }
        std::sort (ch.begin(), ch.end());
        prev = ch;
        // Disposicion
        auto voiced = ch;
        if (p.voicing == 1 && voiced.size() >= 3) voiced[1] += 12;
        else if (p.voicing == 2 && voiced.size() >= 4) voiced[voiced.size() - 2] -= 12;
        else if (p.voicing == 3) for (size_t k = 1; k < voiced.size(); k += 2) voiced[k] += 12;
        std::sort (voiced.begin(), voiced.end());
        if (p.addBass)
        {
            const int bassPc = pc (diatonicChord (degree, p.root, scaleIdx, 0, p.octave)[0]);
            int b = voiced.front() - 1;
            while (pc (b) != bassPc) --b;
            if (voiced.front() - b < 7) b -= 12;
            voiced.insert (voiced.begin(), jmax (0, b));
        }

        // Ritmo
        const int64 start = (int64) c * chordTicks;
        std::vector<std::pair<int, int>> hits; // (offset, length) en ticks
        const int q = PPQ, e8 = PPQ / 2, s16 = PPQ / 4;
        switch (p.rhythm)
        {
            case 1: for (int o = 0; o < chordTicks; o += 2 * q) hits.push_back ({ o, jmin (2 * q, chordTicks - o) - 4 }); break;
            case 2: for (int o = 0; o < chordTicks; o += q) hits.push_back ({ o, q - 8 }); break;
            case 3: for (int o = 0; o < chordTicks; o += e8) hits.push_back ({ o, e8 - 6 }); break;
            case 4: for (int o : { 0, 3 * e8, 6 * e8 }) if (o < chordTicks) hits.push_back ({ o, jmin (3 * e8, chordTicks - o) - 6 }); break;
            case 5: for (int bar = 0; bar < chordTicks; bar += 4 * q)
                        for (int o : { 0, 3 * s16, 2 * q, 2 * q + 3 * s16 })
                            if (bar + o < chordTicks) hits.push_back ({ bar + o, s16 * 2 - 4 });
                    break;
            case 6: for (int bar = 0; bar < chordTicks; bar += 4 * q)
                        for (int o : { 0, 3 * e8 })
                            if (bar + o < chordTicks) hits.push_back ({ bar + o, e8 });
                    break;
            case 7: for (int o = e8; o < chordTicks; o += q) hits.push_back ({ o, e8 - 6 }); break;
            case 8:
            {
                int k = 0;
                for (int o = 0; o < chordTicks; o += s16, ++k)
                {
                    Note n; n.tick = start + o; n.length = s16 - 2; n.velocity = p.velocity - (k % 4 == 0 ? 0 : 14);
                    n.note = voiced[(size_t) (k % (int) voiced.size())];
                    out.push_back (n);
                }
                continue;
            }
            case 9:
            {
                // Montuno: alterna bajo del acorde y acorde a contratiempo en corcheas
                int k = 0;
                for (int o = 0; o < chordTicks; o += e8, ++k)
                {
                    if (k % 2 == 0)
                    {
                        Note n; n.tick = start + o; n.length = e8 - 6; n.velocity = p.velocity; n.note = voiced.front();
                        out.push_back (n);
                    }
                    else
                        for (size_t v = 1; v < voiced.size(); ++v)
                        {
                            Note n; n.tick = start + o; n.length = e8 - 6; n.velocity = p.velocity - 10; n.note = voiced[v];
                            out.push_back (n);
                        }
                }
                continue;
            }
            default: hits.push_back ({ 0, chordTicks - 6 }); break;
        }
        for (auto& [o, len] : hits)
            for (int pitch : voiced)
            {
                Note n;
                n.tick = start + o;
                n.length = jmax (6, len);
                n.note = jlimit (0, 127, pitch);
                n.velocity = jlimit (1, 127, p.velocity - (o % q == 0 ? 0 : 10));
                out.push_back (n);
            }
    }
    return out;
}
}
