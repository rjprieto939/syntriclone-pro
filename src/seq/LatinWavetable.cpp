#include "seq/LatinWavetable.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    constexpr int N = LatinWavetable::tableSize, F = LatinWavetable::numFrames, L = LatinWavetable::numLevels;
    constexpr int numTables = 11;

    /** Espectro (amplitud con signo) del armonico h en la tabla 'tab' y el cuadro t (0..1). */
    float harmonic (int tab, float t, int h)
    {
        const float hf = (float) h;
        switch (tab)
        {
            case 0: // Analogica: seno -> triangulo -> sierra -> cuadrada
            {
                const float sine = h == 1 ? 1.0f : 0.0f;
                const float tri = (h % 2 == 1) ? ((h / 2) % 2 == 0 ? 1.0f : -1.0f) * 0.81f / (hf * hf) : 0.0f;
                const float saw = 0.6f / hf;
                const float sq = (h % 2 == 1) ? 0.8f / hf : 0.0f;
                const float x = t * 3.0f;
                if (x < 1.0f) return sine + (tri - sine) * x;
                if (x < 2.0f) return tri + (saw - tri) * (x - 1.0f);
                return saw + (sq - saw) * (x - 2.0f);
            }
            case 1: // Pulso con ancho variable (PWM)
            {
                const float w = 0.5f - 0.45f * t;
                return 0.8f * std::sin (MathConstants<float>::pi * hf * w) / hf;
            }
            case 2: // Organo de tiradores: flauta -> registro de reggae ("bubble") -> pleno
            {
                static const float flute[] = { 1, 0.15f, 0, 0.05f };
                static const float bubble[] = { 1, 0.8f, 0.55f, 0.6f, 0.1f, 0.45f, 0, 0.3f };
                static const float full[] = { 1, 0.9f, 0.8f, 0.8f, 0.4f, 0.7f, 0.1f, 0.6f, 0, 0.45f, 0, 0.35f, 0, 0, 0, 0.3f };
                auto get = [h] (const float* a, int n) { return h <= n ? a[h - 1] : 0.0f; };
                const float a = get (flute, 4), b = get (bubble, 8), c = get (full, 16);
                return 0.5f * (t < 0.5f ? a + (b - a) * t * 2.0f : b + (c - b) * (t - 0.5f) * 2.0f);
            }
            case 3: // Vocal: vocales a - e - i - o - u (formantes para una voz de ~180 Hz)
            {
                static const float fm[5][3] = { { 800, 1150, 2900 }, { 450, 1900, 2600 }, { 300, 2250, 3000 }, { 500, 850, 2600 }, { 330, 700, 2400 } };
                const float x = t * 4.0f;
                const int a = jmin (3, (int) x);
                const float k = x - a;
                const float f = hf * 180.0f;
                float amp = 0;
                for (int i = 0; i < 3; ++i)
                {
                    const float c = fm[a][i] + (fm[a + 1][i] - fm[a][i]) * k;
                    const float bw = 90.0f + 40.0f * i;
                    amp += std::exp (-((f - c) * (f - c)) / (2.0f * bw * bw)) * (i == 0 ? 1.0f : 0.6f / i);
                }
                return amp / std::sqrt (hf) * 0.9f;
            }
            case 4: // Campana / metal: armonicos dispersos, mas brillo con t
            {
                static const int bell[] = { 1, 3, 5, 7, 9, 11, 13, 17, 19, 23 };
                for (int i = 0; i < 10; ++i)
                    if (bell[i] == h) return 0.9f / (1.0f + i * (1.6f - 1.3f * t));
                return 0.0f;
            }
            case 5: // Steel pan: fundamental, octava y doble octava fuertes
            {
                static const float pan[] = { 1.0f, 0.75f, 0.2f, 0.55f, 0.05f, 0.18f, 0, 0.12f };
                const float b = h <= 8 ? pan[h - 1] : 0.0f;
                return b * (h == 1 ? 1.0f : 0.4f + 0.8f * t) * 0.7f;
            }
            case 6: // Marimba / mazos: fundamental + 4o y 10o armonico (madera)
            {
                if (h == 1) return 1.0f;
                if (h == 4) return 0.55f * t;
                if (h == 10) return 0.25f * t * t;
                if (h == 2) return 0.08f;
                return 0.0f;
            }
            case 7: // Metales: sierra con inclinacion de brillo (la envolvente abre el "bwah")
            {
                const float k = 0.5f - 0.48f * t;
                return 0.75f / hf * std::exp (-(hf - 1.0f) * k);
            }
            case 8: // Cuerda pulsada (guitarra / cuatro / tres): punto de pulsacion variable
            {
                const float p = 0.08f + 0.4f * t;
                return 0.9f * std::abs (std::sin (MathConstants<float>::pi * hf * p)) / std::pow (hf, 1.1f);
            }
            case 9: // Digital (estilo PPG): mezcla de armonicos que cambia por cuadros
            {
                const int fr = (int) (t * (F - 1));
                Random r ((int64) (fr * 7919 + 17));
                float a = 0;
                for (int i = 0; i < h; ++i) a = r.nextFloat();
                return (a > 0.55f ? a : 0.0f) / std::sqrt (hf) * (h <= 48 ? 1.0f : 0.0f);
            }
            default: // Acordeon / lengueta: sierra suave con formante nasal
            {
                const float f = hf * 262.0f;
                const float form = 1.0f + 2.2f * std::exp (-((f - (1200.0f + 900.0f * t)) * (f - (1200.0f + 900.0f * t))) / (2.0f * 500.0f * 500.0f));
                return 0.5f / std::pow (hf, 0.85f) * form;
            }
        }
    }

    struct Tables
    {
        std::vector<float> data;   // [tab][level][frame][N + 1]
        static size_t idx (int tab, int level, int frame) { return ((((size_t) tab * L + (size_t) level) * F) + (size_t) frame) * (N + 1); }
        Tables()
        {
            data.assign ((size_t) numTables * L * F * (N + 1), 0.0f);
            dsp::FFT fft (11);   // 2048
            std::vector<float> buf ((size_t) N * 2);
            for (int tab = 0; tab < numTables; ++tab)
                for (int fr = 0; fr < F; ++fr)
                {
                    const float t = (float) fr / (F - 1);
                    float scale = 1.0f;
                    for (int lv = 0; lv < L; ++lv)
                    {
                        const int maxH = (N / 2) >> lv;
                        std::fill (buf.begin(), buf.end(), 0.0f);
                        for (int h = 1; h < jmin (maxH, N / 2); ++h)
                        {
                            const float a = harmonic (tab, t, h);
                            buf[(size_t) h * 2] = 0.0f;
                            buf[(size_t) h * 2 + 1] = -a;   // componente seno
                        }
                        fft.performRealOnlyInverseTransform (buf.data());
                        if (lv == 0)
                        {
                            float pk = 0;
                            for (int i = 0; i < N; ++i) pk = jmax (pk, std::abs (buf[(size_t) i]));
                            scale = pk > 0 ? 0.9f / pk : 1.0f;
                        }
                        float* dst = &data[idx (tab, lv, fr)];
                        for (int i = 0; i < N; ++i) dst[i] = buf[(size_t) i] * scale;
                        dst[N] = dst[0];   // muestra de guarda para la interpolacion
                    }
                }
        }
    };
    const Tables& tables() { static Tables t; return t; }

    SynthParamInfo P (const String& id, const String& name, float mn, float mx, float def, const String& unit, float skew, int dec, const String& group, StringArray ch = {})
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; p.decimals = dec; p.group = group; p.choices = ch;
        return p;
    }
}

StringArray LatinWavetable::tableNames()
{
    return { "Analogica", "Pulso PWM", "Organo", "Vocal", "Campana", "Steel pan", "Marimba", "Metales", "Cuerda pulsada", "Digital", "Acordeon" };
}

const float* LatinWavetable::frameData (int table, int frame, int level)
{
    return &tables().data[Tables::idx (jlimit (0, numTables - 1, table), jlimit (0, L - 1, level), jlimit (0, F - 1, frame))];
}

LatinWavetable::LatinWavetable() { initParams(); presetName = "Init"; tables(); }

void LatinWavetable::prepare (double rate, int) { sr = rate; allNotesOff(); }

const std::vector<SynthParamInfo>& LatinWavetable::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        const auto tn = tableNames();
        std::vector<SynthParamInfo> v;
        v.push_back (P ("tabA", "Tabla", 0, (float) numTables - 1, 0, "", 0, 0, "Oscilador A", tn));
        v.push_back (P ("posA", "Posicion", 0, 1, 0.6f, "", 0, 2, "Oscilador A"));
        v.push_back (P ("octA", "Octava", -2, 2, 0, "", 0, 0, "Oscilador A"));
        v.push_back (P ("lvlA", "Nivel", 0, 1, 0.8f, "", 0, 2, "Oscilador A"));
        v.push_back (P ("tabB", "Tabla", 0, (float) numTables - 1, 0, "", 0, 0, "Oscilador B", tn));
        v.push_back (P ("posB", "Posicion", 0, 1, 0.6f, "", 0, 2, "Oscilador B"));
        v.push_back (P ("semiB", "Semitonos", -24, 24, 0, "st", 0, 0, "Oscilador B"));
        v.push_back (P ("detB", "Fino", -50, 50, 6, "ct", 0, 0, "Oscilador B"));
        v.push_back (P ("lvlB", "Nivel", 0, 1, 0.0f, "", 0, 2, "Oscilador B"));
        v.push_back (P ("uni", "Voces unisono", 1, (float) maxUnison, 1, "", 0, 0, "Unisono"));
        v.push_back (P ("uniDet", "Desafinacion", 0, 50, 12, "ct", 0, 0, "Unisono"));
        v.push_back (P ("width", "Ancho estereo", 0, 1, 0.5f, "", 0, 2, "Unisono"));
        v.push_back (P ("sub", "Sub", 0, 1, 0, "", 0, 2, "Unisono"));
        v.push_back (P ("noise", "Ruido", 0, 1, 0, "", 0, 2, "Unisono"));
        v.push_back (P ("penv", "Env -> posicion", -1, 1, 0, "", 0, 2, "Modulacion"));
        v.push_back (P ("plfo", "LFO -> posicion", 0, 1, 0, "", 0, 2, "Modulacion"));
        v.push_back (P ("pitchEnv", "Env -> tono", -24, 24, 0, "st", 0, 1, "Modulacion"));
        v.push_back (P ("ftype", "Filtro", 0, 2, 0, "", 0, 0, "Filtro", { "Paso bajo", "Paso banda", "Paso alto" }));
        v.push_back (P ("cutoff", "Corte", 30, 18000, 6000, "Hz", 1200, 0, "Filtro"));
        v.push_back (P ("reso", "Resonancia", 0, 1, 0.15f, "", 0, 2, "Filtro"));
        v.push_back (P ("fenv", "Envolvente", -1, 1, 0.3f, "", 0, 2, "Filtro"));
        v.push_back (P ("ktrack", "Teclado", 0, 1, 0.5f, "", 0, 2, "Filtro"));
        v.push_back (P ("drive", "Saturacion", 0, 1, 0.1f, "", 0, 2, "Filtro"));
        v.push_back (P ("fa", "Ataque", 0.001f, 8, 0.002f, "s", 0.3f, 3, "Env. mod (filtro / posicion)"));
        v.push_back (P ("fd", "Caida", 0.005f, 8, 0.4f, "s", 0.6f, 3, "Env. mod (filtro / posicion)"));
        v.push_back (P ("fs", "Sostenido", 0, 1, 0.3f, "", 0, 2, "Env. mod (filtro / posicion)"));
        v.push_back (P ("fr", "Liberacion", 0.005f, 8, 0.3f, "s", 0.6f, 3, "Env. mod (filtro / posicion)"));
        v.push_back (P ("aa", "Ataque", 0.001f, 8, 0.002f, "s", 0.3f, 3, "Env. volumen"));
        v.push_back (P ("ad", "Caida", 0.005f, 8, 0.6f, "s", 0.6f, 3, "Env. volumen"));
        v.push_back (P ("as", "Sostenido", 0, 1, 0.8f, "", 0, 2, "Env. volumen"));
        v.push_back (P ("ar", "Liberacion", 0.005f, 8, 0.25f, "s", 0.6f, 3, "Env. volumen"));
        v.push_back (P ("lfoRate", "Velocidad", 0.05f, 20, 4.5f, "Hz", 3, 2, "LFO"));
        v.push_back (P ("lfoWave", "Forma", 0, 3, 0, "", 0, 0, "LFO", { "Seno", "Triangulo", "Cuadrada", "Aleatorio" }));
        v.push_back (P ("lfoPitch", "-> Tono (vibrato)", 0, 1, 0, "st", 0, 2, "LFO"));
        v.push_back (P ("lfoFilt", "-> Filtro", 0, 3, 0, "oct", 0, 2, "LFO"));
        v.push_back (P ("lfoAmp", "-> Volumen (tremolo)", 0, 1, 0, "", 0, 2, "LFO"));
        v.push_back (P ("mono", "Modo", 0, 1, 0, "", 0, 0, "Interpretacion", { "Poli", "Mono (legato)" }));
        v.push_back (P ("glide", "Portamento", 0, 1, 0, "s", 0.2f, 3, "Interpretacion"));
        v.push_back (P ("velsens", "Velocidad", 0, 1, 0.6f, "", 0, 2, "Interpretacion"));
        v.push_back (P ("vol", "Volumen", 0, 1, 0.65f, "", 0, 2, "Interpretacion"));
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> LatinWavetable::getPresets() const
{
    using V = std::vector<std::pair<String, float>>;
    auto mk = [] (const String& n, V v) { return SynthPresetValues { n, v }; };
    // tabla: 0 analog, 1 pulso, 2 organo, 3 vocal, 4 campana, 5 steel, 6 marimba, 7 metales, 8 cuerda, 9 digital, 10 acordeon
    return {
        mk ("Init", {}),
        // ---- BAJOS
        mk ("BAJO - Sub dembow", { { "tabA", 0 }, { "posA", 0.05f }, { "octA", -1 }, { "cutoff", 900 }, { "fenv", 0.15f }, { "ad", 1.2f }, { "as", 0.85f }, { "ar", 0.12f }, { "drive", 0.35f }, { "mono", 1 }, { "glide", 0.04f } }),
        mk ("BAJO - 808 con glide (reggaeton)", { { "tabA", 0 }, { "posA", 0.0f }, { "octA", -1 }, { "pitchEnv", 7 }, { "fd", 0.06f }, { "fs", 0 }, { "ad", 2.5f }, { "as", 0.6f }, { "drive", 0.55f }, { "mono", 1 }, { "glide", 0.09f }, { "cutoff", 2500 } }),
        mk ("BAJO - Dub reggae redondo", { { "tabA", 0 }, { "posA", 0.2f }, { "octA", -1 }, { "cutoff", 520 }, { "reso", 0.2f }, { "fenv", 0.2f }, { "fd", 0.3f }, { "aa", 0.006f }, { "ad", 0.9f }, { "as", 0.7f }, { "ar", 0.15f }, { "drive", 0.25f }, { "mono", 1 } }),
        mk ("BAJO - Dancehall sierra", { { "tabA", 0 }, { "posA", 0.62f }, { "octA", -1 }, { "lvlB", 0.6f }, { "tabB", 0 }, { "posB", 0.4f }, { "semiB", -12 }, { "cutoff", 700 }, { "reso", 0.35f }, { "fenv", 0.55f }, { "fd", 0.22f }, { "fs", 0.1f }, { "drive", 0.4f }, { "mono", 1 } }),
        mk ("BAJO - Tumbao tropical", { { "tabA", 8 }, { "posA", 0.4f }, { "octA", -1 }, { "cutoff", 1800 }, { "fenv", 0.3f }, { "fd", 0.2f }, { "ad", 0.6f }, { "as", 0.3f }, { "ar", 0.1f } }),
        // ---- PLUCKS
        mk ("PLUCK - Reggaeton pluck", { { "tabA", 0 }, { "posA", 0.6f }, { "tabB", 1 }, { "posB", 0.3f }, { "lvlB", 0.5f }, { "detB", 9 }, { "uni", 3 }, { "uniDet", 14 }, { "cutoff", 900 }, { "fenv", 0.75f }, { "fd", 0.18f }, { "fs", 0 }, { "ad", 0.35f }, { "as", 0 }, { "ar", 0.2f } }),
        mk ("PLUCK - Dembow marimba pluck", { { "tabA", 6 }, { "posA", 0.8f }, { "penv", -0.6f }, { "fd", 0.12f }, { "fs", 0 }, { "ad", 0.45f }, { "as", 0 }, { "ar", 0.25f }, { "cutoff", 7000 } }),
        mk ("PLUCK - Kalimba", { { "tabA", 4 }, { "posA", 0.3f }, { "tabB", 6 }, { "posB", 1 }, { "lvlB", 0.4f }, { "semiB", 12 }, { "ad", 0.8f }, { "as", 0 }, { "ar", 0.4f }, { "cutoff", 9000 } }),
        mk ("PLUCK - Digital trap latino", { { "tabA", 9 }, { "posA", 0.4f }, { "penv", 0.5f }, { "fd", 0.15f }, { "fs", 0 }, { "cutoff", 2400 }, { "fenv", 0.5f }, { "ad", 0.4f }, { "as", 0 }, { "uni", 2 }, { "uniDet", 10 } }),
        // ---- TECLAS
        mk ("TECLAS - Organo bubble (reggae)", { { "tabA", 2 }, { "posA", 0.5f }, { "cutoff", 8000 }, { "fenv", 0 }, { "aa", 0.004f }, { "ad", 0.25f }, { "as", 0.2f }, { "ar", 0.06f }, { "lfoAmp", 0.15f }, { "lfoRate", 6.2f } }),
        mk ("TECLAS - Skank (stab de reggae)", { { "tabA", 8 }, { "posA", 0.25f }, { "tabB", 2 }, { "posB", 0.5f }, { "lvlB", 0.4f }, { "cutoff", 2800 }, { "fenv", 0.4f }, { "fd", 0.08f }, { "fs", 0 }, { "ad", 0.18f }, { "as", 0 }, { "ar", 0.05f } }),
        mk ("TECLAS - Piano electrico", { { "tabA", 4 }, { "posA", 0.15f }, { "tabB", 0 }, { "posB", 0.0f }, { "lvlB", 0.6f }, { "ad", 2.0f }, { "as", 0.2f }, { "ar", 0.5f }, { "lfoAmp", 0.12f }, { "lfoRate", 4.5f }, { "cutoff", 6000 } }),
        mk ("TECLAS - Organo pleno", { { "tabA", 2 }, { "posA", 1.0f }, { "as", 1.0f }, { "ar", 0.08f }, { "lfoPitch", 0.08f }, { "lfoRate", 6.8f }, { "cutoff", 9000 } }),
        mk ("TECLAS - Clavinet funk", { { "tabA", 8 }, { "posA", 0.05f }, { "cutoff", 3500 }, { "reso", 0.35f }, { "fenv", 0.5f }, { "fd", 0.12f }, { "fs", 0.2f }, { "ad", 0.5f }, { "as", 0.3f }, { "ar", 0.05f } }),
        // ---- MALLETS
        mk ("MALLETS - Steel pan", { { "tabA", 5 }, { "posA", 0.7f }, { "penv", -0.5f }, { "fd", 0.3f }, { "fs", 0.1f }, { "aa", 0.002f }, { "ad", 1.0f }, { "as", 0.0f }, { "ar", 0.6f }, { "lfoPitch", 0.05f }, { "lfoRate", 5.5f }, { "cutoff", 9000 } }),
        mk ("MALLETS - Marimba", { { "tabA", 6 }, { "posA", 0.75f }, { "penv", -0.5f }, { "fd", 0.06f }, { "fs", 0 }, { "ad", 0.6f }, { "as", 0 }, { "ar", 0.3f }, { "cutoff", 8000 } }),
        mk ("MALLETS - Vibrafono", { { "tabA", 4 }, { "posA", 0.05f }, { "ad", 2.5f }, { "as", 0 }, { "ar", 1.2f }, { "lfoAmp", 0.35f }, { "lfoRate", 5.0f }, { "cutoff", 7000 } }),
        mk ("MALLETS - Campanas tropicales", { { "tabA", 4 }, { "posA", 0.8f }, { "tabB", 5 }, { "posB", 0.5f }, { "lvlB", 0.5f }, { "semiB", 12 }, { "ad", 2.0f }, { "as", 0 }, { "ar", 1.0f } }),
        // ---- METALES
        mk ("METALES - Brass stab salsa", { { "tabA", 7 }, { "posA", 0.3f }, { "penv", 0.6f }, { "fa", 0.03f }, { "fd", 0.25f }, { "fs", 0.4f }, { "uni", 3 }, { "uniDet", 8 }, { "aa", 0.015f }, { "ad", 0.4f }, { "as", 0.6f }, { "ar", 0.12f }, { "cutoff", 5000 }, { "fenv", 0.3f } }),
        mk ("METALES - Trompetas", { { "tabA", 7 }, { "posA", 0.45f }, { "penv", 0.45f }, { "fa", 0.05f }, { "fd", 0.4f }, { "fs", 0.5f }, { "aa", 0.03f }, { "as", 0.85f }, { "lfoPitch", 0.1f }, { "lfoRate", 5.5f }, { "cutoff", 6000 } }),
        mk ("METALES - Synth brass 80s", { { "tabA", 0 }, { "posA", 0.66f }, { "tabB", 0 }, { "posB", 0.66f }, { "lvlB", 0.8f }, { "detB", 10 }, { "cutoff", 900 }, { "fenv", 0.6f }, { "fa", 0.05f }, { "fd", 0.6f }, { "fs", 0.4f }, { "aa", 0.03f } }),
        // ---- LEADS
        mk ("LEAD - Silbido dancehall", { { "tabA", 0 }, { "posA", 0.0f }, { "noise", 0.06f }, { "mono", 1 }, { "glide", 0.06f }, { "lfoPitch", 0.2f }, { "lfoRate", 6 }, { "aa", 0.04f }, { "as", 0.9f }, { "ar", 0.15f } }),
        mk ("LEAD - Sierra reggaeton", { { "tabA", 0 }, { "posA", 0.66f }, { "uni", 5 }, { "uniDet", 22 }, { "width", 0.9f }, { "cutoff", 4500 }, { "fenv", 0.2f }, { "mono", 1 }, { "glide", 0.03f } }),
        mk ("LEAD - Flauta de pan", { { "tabA", 3 }, { "posA", 0.9f }, { "noise", 0.15f }, { "aa", 0.06f }, { "as", 0.85f }, { "ar", 0.25f }, { "lfoPitch", 0.12f }, { "lfoRate", 5 }, { "cutoff", 5000 } }),
        mk ("LEAD - Digital vocal", { { "tabA", 3 }, { "posA", 0.0f }, { "plfo", 0.5f }, { "lfoRate", 1.5f }, { "uni", 2 }, { "uniDet", 8 }, { "mono", 1 }, { "glide", 0.05f } }),
        // ---- PADS / CUERDAS / VOCES
        mk ("PAD - Pad tropical", { { "tabA", 0 }, { "posA", 0.6f }, { "tabB", 3 }, { "posB", 0.2f }, { "lvlB", 0.5f }, { "uni", 4 }, { "uniDet", 16 }, { "width", 1 }, { "aa", 0.6f }, { "as", 0.9f }, { "ar", 1.2f }, { "cutoff", 3000 }, { "plfo", 0.25f }, { "lfoRate", 0.4f } }),
        mk ("PAD - Cuerdas", { { "tabA", 0 }, { "posA", 0.66f }, { "uni", 5 }, { "uniDet", 14 }, { "width", 1 }, { "aa", 0.35f }, { "as", 0.9f }, { "ar", 0.9f }, { "cutoff", 4200 }, { "lfoPitch", 0.05f }, { "lfoRate", 5 } }),
        mk ("PAD - Coro aah", { { "tabA", 3 }, { "posA", 0.0f }, { "uni", 4 }, { "uniDet", 10 }, { "width", 1 }, { "aa", 0.3f }, { "as", 0.9f }, { "ar", 0.8f }, { "lfoPitch", 0.06f }, { "lfoRate", 5 } }),
        mk ("PAD - Digital evolutivo", { { "tabA", 9 }, { "posA", 0.0f }, { "penv", 1.0f }, { "fa", 3.0f }, { "fs", 1.0f }, { "plfo", 0.2f }, { "lfoRate", 0.2f }, { "uni", 3 }, { "aa", 0.8f }, { "as", 0.9f }, { "ar", 1.5f } }),
        // ---- GUITARRA / ACORDEON
        mk ("GUITARRA - Skank reggae", { { "tabA", 8 }, { "posA", 0.15f }, { "cutoff", 2600 }, { "reso", 0.2f }, { "fenv", 0.45f }, { "fd", 0.07f }, { "fs", 0 }, { "ad", 0.15f }, { "as", 0 }, { "ar", 0.04f }, { "ftype", 1 } }),
        mk ("GUITARRA - Cuatro / tres", { { "tabA", 8 }, { "posA", 0.55f }, { "tabB", 8 }, { "posB", 0.4f }, { "lvlB", 0.6f }, { "semiB", 12 }, { "detB", 4 }, { "ad", 0.9f }, { "as", 0 }, { "ar", 0.35f }, { "cutoff", 6000 } }),
        mk ("GUITARRA - Nylon", { { "tabA", 8 }, { "posA", 0.8f }, { "cutoff", 3200 }, { "fenv", 0.25f }, { "fd", 0.3f }, { "ad", 1.6f }, { "as", 0 }, { "ar", 0.4f } }),
        mk ("ACORDEON - Merengue / vallenato", { { "tabA", 10 }, { "posA", 0.5f }, { "tabB", 10 }, { "posB", 0.5f }, { "lvlB", 0.7f }, { "detB", 12 }, { "aa", 0.02f }, { "as", 0.95f }, { "ar", 0.1f }, { "lfoAmp", 0.08f }, { "lfoRate", 6.5f }, { "cutoff", 7000 } }),
        mk ("ACORDEON - Bandoneon", { { "tabA", 10 }, { "posA", 0.2f }, { "tabB", 10 }, { "posB", 0.3f }, { "lvlB", 0.6f }, { "semiB", -12 }, { "detB", 5 }, { "aa", 0.06f }, { "as", 0.9f }, { "ar", 0.2f }, { "cutoff", 4000 } }),
    };
}

void LatinWavetable::startVoice (Voice& v, int note, int velocity, int tune)
{
    const bool legato = get ("mono") > 0.5f && v.on;
    v.on = v.held = true;
    v.note = note;
    const float vs = get ("velsens");
    v.vel = 1.0f - vs + vs * velocity / 127.0f;
    v.target = 440.0 * std::pow (2.0, (note + tune - 69) / 12.0);
    if (! legato || get ("glide") <= 0.0f)
    {
        v.freq = v.target;
        for (auto& p : v.phA) p = rng.nextDouble();
        for (auto& p : v.phB) p = rng.nextDouble();
    }
    if (! legato)
    {
        v.fenv = { 1, 0 };
        v.aenv = { 1, 0 };
        v.s1L = v.s2L = v.s1R = v.s2R = 0;
    }
    v.age = ++counter;
}

void LatinWavetable::noteOn (int note, int velocity, int tune)
{
    if (velocity <= 0) { noteOff (note); return; }
    if (get ("mono") > 0.5f)
    {
        startVoice (voices[0], note, velocity, tune);
        ++active;
        return;
    }
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age < v->age) v = &x; }
    startVoice (*v, note, velocity, tune);
    ++active;
}

void LatinWavetable::noteOff (int note)
{
    for (auto& v : voices)
        if (v.on && v.held && v.note == note)
        {
            v.held = false;
            v.fenv.stage = 4;
            v.aenv.stage = 4;
        }
}

void LatinWavetable::allNotesOff()
{
    for (auto& v : voices) v = Voice();
    active = 0;
}

void LatinWavetable::render (AudioBuffer<float>& out, int start, int n)
{
    const auto& T = tables();
    const int tabA = (int) get ("tabA"), tabB = (int) get ("tabB");
    const float posA = get ("posA"), posB = get ("posB"), lvlA = get ("lvlA"), lvlB = get ("lvlB");
    const float octA = std::round (get ("octA")), semiB = get ("semiB"), detB = get ("detB");
    const int uni = jlimit (1, maxUnison, (int) std::round (get ("uni")));
    const float uniDet = get ("uniDet"), width = get ("width"), subL = get ("sub"), noiseL = get ("noise");
    const float penv = get ("penv"), plfo = get ("plfo"), pitchEnv = get ("pitchEnv");
    const int ftype = (int) get ("ftype");
    const float cutoff = get ("cutoff"), reso = get ("reso"), fenvAmt = get ("fenv"), ktrack = get ("ktrack"), drive = get ("drive");
    auto rateOf = [this] (float sec) { return (float) (1.0 / jmax (1.0, sec * sr)); };
    auto coefOf = [this] (float sec) { return (float) std::exp (-1.0 / jmax (1.0, sec * sr * 0.3)); };
    const float fA = rateOf (get ("fa")), fD = coefOf (get ("fd")), fS = get ("fs"), fR = coefOf (get ("fr"));
    const float aA = rateOf (get ("aa")), aD = coefOf (get ("ad")), aS = get ("as"), aR = coefOf (get ("ar"));
    const double lfoInc = get ("lfoRate") / sr;
    const int lfoW = (int) get ("lfoWave");
    const float lfoPitch = get ("lfoPitch") + modWheel.load() * 0.5f, lfoFilt = get ("lfoFilt"), lfoAmp = get ("lfoAmp");
    const float glide = get ("glide");
    const float glideCoef = glide > 0 ? (float) std::exp (-1.0 / (glide * sr * 0.3)) : 0.0f;
    const float vol = get ("vol");
    const double bend = bendRatio();
    float* outL = out.getWritePointer (0) + start;
    float* outR = out.getWritePointer (jmin (1, out.getNumChannels() - 1)) + start;
    const float k = 2.0f - 1.96f * reso;
    int count = 0;

    auto readTable = [&T] (int tab, int level, float pos, double ph) {
        const float fpos = jlimit (0.0f, 1.0f, pos) * (F - 1);
        const int f0 = (int) fpos;
        const int f1 = jmin (F - 1, f0 + 1);
        const float fk = fpos - f0;
        const double x = ph * N;
        const int i = (int) x;
        const float fr = (float) (x - i);
        const float* a = &T.data[Tables::idx (tab, level, f0)];
        const float* b = &T.data[Tables::idx (tab, level, f1)];
        const float va = a[i] + (a[i + 1] - a[i]) * fr;
        const float vb = b[i] + (b[i + 1] - b[i]) * fr;
        return va + (vb - va) * fk;
    };
    auto levelFor = [this] (double f) {
        const double maxH = sr * 0.5 / jmax (1.0, f);
        const int l = (int) std::ceil (std::log2 (jmax (1.0, (N / 2) / maxH)));
        return jlimit (0, L - 1, l);
    };

    for (auto& v : voices)
    {
        if (! v.on) continue;
        const double lfoStart = lfoPh;
        double lp = lfoStart;
        for (int i = 0; i < n; ++i)
        {
            // LFO (comun)
            const double prev = lp;
            lp += lfoInc;
            if (lp >= 1.0) lp -= 1.0;
            float lfo;
            switch (lfoW)
            {
                case 1: lfo = (float) (lp < 0.5 ? lp * 4.0 - 1.0 : 3.0 - lp * 4.0); break;
                case 2: lfo = lp < 0.5 ? 1.0f : -1.0f; break;
                case 3: if (lp < prev) sh = rng.nextFloat() * 2.0f - 1.0f; lfo = sh; break;
                default: lfo = (float) std::sin (lp * MathConstants<double>::twoPi); break;
            }
            // envolventes
            auto envStep = [] (Env& e, float a, float d, float s, float r) {
                switch (e.stage)
                {
                    case 1: e.v += a; if (e.v >= 1.0f) { e.v = 1.0f; e.stage = 2; } break;
                    case 2: e.v = s + (e.v - s) * d; break;
                    case 4: e.v *= r; if (e.v < 1.0e-4f) { e.v = 0; e.stage = 0; } break;
                    default: break;
                }
            };
            envStep (v.fenv, fA, fD, fS, fR);
            envStep (v.aenv, aA, aD, aS, aR);
            if (v.aenv.stage == 0) { v.on = false; break; }
            if (glideCoef > 0) v.freq = v.target + (v.freq - v.target) * glideCoef; else v.freq = v.target;
            const double base = v.freq * bend * std::exp2 ((lfo * lfoPitch + pitchEnv * v.fenv.v) / 12.0);
            const float pA = posA + penv * v.fenv.v + plfo * lfo * 0.5f;
            const float pB = posB + penv * v.fenv.v + plfo * lfo * 0.5f;
            const double fA0 = base * std::exp2 (octA), fB0 = base * std::exp2 ((semiB + detB / 100.0) / 12.0);
            const int levA = levelFor (fA0 * (1.0 + uniDet / 1200.0)), levB = levelFor (fB0 * (1.0 + uniDet / 1200.0));
            float l = 0, r = 0;
            for (int u = 0; u < uni; ++u)
            {
                const float spread = uni > 1 ? (u / (float) (uni - 1)) * 2.0f - 1.0f : 0.0f;
                const double detMul = std::exp2 (spread * uniDet / 1200.0);
                float s = 0;
                if (lvlA > 0)
                {
                    v.phA[(size_t) u] += fA0 * detMul / sr;
                    v.phA[(size_t) u] -= std::floor (v.phA[(size_t) u]);
                    s += readTable (tabA, levA, pA, v.phA[(size_t) u]) * lvlA;
                }
                if (lvlB > 0)
                {
                    v.phB[(size_t) u] += fB0 * detMul / sr;
                    v.phB[(size_t) u] -= std::floor (v.phB[(size_t) u]);
                    s += readTable (tabB, levB, pB, v.phB[(size_t) u]) * lvlB;
                }
                const float pan = spread * width;
                l += s * (1.0f - jmax (0.0f, pan));
                r += s * (1.0f + jmin (0.0f, pan));
            }
            const float norm = 1.0f / std::sqrt ((float) uni);
            l *= norm; r *= norm;
            if (subL > 0)
            {
                v.subPh += fA0 * 0.5 / sr;
                v.subPh -= std::floor (v.subPh);
                const float sb = (float) std::sin (v.subPh * MathConstants<double>::twoPi) * subL;
                l += sb; r += sb;
            }
            if (noiseL > 0)
            {
                const float nz = (rng.nextFloat() * 2.0f - 1.0f) * noiseL * 0.5f;
                l += nz; r += nz;
            }
            // filtro multimodo (SVF) con saturacion
            const float keyOct = ktrack * (v.note - 60) / 12.0f;
            const float fc = jlimit (30.0f, (float) sr * 0.45f, cutoff * std::exp2 (fenvAmt * 6.0f * v.fenv.v + lfo * lfoFilt + keyOct));
            const float g = std::tan (MathConstants<float>::pi * fc / (float) sr);
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            auto svf = [&] (float x, float& s1, float& s2) {
                if (drive > 0) x = std::tanh (x * (1.0f + drive * 3.0f)) / (1.0f + drive);
                const float v3 = x - s2;
                const float v1 = a1 * s1 + a2 * v3;
                const float v2 = s2 + a2 * s1 + a3 * v3;
                s1 = 2.0f * v1 - s1;
                s2 = 2.0f * v2 - s2;
                return ftype == 0 ? v2 : ftype == 1 ? v1 * k : x - k * v1 - v2;
            };
            l = svf (l, v.s1L, v.s2L);
            r = svf (r, v.s1R, v.s2R);
            const float amp = v.aenv.v * v.vel * vol * (1.0f - lfoAmp * 0.5f * (1.0f + lfo)) * 0.5f;
            outL[i] += l * amp;
            outR[i] += r * amp;
        }
        if (v.on) ++count;
    }
    lfoPh += lfoInc * n;
    lfoPh -= std::floor (lfoPh);
    active = count;
}
}
