#include "seq/Groove.h"
#include <cmath>
#include <map>

namespace syntri::seq
{
using namespace juce;

float Groove::swingPercent() const
{
    // en una rejilla de semicorcheas/corcheas: pasos impares respecto al par (en % de la pareja)
    if (stepsPerBar % 2 != 0 || offset.empty()) return 50.0f;
    double sum = 0; int n = 0;
    for (int k = 1; k < numSteps(); k += 2) { sum += offset[(size_t) k] - offset[(size_t) k - 1]; ++n; }
    const double pair = 2.0 * gridTicks();
    return (float) (50.0 + 100.0 * (n > 0 ? sum / n : 0.0) / pair);
}

double applyGroove (const Groove& g, int64 tick, float amount, float velAmount, int& velocity)
{
    const int n = g.numSteps();
    if (n <= 0 || (int) g.offset.size() < n) return (double) tick;
    const double grid = g.gridTicks();
    const int64 k = (int64) std::floor ((double) tick / grid + 0.5);
    const double base = (double) k * grid;
    const double dev = (double) tick - base;   // lo que la nota se aparta de la rejilla (se conserva)
    const int slot = (int) (((k % n) + n) % n);
    double target = base + dev + g.offset[(size_t) slot];
    if (g.machinePPQ > 0)
    {
        const double q = (double) PPQ / g.machinePPQ;   // resolucion del secuenciador emulado, en ticks
        target = std::round (target / q) * q;
    }
    if (! g.velocity.empty() && velAmount > 0.0f)
        velocity = jlimit (1, 127, (int) std::lround (velocity * (1.0 + velAmount * amount * (g.velocity[(size_t) slot] - 1.0))));
    return (double) tick + amount * (target - (double) tick);
}

Groove swingGroove (const String& name, float percent, int stepsPerBar, int machinePPQ)
{
    Groove g;
    g.name = name;
    g.stepsPerBar = stepsPerBar;
    g.bars = 1;
    g.machinePPQ = machinePPQ;
    g.factory = true;
    const double pair = 2.0 * g.gridTicks();
    for (int k = 0; k < stepsPerBar; ++k)
    {
        g.offset.push_back ((k % 2 == 1) ? (float) (pair * percent / 100.0 - pair / 2.0) : 0.0f);
        g.velocity.push_back (1.0f);
    }
    return g;
}

std::vector<Groove> factoryGrooves()
{
    std::vector<Groove> v;
    auto add = [&v] (Groove g, const String& desc) { g.description = desc; v.push_back (std::move (g)); };
    for (float s : { 54.0f, 58.0f, 62.0f, 66.0f })
        add (swingGroove ("Swing 1/16 " + String ((int) s) + "%", s, 16, 0), "Swing clasico sobre semicorcheas (50 = recto).");
    for (float s : { 58.0f, 66.0f })
        add (swingGroove ("Swing 1/8 " + String ((int) s) + "%", s, 8, 0), "Swing sobre corcheas.");
    // Aproximaciones de secuenciadores clasicos: resolucion del reloj interno (PPQ) + swing en semicorcheas
    add (swingGroove ("SP-1200 recto (24 PPQ, aprox.)", 50.0f, 16, 24), "Rejilla de 24 pulsos por negra: las notas caen en pasos de 1/96 de compas.");
    add (swingGroove ("SP-1200 swing 58% (24 PPQ, aprox.)", 58.0f, 16, 24), "Swing de semicorcheas con la resolucion gruesa de 24 PPQ.");
    add (swingGroove ("SP-1200 swing 63% (24 PPQ, aprox.)", 63.0f, 16, 24), "Swing marcado con la resolucion gruesa de 24 PPQ.");
    for (float s : { 54.0f, 58.0f, 62.0f, 66.0f, 71.0f })
        add (swingGroove ("MPC 3000 swing " + String ((int) s) + "% (96 PPQ, aprox.)", s, 16, 96), "Timing Correct de semicorcheas con swing, resolucion de 96 PPQ.");
    add (swingGroove ("ASR-10 swing 56% (96 PPQ, aprox.)", 56.0f, 16, 96), "Cuantizacion de 96 PPQ con swing suave.");
    add (swingGroove ("ASR-10 recto (96 PPQ, aprox.)", 50.0f, 16, 96), "Cuantizacion recta de 96 PPQ.");
    add (swingGroove ("M1 recto (48 PPQ, aprox.)", 50.0f, 16, 48), "Resolucion de 48 pulsos por negra.");
    add (swingGroove ("M1 swing 58% (48 PPQ, aprox.)", 58.0f, 16, 48), "Swing de semicorcheas a 48 PPQ.");
    add (swingGroove ("Triton swing 55% (480 PPQ, aprox.)", 55.0f, 16, 480), "Resolucion fina (480 PPQ) con swing suave.");
    return v;
}

// ============================================================================
// Analisis de loops
// ============================================================================
std::vector<std::pair<double, float>> detectOnsets (const AudioBuffer<float>& b, double sr)
{
    std::vector<std::pair<double, float>> out;
    const int n = b.getNumSamples();
    if (n < 512) return out;
    // mezcla mono y banda alta (charles/aros se ven aunque suenen sobre el bombo)
    std::vector<float> mono ((size_t) n), high ((size_t) n);
    float lp = 0;
    const float aHp = (float) std::exp (-2.0 * MathConstants<double>::pi * 3000.0 / sr);
    for (int i = 0; i < n; ++i)
    {
        float s = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i);
        s /= (float) jmax (1, b.getNumChannels());
        mono[(size_t) i] = s;
        lp = aHp * lp + (1.0f - aHp) * s;
        high[(size_t) i] = s - lp;
    }
    const int hop = jmax (32, (int) (sr * 0.0015)), win = hop * 2;
    const int frames = (n - win) / hop + 1;
    std::vector<int> cands;
    for (int band = 0; band < 2; ++band)
    {
        const auto& x = band == 0 ? mono : high;
        std::vector<float> e ((size_t) frames);
        for (int f = 0; f < frames; ++f)
        {
            double s = 0;
            for (int i = 0; i < win; ++i) { const float v = x[(size_t) (f * hop + i)]; s += v * v; }
            e[(size_t) f] = (float) std::sqrt (s / win);
        }
        std::vector<float> odf ((size_t) frames, 0.0f);
        float mx = 0;
        for (int f = 1; f < frames; ++f)
        {
            float prev = 0;
            for (int j = jmax (0, f - 8); j < f; ++j) prev = jmax (prev, e[(size_t) j]);
            odf[(size_t) f] = jmax (0.0f, e[(size_t) f] - 1.4f * prev);
            mx = jmax (mx, odf[(size_t) f]);
        }
        if (mx <= 0) continue;
        const int minGap = (int) (0.045 * sr / hop);
        int last = -minGap * 2;
        for (int f = 1; f + 1 < frames; ++f)
            if (odf[(size_t) f] > 0.08f * mx && odf[(size_t) f] >= odf[(size_t) f - 1] && odf[(size_t) f] >= odf[(size_t) f + 1] && f - last >= minGap)
            {
                cands.push_back (f * hop);
                last = f;
            }
    }
    // el primer golpe de un loop suele estar en 0: su subida no se ve contra el silencio previo
    {
        float pk = 0;
        for (int i = 0; i < jmin (n, (int) (sr * 0.01)); ++i) pk = jmax (pk, std::abs (mono[(size_t) i]));
        if (pk > 0.05f) cands.push_back (0);
    }
    std::sort (cands.begin(), cands.end());
    // refinamiento a la muestra: primer cruce del 25 % del pico local
    float globalPk = 0;
    for (auto v : mono) globalPk = jmax (globalPk, std::abs (v));
    std::vector<std::pair<double, float>> raw;
    for (int c : cands)
    {
        const int s0 = jmax (0, c - win * 2), s1 = jmin (n, c + (int) (sr * 0.03));
        float pk = 0;
        for (int i = s0; i < s1; ++i) pk = jmax (pk, std::abs (mono[(size_t) i]));
        if (pk < 0.02f * globalPk) continue;
        int at = s0;
        for (int i = s0; i < s1; ++i)
            if (std::abs (mono[(size_t) i]) >= 0.25f * pk) { at = i; break; }
        raw.push_back ({ at / sr, pk });
    }
    // fusiona golpes a menos de 25 ms (bandas distintas detectan el mismo ataque)
    for (auto& r : raw)
    {
        if (! out.empty() && r.first - out.back().first < 0.025)
        {
            out.back().second = jmax (out.back().second, r.second);
            continue;
        }
        out.push_back (r);
    }
    return out;
}

GrooveAnalysis analyzeLoop (const AudioBuffer<float>& b, double sr, double bpmHint, int stepsPerBar)
{
    GrooveAnalysis a;
    const double len = b.getNumSamples() / sr;
    const auto ons = detectOnsets (b, sr);
    a.onsets = (int) ons.size();
    for (auto& o : ons) a.onsetTimes.push_back (o.first);
    if (ons.size() < 2 || len <= 0.2)
    {
        a.report = "No se encontraron suficientes golpes en el loop.";
        return a;
    }
    auto errorFor = [&] (double bpm, int spb) {
        const double gridSec = 240.0 / bpm / spb;
        double err = 0;
        for (auto& o : ons)
        {
            const double g = o.first / gridSec;
            err += std::abs (g - std::round (g)) * gridSec;
        }
        return err / ons.size();
    };
    // BPM: el loop dura un numero entero de compases de 4/4
    if (bpmHint > 0)
    {
        a.bpm = bpmHint;
        a.bars = jmax (1, (int) std::lround (len * bpmHint / 240.0));
    }
    else
    {
        double bestScore = 1e9;
        for (int bars : { 1, 2, 4, 8 })
        {
            const double bpm = bars * 240.0 / len;
            if (bpm < 60.0 || bpm > 200.0) continue;
            const double score = errorFor (bpm, 16) * 1000.0 + std::abs (bpm - 110.0) * 0.02; // ms (+ leve preferencia por tempos centrales)
            if (score < bestScore) { bestScore = score; a.bpm = bpm; a.bars = bars; }
        }
        if (a.bars == 0) { a.bars = jmax (1, (int) std::lround (len / 2.0)); a.bpm = a.bars * 240.0 / len; }
    }
    // Rejilla
    int spb = stepsPerBar;
    if (spb <= 0)
    {
        const double e8 = errorFor (a.bpm, 8), e16 = errorFor (a.bpm, 16), e12 = errorFor (a.bpm, 12), e24 = errorFor (a.bpm, 24);
        spb = e8 <= e16 + 0.002 ? 8 : 16;
        if (e12 < 0.6 * jmin (e8, e16)) spb = 12;
        if (e24 < 0.6 * jmin (e12, e16) && e24 < 0.6 * e12) spb = 24;
    }
    auto& g = a.groove;
    g.stepsPerBar = spb;
    g.bars = jmin (2, a.bars);
    const int N = g.numSteps();
    const double gridSec = 240.0 / a.bpm / spb;
    const double ticksPerSec = a.bpm / 60.0 * PPQ;
    std::vector<double> sumDev ((size_t) N, 0.0), sumW ((size_t) N, 0.0);
    std::vector<float> vel ((size_t) N, 0.0f);
    double absErr = 0;
    for (auto& o : ons)
    {
        const double gp = o.first / gridSec;
        const int64 k = (int64) std::llround (gp);
        const double devSec = (gp - (double) k) * gridSec;
        absErr += std::abs (devSec);
        const int slot = (int) (((k % N) + N) % N);
        const double w = jmax (0.05f, o.second);
        sumDev[(size_t) slot] += devSec * ticksPerSec * w;
        sumW[(size_t) slot] += w;
        vel[(size_t) slot] = jmax (vel[(size_t) slot], o.second);
    }
    a.meanErrorMs = (float) (absErr / ons.size() * 1000.0);
    // pasos sin golpe: media de los pasos con la misma posicion dentro del tiempo
    const int perBeat = jmax (1, spb / 4);
    std::map<int, std::pair<double, double>> byPos;
    for (int k = 0; k < N; ++k)
        if (sumW[(size_t) k] > 0) { auto& p = byPos[k % perBeat]; p.first += sumDev[(size_t) k] / sumW[(size_t) k]; p.second += 1; }
    double velMean = 0; int velN = 0;
    for (auto v : vel) if (v > 0) { velMean += v; ++velN; }
    velMean = velN > 0 ? velMean / velN : 1.0;
    g.offset.resize ((size_t) N);
    g.velocity.resize ((size_t) N);
    for (int k = 0; k < N; ++k)
    {
        double off = 0;
        if (sumW[(size_t) k] > 0) off = sumDev[(size_t) k] / sumW[(size_t) k];
        else if (auto it = byPos.find (k % perBeat); it != byPos.end()) off = it->second.first / it->second.second;
        g.offset[(size_t) k] = (float) jlimit (-g.gridTicks() * 0.5, g.gridTicks() * 0.5, off);
        g.velocity[(size_t) k] = vel[(size_t) k] > 0 ? (float) jlimit (0.4, 1.6, vel[(size_t) k] / velMean) : 1.0f;
    }
    const String gridName = spb == 8 ? "1/8" : spb == 16 ? "1/16" : spb == 12 ? "tresillos de 1/8" : spb == 24 ? "tresillos de 1/16" : String (spb) + " pasos";
    g.name = "Groove " + String (a.bpm, 1) + " BPM";
    g.description = "Analizado de un loop: " + String (a.bars) + " compas(es), rejilla " + gridName;
    a.report = "BPM: " + String (a.bpm, 2) + "   Compases: " + String (a.bars) + "   Rejilla: " + gridName + "\n"
             + "Golpes detectados: " + String (a.onsets) + "   Swing equivalente: " + String (g.swingPercent(), 1) + " %\n"
             + "Desviacion media respecto a la rejilla recta: " + String (a.meanErrorMs, 1) + " ms";
    return a;
}
}
