#include "seq/FM6Synth.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    inline double mtof (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }

    FM6Algorithm alg (std::initializer_list<const char*> edges, std::initializer_list<int> carriers, int fb)
    {
        FM6Algorithm a;
        for (auto* e : edges)
        {
            const String s (e);
            a.edges.push_back ({ s.upToFirstOccurrenceOf (">", false, false).getIntValue() - 1, s.fromFirstOccurrenceOf (">", false, false).getIntValue() - 1 });
        }
        for (int c : carriers) a.carriers.push_back (c - 1);
        a.feedbackOp = fb - 1;
        return a;
    }

    const std::vector<FM6Algorithm>& algorithms()
    {
        static const std::vector<FM6Algorithm> a {
            alg ({ "2>1", "6>5", "5>4", "4>3" }, { 1, 3 }, 6),            // 1
            alg ({ "2>1", "6>5", "5>4", "4>3" }, { 1, 3 }, 2),            // 2
            alg ({ "3>2", "2>1", "6>5", "5>4" }, { 1, 4 }, 6),            // 3
            alg ({ "3>2", "2>1", "6>5", "5>4" }, { 1, 4 }, 4),            // 4
            alg ({ "2>1", "4>3", "6>5" }, { 1, 3, 5 }, 6),                // 5
            alg ({ "2>1", "4>3", "6>5" }, { 1, 3, 5 }, 5),                // 6
            alg ({ "2>1", "4>3", "5>3", "6>5" }, { 1, 3 }, 6),            // 7
            alg ({ "2>1", "4>3", "5>3", "6>5" }, { 1, 3 }, 4),            // 8
            alg ({ "2>1", "4>3", "5>3", "6>5" }, { 1, 3 }, 2),            // 9
            alg ({ "3>2", "2>1", "5>4", "6>4" }, { 1, 4 }, 3),            // 10
            alg ({ "3>2", "2>1", "5>4", "6>4" }, { 1, 4 }, 6),            // 11
            alg ({ "2>1", "4>3", "5>3", "6>3" }, { 1, 3 }, 2),            // 12
            alg ({ "2>1", "4>3", "5>3", "6>3" }, { 1, 3 }, 6),            // 13
            alg ({ "2>1", "4>3", "5>4", "6>4" }, { 1, 3 }, 6),            // 14
            alg ({ "2>1", "4>3", "5>4", "6>4" }, { 1, 3 }, 2),            // 15
            alg ({ "2>1", "3>1", "5>1", "4>3", "6>5" }, { 1 }, 6),        // 16
            alg ({ "2>1", "3>1", "5>1", "4>3", "6>5" }, { 1 }, 2),        // 17
            alg ({ "2>1", "3>1", "4>1", "5>4", "6>5" }, { 1 }, 3),        // 18
            alg ({ "3>2", "2>1", "6>4", "6>5" }, { 1, 4, 5 }, 6),         // 19
            alg ({ "3>1", "3>2", "5>4", "6>4" }, { 1, 2, 4 }, 3),         // 20
            alg ({ "3>1", "3>2", "6>4", "6>5" }, { 1, 2, 4, 5 }, 3),      // 21
            alg ({ "2>1", "6>3", "6>4", "6>5" }, { 1, 3, 4, 5 }, 6),      // 22
            alg ({ "3>2", "6>4", "6>5" }, { 1, 2, 4, 5 }, 6),             // 23
            alg ({ "6>3", "6>4", "6>5" }, { 1, 2, 3, 4, 5 }, 6),          // 24
            alg ({ "6>4", "6>5" }, { 1, 2, 3, 4, 5 }, 6),                 // 25
            alg ({ "3>2", "5>4", "6>4" }, { 1, 2, 4 }, 6),                // 26
            alg ({ "3>2", "5>4", "6>4" }, { 1, 2, 4 }, 3),                // 27
            alg ({ "2>1", "4>3", "5>4" }, { 1, 3, 6 }, 5),                // 28
            alg ({ "4>3", "6>5" }, { 1, 2, 3, 5 }, 6),                    // 29
            alg ({ "4>3", "5>4" }, { 1, 2, 3, 6 }, 5),                    // 30
            alg ({ "6>5" }, { 1, 2, 3, 4, 5 }, 6),                        // 31
            alg ({}, { 1, 2, 3, 4, 5, 6 }, 6),                            // 32
        };
        return a;
    }

    SynthParamInfo P (const String& id, const String& name, float mn, float mx, float def, const String& unit, float skew, int dec, const String& group)
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; p.decimals = dec; p.group = group;
        return p;
    }
}

const FM6Algorithm& fm6Algorithm (int i) { return algorithms()[(size_t) jlimit (0, 31, i)]; }

FM6Synth::FM6Synth() { initParams(); presetName = "Init"; }

String FM6Synth::categoryOf (const String& n) { return n.contains (" - ") ? n.upToFirstOccurrenceOf (" - ", false, false) : String ("OTROS"); }

const std::vector<SynthParamInfo>& FM6Synth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        std::vector<SynthParamInfo> v;
        StringArray algs;
        for (int i = 1; i <= 32; ++i) algs.add ("Algoritmo " + String (i));
        auto a = P ("alg", "Algoritmo", 0, 31, 0, "", 0, 0, "Global");
        a.choices = algs;
        v.push_back (a);
        v.push_back (P ("fb", "Realimentacion", 0, 7, 0, "", 0, 1, "Global"));
        for (int o = 1; o <= 6; ++o)
        {
            const String k (o), g ("OP" + k);
            v.push_back (P ("r" + k, "Ratio", 0.5f, 16, 1, "", 3, 2, g));
            v.push_back (P ("d" + k, "Desafinacion", -50, 50, 0, "ct", 0, 0, g));
            v.push_back (P ("l" + k, "Nivel", 0, 99, o == 1 ? 99.0f : 0.0f, "", 0, 0, g));
            v.push_back (P ("a" + k, "Ataque", 0.001f, 10, 0.002f, "s", 0.3f, 3, g));
            v.push_back (P ("dc" + k, "Caida", 0.01f, 20, 1, "s", 1, 2, g));
            v.push_back (P ("s" + k, "Sostenido", 0, 1, o == 1 ? 0.8f : 0.5f, "", 0, 2, g));
            v.push_back (P ("rl" + k, "Liberacion", 0.005f, 10, 0.3f, "s", 0.5f, 3, g));
            v.push_back (P ("v" + k, "Velocidad", 0, 1, 0.3f, "", 0, 2, g));
        }
        v.push_back (P ("tr", "Transposicion", -24, 24, 0, "st", 0, 0, "Global"));
        v.push_back (P ("lfor", "LFO velocidad", 0.1f, 12, 5.5f, "Hz", 0, 1, "Global"));
        v.push_back (P ("lfop", "LFO tono", 0, 100, 0, "ct", 0, 0, "Global"));
        v.push_back (P ("lfoa", "LFO amplitud", 0, 1, 0, "", 0, 2, "Global"));
        auto m = P ("mono", "Modo", 0, 1, 0, "", 0, 0, "Global");
        m.choices = { "Polifonico", "Monofonico" };
        v.push_back (m);
        v.push_back (P ("glide", "Portamento", 0, 1, 0, "s", 0.2f, 3, "Global"));
        v.push_back (P ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2, "Global"));
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> FM6Synth::getPresets() const
{
    using V = std::vector<std::pair<String, float>>;
    // o (n, ratio, nivel, ataque, caida, sostenido, liberacion, velocidad, desafinacion)
    auto o = [] (int n, float r, float l, float a, float d, float s, float rl, float vs = 0.3f, float det = 0) {
        const String k (n);
        return V { { "r" + k, r }, { "l" + k, l }, { "a" + k, a }, { "dc" + k, d }, { "s" + k, s }, { "rl" + k, rl }, { "v" + k, vs }, { "d" + k, det } };
    };
    auto mk = [] (const String& name, int algNo, float fb, std::initializer_list<V> ops, V extra = {}) {
        SynthPresetValues p;
        p.name = name;
        p.values.push_back ({ "alg", (float) algNo - 1 });
        p.values.push_back ({ "fb", fb });
        for (auto& x : ops) p.values.insert (p.values.end(), x.begin(), x.end());
        p.values.insert (p.values.end(), extra.begin(), extra.end());
        return p;
    };
    return {
        mk ("Init", 1, 0, { o (1, 1, 99, 0.002f, 1, 0.8f, 0.3f) }),
        // PIANOS
        mk ("PIANO - Piano electrico de puas", 5, 3, { o (1, 1, 99, 0.001f, 3.2f, 0, 0.5f, 0.5f, 3), o (2, 1, 66, 0.001f, 1.6f, 0, 0.4f, 0.8f),
                                                     o (3, 1, 92, 0.001f, 3.0f, 0, 0.5f, 0.5f, -3), o (4, 14, 58, 0.001f, 0.25f, 0, 0.2f, 0.95f),
                                                     o (5, 1, 80, 0.001f, 2.6f, 0, 0.5f, 0.4f, 6), o (6, 1, 60, 0.001f, 1.2f, 0, 0.4f, 0.6f) }),
        mk ("PIANO - Piano electrico suave", 5, 1, { o (1, 1, 99, 0.002f, 3.5f, 0, 0.6f, 0.4f), o (2, 1, 58, 0.002f, 2, 0, 0.5f, 0.6f),
                                                   o (3, 1, 85, 0.002f, 3.5f, 0, 0.6f, 0.4f, 4), o (4, 3, 45, 0.001f, 0.6f, 0, 0.3f, 0.7f) }),
        mk ("PIANO - Piano FM brillante", 3, 4, { o (1, 1, 99, 0.001f, 3, 0, 0.5f, 0.5f), o (2, 2, 70, 0.001f, 1.5f, 0, 0.4f, 0.7f), o (3, 3, 62, 0.001f, 0.6f, 0, 0.3f, 0.8f),
                                                o (4, 1, 90, 0.001f, 2.8f, 0, 0.5f, 0.5f, 5), o (5, 1, 68, 0.001f, 1.2f, 0, 0.4f, 0.7f), o (6, 7, 50, 0.001f, 0.2f, 0, 0.2f, 0.8f) }),
        mk ("PIANO - Clavinet FM", 1, 5, { o (1, 1, 99, 0.001f, 1.0f, 0.25f, 0.06f, 0.5f), o (2, 3, 76, 0.001f, 0.5f, 0.2f, 0.06f, 0.7f),
                                         o (3, 1, 85, 0.001f, 0.8f, 0.2f, 0.06f, 0.5f, 5), o (4, 5, 60, 0.001f, 0.2f, 0, 0.05f, 0.8f) }),
        mk ("PIANO - Clave (harpsichord)", 5, 2, { o (1, 1, 99, 0.001f, 1.8f, 0, 0.2f), o (2, 4, 72, 0.001f, 0.9f, 0, 0.2f, 0.4f),
                                                 o (3, 2, 85, 0.001f, 1.5f, 0, 0.2f), o (4, 7, 65, 0.001f, 0.5f, 0, 0.1f), o (5, 1, 70, 0.001f, 1.2f, 0, 0.2f, 0.3f, 7), o (6, 9, 50, 0.001f, 0.3f, 0, 0.1f) }),
        // BAJOS
        mk ("BAJO - Bajo solido", 1, 5, { o (1, 0.5f, 99, 0.001f, 1.2f, 0.6f, 0.08f), o (2, 0.5f, 82, 0.001f, 0.35f, 0.25f, 0.1f, 0.6f),
                                        o (3, 1, 70, 0.001f, 0.25f, 0.1f, 0.1f), o (4, 1, 60, 0.001f, 0.3f, 0.2f, 0.1f) }, { { "mono", 1 }, { "glide", 0.02f } }),
        mk ("BAJO - Bajo slap", 1, 4, { o (1, 1, 99, 0.001f, 0.8f, 0.3f, 0.08f), o (2, 3, 80, 0.001f, 0.08f, 0, 0.08f, 0.9f),
                                      o (3, 1, 66, 0.001f, 0.3f, 0, 0.1f), o (4, 7, 55, 0.001f, 0.03f, 0, 0.05f) }, { { "mono", 1 } }),
        mk ("BAJO - Bajo de madera", 16, 3, { o (1, 1, 99, 0.002f, 1.5f, 0.3f, 0.15f, 0.4f), o (2, 1, 70, 0.002f, 0.4f, 0.1f, 0.1f, 0.6f),
                                            o (3, 2, 55, 0.002f, 0.2f, 0, 0.1f), o (5, 0.5f, 60, 0.002f, 0.6f, 0.1f, 0.1f) }, { { "mono", 1 } }),
        mk ("BAJO - Sub FM", 1, 0, { o (1, 0.5f, 99, 0.002f, 3, 0.9f, 0.15f), o (2, 0.5f, 52, 0.001f, 0.1f, 0, 0.1f, 0.5f) }, { { "mono", 1 }, { "glide", 0.04f } }),
        mk ("BAJO - Bajo sintetico 80s", 1, 6, { o (1, 0.5f, 99, 0.001f, 0.9f, 0.5f, 0.06f), o (2, 0.5f, 85, 0.001f, 0.2f, 0.1f, 0.06f, 0.7f),
                                               o (3, 0.5f, 90, 0.001f, 1.0f, 0.5f, 0.06f, 0.4f, 7), o (4, 1, 74, 0.001f, 0.12f, 0, 0.06f, 0.7f) }, { { "mono", 1 } }),
        // CAMPANAS
        mk ("CAMPANA - Campanas tubulares", 5, 0, { o (1, 1, 99, 0.001f, 6, 0, 3), o (2, 3.5f, 78, 0.001f, 4, 0, 3), o (3, 1, 85, 0.001f, 5, 0, 3, 0.3f, 4),
                                                  o (4, 5.19f, 66, 0.001f, 3, 0, 3), o (5, 2, 70, 0.001f, 4, 0, 3), o (6, 7.1f, 50, 0.001f, 2, 0, 2) }),
        mk ("CAMPANA - Celesta", 5, 0, { o (1, 2, 99, 0.001f, 1.8f, 0, 0.8f), o (2, 7, 60, 0.001f, 0.5f, 0, 0.3f, 0.7f), o (3, 4, 80, 0.001f, 1.5f, 0, 0.8f), o (4, 11, 50, 0.001f, 0.3f, 0, 0.2f) }),
        mk ("CAMPANA - Glockenspiel", 5, 0, { o (1, 4, 99, 0.001f, 2.5f, 0, 1), o (2, 11.2f, 62, 0.001f, 0.6f, 0, 0.4f), o (3, 2, 80, 0.001f, 2, 0, 1), o (4, 9, 55, 0.001f, 0.3f, 0, 0.3f) }),
        mk ("CAMPANA - Campana de cristal", 29, 2, { o (1, 1, 92, 0.001f, 5, 0, 3), o (2, 3, 80, 0.001f, 4, 0, 3), o (3, 1, 85, 0.001f, 5, 0, 3),
                                                   o (4, 3.5f, 70, 0.001f, 3, 0, 3), o (5, 2, 80, 0.001f, 4, 0, 3), o (6, 7, 60, 0.001f, 2, 0, 2) }),
        // ORGANOS
        mk ("ORGANO - Drawbars", 32, 0, { o (1, 0.5f, 92, 0.005f, 1, 1, 0.06f), o (2, 1, 99, 0.005f, 1, 1, 0.06f), o (3, 1.5f, 80, 0.005f, 1, 1, 0.06f),
                                        o (4, 2, 85, 0.005f, 1, 1, 0.06f), o (5, 3, 75, 0.005f, 1, 1, 0.06f), o (6, 4, 70, 0.005f, 1, 1, 0.06f) }, { { "lfop", 8 } }),
        mk ("ORGANO - Organo percusivo", 32, 0, { o (1, 1, 99, 0.004f, 1, 1, 0.06f), o (2, 2, 85, 0.004f, 1, 1, 0.06f), o (3, 3, 88, 0.001f, 0.25f, 0, 0.05f),
                                                o (4, 4, 70, 0.004f, 1, 1, 0.06f), o (5, 0.5f, 85, 0.004f, 1, 1, 0.06f) }),
        mk ("ORGANO - Organo de iglesia", 32, 0, { o (1, 0.5f, 95, 0.08f, 1, 1, 0.5f), o (2, 1, 99, 0.08f, 1, 1, 0.5f), o (3, 2, 90, 0.08f, 1, 1, 0.5f),
                                                 o (4, 3, 82, 0.08f, 1, 1, 0.5f), o (5, 4, 80, 0.08f, 1, 1, 0.5f), o (6, 8, 70, 0.08f, 1, 1, 0.5f) }),
        // METALES
        mk ("METALES - Seccion de metales", 22, 6, { o (1, 1, 99, 0.05f, 0.5f, 0.85f, 0.2f), o (2, 1, 80, 0.08f, 0.6f, 0.7f, 0.2f, 0.6f),
                                                   o (3, 1, 90, 0.05f, 0.5f, 0.85f, 0.2f, 0.3f, 6), o (4, 1, 88, 0.05f, 0.5f, 0.85f, 0.2f, 0.3f, -6),
                                                   o (5, 1, 85, 0.05f, 0.5f, 0.85f, 0.2f, 0.3f, 3), o (6, 1, 75, 0.1f, 0.6f, 0.6f, 0.2f, 0.6f) }, { { "lfop", 6 } }),
        mk ("METALES - Brass sintetico", 18, 5, { o (1, 1, 99, 0.04f, 0.6f, 0.8f, 0.25f), o (2, 1, 78, 0.06f, 0.5f, 0.6f, 0.2f, 0.6f), o (3, 2, 62, 0.06f, 0.5f, 0.5f, 0.2f),
                                                o (4, 1, 70, 0.1f, 0.8f, 0.5f, 0.2f), o (5, 1, 60, 0.1f, 0.8f, 0.4f, 0.2f), o (6, 1, 55, 0.1f, 0.8f, 0.3f, 0.2f) }),
        mk ("METALES - Trompeta solista", 18, 6, { o (1, 1, 99, 0.03f, 0.4f, 0.9f, 0.12f), o (2, 1, 80, 0.04f, 0.4f, 0.7f, 0.12f, 0.7f), o (3, 3, 58, 0.04f, 0.4f, 0.4f, 0.1f),
                                                 o (4, 1, 70, 0.05f, 0.5f, 0.6f, 0.1f), o (5, 2, 55, 0.05f, 0.5f, 0.4f, 0.1f) }, { { "mono", 1 }, { "glide", 0.03f }, { "lfop", 10 } }),
        // CUERDAS / PADS
        mk ("CUERDAS - Cuerdas FM", 2, 3, { o (1, 1, 99, 0.35f, 2, 0.85f, 0.8f, 0.2f, -4), o (2, 1, 70, 0.4f, 2, 0.6f, 0.8f, 0.2f), o (3, 1, 95, 0.35f, 2, 0.85f, 0.8f, 0.2f, 5),
                                          o (4, 2, 62, 0.4f, 2, 0.6f, 0.8f), o (5, 1, 55, 0.5f, 2, 0.5f, 0.8f), o (6, 3, 45, 0.5f, 2, 0.4f, 0.8f) }, { { "lfop", 6 }, { "lfor", 5 } }),
        mk ("PAD - Pad calido", 5, 2, { o (1, 1, 92, 1.2f, 3, 0.85f, 2.0f, 0.1f), o (2, 1, 65, 1.5f, 3, 0.6f, 2.0f), o (3, 1, 90, 1.2f, 3, 0.85f, 2.0f, 0.1f, 7),
                                      o (4, 2, 55, 1.8f, 3, 0.5f, 2.0f), o (5, 0.5f, 85, 1.3f, 3, 0.85f, 2.0f, 0.1f, -6), o (6, 1, 50, 2.0f, 3, 0.5f, 2.0f) }, { { "lfop", 5 }, { "lfor", 4 } }),
        mk ("PAD - Pad de cristal", 30, 3, { o (1, 1, 90, 1.5f, 4, 0.8f, 2.5f), o (2, 2, 85, 1.5f, 4, 0.8f, 2.5f, 0.1f, 5), o (3, 1, 85, 1.2f, 4, 0.8f, 2.5f),
                                           o (4, 3.5f, 60, 2.0f, 4, 0.5f, 2.5f), o (5, 7, 45, 2.0f, 4, 0.4f, 2.5f), o (6, 4, 70, 1.5f, 4, 0.7f, 2.5f) }, { { "lfoa", 0.2f }, { "lfor", 0.5f } }),
        mk ("PAD - Coros FM", 22, 2, { o (1, 1, 95, 0.6f, 3, 0.85f, 1.2f), o (2, 1, 55, 0.6f, 3, 0.5f, 1.2f), o (3, 1, 88, 0.6f, 3, 0.85f, 1.2f, 0.2f, 6),
                                     o (4, 2, 80, 0.6f, 3, 0.8f, 1.2f, 0.2f, -6), o (5, 3, 70, 0.6f, 3, 0.7f, 1.2f), o (6, 1, 45, 0.8f, 3, 0.4f, 1.2f) }, { { "lfop", 9 }, { "lfor", 5.5f } }),
        // LEADS
        mk ("LEAD - Lead brillante", 16, 6, { o (1, 1, 99, 0.005f, 1, 0.9f, 0.15f), o (2, 1, 82, 0.005f, 1, 0.7f, 0.15f), o (3, 2, 70, 0.005f, 1, 0.6f, 0.15f),
                                            o (4, 3, 55, 0.005f, 0.6f, 0.4f, 0.1f), o (5, 1, 75, 0.005f, 1, 0.6f, 0.15f), o (6, 1, 70, 0.005f, 1, 0.6f, 0.15f) }, { { "mono", 1 }, { "glide", 0.05f }, { "lfop", 12 } }),
        mk ("LEAD - Flauta FM", 1, 2, { o (1, 1, 99, 0.06f, 1, 0.9f, 0.15f, 0.4f), o (2, 1, 50, 0.04f, 0.3f, 0.3f, 0.1f, 0.6f), o (3, 2, 40, 0.08f, 1, 0.4f, 0.15f) },
            { { "mono", 1 }, { "glide", 0.04f }, { "lfop", 14 }, { "lfor", 5 } }),
        mk ("LEAD - Lead agresivo", 1, 7, { o (1, 1, 99, 0.002f, 1, 0.9f, 0.1f), o (2, 1, 90, 0.002f, 1, 0.85f, 0.1f), o (3, 1.01f, 92, 0.002f, 1, 0.9f, 0.1f),
                                          o (4, 2, 80, 0.002f, 1, 0.8f, 0.1f), o (5, 1, 75, 0.002f, 1, 0.8f, 0.1f), o (6, 1, 80, 0.002f, 1, 0.8f, 0.1f) }, { { "mono", 1 }, { "glide", 0.06f } }),
        // MALLETS / PLUCKS
        mk ("MALLET - Marimba", 5, 0, { o (1, 1, 99, 0.001f, 0.6f, 0, 0.3f), o (2, 4, 72, 0.001f, 0.08f, 0, 0.1f, 0.8f), o (3, 3, 70, 0.001f, 0.3f, 0, 0.2f), o (4, 10, 50, 0.001f, 0.05f, 0, 0.05f) }),
        mk ("MALLET - Vibrafono", 5, 0, { o (1, 1, 99, 0.001f, 3.5f, 0, 1.2f), o (2, 4, 55, 0.001f, 0.6f, 0, 0.4f, 0.7f), o (3, 1, 75, 0.001f, 2.5f, 0, 1, 0.3f, 3), o (4, 10, 45, 0.001f, 0.2f, 0, 0.1f) },
            { { "lfoa", 0.35f }, { "lfor", 5 } }),
        mk ("MALLET - Kalimba", 5, 1, { o (1, 1, 99, 0.001f, 1.2f, 0, 0.5f), o (2, 6, 60, 0.001f, 0.15f, 0, 0.1f, 0.8f), o (3, 2.5f, 60, 0.001f, 0.4f, 0, 0.2f), o (4, 8, 45, 0.001f, 0.05f, 0, 0.05f) }),
        mk ("PLUCK - Arpa FM", 1, 2, { o (1, 1, 99, 0.001f, 2.5f, 0, 1.0f), o (2, 2, 60, 0.001f, 0.6f, 0, 0.4f, 0.7f), o (3, 1, 70, 0.001f, 2, 0, 1, 0.3f, 4), o (4, 3, 45, 0.001f, 0.3f, 0, 0.2f) }),
        mk ("PLUCK - Guitarra pulsada", 1, 4, { o (1, 1, 99, 0.001f, 1.6f, 0, 0.3f), o (2, 3, 72, 0.001f, 0.35f, 0, 0.2f, 0.8f), o (3, 1, 80, 0.001f, 1.2f, 0, 0.3f),
                                              o (4, 1, 60, 0.001f, 0.4f, 0, 0.2f), o (5, 2, 50, 0.001f, 0.2f, 0, 0.1f), o (6, 5, 40, 0.001f, 0.1f, 0, 0.1f) }),
        mk ("PLUCK - Koto FM", 1, 3, { o (1, 1, 99, 0.001f, 1.8f, 0, 0.6f), o (2, 3, 70, 0.001f, 0.5f, 0, 0.3f, 0.8f), o (3, 1, 60, 0.001f, 1.0f, 0, 0.5f), o (4, 5, 55, 0.001f, 0.2f, 0, 0.1f) }),
        // EFECTOS
        mk ("EFECTO - Ola metalica", 1, 6, { o (1, 1, 92, 1.5f, 6, 0.5f, 3), o (2, 1.41f, 85, 2.5f, 6, 0.5f, 3), o (3, 0.5f, 80, 2, 6, 0.5f, 3),
                                           o (4, 2.73f, 75, 3, 6, 0.4f, 3), o (5, 3.3f, 70, 3, 6, 0.4f, 3), o (6, 5.6f, 70, 3, 6, 0.4f, 3) }, { { "lfoa", 0.3f }, { "lfor", 0.3f } }),
        mk ("EFECTO - Ciencia ficcion", 16, 7, { o (1, 1, 92, 0.01f, 4, 0.5f, 2), o (2, 0.71f, 85, 1.5f, 4, 0.5f, 2), o (3, 3.17f, 75, 2, 4, 0.4f, 2),
                                               o (4, 1, 70, 0.5f, 4, 0.5f, 2), o (5, 7.3f, 65, 2, 4, 0.3f, 2), o (6, 0.5f, 80, 1, 4, 0.5f, 2) }, { { "lfop", 60 }, { "lfor", 0.8f } }),
        mk ("EFECTO - Bombo FM", 1, 0, { o (1, 0.5f, 99, 0.001f, 0.35f, 0, 0.1f, 0.5f), o (2, 0.5f, 80, 0.001f, 0.03f, 0, 0.02f) }),
    };
}

void FM6Synth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) { noteOff (note); return; }
    const bool mono = get ("mono") > 0.5f;
    const double f = mtof (note + tuneSemis + get ("tr"));
    Voice* v = nullptr;
    if (mono)
    {
        v = &voices[0];
        const bool legato = v->on && v->held;
        v->note = note;
        v->target = f;
        if (! legato || get ("glide") <= 0.0f) v->freq = f;
        v->held = true;
        v->vel = velocity / 127.0f;
        if (! legato) { v->on = true; for (auto& e : v->env) e.stage = 1; }
        return;
    }
    for (auto& c : voices) if (! c.on) { v = &c; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& c : voices) if (c.age < v->age) v = &c;
    }
    *v = Voice();
    v->on = v->held = true;
    v->note = note;
    v->vel = velocity / 127.0f;
    v->freq = v->target = f;
    v->age = ++counter;
    for (auto& e : v->env) { e.stage = 1; e.v = 0; }
}

void FM6Synth::noteOff (int note)
{
    for (auto& v : voices)
        if (v.on && v.held && v.note == note)
        {
            v.held = false;
            for (auto& e : v.env) if (e.stage != 0) e.stage = 4;
        }
}

void FM6Synth::allNotesOff() { for (auto& v : voices) v = Voice(); active = 0; }

void FM6Synth::render (AudioBuffer<float>& out, int start, int n)
{
    const auto& al = fm6Algorithm ((int) get ("alg"));
    const float fbv = get ("fb");
    const float beta = fbv <= 0.0f ? 0.0f : (float) (MathConstants<double>::pi * std::pow (2.0, fbv - 7.0));
    float ratio[numOps], det[numOps], gain[numOps], A[numOps], D[numOps], S[numOps], R[numOps], vs[numOps];
    for (int o = 0; o < numOps; ++o)
    {
        const String k (o + 1);
        ratio[o] = get ("r" + k); det[o] = get ("d" + k);
        const float l = get ("l" + k);
        gain[o] = l <= 0.0f ? 0.0f : std::pow (2.0f, (l - 99.0f) / 8.0f);
        A[o] = get ("a" + k); D[o] = get ("dc" + k); S[o] = get ("s" + k); R[o] = get ("rl" + k); vs[o] = get ("v" + k);
    }
    // moduladores de cada operador
    int modSrc[numOps][numOps];
    int modCount[numOps] {};
    for (auto& [src, dst] : al.edges) modSrc[dst][modCount[dst]++] = src;
    bool isCarrier[numOps] {};
    for (int c : al.carriers) isCarrier[c] = true;
    const float carrierNorm = 0.6f / std::sqrt ((float) al.carriers.size());
    const float vol = get ("vol");
    const float mw = modWheel.load();
    const double lfoInc = get ("lfor") / sr;
    const float lfoPitch = get ("lfop") + mw * 50.0f, lfoAmp = get ("lfoa");
    const double bendMul = bendRatio();
    const float glide = get ("glide");
    const float glideCoef = glide > 0 ? (float) std::exp (-1.0 / (glide * sr)) : 0.0f;
    const double twoPi = MathConstants<double>::twoPi;
    constexpr float modDepth = 4.0f * MathConstants<float>::pi;
    float* L = out.getWritePointer (0) + start;
    float* Rr = out.getWritePointer (jmin (1, out.getNumChannels() - 1)) + start;
    float rateA[numOps], rateD[numOps], rateR[numOps];
    for (int o = 0; o < numOps; ++o)
    {
        rateA[o] = (float) (1.0 / jmax (1.0, A[o] * sr));
        rateD[o] = (float) std::exp (-1.0 / jmax (1.0, D[o] * sr * 0.3));
        rateR[o] = (float) std::exp (-1.0 / jmax (1.0, R[o] * sr * 0.3));
    }
    double detMul[numOps];
    for (int o = 0; o < numOps; ++o) detMul[o] = ratio[o] * std::pow (2.0, det[o] / 1200.0) / sr;
    float meter[numOps] {};
    int count = 0;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        double lp = lfoPh;
        for (int i = 0; i < n; ++i)
        {
            if (glideCoef > 0.0f) v.freq = v.target + (v.freq - v.target) * glideCoef;
            lp += lfoInc;
            if (lp >= 1.0) lp -= 1.0;
            const float lfo = (float) std::sin (lp * twoPi);
            const double f = v.freq * bendMul * (lfoPitch > 0.0f ? std::exp2 (lfo * lfoPitch / 1200.0) : 1.0);
            bool anyAlive = false;
            float sum = 0;
            for (int o = numOps - 1; o >= 0; --o)
            {
                auto& e = v.env[o];
                switch (e.stage)
                {
                    case 1: e.v += rateA[o]; if (e.v >= 1.0f) { e.v = 1.0f; e.stage = 2; } break;
                    case 2: e.v = S[o] + (e.v - S[o]) * rateD[o]; if (std::abs (e.v - S[o]) < 1e-4f) { e.v = S[o]; e.stage = 3; } break;
                    case 3: break;
                    case 4: e.v *= rateR[o]; if (e.v < 1e-4f) { e.v = 0; e.stage = 0; } break;
                    default: break;
                }
                if (e.stage != 0 && isCarrier[o]) anyAlive = true;
                float mod = 0;
                for (int m = 0; m < modCount[o]; ++m) mod += v.out[modSrc[o][m]];
                if (o == al.feedbackOp && beta > 0.0f) mod += (v.fb1 + v.fb2) * 0.5f * beta / modDepth;
                v.ph[o] += f * detMul[o];
                if (v.ph[o] >= 1.0) v.ph[o] -= std::floor (v.ph[o]);
                const float velMul = 1.0f - vs[o] * (1.0f - v.vel);
                const float y = (float) std::sin (v.ph[o] * twoPi + mod * modDepth) * e.v * gain[o] * velMul;
                if (o == al.feedbackOp) { v.fb2 = v.fb1; v.fb1 = y; }
                v.out[o] = y;
                if (isCarrier[o]) sum += y;
                meter[o] = jmax (meter[o], std::abs (y));
            }
            const float s = sum * carrierNorm * vol * (1.0f - lfoAmp * 0.5f * (1.0f + lfo));
            L[i] += s;
            Rr[i] += s;
            if (! anyAlive) { v.on = false; break; }
        }
        if (v.on) ++count;
    }
    lfoPh += lfoInc * n;
    lfoPh -= std::floor (lfoPh);
    for (int o = 0; o < numOps; ++o) opMeter[(size_t) o] = jmax (meter[o], opMeter[(size_t) o].load() * 0.85f);
    active = count;
}
}
