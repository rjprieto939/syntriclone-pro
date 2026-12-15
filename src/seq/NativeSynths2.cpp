#include "seq/PolyMemorySynth.h"
#include "seq/NativeSynths2.h"
#include "seq/AcousticSynths.h"
#include "seq/SampleChannel.h"
#include "seq/FM6Synth.h"
#include "seq/OB8Synth.h"
#include "seq/SFXSynth.h"
#include "seq/LatinWavetable.h"
#include "seq/ThunderDrum.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    constexpr double twoPi = MathConstants<double>::twoPi;
    constexpr float pi = MathConstants<float>::pi;
    inline double mtof (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }

    SynthParamInfo P (const String& id, const char* name, float mn, float mx, float def, const char* unit, float skew, int dec, const char* group)
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; p.decimals = dec; p.group = group;
        return p;
    }
    SynthParamInfo C (const String& id, const char* name, StringArray items, int def, const char* group)
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.choices = items; p.min = 0; p.max = (float) items.size() - 1; p.def = (float) def; p.decimals = 0; p.group = group;
        return p;
    }
    inline double polyBlep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    inline float sawBlep (double ph, double dt) { return (float) (2.0 * ph - 1.0 - polyBlep (ph, dt)); }
    inline void advance (double& ph, double dt) { ph += dt; ph -= std::floor (ph); }

    /** SVF de Simper (TPT). mode 0 LP, 1 BP, 2 HP. */
    inline float svf (float& ic1, float& ic2, float x, float g, float k, int mode)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return mode == 0 ? v2 : mode == 1 ? v1 : x - k * v1 - v2;
    }
    inline float gOf (double fc, double sr) { return (float) std::tan (MathConstants<double>::pi * jlimit (10.0, sr * 0.45, fc) / sr); }

    using PV = std::vector<std::pair<String, float>>;
}

// ============================================================================
// HybridSynth (Workstation / Sinte LA)
// ============================================================================
StringArray HybridSynth::generatorNames()
{
    return { "Apagado", "Sierra", "Pulso (PWM)", "Seno", "Triangulo", "Supersierra", "Piano FM", "E.Piano (tine)", "Organo",
             "Coro (vocal)", "Campana", "Ruido", "Golpe (mallet)", "Soplo (aire)", "Pulsado (ataque)", "Marimba" };
}

HybridSynth::HybridSynth (bool laMode) : la (laMode)
{
    initParams();
    const auto pr = getPresets();
    if (! pr.empty()) applyPreset (pr.front().name);
}

const std::vector<SynthParamInfo>& HybridSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        const auto gens = generatorNames();
        std::vector<SynthParamInfo> v;
        for (int l = 0; l < 2; ++l)
        {
            const char* g = l == 0 ? "Capa A" : "Capa B";
            const String p = l == 0 ? "a" : "b";
            auto id = [&p] (const char* s) { return p + s; };
            v.push_back (C ((id ("Gen")), "Generador", gens, l == 0 ? 1 : 0, g));
            v.push_back (P ((id ("Lvl")), "Nivel", 0, 1, l == 0 ? 0.8f : 0.6f, "", 0, 2, g));
            v.push_back (P ((id ("Oct")), "Octava", -2, 2, 0, "oct", 0, 0, g));
            v.push_back (P ((id ("Semi")), "Semitonos", -12, 12, 0, "st", 0, 0, g));
            v.push_back (P ((id ("Fine")), "Afinacion fina", -50, 50, l == 0 ? 0 : 6, "ct", 0, 0, g));
            v.push_back (P ((id ("Timbre")), "Timbre", 0, 1, 0.5f, "", 0, 2, g));
            v.push_back (P ((id ("Decay")), "Decaimiento de la capa (0 = sostenida)", 0, 12, 0, "s", 1.0f, 2, g));
        }
        v.push_back (P ("detune", "Detune / ancho", 0, 50, 12, "ct", 0, 0, "Capa A"));
        v.push_back (C ("fType", "Tipo de filtro", { "Paso bajo", "Paso banda", "Paso alto" }, 0, "Filtro"));
        v.push_back (P ("cutoff", "Corte", 40, 20000, 6000, "Hz", 1200, 0, "Filtro"));
        v.push_back (P ("reso", "Resonancia", 0, 1, 0.15f, "", 0, 2, "Filtro"));
        v.push_back (P ("fEnv", "Envolvente al filtro", -1, 1, 0.2f, "", 0, 2, "Filtro"));
        v.push_back (P ("fKey", "Seguimiento de teclado", 0, 1, 0.5f, "", 0, 2, "Filtro"));
        v.push_back (P ("fVel", "Velocidad al filtro", 0, 1, 0.3f, "", 0, 2, "Filtro"));
        v.push_back (P ("fA", "Ataque", 0.001f, 5, 0.005f, "s", 0.3f, 3, "Env filtro"));
        v.push_back (P ("fD", "Decaimiento", 0.01f, 8, 0.6f, "s", 1.0f, 2, "Env filtro"));
        v.push_back (P ("fS", "Sostenido", 0, 1, 0.4f, "", 0, 2, "Env filtro"));
        v.push_back (P ("fR", "Relajacion", 0.01f, 8, 0.4f, "s", 1.0f, 2, "Env filtro"));
        v.push_back (P ("A", "Ataque", 0.001f, 5, 0.005f, "s", 0.3f, 3, "Amplificador"));
        v.push_back (P ("D", "Decaimiento", 0.01f, 10, 1.0f, "s", 1.0f, 2, "Amplificador"));
        v.push_back (P ("S", "Sostenido", 0, 1, 0.8f, "", 0, 2, "Amplificador"));
        v.push_back (P ("R", "Relajacion", 0.01f, 10, 0.4f, "s", 1.0f, 2, "Amplificador"));
        v.push_back (P ("velSens", "Sensibilidad a la velocidad", 0, 1, 0.6f, "", 0, 2, "Amplificador"));
        v.push_back (P ("lfoRate", "Velocidad", 0.05f, 12, 5, "Hz", 2.0f, 2, "LFO"));
        v.push_back (P ("vib", "Vibrato", 0, 60, 0, "ct", 0, 0, "LFO"));
        v.push_back (P ("wob", "Al filtro", 0, 3, 0, "oct", 0, 2, "LFO"));
        v.push_back (P ("trem", "Tremolo", 0, 1, 0, "", 0, 2, "LFO"));
        v.push_back (P ("chorus", "Chorus / ensemble", 0, 1, 0.2f, "", 0, 2, "Efectos"));
        v.push_back (P ("reverb", "Reverb", 0, 1, 0.2f, "", 0, 2, "Efectos"));
        v.push_back (P ("room", "Tamano de sala", 0, 1, 0.6f, "", 0, 2, "Efectos"));
        v.push_back (P ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2, "Efectos"));
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> HybridSynth::getPresets() const
{
    // Generadores: 1 Sierra 2 Pulso 3 Seno 4 Triangulo 5 Supersierra 6 PianoFM 7 EPiano 8 Organo 9 Coro 10 Campana
    //              11 Ruido 12 Golpe 13 Soplo 14 Pulsado 15 Marimba
    if (la)
        return {
            { "Cristal digital", PV { { "aGen", 12 }, { "aLvl", 0.7f }, { "aOct", 1 }, { "aDecay", 0.5f }, { "aTimbre", 0.7f }, { "bGen", 5 }, { "bLvl", 0.55f },
                                      { "detune", 14 }, { "cutoff", 5200 }, { "fEnv", 0.25f }, { "A", 0.01f }, { "D", 3 }, { "S", 0.7f }, { "R", 1.6f },
                                      { "chorus", 0.55f }, { "reverb", 0.45f }, { "room", 0.8f } } },
            { "Campanas y cuerdas", PV { { "aGen", 10 }, { "aLvl", 0.6f }, { "aDecay", 2.2f }, { "aTimbre", 0.4f }, { "bGen", 5 }, { "bLvl", 0.6f }, { "detune", 18 },
                                         { "cutoff", 4200 }, { "A", 0.25f }, { "D", 2 }, { "S", 0.85f }, { "R", 2.2f }, { "chorus", 0.6f }, { "reverb", 0.5f }, { "room", 0.85f } } },
            { "Flauta con soplo", PV { { "aGen", 13 }, { "aLvl", 0.5f }, { "aDecay", 0.3f }, { "aTimbre", 0.6f }, { "bGen", 4 }, { "bLvl", 0.8f }, { "cutoff", 3500 },
                                       { "A", 0.06f }, { "S", 0.9f }, { "R", 0.35f }, { "vib", 12 }, { "lfoRate", 5.2f }, { "chorus", 0.2f }, { "reverb", 0.35f } } },
            { "Pad de nubes", PV { { "aGen", 13 }, { "aLvl", 0.4f }, { "aDecay", 1.0f }, { "bGen", 2 }, { "bLvl", 0.7f }, { "bTimbre", 0.6f }, { "cutoff", 2400 }, { "reso", 0.25f },
                                   { "fEnv", 0.3f }, { "fA", 1.2f }, { "fD", 3 }, { "A", 0.9f }, { "D", 3 }, { "S", 0.85f }, { "R", 3 }, { "lfoRate", 0.4f },
                                   { "chorus", 0.7f }, { "reverb", 0.6f }, { "room", 0.9f } } },
            { "Piano digital LA", PV { { "aGen", 12 }, { "aLvl", 0.5f }, { "aDecay", 0.25f }, { "aOct", 1 }, { "bGen", 7 }, { "bLvl", 0.8f }, { "bTimbre", 0.45f }, { "bDecay", 4 },
                                       { "cutoff", 8000 }, { "A", 0.002f }, { "D", 4 }, { "S", 0.0f }, { "R", 0.5f }, { "chorus", 0.35f }, { "reverb", 0.3f } } },
            { "Bajo slap digital", PV { { "aGen", 14 }, { "aLvl", 0.9f }, { "aDecay", 0.12f }, { "bGen", 2 }, { "bLvl", 0.7f }, { "bTimbre", 0.3f }, { "bOct", -1 },
                                        { "cutoff", 900 }, { "reso", 0.35f }, { "fEnv", 0.6f }, { "fD", 0.25f }, { "fS", 0.1f }, { "A", 0.002f }, { "D", 0.8f },
                                        { "S", 0.5f }, { "R", 0.12f }, { "chorus", 0.1f }, { "reverb", 0.05f } } },
            { "Coro espacial", PV { { "aGen", 13 }, { "aLvl", 0.4f }, { "aDecay", 0.6f }, { "bGen", 9 }, { "bLvl", 0.8f }, { "bTimbre", 0.3f }, { "cutoff", 5000 },
                                    { "A", 0.5f }, { "S", 0.9f }, { "R", 2 }, { "vib", 8 }, { "lfoRate", 4.5f }, { "chorus", 0.6f }, { "reverb", 0.6f }, { "room", 0.9f } } },
            { "Metales sinteticos", PV { { "aGen", 14 }, { "aLvl", 0.5f }, { "aDecay", 0.15f }, { "bGen", 1 }, { "bLvl", 0.8f }, { "cutoff", 1400 }, { "reso", 0.2f },
                                         { "fEnv", 0.55f }, { "fA", 0.06f }, { "fD", 0.5f }, { "fS", 0.5f }, { "A", 0.03f }, { "S", 0.85f }, { "R", 0.3f },
                                         { "chorus", 0.4f }, { "reverb", 0.3f } } },
            { "Marimba de vidrio", PV { { "aGen", 15 }, { "aLvl", 0.8f }, { "aDecay", 0.9f }, { "bGen", 10 }, { "bLvl", 0.35f }, { "bOct", 1 }, { "bDecay", 1.8f },
                                        { "cutoff", 9000 }, { "A", 0.001f }, { "D", 2 }, { "S", 0 }, { "R", 0.8f }, { "chorus", 0.3f }, { "reverb", 0.4f } } },
            { "Pizz sintetico", PV { { "aGen", 14 }, { "aLvl", 0.7f }, { "aDecay", 0.1f }, { "bGen", 1 }, { "bLvl", 0.7f }, { "bDecay", 0.35f }, { "cutoff", 2500 },
                                     { "fEnv", 0.4f }, { "fD", 0.2f }, { "fS", 0 }, { "A", 0.002f }, { "D", 0.4f }, { "S", 0 }, { "R", 0.2f }, { "chorus", 0.4f }, { "reverb", 0.35f } } },
            { "Lead nasal", PV { { "aGen", 12 }, { "aLvl", 0.4f }, { "aDecay", 0.08f }, { "bGen", 2 }, { "bLvl", 0.85f }, { "bTimbre", 0.85f }, { "cutoff", 3000 },
                                 { "reso", 0.4f }, { "A", 0.005f }, { "S", 0.9f }, { "R", 0.25f }, { "vib", 15 }, { "lfoRate", 5.5f }, { "chorus", 0.25f }, { "reverb", 0.3f } } },
            { "Atmosfera oscura", PV { { "aGen", 11 }, { "aLvl", 0.25f }, { "aTimbre", 0.3f }, { "bGen", 5 }, { "bLvl", 0.7f }, { "bOct", -1 }, { "detune", 25 },
                                       { "cutoff", 700 }, { "reso", 0.45f }, { "wob", 1.2f }, { "lfoRate", 0.15f }, { "A", 1.5f }, { "S", 0.9f }, { "R", 4 },
                                       { "chorus", 0.5f }, { "reverb", 0.7f }, { "room", 0.95f } } },
        };
    return {
        { "Piano: Gran piano brillante", PV { { "aGen", 6 }, { "aLvl", 0.85f }, { "aTimbre", 0.55f }, { "aDecay", 3.5f }, { "bGen", 6 }, { "bLvl", 0.25f }, { "bOct", 1 },
                                              { "bTimbre", 0.3f }, { "bDecay", 1.5f }, { "cutoff", 9000 }, { "fEnv", 0 }, { "A", 0.001f }, { "D", 5 }, { "S", 0 },
                                              { "R", 0.6f }, { "velSens", 0.8f }, { "chorus", 0.1f }, { "reverb", 0.28f } } },
        { "Piano: Suave", PV { { "aGen", 6 }, { "aLvl", 0.9f }, { "aTimbre", 0.3f }, { "aDecay", 4 }, { "cutoff", 3200 }, { "fEnv", 0 }, { "A", 0.003f }, { "D", 6 },
                               { "S", 0 }, { "R", 0.7f }, { "velSens", 0.85f }, { "chorus", 0.15f }, { "reverb", 0.35f } } },
        { "Piano: House de los 90", PV { { "aGen", 6 }, { "aLvl", 0.8f }, { "aTimbre", 0.8f }, { "aDecay", 1.8f }, { "bGen", 8 }, { "bLvl", 0.3f }, { "bTimbre", 0.8f },
                                         { "bDecay", 1.2f }, { "cutoff", 11000 }, { "A", 0.001f }, { "D", 2.5f }, { "S", 0 }, { "R", 0.4f }, { "chorus", 0.3f }, { "reverb", 0.3f } } },
        { "E.Piano: Tine de los 80", PV { { "aGen", 7 }, { "aLvl", 0.85f }, { "aTimbre", 0.6f }, { "aDecay", 3 }, { "cutoff", 8000 }, { "A", 0.001f }, { "D", 4 },
                                          { "S", 0 }, { "R", 0.5f }, { "chorus", 0.45f }, { "reverb", 0.25f } } },
        { "E.Piano: Suitcase calido", PV { { "aGen", 7 }, { "aLvl", 0.85f }, { "aTimbre", 0.3f }, { "aDecay", 3.5f }, { "cutoff", 3500 }, { "A", 0.002f }, { "D", 5 },
                                           { "S", 0 }, { "R", 0.5f }, { "trem", 0.35f }, { "lfoRate", 4.5f }, { "chorus", 0.2f }, { "reverb", 0.25f } } },
        { "Organo: Jazz", PV { { "aGen", 8 }, { "aLvl", 0.75f }, { "aTimbre", 0.2f }, { "cutoff", 9000 }, { "fEnv", 0 }, { "A", 0.004f }, { "D", 1 }, { "S", 1 },
                               { "R", 0.05f }, { "vib", 10 }, { "lfoRate", 6.5f }, { "chorus", 0.5f }, { "reverb", 0.2f } } },
        { "Organo: Rock completo", PV { { "aGen", 8 }, { "aLvl", 0.75f }, { "aTimbre", 1 }, { "cutoff", 12000 }, { "fEnv", 0 }, { "A", 0.003f }, { "S", 1 },
                                        { "R", 0.06f }, { "vib", 14 }, { "lfoRate", 6.8f }, { "chorus", 0.6f }, { "reverb", 0.25f } } },
        { "Organo: Iglesia", PV { { "aGen", 8 }, { "aLvl", 0.6f }, { "aTimbre", 0.9f }, { "bGen", 8 }, { "bLvl", 0.45f }, { "bOct", -1 }, { "bTimbre", 0.5f },
                                  { "cutoff", 8000 }, { "fEnv", 0 }, { "A", 0.08f }, { "S", 1 }, { "R", 1.2f }, { "reverb", 0.7f }, { "room", 0.95f } } },
        { "Cuerdas: Ensemble", PV { { "aGen", 5 }, { "aLvl", 0.75f }, { "detune", 16 }, { "bGen", 1 }, { "bLvl", 0.35f }, { "bOct", -1 }, { "cutoff", 4500 },
                                    { "fEnv", 0.1f }, { "A", 0.35f }, { "D", 2 }, { "S", 0.9f }, { "R", 0.9f }, { "vib", 6 }, { "lfoRate", 5 },
                                    { "chorus", 0.7f }, { "reverb", 0.45f } } },
        { "Cuerdas: Sinfonicas lentas", PV { { "aGen", 5 }, { "aLvl", 0.75f }, { "detune", 12 }, { "cutoff", 3000 }, { "fEnv", 0.15f }, { "fA", 1 }, { "A", 0.9f },
                                             { "S", 0.95f }, { "R", 1.8f }, { "vib", 8 }, { "lfoRate", 4.8f }, { "chorus", 0.6f }, { "reverb", 0.6f }, { "room", 0.85f } } },
        { "Cuerdas: Pizzicato", PV { { "aGen", 14 }, { "aLvl", 0.8f }, { "aDecay", 0.35f }, { "bGen", 5 }, { "bLvl", 0.3f }, { "bDecay", 0.25f }, { "cutoff", 2800 },
                                     { "A", 0.001f }, { "D", 0.4f }, { "S", 0 }, { "R", 0.25f }, { "reverb", 0.45f } } },
        { "Metales: Seccion brillante", PV { { "aGen", 1 }, { "aLvl", 0.8f }, { "bGen", 1 }, { "bLvl", 0.6f }, { "bFine", 8 }, { "cutoff", 1600 }, { "reso", 0.1f },
                                             { "fEnv", 0.55f }, { "fA", 0.05f }, { "fD", 0.4f }, { "fS", 0.55f }, { "A", 0.03f }, { "S", 0.9f }, { "R", 0.25f },
                                             { "vib", 6 }, { "chorus", 0.3f }, { "reverb", 0.3f } } },
        { "Metales: Trompas suaves", PV { { "aGen", 1 }, { "aLvl", 0.7f }, { "bGen", 4 }, { "bLvl", 0.5f }, { "cutoff", 900 }, { "fEnv", 0.35f }, { "fA", 0.15f },
                                          { "A", 0.12f }, { "S", 0.9f }, { "R", 0.5f }, { "reverb", 0.45f } } },
        { "Metales: Synth brass 80s", PV { { "aGen", 5 }, { "aLvl", 0.8f }, { "detune", 10 }, { "cutoff", 1200 }, { "reso", 0.2f }, { "fEnv", 0.7f }, { "fA", 0.02f },
                                           { "fD", 0.35f }, { "fS", 0.4f }, { "A", 0.01f }, { "S", 0.85f }, { "R", 0.3f }, { "chorus", 0.5f }, { "reverb", 0.3f } } },
        { "Pad: Calido", PV { { "aGen", 1 }, { "aLvl", 0.6f }, { "bGen", 2 }, { "bLvl", 0.5f }, { "bFine", 10 }, { "bTimbre", 0.5f }, { "cutoff", 1800 },
                              { "fEnv", 0.15f }, { "A", 0.8f }, { "D", 2 }, { "S", 0.9f }, { "R", 2 }, { "lfoRate", 0.3f }, { "chorus", 0.6f }, { "reverb", 0.55f } } },
        { "Pad: Supersierra trance", PV { { "aGen", 5 }, { "aLvl", 0.8f }, { "detune", 28 }, { "cutoff", 6000 }, { "fEnv", 0.1f }, { "A", 0.3f }, { "S", 0.9f },
                                          { "R", 1.5f }, { "chorus", 0.4f }, { "reverb", 0.55f }, { "room", 0.85f } } },
        { "Pad: Barrido (sweep)", PV { { "aGen", 5 }, { "aLvl", 0.7f }, { "detune", 18 }, { "cutoff", 400 }, { "reso", 0.5f }, { "fEnv", 0.8f }, { "fA", 3 },
                                       { "fD", 4 }, { "fS", 0.3f }, { "A", 0.6f }, { "S", 0.9f }, { "R", 2.5f }, { "chorus", 0.5f }, { "reverb", 0.6f } } },
        { "Pad: Hielo", PV { { "aGen", 10 }, { "aLvl", 0.35f }, { "aOct", 1 }, { "aDecay", 2.5f }, { "bGen", 3 }, { "bLvl", 0.7f }, { "cutoff", 7000 },
                             { "A", 0.6f }, { "S", 0.9f }, { "R", 2.5f }, { "trem", 0.15f }, { "lfoRate", 3 }, { "chorus", 0.7f }, { "reverb", 0.7f }, { "room", 0.9f } } },
        { "Coro: Aahs", PV { { "aGen", 9 }, { "aLvl", 0.85f }, { "aTimbre", 0.0f }, { "detune", 10 }, { "cutoff", 6000 }, { "A", 0.35f }, { "S", 0.95f },
                             { "R", 1.2f }, { "vib", 9 }, { "lfoRate", 4.8f }, { "chorus", 0.6f }, { "reverb", 0.55f } } },
        { "Coro: Oohs", PV { { "aGen", 9 }, { "aLvl", 0.85f }, { "aTimbre", 0.6f }, { "cutoff", 4000 }, { "A", 0.4f }, { "S", 0.95f }, { "R", 1.2f }, { "vib", 8 },
                             { "lfoRate", 4.6f }, { "chorus", 0.6f }, { "reverb", 0.55f } } },
        { "Coro: Voces etereas", PV { { "aGen", 9 }, { "aLvl", 0.7f }, { "aTimbre", 0.3f }, { "bGen", 13 }, { "bLvl", 0.25f }, { "cutoff", 5000 }, { "A", 0.9f },
                                      { "S", 0.95f }, { "R", 2.5f }, { "vib", 6 }, { "chorus", 0.7f }, { "reverb", 0.75f }, { "room", 0.95f } } },
        { "Campanas: Tubulares", PV { { "aGen", 10 }, { "aLvl", 0.85f }, { "aTimbre", 0.5f }, { "aDecay", 4 }, { "cutoff", 12000 }, { "fEnv", 0 }, { "A", 0.001f },
                                      { "D", 6 }, { "S", 0 }, { "R", 3 }, { "reverb", 0.5f }, { "room", 0.85f } } },
        { "Campanas: Caja de musica", PV { { "aGen", 10 }, { "aLvl", 0.7f }, { "aTimbre", 0.2f }, { "aOct", 1 }, { "aDecay", 1.5f }, { "bGen", 3 }, { "bLvl", 0.4f },
                                           { "bOct", 1 }, { "bDecay", 1.2f }, { "cutoff", 12000 }, { "A", 0.001f }, { "D", 2 }, { "S", 0 }, { "R", 1.5f }, { "reverb", 0.4f } } },
        { "Mallet: Marimba", PV { { "aGen", 15 }, { "aLvl", 0.9f }, { "aDecay", 0.7f }, { "cutoff", 9000 }, { "A", 0.001f }, { "D", 1 }, { "S", 0 }, { "R", 0.5f },
                                  { "reverb", 0.25f } } },
        { "Mallet: Vibrafono", PV { { "aGen", 15 }, { "aLvl", 0.7f }, { "aTimbre", 0.2f }, { "aDecay", 2.5f }, { "bGen", 3 }, { "bLvl", 0.4f }, { "bDecay", 2 },
                                    { "cutoff", 9000 }, { "A", 0.001f }, { "D", 3 }, { "S", 0 }, { "R", 1.2f }, { "trem", 0.4f }, { "lfoRate", 5 }, { "reverb", 0.35f } } },
        { "Lead: Sierra clasica", PV { { "aGen", 1 }, { "aLvl", 0.8f }, { "bGen", 1 }, { "bLvl", 0.6f }, { "bFine", 9 }, { "cutoff", 3500 }, { "reso", 0.3f },
                                       { "fEnv", 0.3f }, { "A", 0.005f }, { "S", 0.9f }, { "R", 0.2f }, { "vib", 14 }, { "lfoRate", 5.5f }, { "chorus", 0.2f }, { "reverb", 0.25f } } },
        { "Lead: Cuadrada", PV { { "aGen", 2 }, { "aLvl", 0.8f }, { "aTimbre", 0.0f }, { "cutoff", 4000 }, { "A", 0.004f }, { "S", 0.9f }, { "R", 0.2f },
                                 { "vib", 12 }, { "lfoRate", 5.5f }, { "reverb", 0.25f } } },
        { "Lead: Supersierra", PV { { "aGen", 5 }, { "aLvl", 0.85f }, { "detune", 22 }, { "cutoff", 7000 }, { "reso", 0.15f }, { "A", 0.003f }, { "S", 0.95f },
                                    { "R", 0.3f }, { "chorus", 0.3f }, { "reverb", 0.35f } } },
        { "Bajo: Sinte redondo", PV { { "aGen", 1 }, { "aLvl", 0.7f }, { "aOct", -1 }, { "bGen", 3 }, { "bLvl", 0.6f }, { "bOct", -1 }, { "cutoff", 650 }, { "reso", 0.2f },
                                      { "fEnv", 0.4f }, { "fD", 0.3f }, { "fS", 0.2f }, { "A", 0.002f }, { "D", 1 }, { "S", 0.8f }, { "R", 0.15f },
                                      { "chorus", 0 }, { "reverb", 0 } } },
        { "Bajo: Pulso", PV { { "aGen", 2 }, { "aLvl", 0.8f }, { "aOct", -1 }, { "aTimbre", 0.5f }, { "cutoff", 900 }, { "reso", 0.3f }, { "fEnv", 0.5f },
                              { "fD", 0.25f }, { "fS", 0.15f }, { "A", 0.002f }, { "S", 0.8f }, { "R", 0.12f }, { "chorus", 0 }, { "reverb", 0 } } },
        { "Bajo: Fretless sintetico", PV { { "aGen", 4 }, { "aLvl", 0.8f }, { "aOct", -1 }, { "bGen", 3 }, { "bLvl", 0.5f }, { "bOct", -1 }, { "cutoff", 1200 },
                                           { "fEnv", 0.2f }, { "A", 0.02f }, { "S", 0.85f }, { "R", 0.25f }, { "vib", 6 }, { "chorus", 0.2f }, { "reverb", 0.1f } } },
        { "Bajo: Acustico pulsado", PV { { "aGen", 14 }, { "aLvl", 0.8f }, { "aOct", -1 }, { "aDecay", 1.6f }, { "bGen", 3 }, { "bLvl", 0.5f }, { "bOct", -1 },
                                         { "bDecay", 1.4f }, { "cutoff", 1500 }, { "A", 0.001f }, { "D", 2 }, { "S", 0 }, { "R", 0.2f }, { "chorus", 0 }, { "reverb", 0.1f } } },
        { "Synth: Stab de house", PV { { "aGen", 5 }, { "aLvl", 0.8f }, { "detune", 15 }, { "bGen", 8 }, { "bLvl", 0.35f }, { "bTimbre", 0.9f }, { "cutoff", 2600 },
                                       { "fEnv", 0.45f }, { "fD", 0.25f }, { "fS", 0 }, { "A", 0.001f }, { "D", 0.45f }, { "S", 0 }, { "R", 0.25f },
                                       { "chorus", 0.35f }, { "reverb", 0.35f } } },
        { "Synth: Arpegio brillante", PV { { "aGen", 2 }, { "aLvl", 0.75f }, { "aTimbre", 0.4f }, { "bGen", 1 }, { "bLvl", 0.5f }, { "bOct", 1 }, { "cutoff", 2200 },
                                           { "reso", 0.35f }, { "fEnv", 0.5f }, { "fD", 0.2f }, { "fS", 0.1f }, { "A", 0.001f }, { "D", 0.3f }, { "S", 0.2f },
                                           { "R", 0.2f }, { "chorus", 0.3f }, { "reverb", 0.35f } } },
        { "FX: Viento", PV { { "aGen", 11 }, { "aLvl", 0.6f }, { "aTimbre", 0.6f }, { "fType", 1 }, { "cutoff", 1200 }, { "reso", 0.7f }, { "wob", 2 },
                             { "lfoRate", 0.2f }, { "A", 1.5f }, { "S", 0.9f }, { "R", 3 }, { "reverb", 0.6f } } },
        { "FX: Barrido de ruido", PV { { "aGen", 11 }, { "aLvl", 0.6f }, { "aTimbre", 1 }, { "cutoff", 200 }, { "reso", 0.4f }, { "fEnv", 1 }, { "fA", 4 },
                                       { "fD", 2 }, { "fS", 0.8f }, { "A", 0.5f }, { "S", 0.9f }, { "R", 2 }, { "reverb", 0.5f } } },
    };
}

void HybridSynth::prepare (double rate, int maxBlock)
{
    sr = rate;
    for (auto& b : chorusBuf) b.assign ((size_t) (sr * 0.05) + 4, 0.0f);
    chorusPos = 0;
    reverb.setSampleRate (sr);
    wetL.assign ((size_t) jmax (256, maxBlock), 0.0f);
    wetR.assign ((size_t) jmax (256, maxBlock), 0.0f);
    allNotesOff();
}

void HybridSynth::noteOn (int note, int velocity, int tuneSemis)
{
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& x : voices) if (x.age < v->age) v = &x;
    }
    *v = Voice();
    v->on = v->held = true;
    v->note = note;
    v->vel = jlimit (0.0f, 1.0f, velocity / 127.0f);
    v->freq = mtof (note + tuneSemis);
    v->ampStage = 1;
    v->fStage = 1;
    v->age = ++counter;
    silentSamples = 0;
    for (auto& l : v->layer)
        for (auto& p : l.ph) p = rng.nextDouble();
}

void HybridSynth::noteOff (int note)
{
    for (auto& v : voices)
        if (v.on && v.held && v.note == note)
        {
            v.held = false;
            v.ampStage = 4;
            v.fStage = 4;
        }
}

void HybridSynth::allNotesOff()
{
    for (auto& v : voices) v = Voice();
    active = 0;
    reverb.reset();
    for (auto& b : chorusBuf) std::fill (b.begin(), b.end(), 0.0f);
}

float HybridSynth::renderLayer (Voice& v, int li, int gen, double f, float timbre, float detune)
{
    auto& L = v.layer[li];
    const double dt = f / sr;
    const double t = (double) v.t / sr;
    switch (gen)
    {
        case 1: { const float s = sawBlep (L.ph[0], dt); advance (L.ph[0], dt); return s; }
        case 2:
        {
            const double w = jlimit (0.05, 0.95, 0.5 - 0.42 * timbre * (0.6 + 0.4 * std::sin (twoPi * lfoPh)));
            double ph2 = L.ph[0] + w; ph2 -= std::floor (ph2);
            const float s = sawBlep (L.ph[0], dt) - sawBlep (ph2, dt);
            advance (L.ph[0], dt);
            return s * 0.8f;
        }
        case 3: { const float s = (float) std::sin (twoPi * L.ph[0]); advance (L.ph[0], dt); return s; }
        case 4: { const float s = (float) (1.0 - 4.0 * std::abs (L.ph[0] - 0.5)); advance (L.ph[0], dt); return s; }
        case 5:
        {
            static const float spread[7] = { -1.0f, -0.62f, -0.3f, 0.0f, 0.3f, 0.62f, 1.0f };
            float s = 0;
            for (int k = 0; k < 7; ++k)
            {
                const double fk = dt * std::pow (2.0, spread[k] * detune * (0.5 + timbre) / 1200.0);
                s += sawBlep (L.ph[k], fk);
                advance (L.ph[k], fk);
            }
            return s * 0.33f;
        }
        case 6: // Piano FM: indice que decae, segundo parcial brillante
        {
            const double idx = (0.8 + 3.5 * timbre) * (0.4 + 0.6 * v.vel) * std::exp (-t / 0.35) + 0.25;
            const float m = (float) std::sin (twoPi * L.modPh);
            const float s = (float) std::sin (twoPi * L.ph[0] + idx * m) + 0.25f * (float) std::sin (twoPi * L.ph[1]) * (float) std::exp (-t / 0.8);
            advance (L.ph[0], dt); advance (L.modPh, dt); advance (L.ph[1], dt * 2.0);
            return s * 0.7f;
        }
        case 7: // E.Piano: par 1:1 + "tine" 1:14 de caida rapida
        {
            const double i1 = (0.4 + 1.6 * timbre) * (0.5 + 0.5 * v.vel) * std::exp (-t / 0.9);
            const double i2 = (1.0 + 3.0 * timbre) * v.vel * std::exp (-t / 0.04);
            const float m1 = (float) std::sin (twoPi * L.modPh);
            const float m2 = (float) std::sin (twoPi * L.ph[2]);
            const float s = (float) std::sin (twoPi * L.ph[0] + i1 * m1) + 0.35f * (float) std::sin (twoPi * L.ph[1] + i2 * m2) * (float) std::exp (-t / 0.25);
            advance (L.ph[0], dt); advance (L.modPh, dt); advance (L.ph[1], dt); advance (L.ph[2], dt * 14.0);
            return s * 0.7f;
        }
        case 8: // Organo de ruedas (16', 8', 5 1/3', 4', 2 2/3', 2')
        {
            static const double ratios[6] = { 0.5, 1.0, 1.5, 2.0, 3.0, 4.0 };
            const float jazz[6] = { 0.8f, 1.0f, 0.6f, 0.0f, 0.0f, 0.0f }, full[6] = { 1.0f, 1.0f, 0.8f, 0.8f, 0.6f, 0.7f };
            float s = 0;
            for (int k = 0; k < 6; ++k)
            {
                s += (jazz[k] + (full[k] - jazz[k]) * timbre) * (float) std::sin (twoPi * L.ph[k]);
                advance (L.ph[k], dt * ratios[k]);
            }
            if (t < 0.006) s += (rng.nextFloat() * 2.0f - 1.0f) * 0.3f * (float) (1.0 - t / 0.006); // click de tecla
            return s * 0.3f;
        }
        case 9: // Coro: sierra por dos formantes (a -> o -> u)
        {
            const float sw = sawBlep (L.ph[0], dt);
            advance (L.ph[0], dt);
            const float f1 = jmap (timbre, 800.0f, 330.0f), f2 = jmap (timbre, 1200.0f, 720.0f);
            const float a = svf (L.formA[0], L.formA[1], sw, gOf (f1, sr), 0.25f, 1);
            const float b = svf (L.formB[0], L.formB[1], sw, gOf (f2, sr), 0.3f, 1);
            return (a + 0.6f * b) * 0.9f;
        }
        case 10: // Campana FM inarmonica
        {
            const double idx = (1.5 + 4.0 * timbre) * std::exp (-t / 1.2);
            const float s = (float) std::sin (twoPi * L.ph[0] + idx * std::sin (twoPi * L.modPh));
            advance (L.ph[0], dt); advance (L.modPh, dt * 3.5);
            return s * 0.7f;
        }
        case 11: // Ruido coloreado
        {
            const float n = rng.nextFloat() * 2.0f - 1.0f;
            const float k = 0.02f + 0.9f * timbre;
            L.noiseLp += k * (n - L.noiseLp);
            return L.noiseLp * (1.2f - 0.6f * timbre);
        }
        case 12: // Golpe de mazo: seno con caida de tono + parcial inarmonico
        {
            const double fp = dt * (1.0 + 1.5 * std::exp (-t / 0.004));
            const float s = (float) std::sin (twoPi * L.ph[0]) + 0.4f * timbre * (float) std::sin (twoPi * L.ph[1]);
            advance (L.ph[0], fp); advance (L.ph[1], fp * 4.2);
            return s;
        }
        case 13: // Soplo: ruido filtrado en la altura de la nota
        {
            const float n = rng.nextFloat() * 2.0f - 1.0f;
            return svf (L.formA[0], L.formA[1], n, gOf (f, sr), 0.05f + 0.6f * (1.0f - timbre), 1) * 2.0f;
        }
        case 14: // Pulsado: sierra con filtro que se cierra muy rapido (ataque de cuerda)
        {
            const float sw = sawBlep (L.ph[0], dt);
            advance (L.ph[0], dt);
            const double fc = f * (1.0 + (6.0 + 10.0 * timbre) * std::exp (-t / 0.03));
            return svf (L.formA[0], L.formA[1], sw, gOf (fc, sr), 1.2f, 0);
        }
        case 15: // Marimba: fundamental + 4x y 10x que caen rapido
        {
            const float s = (float) std::sin (twoPi * L.ph[0]) + (0.35f + 0.3f * timbre) * (float) std::sin (twoPi * L.ph[1]) * (float) std::exp (-t / 0.15)
                          + 0.15f * (float) std::sin (twoPi * L.ph[2]) * (float) std::exp (-t / 0.03);
            advance (L.ph[0], dt); advance (L.ph[1], dt * 3.93); advance (L.ph[2], dt * 9.9);
            return s * 0.8f;
        }
        default: return 0.0f;
    }
}

void HybridSynth::render (AudioBuffer<float>& out, int start, int n)
{
    // en bloques que caben en el buffer de efectos
    const int maxChunk = (int) wetL.size();
    if (n > maxChunk && maxChunk > 0)
    {
        for (int p = 0; p < n; p += maxChunk)
            render (out, start + p, jmin (maxChunk, n - p));
        return;
    }
    if (wetL.empty()) return;
    std::fill (wetL.begin(), wetL.begin() + n, 0.0f);
    std::fill (wetR.begin(), wetR.begin() + n, 0.0f);

    int gen[2] = { (int) get ("aGen"), (int) get ("bGen") };
    float lvl[2] = { get ("aLvl"), get ("bLvl") }, timbre[2] = { get ("aTimbre"), get ("bTimbre") }, ldec[2] = { get ("aDecay"), get ("bDecay") };
    double ratio[2];
    for (int l = 0; l < 2; ++l)
    {
        const String p = l == 0 ? "a" : "b";
        ratio[l] = std::pow (2.0, get (p + "Oct") + get (p + "Semi") / 12.0 + get (p + "Fine") / 1200.0);
    }
    float ldecK[2];
    for (int l = 0; l < 2; ++l) ldecK[l] = ldec[l] > 0.0f ? (float) std::exp (-1.0 / (ldec[l] * 0.3 * sr)) : 1.0f;
    const float detune = get ("detune");
    const int ftype = (int) get ("fType");
    const float cutoff = get ("cutoff"), reso = get ("reso"), fEnvAmt = get ("fEnv"), fKey = get ("fKey"), fVel = get ("fVel");
    const float k = 2.0f - 1.96f * reso;
    auto rateOf = [this] (float sec) { return (float) std::exp (-1.0 / (jmax (0.001f, sec) * 0.25 * sr)); };
    const float fAinc = 1.0f / (float) jmax (1.0, get ("fA") * sr), fDk = rateOf (get ("fD")), fS = get ("fS"), fRk = rateOf (get ("fR"));
    const float aAinc = 1.0f / (float) jmax (1.0, get ("A") * sr), aDk = rateOf (get ("D")), aS = get ("S"), aRk = rateOf (get ("R"));
    const float velSens = get ("velSens");
    const double lfoInc = get ("lfoRate") / sr;
    const float vib = get ("vib"), wob = get ("wob"), trem = get ("trem");
    const double bend = bendRatio();
    const float mw = modWheel.load();
    int count = 0;
    double lfo0 = lfoPh;

    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        const float velGain = 1.0f - velSens + velSens * v.vel;
        double lph = lfo0;
        float gCoef = 0.5f;
        for (int i = 0; i < n; ++i)
        {
            const float lfo = (float) std::sin (twoPi * lph);
            lph += lfoInc;
            lfoPh = lph;
            // envolventes
            switch (v.ampStage)
            {
                case 1: v.amp += aAinc; if (v.amp >= 1.0f) { v.amp = 1.0f; v.ampStage = 2; } break;
                case 2: v.amp = aS + (v.amp - aS) * aDk; if (std::abs (v.amp - aS) < 1.0e-4f) v.ampStage = 3; break;
                case 4: v.amp *= aRk; if (v.amp < 1.0e-5f) { v.amp = 0; v.ampStage = 0; } break;
                default: break;
            }
            switch (v.fStage)
            {
                case 1: v.fenv += fAinc; if (v.fenv >= 1.0f) { v.fenv = 1.0f; v.fStage = 2; } break;
                case 2: v.fenv = fS + (v.fenv - fS) * fDk; break;
                case 4: v.fenv *= fRk; break;
                default: break;
            }
            if (v.ampStage == 0) { v.on = false; break; }
            const float vibCents = (vib + mw * 50.0f) * lfo;
            const double f = vibCents != 0.0f ? v.freq * bend * std::exp2 (vibCents / 1200.0) : v.freq * bend;
            float s = 0.0f;
            for (int l = 0; l < 2; ++l)
            {
                if (gen[l] == 0 || lvl[l] <= 0.0f) continue;
                s += lvl[l] * v.layer[l].lvl * renderLayer (v, l, gen[l], f * ratio[l], timbre[l], detune);
                v.layer[l].lvl *= ldecK[l];
            }
            // filtro
            if ((i & 7) == 0) // coeficiente del filtro cada 8 muestras
            {
                const double oct = fEnvAmt * 6.0 * v.fenv + wob * lfo + fVel * 2.0 * (v.vel - 0.5) + fKey * (v.note - 60) / 12.0;
                gCoef = gOf (cutoff * std::pow (2.0, oct), sr);
            }
            s = svf (v.filt[0].ic1, v.filt[0].ic2, s, gCoef, k, ftype);
            s *= v.amp * velGain * (1.0f - trem * 0.5f * (1.0f + lfo));
            ++v.t;
            wetL[(size_t) i] += s;
            wetR[(size_t) i] += s;
        }
    }
    lfoPh = lfo0 + lfoInc * n;
    lfoPh -= std::floor (lfoPh);
    active = count;

    // chorus estereo (dos lineas moduladas en contrafase)
    const float chorus = get ("chorus");
    if (chorus > 0.0f && ! chorusBuf[0].empty())
    {
        const int len = (int) chorusBuf[0].size();
        for (int i = 0; i < n; ++i)
        {
            const float inL = wetL[(size_t) i], inR = wetR[(size_t) i];
            chorusBuf[0][(size_t) chorusPos] = inL;
            chorusBuf[1][(size_t) chorusPos] = inR;
            const double m = std::sin (twoPi * chorusPh);
            chorusPh += 0.6 / sr;
            if (chorusPh >= 1.0) chorusPh -= 1.0;
            float wet[2];
            for (int c = 0; c < 2; ++c)
            {
                const double d = sr * (0.012 + (c == 0 ? 1.0 : -1.0) * 0.004 * m);
                double rp = chorusPos - d;
                while (rp < 0) rp += len;
                const int i0 = (int) rp;
                const float fr = (float) (rp - i0);
                wet[c] = chorusBuf[(size_t) c][(size_t) i0] * (1.0f - fr) + chorusBuf[(size_t) c][(size_t) ((i0 + 1) % len)] * fr;
            }
            wetL[(size_t) i] = inL * (1.0f - chorus * 0.4f) + wet[0] * chorus * 0.7f;
            wetR[(size_t) i] = inR * (1.0f - chorus * 0.4f) + wet[1] * chorus * 0.7f;
            chorusPos = (chorusPos + 1) % len;
        }
    }
    // reverb
    const float rv = get ("reverb");
    if (rv > 0.0f)
    {
        Reverb::Parameters p;
        p.roomSize = 0.3f + 0.68f * get ("room");
        p.damping = 0.45f;
        p.wetLevel = rv * 0.45f;
        p.dryLevel = 1.0f - rv * 0.3f;
        p.width = 1.0f;
        reverb.setParameters (p);
        reverb.processStereo (wetL.data(), wetR.data(), n);
    }
    const float vol = get ("vol") * 0.5f;
    {
        float pk = 0;
        for (int i = 0; i < n; ++i) pk = jmax (pk, std::abs (wetL[(size_t) i]), std::abs (wetR[(size_t) i]));
        silentSamples = (count == 0 && pk < 1.0e-5f) ? silentSamples + n : 0.0;
    }
    out.addFrom (0, start, wetL.data(), n, vol);
    out.addFrom (out.getNumChannels() > 1 ? 1 : 0, start, wetR.data(), n, vol);
}

// ============================================================================
// Cajas de ritmos
// ============================================================================
float DrumMachine::Svf::process (float x, float g, float k, int mode) { return svf (ic1, ic2, x, g, k, mode); }

DrumMachine::DrumMachine (Model m) : model (m)
{
    initParams();
    const auto pr = getPresets();
    if (! pr.empty()) applyPreset (pr.front().name);
}

String DrumMachine::getTypeName() const { return model == m808 ? "Caja de ritmos 808" : model == m909 ? "Caja de ritmos 909" : "Caja de ritmos 707"; }
String DrumMachine::getTypeId() const { return model == m808 ? "dm808" : model == m909 ? "dm909" : "dm707"; }

const std::vector<SynthParamInfo>& DrumMachine::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = {
        P ("vol", "Volumen", 0, 1, 0.8f, "", 0, 2, "General"),
        P ("tune", "Afinacion general", -12, 12, 0, "st", 0, 1, "General"),
        P ("decay", "Decaimiento general", 0.25f, 2.5f, 1, "x", 1, 2, "General"),
        P ("accent", "Acento (velocidad)", 0, 1, 0.6f, "", 0, 2, "General"),
        P ("crush", "Bits (707 digital)", 0, 1, 0, "", 0, 2, "General"),
        P ("kLvl", "Nivel", 0, 1, 0.9f, "", 0, 2, "Bombo"),
        P ("kTune", "Afinacion", -12, 12, 0, "st", 0, 1, "Bombo"),
        P ("kDec", "Decaimiento", 0.05f, 3, 0.5f, "s", 0.5f, 2, "Bombo"),
        P ("kClick", "Ataque / click", 0, 1, 0.3f, "", 0, 2, "Bombo"),
        P ("kDrive", "Saturacion", 0, 1, 0.1f, "", 0, 2, "Bombo"),
        P ("sLvl", "Nivel", 0, 1, 0.8f, "", 0, 2, "Caja"),
        P ("sTune", "Afinacion", -12, 12, 0, "st", 0, 1, "Caja"),
        P ("sTone", "Tono (cuerpo)", 0, 1, 0.5f, "", 0, 2, "Caja"),
        P ("sSnap", "Bordonero (snappy)", 0, 1, 0.6f, "", 0, 2, "Caja"),
        P ("sDec", "Decaimiento", 0.05f, 1, 0.2f, "s", 0, 2, "Caja"),
        P ("cLvl", "Nivel palmas", 0, 1, 0.75f, "", 0, 2, "Palmas"),
        P ("cDec", "Cola palmas", 0.05f, 1, 0.2f, "s", 0, 2, "Palmas"),
        P ("hLvl", "Nivel", 0, 1, 0.6f, "", 0, 2, "Charles y platos"),
        P ("hDec", "Charles cerrado", 0.01f, 0.3f, 0.05f, "s", 0, 3, "Charles y platos"),
        P ("ohDec", "Charles abierto", 0.05f, 1.5f, 0.35f, "s", 0, 2, "Charles y platos"),
        P ("hTone", "Brillo", 0, 1, 0.5f, "", 0, 2, "Charles y platos"),
        P ("cyLvl", "Nivel platos", 0, 1, 0.5f, "", 0, 2, "Charles y platos"),
        P ("cyDec", "Cola platos", 0.2f, 4, 1.2f, "s", 0, 2, "Charles y platos"),
        P ("tLvl", "Nivel", 0, 1, 0.7f, "", 0, 2, "Toms y percusion"),
        P ("tTune", "Afinacion toms", -12, 12, 0, "st", 0, 1, "Toms y percusion"),
        P ("tDec", "Decaimiento toms", 0.05f, 2, 0.4f, "s", 0, 2, "Toms y percusion"),
        P ("pLvl", "Nivel percusion", 0, 1, 0.6f, "", 0, 2, "Toms y percusion"),
        // (al final: los indices de los parametros anteriores se usan directamente en el render)
        C ("keymap", "Teclado", { "Por octava (Do = bombo en todas)", "General MIDI (bombo en nota 36)" }, 0, "General"),
    };
    return info;
}

std::vector<SynthPresetValues> DrumMachine::getPresets() const
{
    if (model == m808)
        return {
            { "808 clasico", PV { { "kDec", 0.6f }, { "kClick", 0.1f }, { "kDrive", 0.05f }, { "sTone", 0.55f }, { "sSnap", 0.5f }, { "sDec", 0.18f }, { "hDec", 0.045f } } },
            { "808 trap (bombo largo)", PV { { "kDec", 2.2f }, { "kTune", -3 }, { "kClick", 0.15f }, { "kDrive", 0.3f }, { "sSnap", 0.75f }, { "sDec", 0.15f },
                                             { "hDec", 0.03f }, { "hTone", 0.7f } } },
            { "808 Miami bass", PV { { "kDec", 1.6f }, { "kTune", -5 }, { "kDrive", 0.4f }, { "kLvl", 1 }, { "sTone", 0.4f }, { "cLvl", 0.85f } } },
            { "808 electro", PV { { "kDec", 0.35f }, { "kClick", 0.4f }, { "sTone", 0.7f }, { "sSnap", 0.8f }, { "hDec", 0.06f }, { "tDec", 0.6f } } },
            { "808 reggaeton", PV { { "kDec", 0.9f }, { "kTune", -2 }, { "kDrive", 0.2f }, { "sTone", 0.45f }, { "sSnap", 0.85f }, { "sDec", 0.22f }, { "cLvl", 0.9f } } },
        };
    if (model == m909)
        return {
            { "909 house", PV { { "kDec", 0.45f }, { "kClick", 0.55f }, { "kDrive", 0.25f }, { "sTone", 0.45f }, { "sSnap", 0.7f }, { "sDec", 0.22f }, { "hDec", 0.05f },
                                { "ohDec", 0.4f } } },
            { "909 techno duro", PV { { "kDec", 0.55f }, { "kClick", 0.8f }, { "kDrive", 0.6f }, { "kTune", -1 }, { "sSnap", 0.85f }, { "hDec", 0.035f }, { "hTone", 0.75f } } },
            { "909 garage", PV { { "kDec", 0.35f }, { "kClick", 0.4f }, { "sTone", 0.6f }, { "sSnap", 0.6f }, { "sDec", 0.15f }, { "ohDec", 0.25f } } },
            { "909 trance", PV { { "kDec", 0.5f }, { "kClick", 0.65f }, { "kDrive", 0.4f }, { "cyDec", 2.2f }, { "ohDec", 0.5f } } },
        };
    return {
        { "707 pop 80s", PV { { "crush", 0.45f }, { "kDec", 0.3f }, { "kClick", 0.35f }, { "sTone", 0.6f }, { "sSnap", 0.65f }, { "sDec", 0.2f }, { "hDec", 0.05f } } },
        { "707 freestyle", PV { { "crush", 0.4f }, { "kDec", 0.4f }, { "kTune", 1 }, { "sSnap", 0.8f }, { "cLvl", 0.9f }, { "pLvl", 0.75f } } },
        { "707 lo-fi", PV { { "crush", 0.85f }, { "kDec", 0.35f }, { "sDec", 0.25f }, { "hTone", 0.3f }, { "tDec", 0.5f } } },
    };
}

int DrumMachine::drumForNote (int note)
{
    switch (note)
    {
        case 35: case 36: return kick;
        case 37: return rim;
        case 38: case 40: return snare;
        case 39: return clap;
        case 41: case 43: return lowTom;
        case 45: case 47: return midTom;
        case 48: case 50: return hiTom;
        case 42: case 44: return closedHat;
        case 46: return openHat;
        case 49: case 52: case 55: case 57: return crash;
        case 51: case 53: case 59: return ride;
        case 54: return tamb;
        case 56: return cowbell;
        case 62: case 63: return congaHi;
        case 64: return congaLow;
        case 70: return maracas;
        case 75: return claves;
        default: break;
    }
    static const int fold[12] = { kick, rim, snare, clap, snare, lowTom, closedHat, midTom, closedHat, hiTom, openHat, crash };
    return fold[((note - 36) % 12 + 12) % 12];
}

int DrumMachine::noteForDrum (int d)
{
    static const int notes[numDrums] = { 36, 37, 38, 39, 41, 45, 48, 42, 46, 49, 51, 56, 75, 70, 54, 64, 62 };
    return notes[jlimit (0, (int) numDrums - 1, d)];
}

String DrumMachine::drumName (int d)
{
    static const char* names[numDrums] = { "Bombo", "Aro", "Caja", "Palmas", "Tom grave", "Tom medio", "Tom agudo", "Charles cerrado", "Charles abierto",
                                           "Crash", "Ride", "Cencerro", "Claves", "Maracas", "Pandereta", "Conga grave", "Conga aguda" };
    return names[jlimit (0, (int) numDrums - 1, d)];
}

std::array<int, 16> DrumMachine::padLayout()
{
    return { kick, snare, closedHat, openHat, clap, rim, lowTom, midTom, hiTom, crash, ride, cowbell, claves, maracas, tamb, congaHi };
}

int DrumMachine::drumForKey (int note, int keymap)
{
    if (keymap == 1) return drumForNote (note);
    // Por octava: los 12 sonidos principales en cada octava (sirve con cualquier octava del teclado)
    static const int octave[12] = { kick, rim, snare, clap, closedHat, lowTom, openHat, midTom, cowbell, hiTom, crash, ride };
    return octave[((note % 12) + 12) % 12];
}

void DrumMachine::noteOn (int note, int velocity, int)
{
    // notas 0-15 = los 16 pads de la MPC dirigidos a esta caja de ritmos (orden de padLayout)
    const int d = note < 16 ? padLayout()[(size_t) note] : drumForKey (note, (int) get ("keymap"));
    auto& h = hits[(size_t) d];
    h = Hit();
    h.on = true;
    const float acc = get ("accent");
    h.vel = (1.0f - acc) + acc * jlimit (0.0f, 1.0f, velocity / 127.0f);
    for (auto& p : h.ph) p = 0.0;
    if (d == closedHat) hits[(size_t) openHat].choke = 0.0f; // el cerrado corta al abierto
}

void DrumMachine::allNotesOff()
{
    for (auto& h : hits) h = Hit();
    active = 0;
}

float DrumMachine::renderDrum (int d, Hit& h)
{
    const double t = (double) h.t / sr;
    const float decayMul = get (2 /*decay*/);
    const double tuneMul = std::pow (2.0, get (1 /*tune*/) / 12.0);
    const float noise = rng.nextFloat() * 2.0f - 1.0f;
    const bool is909 = model == m909, is707 = model == m707;
    auto env = [&] (double tau) { return (float) std::exp (-t / jmax (1.0e-4, tau * decayMul)); };
    auto sine = [&] (int i, double f) { const float s = (float) std::sin (twoPi * h.ph[i]); h.ph[i] += f / sr; h.ph[i] -= std::floor (h.ph[i]); return s; };
    auto metallic = [&] (double mul) {
        static const double fr[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
        float s = 0;
        for (int i = 0; i < 6; ++i)
        {
            s += h.ph[i] < 0.5 ? 1.0f : -1.0f;
            h.ph[i] += fr[i] * mul * tuneMul / sr;
            h.ph[i] -= std::floor (h.ph[i]);
        }
        return s / 6.0f;
    };
    float out = 0, e = 1;
    switch (d)
    {
        case kick:
        {
            const double base = (is909 ? 52.0 : is707 ? 58.0 : 48.0) * std::pow (2.0, get (6 /*kTune*/) / 12.0) * tuneMul;
            const double sweep = is909 ? 4.5 : is707 ? 3.0 : 2.2, tauP = is909 ? 0.012 : is707 ? 0.008 : 0.02;
            const double f = base * (1.0 + (sweep - 1.0) * std::exp (-t / tauP));
            e = env (get (7 /*kDec*/) * (is909 ? 0.6 : is707 ? 0.5 : 1.0));
            out = sine (0, f) * e;
            const float click = get (8 /*kClick*/);
            if (t < 0.004) out += click * (is909 ? noise * 0.7f : 0.6f) * (float) (1.0 - t / 0.004);
            const float drive = get (9 /*kDrive*/);
            if (drive > 0) out = std::tanh (out * (1.0f + drive * 5.0f)) / std::tanh (1.0f + drive * 5.0f);
            out *= get (5 /*kLvl*/) * 1.1f;
            break;
        }
        case snare:
        {
            const double tm = std::pow (2.0, get (11 /*sTune*/) / 12.0) * tuneMul;
            const double drop = 1.0 + (is909 ? 0.3 : 0.1) * std::exp (-t / 0.01);
            const float tone = get (12 /*sTone*/);
            const float body = (sine (0, 180.0 * tm * drop) * 0.6f + sine (1, 330.0 * tm * drop) * 0.4f) * env (0.07 + 0.05 * tone);
            const float hpN = h.f2.process (noise, gOf (is909 ? 1800.0 : 2500.0, sr), 1.2f, 2);
            const float nz = hpN * env (get (14 /*sDec*/) * (is909 ? 1.3 : 1.0)) * get (13 /*sSnap*/) * (is909 ? 1.3f : 1.0f);
            e = env (get (14 /*sDec*/) * 1.5);
            out = (body * (0.5f + tone) + nz) * get (10 /*sLvl*/);
            break;
        }
        case clap:
        {
            const float bp = h.f1.process (noise, gOf (1200.0 * tuneMul, sr), 0.7f, 1);
            float burst = 0;
            for (int k = 0; k < 3; ++k)
            {
                const double tk = t - k * 0.011;
                if (tk >= 0 && tk < 0.011) burst = jmax (burst, (float) std::exp (-tk / 0.003));
            }
            const double tt = t - 0.033;
            const float tail = tt >= 0 ? (float) std::exp (-tt / (get (16 /*cDec*/) * decayMul)) : 0.0f;
            e = t < 0.04 ? 1.0f : tail;
            out = bp * (burst + tail * 0.8f) * get (15 /*cLvl*/) * 2.2f;
            break;
        }
        case rim:
        {
            e = env (is909 ? 0.012 : 0.009);
            out = (sine (0, 1700.0 * tuneMul) * 0.7f + sine (1, 480.0 * tuneMul) * 0.4f + (model == m808 ? 0.0f : noise * 0.3f)) * e * get (26 /*pLvl*/);
            break;
        }
        case lowTom: case midTom: case hiTom:
        {
            const double f0 = (d == lowTom ? 90.0 : d == midTom ? 135.0 : 200.0) * (is909 ? 1.1 : 1.0) * std::pow (2.0, get (24 /*tTune*/) / 12.0) * tuneMul;
            const double f = f0 * (1.0 + 0.35 * std::exp (-t / 0.03));
            e = env (get (25 /*tDec*/));
            out = (sine (0, f) + (is909 ? noise * 0.15f * env (0.02) : 0.0f)) * e * get (23 /*tLvl*/);
            break;
        }
        case closedHat: case openHat:
        {
            const float tone = get (20 /*hTone*/);
            const float m = metallic (1.0 + tone * 0.6);
            const float src = model == m808 ? m : m * 0.5f + noise * 0.5f;
            const float bpv = h.f1.process (src, gOf (8000.0 + tone * 4000.0, sr), 1.0f, 1);
            const float hpv = h.f2.process (bpv, gOf (7000.0, sr), 1.4f, 2);
            e = env (d == closedHat ? get (18 /*hDec*/) : get (19 /*ohDec*/)) * h.choke;
            if (d == openHat && h.choke < 1.0f) h.choke *= 0.995f;
            out = hpv * e * get (17 /*hLvl*/) * 2.5f;
            break;
        }
        case crash: case ride:
        {
            const float m = metallic (d == ride ? 1.35 : 1.0);
            const float src = d == ride ? m * 0.8f + noise * 0.2f : m * 0.45f + noise * 0.55f;
            const float hpv = h.f1.process (src, gOf (d == ride ? 6000.0 : 4500.0, sr), 1.0f, 2);
            e = env (get (22 /*cyDec*/) * (d == ride ? 1.2 : 1.0) * (is707 ? 0.6 : 1.0));
            out = hpv * e * get (21 /*cyLvl*/) * 1.6f;
            break;
        }
        case cowbell:
        {
            const float sq = (sine (0, 540.0 * tuneMul) > 0 ? 0.5f : -0.5f) + (sine (1, 800.0 * tuneMul) > 0 ? 0.5f : -0.5f);
            const float bp = h.f1.process (sq, gOf (900.0, sr), 0.6f, 1);
            e = t < 0.012 ? 1.0f : (float) std::exp (-(t - 0.012) / (0.18 * decayMul)) * 0.6f;
            out = bp * e * get (26 /*pLvl*/) * 1.4f;
            break;
        }
        case claves: e = env (0.022); out = sine (0, 2500.0 * tuneMul) * e * get (26 /*pLvl*/); break;
        case maracas: e = env (0.03); out = h.f1.process (noise, gOf (6000.0, sr), 1.2f, 2) * e * get (26 /*pLvl*/); break;
        case tamb:
        {
            float jingle = 0;
            for (int k = 0; k < 3; ++k) { const double tk = t - k * 0.02; if (tk >= 0) jingle += (float) std::exp (-tk / 0.06); }
            const float src = metallic (2.2) * 0.6f + noise * 0.4f;
            e = env (0.18);
            out = h.f1.process (src, gOf (8000.0, sr), 1.2f, 2) * jingle * 0.5f * get (26 /*pLvl*/) * 1.5f;
            break;
        }
        case congaLow: case congaHi:
        {
            const double f0 = (d == congaLow ? 250.0 : 370.0) * tuneMul;
            e = env (0.18);
            out = sine (0, f0 * (1.0 + 0.1 * std::exp (-t / 0.01))) * e * get (26 /*pLvl*/);
            break;
        }
        default: break;
    }
    ++h.t;
    if (e < 1.0e-4f && t > 0.05) h.on = false;
    return out * h.vel;
}

void DrumMachine::render (AudioBuffer<float>& out, int start, int n)
{
    const float vol = get (0 /*vol*/) * 0.7f;
    const float crush = model == m707 ? jmax (0.3f, get (4 /*crush*/)) : get (4 /*crush*/);
    const int holdN = crush > 0.0f ? 1 + (int) (crush * 2.0f) : 1;          // reduccion de frecuencia de muestreo
    const float levels = crush > 0.0f ? std::pow (2.0f, 12.0f - crush * 6.0f) : 0.0f; // 12 -> 6 bits
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    int count = 0;
    for (int d = 0; d < numDrums; ++d)
    {
        auto& h = hits[(size_t) d];
        if (! h.on) continue;
        ++count;
        // paneo fijo de cada sonido, como en las mezclas clasicas
        static const float pans[numDrums] = { 0, 0.1f, 0, -0.05f, -0.35f, 0.0f, 0.35f, 0.25f, 0.25f, -0.3f, 0.3f, -0.2f, 0.2f, 0.3f, -0.25f, -0.2f, 0.2f };
        const float gl = vol * (1.0f - jmax (0.0f, pans[d])), gr = vol * (1.0f + jmin (0.0f, pans[d]));
        for (int i = 0; i < n && h.on; ++i)
        {
            float s = renderDrum (d, h);
            if (levels > 0.0f)
            {
                if (h.crushCount++ % holdN == 0) h.crushHold = std::round (s * levels) / levels;
                s = h.crushHold;
            }
            L[i] += s * gl;
            R[i] += s * gr;
        }
    }
    active = count;
}

AudioBuffer<float> DrumMachine::renderHit (int drum, double rate, int velocity)
{
    const double oldSr = sr;
    prepare (rate, 512);
    const int len = (int) (rate * (drum == crash || drum == ride ? 4.0 : drum == kick ? 3.2 : 1.5));
    AudioBuffer<float> b (2, len);
    b.clear();
    {
        // dispara el sonido pedido directamente (sin depender del mapa del teclado)
        auto& h = hits[(size_t) jlimit (0, (int) numDrums - 1, drum)];
        h = Hit();
        h.on = true;
        const float acc = get ("accent");
        h.vel = (1.0f - acc) + acc * jlimit (0.0f, 1.0f, velocity / 127.0f);
    }
    for (int p = 0; p < len; p += 512)
        render (b, p, jmin (512, len - p));
    // recorta el silencio final
    int last = len - 1;
    while (last > 1000 && std::abs (b.getSample (0, last)) < 1.0e-4f && std::abs (b.getSample (1, last)) < 1.0e-4f) --last;
    b.setSize (2, last + 1, true);
    prepare (oldSr, 512);
    return b;
}

// ============================================================================
std::unique_ptr<ParamInstrument> createExtraSynth (const String& id)
{
    if (id == "ws") return std::make_unique<HybridSynth> (false);
    if (id == "la") return std::make_unique<HybridSynth> (true);
    if (id == "dm808") return std::make_unique<DrumMachine> (DrumMachine::m808);
    if (id == "dm909") return std::make_unique<DrumMachine> (DrumMachine::m909);
    if (id == "dm707") return std::make_unique<DrumMachine> (DrumMachine::m707);
    if (id == "cs01") return std::make_unique<CS01Synth>();
    if (id == "sampler") return std::make_unique<SampleChannel>();
    if (id == "fm6") return std::make_unique<FM6Synth>();
    if (id == "ob8") return std::make_unique<OB8Synth>();
    if (id == "polymemory") return std::make_unique<PolyMemorySynth>();
    if (id == "sfx") return std::make_unique<SFXSynth>();
    if (id == "latinws") return std::make_unique<LatinWavetable>();
    if (id == "thunder") return std::make_unique<ThunderDrum>();
    return createAcousticSynth (id);
}

StringArray extraSynthIds()
{
    StringArray ids { "sampler", "fm6", "ob8", "polymemory", "latinws", "thunder", "sfx", "cs01", "ws", "la", "dm808", "dm909", "dm707" };
    ids.addArray (acousticSynthIds());
    return ids;
}

String extraSynthName (const String& id)
{
    if (id == "thunder") return "TRUENO DS-4 (caja de ritmos de 4 voces estilo Perkons HD-01: secuenciador, BBD)";
    if (id == "latinws") return "LX-8 Latin Workstation (wavetable: dembow, dancehall, reggae, tropical)";
    if (id == "sfx") return "SFX Box (disparos, laseres, videojuego, risas, scratches...)";
    if (id == "ob8") return "OB-8 (8 voces analogicas, estilo Oberheim OB-8)";
    if (id == "polymemory") return "PolyMemory (6 voces x 3 VCO, estilo Memorymoog Plus, 100 programas)";
    if (id == "fm6") return "FM-6 (6 operadores, 32 algoritmos, estilo FM7/DX7)";
    if (id == "sampler") return "Sampler (muestra propia por canal, como FL)";
    if (id == "ws") return "Workstation (pianos, cuerdas, pads, coros...)";
    if (id == "la") return "Sinte LA (estilo D-50)";
    if (id == "dm808") return "Caja de ritmos 808";
    if (id == "dm909") return "Caja de ritmos 909";
    if (id == "dm707") return "Caja de ritmos 707";
    if (id == "cs01") return "Mono CS-01 (estilo Yamaha CS-01)";
    if (auto a = acousticSynthName (id); a.isNotEmpty()) return a;
    return id;
}
}

// ============================================================================
// Mono CS-01
// ============================================================================
namespace syntri::seq
{
using namespace juce;

namespace
{
    SynthParamInfo P2 (const String& id, const char* name, float mn, float mx, float def, const char* unit, float skew, int dec, const char* group)
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; p.decimals = dec; p.group = group;
        return p;
    }
    SynthParamInfo C2 (const String& id, const char* name, StringArray items, int def, const char* group)
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.choices = items; p.min = 0; p.max = (float) items.size() - 1; p.def = (float) def; p.decimals = 0; p.group = group;
        return p;
    }
    inline double blep2 (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    using PV2 = std::vector<std::pair<String, float>>;
}

CS01Synth::CS01Synth()
{
    initParams();
    applyPreset (getPresets().front().name);
}

const std::vector<SynthParamInfo>& CS01Synth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = {
        C2 ("feet", "Pies (FEET)", { "32'", "16'", "8'", "4'" }, 2, "VCO"),
        C2 ("wave", "Forma de onda", { "Sierra", "Cuadrada", "Pulso", "PWM (LFO)" }, 0, "VCO"),
        P2 ("pw", "Ancho de pulso (PW)", 0.05f, 0.5f, 0.25f, "", 0, 2, "VCO"),
        P2 ("tune", "Afinacion (TUNE)", -100, 100, 0, "ct", 0, 0, "VCO"),
        P2 ("gliss", "Glissando", 0, 2, 0, "s", 0.3f, 3, "VCO"),
        P2 ("drift", "Deriva analogica", 0, 1, 0.3f, "", 0, 2, "VCO"),
        P2 ("bend", "Rango del pitch bend", 0, 12, 2, "st", 0, 0, "VCO"),
        P2 ("lfoSpeed", "Velocidad (SPEED)", 0.1f, 30, 5, "Hz", 3, 2, "LFO / Modulacion"),
        C2 ("lfoWave", "Forma del LFO", { "Triangulo", "Cuadrada", "Sample & hold" }, 0, "LFO / Modulacion"),
        P2 ("modVco", "Modulacion al VCO", 0, 1, 0.0f, "", 0, 2, "LFO / Modulacion"),
        P2 ("modVcf", "Modulacion al VCF", 0, 1, 0.0f, "", 0, 2, "LFO / Modulacion"),
        P2 ("modPwm", "Modulacion del PWM", 0, 1, 0.5f, "", 0, 2, "LFO / Modulacion"),
        P2 ("cutoff", "Corte (CUTOFF)", 30, 16000, 2500, "Hz", 900, 0, "VCF"),
        P2 ("reso", "Resonancia", 0, 1, 0.2f, "", 0, 2, "VCF"),
        P2 ("egVcf", "Profundidad EG", -1, 1, 0.4f, "", 0, 2, "VCF"),
        P2 ("kbd", "Seguimiento de teclado", 0, 1, 0.5f, "", 0, 2, "VCF"),
        P2 ("bcVcf", "Soplido al VCF (BC)", 0, 1, 0, "", 0, 2, "VCF"),
        C2 ("vcaMode", "VCA", { "EG", "Soplido (BC)" }, 0, "VCA / EG"),
        P2 ("A", "Ataque", 0.001f, 5, 0.005f, "s", 0.3f, 3, "VCA / EG"),
        P2 ("D", "Decaimiento", 0.005f, 5, 0.4f, "s", 0.6f, 3, "VCA / EG"),
        P2 ("S", "Sostenido", 0, 1, 0.7f, "", 0, 2, "VCA / EG"),
        P2 ("R", "Relajacion", 0.005f, 5, 0.2f, "s", 0.6f, 3, "VCA / EG"),
        P2 ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2, "VCA / EG"),
    };
    return info;
}

std::vector<SynthPresetValues> CS01Synth::getPresets() const
{
    return {
        { "Lead de sierra", PV2 { { "feet", 2 }, { "wave", 0 }, { "cutoff", 3200 }, { "reso", 0.25f }, { "egVcf", 0.35f }, { "A", 0.005f }, { "D", 0.5f }, { "S", 0.8f },
                                  { "R", 0.25f }, { "modVco", 0.12f }, { "lfoSpeed", 5.5f }, { "gliss", 0.05f } } },
        { "Bajo grueso 16'", PV2 { { "feet", 1 }, { "wave", 0 }, { "cutoff", 520 }, { "reso", 0.3f }, { "egVcf", 0.55f }, { "A", 0.002f }, { "D", 0.35f }, { "S", 0.4f },
                                   { "R", 0.12f }, { "kbd", 0.3f } } },
        { "Sub bajo 32'", PV2 { { "feet", 0 }, { "wave", 1 }, { "cutoff", 260 }, { "reso", 0.05f }, { "egVcf", 0.2f }, { "A", 0.004f }, { "D", 1.0f }, { "S", 0.9f },
                                { "R", 0.15f } } },
        { "Bajo de pulso", PV2 { { "feet", 1 }, { "wave", 2 }, { "pw", 0.18f }, { "cutoff", 900 }, { "reso", 0.4f }, { "egVcf", 0.6f }, { "A", 0.002f }, { "D", 0.25f },
                                 { "S", 0.3f }, { "R", 0.1f } } },
        { "Acid mono", PV2 { { "feet", 1 }, { "wave", 0 }, { "cutoff", 380 }, { "reso", 0.85f }, { "egVcf", 0.8f }, { "A", 0.002f }, { "D", 0.18f }, { "S", 0.0f },
                             { "R", 0.08f }, { "gliss", 0.06f } } },
        { "Lead de PWM", PV2 { { "feet", 2 }, { "wave", 3 }, { "pw", 0.3f }, { "modPwm", 0.7f }, { "lfoSpeed", 1.8f }, { "cutoff", 4000 }, { "reso", 0.15f },
                               { "egVcf", 0.2f }, { "A", 0.01f }, { "S", 0.85f }, { "R", 0.3f } } },
        { "Cuerdas mono (PWM lento)", PV2 { { "feet", 2 }, { "wave", 3 }, { "modPwm", 0.9f }, { "lfoSpeed", 0.6f }, { "cutoff", 2200 }, { "egVcf", 0.1f },
                                            { "A", 0.35f }, { "D", 1.0f }, { "S", 0.9f }, { "R", 0.8f }, { "modVco", 0.05f } } },
        { "Trompeta (soplido)", PV2 { { "feet", 2 }, { "wave", 0 }, { "cutoff", 700 }, { "reso", 0.1f }, { "egVcf", 0.3f }, { "bcVcf", 0.8f }, { "A", 0.03f }, { "S", 0.9f },
                                      { "R", 0.15f }, { "modVco", 0.08f }, { "lfoSpeed", 5.2f } } },
        { "Flauta", PV2 { { "feet", 3 }, { "wave", 1 }, { "cutoff", 1500 }, { "reso", 0.0f }, { "egVcf", 0.15f }, { "A", 0.06f }, { "S", 0.9f }, { "R", 0.2f },
                          { "modVco", 0.1f }, { "lfoSpeed", 5.0f } } },
        { "Clavinet mono", PV2 { { "feet", 2 }, { "wave", 2 }, { "pw", 0.1f }, { "cutoff", 1400 }, { "reso", 0.35f }, { "egVcf", 0.7f }, { "A", 0.001f }, { "D", 0.22f },
                                 { "S", 0.0f }, { "R", 0.08f } } },
        { "Pluck de cuadrada", PV2 { { "feet", 2 }, { "wave", 1 }, { "cutoff", 900 }, { "reso", 0.3f }, { "egVcf", 0.75f }, { "A", 0.001f }, { "D", 0.3f }, { "S", 0.0f },
                                     { "R", 0.3f } } },
        { "Sirena (LFO al VCO)", PV2 { { "feet", 2 }, { "wave", 0 }, { "cutoff", 5000 }, { "modVco", 1.0f }, { "lfoSpeed", 0.7f }, { "A", 0.01f }, { "S", 1.0f },
                                       { "R", 0.4f } } },
        { "Abejorro (LFO rapido)", PV2 { { "feet", 1 }, { "wave", 0 }, { "cutoff", 1200 }, { "reso", 0.5f }, { "modVcf", 0.6f }, { "lfoSpeed", 22 }, { "A", 0.01f },
                                         { "S", 0.9f }, { "R", 0.2f } } },
        { "Burbujas (sample & hold)", PV2 { { "feet", 3 }, { "wave", 1 }, { "cutoff", 1800 }, { "reso", 0.75f }, { "modVcf", 0.8f }, { "lfoWave", 2 },
                                            { "lfoSpeed", 9 }, { "A", 0.01f }, { "S", 0.9f }, { "R", 0.5f } } },
    };
}

void CS01Synth::noteOn (int note, int velocity, int tuneSemis)
{
    held.erase (std::remove_if (held.begin(), held.end(), [note] (auto& h) { return h.first == note; }), held.end());
    held.push_back ({ note, tuneSemis });
    vel = jlimit (0.2f, 1.0f, velocity / 127.0f);
    const double f = 440.0 * std::pow (2.0, (note + tuneSemis - 69.0) / 12.0);
    target = f;
    const bool legato = gate;
    if (! legato || get ("gliss") <= 0.0f) freq = f;   // glissando solo al ligar notas (como un mono clasico)
    if (! legato || stage == 3 || stage == 0) stage = 1; // disparo simple: no se redispara al ligar
    gate = true;
}

void CS01Synth::noteOff (int note)
{
    held.erase (std::remove_if (held.begin(), held.end(), [note] (auto& h) { return h.first == note; }), held.end());
    if (held.empty())
    {
        gate = false;
        stage = 3;
    }
    else
        target = 440.0 * std::pow (2.0, (held.back().first + held.back().second - 69.0) / 12.0); // prioridad a la ultima
}

void CS01Synth::allNotesOff()
{
    held.clear();
    gate = false;
    stage = 0;
    env = 0;
    ic1 = ic2 = 0;
}

void CS01Synth::render (AudioBuffer<float>& out, int start, int n)
{
    if (stage == 0 && env <= 1.0e-5f) return;
    const int feet = (int) get ("feet"), wave = (int) get ("wave"), lfoWave = (int) get ("lfoWave"), vcaMode = (int) get ("vcaMode");
    const double octave = std::pow (2.0, (double) feet - 2.0) * std::pow (2.0, get ("tune") / 1200.0);
    const float pwBase = get ("pw"), modVco = get ("modVco"), modVcf = get ("modVcf"), modPwm = get ("modPwm");
    const float cutoff = get ("cutoff"), reso = get ("reso"), egVcf = get ("egVcf"), kbd = get ("kbd"), bcVcf = get ("bcVcf");
    const float driftAmt = get ("drift"), vol = get ("vol");
    const double glideK = get ("gliss") > 0.0f ? std::exp (-1.0 / (get ("gliss") * 0.3 * sr)) : 0.0;
    // curvas RC: el ataque apunta por encima de 1 (como un condensador que se carga) y se corta en 1
    const float aK = (float) std::exp (-1.0 / (jmax (0.0005f, get ("A")) * 0.6 * sr));
    const float dK = (float) std::exp (-1.0 / (jmax (0.001f, get ("D")) * 0.3 * sr));
    const float rK = (float) std::exp (-1.0 / (jmax (0.001f, get ("R")) * 0.3 * sr));
    const float S = get ("S");
    const double lfoInc = get ("lfoSpeed") / sr;
    const float mw = modWheel.load();
    const double bendMul = std::pow (2.0, bendSemis.load() * get ("bend") / 2.0 / 12.0); // la rueda llega en +-2 st
    const float br = breath.load();
    const float k = 2.0f - 1.98f * reso;   // amortiguamiento del filtro (resonancia casi hasta oscilar)
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    float g = 0.3f;
    for (int i = 0; i < n; ++i)
    {
        // LFO (la rueda de modulacion suma profundidad, como en el CS-01)
        lfoPh += lfoInc;
        bool wrapped = false;
        if (lfoPh >= 1.0) { lfoPh -= 1.0; wrapped = true; }
        float lfo = lfoWave == 0 ? (float) (1.0 - 4.0 * std::abs (lfoPh - 0.5)) : lfoWave == 1 ? (lfoPh < 0.5 ? 1.0f : -1.0f) : shValue;
        if (lfoWave == 2 && wrapped) shValue = rng.nextFloat() * 2.0f - 1.0f;
        const float vcoMod = jmin (1.0f, modVco + mw * 0.5f);
        // deriva analogica: paseo aleatorio lento de unos cents
        if (++driftCount >= 512)
        {
            driftCount = 0;
            driftTarget = (rng.nextFloat() * 2.0f - 1.0f) * 6.0 * driftAmt;
        }
        drift += (driftTarget - drift) * 0.0005;
        freq = target + (freq - target) * glideK;
        const double f = freq * octave * bendMul * std::pow (2.0, (vcoMod * lfo * 1.0 + drift / 100.0) / 12.0);
        const double dt = jmin (0.45, f / sr);
        // VCO con polyBLEP
        phase += dt;
        if (phase >= 1.0) phase -= 1.0;
        float osc;
        if (wave == 0)
            osc = (float) (2.0 * phase - 1.0 - blep2 (phase, dt));
        else
        {
            const double pw = wave == 1 ? 0.5 : wave == 2 ? pwBase : jlimit (0.05, 0.95, pwBase + modPwm * 0.4 * lfo);
            double p2 = phase + (1.0 - pw); p2 -= std::floor (p2);
            const double s1 = 2.0 * phase - 1.0 - blep2 (phase, dt), s2 = 2.0 * p2 - 1.0 - blep2 (p2, dt);
            osc = (float) (s1 - s2) * 0.8f;
        }
        // flanco suavizado por el circuito (paso bajo muy leve) y DC bloqueado
        dcState += 0.0005f * (osc - dcState);
        osc -= dcState;
        // EG con curvas RC
        switch (stage)
        {
            case 1: env = 1.25f + (env - 1.25f) * aK; if (env >= 1.0f) { env = 1.0f; stage = 2; } break;
            case 2: env = S + (env - S) * dK; break;
            case 3: env *= rK; if (env < 1.0e-5f) { env = 0; stage = 0; } break;
            default: break;
        }
        // VCF 12 dB/oct con saturacion tipo OTA en la realimentacion
        if ((i & 7) == 0)
        {
            const double oct = egVcf * 6.0 * env + jmin (1.0f, modVcf + mw * 0.3f) * 2.0 * lfo + kbd * (std::log2 (jmax (20.0, freq)) - std::log2 (261.63))
                             + bcVcf * 4.0 * (br - 1.0);
            const double fc = jlimit (20.0, sr * 0.42, cutoff * std::pow (2.0, oct));
            g = (float) std::tan (MathConstants<double>::pi * fc / sr);
        }
        const float x = std::tanh (osc * 0.9f);
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = std::tanh (2.0f * v1 - ic1);   // integradores que saturan como un OTA
        ic2 = 2.0f * v2 - ic2;
        float y = v2;
        // VCA (EG o soplido), con un poco de saturacion
        const float amp = vcaMode == 1 ? br * (gate ? 1.0f : env) : env;
        y = std::tanh (y * amp * 1.3f) * (0.75f + 0.25f * vel) * vol * 0.6f;
        L[i] += y;
        R[i] += y;
    }
}
}
