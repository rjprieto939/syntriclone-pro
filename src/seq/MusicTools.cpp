#include "seq/MusicTools.h"

namespace syntri::seq
{
using namespace juce;

const std::vector<Scale>& scales()
{
    static const std::vector<Scale> s {
        { "Cromatica", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
        { "Mayor", { 0, 2, 4, 5, 7, 9, 11 } },
        { "Menor natural", { 0, 2, 3, 5, 7, 8, 10 } },
        { "Menor armonica", { 0, 2, 3, 5, 7, 8, 11 } },
        { "Menor melodica", { 0, 2, 3, 5, 7, 9, 11 } },
        { "Pentatonica mayor", { 0, 2, 4, 7, 9 } },
        { "Pentatonica menor", { 0, 3, 5, 7, 10 } },
        { "Blues", { 0, 3, 5, 6, 7, 10 } },
        { "Dorica", { 0, 2, 3, 5, 7, 9, 10 } },
        { "Frigia", { 0, 1, 3, 5, 7, 8, 10 } },
        { "Lidia", { 0, 2, 4, 6, 7, 9, 11 } },
        { "Mixolidia", { 0, 2, 4, 5, 7, 9, 10 } },
        { "Locria", { 0, 1, 3, 5, 6, 8, 10 } },
        { "Frigia dominante (flamenco)", { 0, 1, 4, 5, 7, 8, 10 } },
        { "Hungara menor", { 0, 2, 3, 6, 7, 8, 11 } },
        { "Tonos enteros", { 0, 2, 4, 6, 8, 10 } },
        { "Japonesa (In Sen)", { 0, 1, 5, 7, 10 } },
        { "Arabe (doble armonica)", { 0, 1, 4, 5, 7, 8, 11 } },
    };
    return s;
}

StringArray noteNames() { return { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" }; }

bool inScale (int note, int root, int scaleIndex)
{
    const auto& st = scales()[(size_t) jlimit (0, (int) scales().size() - 1, scaleIndex)].steps;
    const int pc = ((note - root) % 12 + 12) % 12;
    return std::find (st.begin(), st.end(), pc) != st.end();
}

int snapToScale (int note, int root, int scaleIndex)
{
    for (int d = 0; d < 12; ++d)
    {
        if (inScale (note - d, root, scaleIndex)) return jlimit (0, 127, note - d);
        if (inScale (note + d, root, scaleIndex)) return jlimit (0, 127, note + d);
    }
    return note;
}

// ============================================================================
StringArray arpModeNames() { return { "Arriba", "Abajo", "Arriba-abajo", "Abajo-arriba", "Aleatorio", "Como se toco", "Acorde" }; }

std::vector<int> arpStep (const std::vector<int>& held, ArpMode mode, int octaves, int step, Random& rng)
{
    if (held.empty())
        return {};
    std::vector<int> sorted (held);
    std::sort (sorted.begin(), sorted.end());
    std::vector<int> seqv;
    octaves = jlimit (1, 4, octaves);
    const auto& base = mode == ArpMode::asPlayed ? held : sorted;
    for (int o = 0; o < octaves; ++o)
        for (int n : base)
            seqv.push_back (n + 12 * o);
    if (mode == ArpMode::chord)
    {
        std::vector<int> c;
        for (int n : sorted) c.push_back (n + 12 * (step % octaves));
        return c;
    }
    const int len = (int) seqv.size();
    switch (mode)
    {
        case ArpMode::down:   return { seqv[(size_t) (len - 1 - step % len)] };
        case ArpMode::upDown:
        case ArpMode::downUp:
        {
            const int cyc = jmax (1, 2 * len - 2);
            int i = step % cyc;
            if (i >= len) i = cyc - i;
            if (mode == ArpMode::downUp) i = len - 1 - i;
            return { seqv[(size_t) jlimit (0, len - 1, i)] };
        }
        case ArpMode::random: return { seqv[(size_t) rng.nextInt (len)] };
        default:              return { seqv[(size_t) (step % len)] };
    }
}

// ============================================================================
StringArray melodyStyles()
{
    return { "Melodia pop (frases)", "Arpegio de acordes", "Bajo con octavas", "Bajo de house (contratiempo)", "Bajo 808 de trap",
             "Riff de reggaeton (dembow)", "Lo-fi / jazz (corcheas swing)", "Lead de trance (semicorcheas)", "Acordes (progresion)" };
}

namespace
{
    int degreeToNote (int degree, const MelodyParams& p)
    {
        const auto& st = scales()[(size_t) jlimit (0, (int) scales().size() - 1, p.scale)].steps;
        const int n = (int) st.size();
        const int oct = (int) std::floor ((double) degree / n);
        const int idx = ((degree % n) + n) % n;
        return jlimit (0, 127, 12 * (p.octave + 1) + p.root + st[(size_t) idx] + 12 * oct);
    }

    Note mk (int64 tick, int len, int note, int vel) { Note n; n.tick = tick; n.length = len; n.note = note; n.velocity = vel; return n; }
}

std::vector<Note> generateMelody (const MelodyParams& p, int bpb)
{
    std::vector<Note> out;
    Random rng (p.seed * 7919 + p.style * 31);
    const int bar = PPQ * bpb;
    const int total = bar * jmax (1, p.bars);
    const int span = 2 + (int) (p.range * 10.0f);
    // progresion I - V - vi - IV en grados (0-index en la escala)
    const int prog[] = { 0, 4, 5, 3 };

    switch (p.style)
    {
        case 0: // melodia pop: pasos cortos con frases de 2 compases y nota final larga
        {
            int deg = 2;
            for (int t = 0; t < total;)
            {
                const bool phraseEnd = (t % (bar * 2)) >= bar * 2 - PPQ;
                const int len = phraseEnd ? PPQ : (rng.nextFloat() < 0.5f ? 48 : (rng.nextFloat() < 0.5f ? 24 : 96));
                if (rng.nextFloat() < 0.35f + p.density * 0.6f || t % bar == 0)
                {
                    deg += rng.nextInt (5) - 2;
                    deg = jlimit (-span / 2, span, deg);
                    out.push_back (mk (t, len - 4, degreeToNote (deg, p), 80 + rng.nextInt (40)));
                }
                t += len;
            }
            break;
        }
        case 1: // arpegio de acordes
        case 8: // acordes en bloque
            for (int b = 0; b < p.bars; ++b)
            {
                const int r = prog[b % 4];
                const int chord[] = { r, r + 2, r + 4, r + 7 };
                if (p.style == 8)
                    for (int k = 0; k < 3; ++k)
                        out.push_back (mk ((int64) b * bar, bar - 8, degreeToNote (chord[k], p), 90));
                else
                {
                    const int stepT = p.density > 0.6f ? 24 : 48;
                    int i = 0;
                    for (int t = 0; t < bar; t += stepT, ++i)
                        out.push_back (mk ((int64) b * bar + t, stepT - 4, degreeToNote (chord[i % 4], p), 85 + (i % 4 == 0 ? 20 : 0)));
                }
            }
            break;
        case 2: // bajo con octavas
            for (int b = 0; b < p.bars; ++b)
                for (int t = 0; t < bar; t += 48)
                {
                    const int r = prog[b % 4];
                    const int n = degreeToNote (r, p) - 12 + ((t / 48) % 2 == 1 ? 12 : 0);
                    if (rng.nextFloat() < 0.5f + p.density * 0.5f || t == 0)
                        out.push_back (mk ((int64) b * bar + t, 40, n, 100));
                }
            break;
        case 3: // bajo de house: contratiempos
            for (int b = 0; b < p.bars; ++b)
                for (int beat = 0; beat < bpb; ++beat)
                    out.push_back (mk ((int64) b * bar + beat * PPQ + 48, 36, degreeToNote (prog[b % 4], p) - 12, 105));
            break;
        case 4: // bajo 808 de trap: notas largas con deslizamientos rapidos
            for (int b = 0; b < p.bars; ++b)
            {
                const int r = degreeToNote (prog[b % 4], p) - 24;
                out.push_back (mk ((int64) b * bar, 144, r, 120));
                out.push_back (mk ((int64) b * bar + 168, 48, r, 100));
                if (rng.nextFloat() < p.density)
                    out.push_back (mk ((int64) b * bar + 264, 96, r + 12, 110));
            }
            break;
        case 5: // reggaeton: ritmo 3-3-2 (dembow) sobre la tonica
            for (int b = 0; b < p.bars; ++b)
                for (int t : { 0, 72, 96, 168, 192, 264, 288, 360 })
                    if (t < bar)
                        out.push_back (mk ((int64) b * bar + t, 20, degreeToNote (prog[b % 4] + (t % 96 == 72 ? 2 : 0), p), t % 96 == 0 ? 110 : 90));
            break;
        case 6: // lo-fi: corcheas con swing y notas de color
            for (int t = 0; t < total; t += 48)
                if (rng.nextFloat() < 0.3f + p.density * 0.5f)
                {
                    const int sw = (t / 48) % 2 == 1 ? 12 : 0;
                    out.push_back (mk (t + sw, 40, degreeToNote (rng.nextInt (span) + ((t / bar) % 2 ? 2 : 0), p), 60 + rng.nextInt (40)));
                }
            break;
        default: // lead de trance: semicorcheas
            for (int t = 0; t < total; t += 24)
            {
                const int b = t / bar;
                const int pattern[] = { 0, 2, 4, 7, 4, 2, 0, 4 };
                if (rng.nextFloat() < 0.6f + p.density * 0.4f)
                    out.push_back (mk (t, 20, degreeToNote (prog[b % 4] + pattern[(t / 24) % 8], p) + 12, 100));
            }
            break;
    }
    return out;
}

// ============================================================================
// Biblioteca de patrones (bateria: notas del sampler de pads, A01 = 36)
// A01 bombo, A02 caja, A03 charles cerrado, A04 abierto, A05 palmada, A06 aro, A14 conga, A15 808
// ============================================================================
namespace
{
    std::vector<Note> drumGrid (int bars, std::initializer_list<std::pair<int, const char*>> rows, int vel = 110)
    {
        std::vector<Note> out;
        for (int b = 0; b < bars; ++b)
            for (auto& [pad, pattern] : rows)
            {
                const String s (pattern);
                for (int i = 0; i < s.length(); ++i)
                    if (s[i] == 'x' || s[i] == 'X' || s[i] == 'o')
                        out.push_back (mk ((int64) b * 384 + i * 24, 12, 36 + pad, s[i] == 'X' ? 127 : s[i] == 'o' ? 70 : vel));
            }
        return out;
    }
}

const std::vector<PatternPreset>& patternLibrary()
{
    static const std::vector<PatternPreset> lib {
        { "Bateria: Boom bap (90 BPM)", true, [] (int bars) { return drumGrid (bars, {
              { 0, "X.........x.x..." }, { 1, "....X.......X..." }, { 2, "x.x.x.x.x.x.x.xo" } }); } },
        { "Bateria: Reggaeton / dembow", true, [] (int bars) { return drumGrid (bars, {
              { 0, "X...X...X...X..." }, { 1, "...x..x....x..x." }, { 2, "x.x.x.x.x.x.x.x." }, { 5, "...x..x....x..x." } }); } },
        { "Bateria: Trap (hats en semicorcheas)", true, [] (int bars) { return drumGrid (bars, {
              { 0, "X.........X....." }, { 1, "........X......." }, { 2, "xxxxxxxxxxoxxxxx" }, { 14, "X.........X....." } }); } },
        { "Bateria: House 4x4", true, [] (int bars) { return drumGrid (bars, {
              { 0, "X...X...X...X..." }, { 4, "....x.......x..." }, { 3, "..x...x...x...x." }, { 2, "x.x.x.x.x.x.x.x." } }); } },
        { "Bateria: Funk (break)", true, [] (int bars) { return drumGrid (bars, {
              { 0, "X.x.......x..x.." }, { 1, "....X..o.o..X..o" }, { 2, "x.x.x.x.x.x.x.x." } }); } },
        { "Bateria: Rock basico", true, [] (int bars) { return drumGrid (bars, {
              { 0, "X.......X.X....." }, { 1, "....X.......X..." }, { 2, "x.x.x.x.x.x.x.x." } }); } },
        { "Bateria: Salsa (clave 3-2 + conga)", true, [] (int bars) { return drumGrid (bars, {
              { 5, "x..x..x...x.x..." }, { 13, "..x.x..x..x.x..x" }, { 2, "x...x...x...x..." } }); } },
        { "Bateria: Bomba / plena (aprox.)", true, [] (int bars) { return drumGrid (bars, {
              { 0, "X.....X.X.....X." }, { 13, "..x.x..x..x.x..x" }, { 5, "x...x...x...x..." } }); } },
        { "Progresion I-V-vi-IV (acordes)", false, [] (int bars) { MelodyParams p; p.style = 8; p.bars = bars; return generateMelody (p); } },
        { "Progresion ii-V-I jazz", false, [] (int bars) {
              std::vector<Note> o; MelodyParams p; p.scale = 1;
              const int degs[] = { 1, 4, 0, 0 };
              for (int b = 0; b < bars; ++b)
                  for (int k : { 0, 2, 4, 6 })
                  {
                      const auto& st = scales()[1].steps;
                      const int d = degs[b % 4] + k;
                      o.push_back (mk ((int64) b * 384, 376, 60 + st[(size_t) (d % 7)] + 12 * (d / 7), 85));
                  }
              return o; } },
        { "Bajo: house en contratiempo", false, [] (int bars) { MelodyParams p; p.style = 3; p.bars = bars; p.octave = 3; return generateMelody (p); } },
        { "Bajo: 808 trap", false, [] (int bars) { MelodyParams p; p.style = 4; p.bars = bars; p.octave = 3; p.scale = 2; return generateMelody (p); } },
        { "Arpegio menor (16avos)", false, [] (int bars) { MelodyParams p; p.style = 1; p.bars = bars; p.scale = 2; p.density = 0.9f; return generateMelody (p); } },
    };
    return lib;
}
}
