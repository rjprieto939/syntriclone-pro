#include "seq/NativeSynths.h"
#include "seq/NativeSynths2.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    constexpr double twoPi = MathConstants<double>::twoPi;
    inline double mtof (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }

    SynthParamInfo P (const char* id, const char* name, float mn, float mx, float def, const char* unit = "", float skew = 0, int dec = 2)
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; p.decimals = dec;
        return p;
    }
    SynthParamInfo C (const char* id, const char* name, StringArray items, int def = 0)
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.choices = items; p.min = 0; p.max = (float) items.size() - 1; p.def = (float) def; p.decimals = 0;
        return p;
    }
}

// ============================================================================
int ParamInstrument::indexOf (const String& id) const
{
    const auto& info = getParamInfo();
    for (int i = 0; i < (int) info.size(); ++i)
        if (info[(size_t) i].id == id)
            return i;
    return -1;
}

void ParamInstrument::set (int i, float v)
{
    const auto& info = getParamInfo();
    if (! isPositiveAndBelow (i, (int) info.size()))
        return;
    values[(size_t) i].store (jlimit (info[(size_t) i].min, info[(size_t) i].max, v), std::memory_order_relaxed);
}

void ParamInstrument::resetToDefaults()
{
    const auto& info = getParamInfo();
    for (int i = 0; i < (int) info.size(); ++i)
        values[(size_t) i].store (info[(size_t) i].def);
}

File ParamInstrument::userPresetDir (const String& typeId)
{
    auto root = presetRootOverride() != File() ? presetRootOverride()
                                              : File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("SyntriClonePro").getChildFile ("Presets");
    return root.getChildFile (File::createLegalFileName (typeId));
}

std::vector<SynthPresetValues> ParamInstrument::allPresets() const
{
    auto v = getPresets();
    auto files = userPresetDir (getTypeId()).findChildFiles (File::findFiles, false, "*.scpreset");
    files.sort();
    for (auto& f : files)
        if (auto x = XmlDocument::parse (f))
        {
            SynthPresetValues p;
            p.name = userPrefix() + x->getStringAttribute ("name", f.getFileNameWithoutExtension());
            for (auto* e : x->getChildWithTagNameIterator ("P"))
                p.values.push_back ({ e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("v") });
            v.push_back (std::move (p));
        }
    return v;
}

String ParamInstrument::saveUserPreset (const String& rawName)
{
    String name = rawName.trim();
    if (isUserPreset (name)) name = name.substring (userPrefix().length());
    if (name.isEmpty()) name = "Preset";
    XmlElement x ("SYNTRIPRESET");
    x.setAttribute ("type", getTypeId());
    x.setAttribute ("name", name);
    const auto& info = getParamInfo();
    for (int i = 0; i < (int) info.size(); ++i)
    {
        auto* e = x.createNewChildElement ("P");
        e->setAttribute ("id", info[(size_t) i].id);
        e->setAttribute ("v", get (i));
    }
    auto dir = userPresetDir (getTypeId());
    dir.createDirectory();
    if (! x.writeTo (dir.getChildFile (File::createLegalFileName (name) + ".scpreset")))
        return {};
    presetName = userPrefix() + name;
    return presetName;
}

bool ParamInstrument::deleteUserPreset (const String& name)
{
    if (! isUserPreset (name)) return false;
    return userPresetDir (getTypeId()).getChildFile (File::createLegalFileName (name.substring (userPrefix().length())) + ".scpreset").deleteFile();
}

bool ParamInstrument::applyPreset (const String& name)
{
    for (auto& p : isUserPreset (name) ? allPresets() : getPresets())
        if (p.name == name)
        {
            resetToDefaults();
            for (auto& [id, v] : p.values)
                set (id, v);
            presetName = name;
            return true;
        }
    return false;
}

// ============================================================================
// FM de 4 operadores
// ============================================================================
namespace
{
    // Moduladores de cada operador (indices 0..3 = OP1..OP4) y portadoras, por algoritmo
    struct Alg { std::vector<int> mods[4]; std::vector<int> carriers; };
    const Alg& fmAlg (int a)
    {
        static const Alg algs[8] = {
            { { { 1 }, { 2 }, { 3 }, {} }, { 0 } },          // 1: 4>3>2>1
            { { { 1 }, { 2, 3 }, {}, {} }, { 0 } },          // 2: (3+4)>2>1
            { { { 1, 2 }, {}, { 3 }, {} }, { 0 } },          // 3: (4>3 + 2)>1
            { { { 1, 2 }, { 3 }, {}, {} }, { 0 } },          // 4: (4>2 + 3)>1
            { { { 1 }, {}, { 3 }, {} }, { 0, 2 } },          // 5: 2>1 + 4>3
            { { { 3 }, { 3 }, { 3 }, {} }, { 0, 1, 2 } },    // 6: 4>(1,2,3)
            { { {}, {}, { 3 }, {} }, { 0, 1, 2 } },          // 7: 4>3 + 2 + 1
            { { {}, {}, {}, {} }, { 0, 1, 2, 3 } },          // 8: aditivo
        };
        return algs[jlimit (0, 7, a)];
    }
    inline float dxLevel (float l) { return l <= 0.0f ? 0.0f : std::pow (10.0f, -(99.0f - l) * 0.75f / 20.0f); }
}

StringArray FMSynth::algorithmNames()
{
    return { "1: 4>3>2>1 (serie)", "2: (3+4)>2>1", "3: (4>3 + 2)>1", "4: (4>2 + 3)>1", "5: dos pares (2>1, 4>3)",
             "6: 4 > 1,2,3", "7: 4>3 + 2 + 1", "8: aditivo (4 portadoras)" };
}

const std::vector<SynthParamInfo>& FMSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        std::vector<SynthParamInfo> v;
        v.push_back (C ("alg", "Algoritmo", algorithmNames(), 0));
        v.push_back (P ("fb", "Realimentacion (OP4)", 0, 7, 0, "", 0, 1));
        for (auto& x : v) x.group = "Algoritmo";
        for (int o = 1; o <= 4; ++o)
        {
            const String n (o);
            // los textos se copian en StringArray/String internamente: los punteros temporales no se guardan
            SynthParamInfo r; r.id = "r" + n; r.name = "OP" + n + " ratio (frecuencia)"; r.min = 0.5f; r.max = 16; r.def = 1; r.skewMid = 3; r.decimals = 2; v.push_back (r);
            SynthParamInfo d; d.id = "d" + n; d.name = "OP" + n + " desafinacion"; d.min = -50; d.max = 50; d.def = 0; d.unit = "cents"; d.decimals = 0; v.push_back (d);
            SynthParamInfo l; l.id = "l" + n; l.name = "OP" + n + " nivel (0-99)"; l.min = 0; l.max = 99; l.def = o == 1 ? 99.0f : 0.0f; l.decimals = 0; v.push_back (l);
            SynthParamInfo a; a.id = "a" + n; a.name = "OP" + n + " ataque"; a.min = 0.001f; a.max = 10; a.def = 0.002f; a.unit = "s"; a.skewMid = 0.3f; a.decimals = 3; v.push_back (a);
            SynthParamInfo dc; dc.id = "dc" + n; dc.name = "OP" + n + " decaimiento"; dc.min = 0.01f; dc.max = 20; dc.def = 1.0f; dc.unit = "s"; dc.skewMid = 1; dc.decimals = 2; v.push_back (dc);
            SynthParamInfo s; s.id = "s" + n; s.name = "OP" + n + " sostenido"; s.min = 0; s.max = 1; s.def = o == 1 ? 0.8f : 0.5f; s.decimals = 2; v.push_back (s);
            SynthParamInfo rl; rl.id = "rl" + n; rl.name = "OP" + n + " liberacion"; rl.min = 0.005f; rl.max = 10; rl.def = 0.3f; rl.unit = "s"; rl.skewMid = 0.5f; rl.decimals = 3; v.push_back (rl);
            SynthParamInfo vs; vs.id = "v" + n; vs.name = "OP" + n + " sensibilidad a velocidad"; vs.min = 0; vs.max = 1; vs.def = 0.3f; vs.decimals = 2; v.push_back (vs);
            for (size_t k = v.size() - 8; k < v.size(); ++k)
            {
                v[k].group = "OP" + n;
                v[k].name = v[k].name.fromFirstOccurrenceOf (" ", false, false); // el grupo ya dice el operador
            }
        }
        v.push_back (P ("tr", "Transposicion", -24, 24, 0, "st", 0, 0));
        v.push_back (P ("vibr", "Vibrato: velocidad", 0.1f, 12, 5.5f, "Hz", 0, 1));
        v.push_back (P ("vibd", "Vibrato: profundidad", 0, 100, 0, "cents", 0, 0));
        v.push_back (C ("mono", "Modo", { "Polifonico", "Monofonico" }, 0));
        v.push_back (P ("glide", "Portamento", 0, 1, 0, "s", 0.2f, 3));
        v.push_back (P ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2));
        for (auto& x : v) if (x.group.isEmpty()) x.group = "Global";
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> FMSynth::getPresets() const
{
    using V = std::vector<std::pair<String, float>>;
    // op(n, ratio, nivel, ataque, decaimiento, sostenido, liberacion)
    auto op = [] (int n, float r, float l, float a, float d, float s, float rl, float vs = 0.3f) {
        const String k (n);
        return V { { "r" + k, r }, { "l" + k, l }, { "a" + k, a }, { "dc" + k, d }, { "s" + k, s }, { "rl" + k, rl }, { "v" + k, vs } };
    };
    auto mk = [&] (const char* name, int alg, float fb, std::initializer_list<V> ops, V extra = {}) {
        SynthPresetValues p;
        p.name = name;
        p.values.push_back ({ "alg", (float) alg - 1 });
        p.values.push_back ({ "fb", fb });
        for (auto& o : ops) p.values.insert (p.values.end(), o.begin(), o.end());
        p.values.insert (p.values.end(), extra.begin(), extra.end());
        return p;
    };
    return {
        mk ("Init (seno)", 1, 0, { op (1, 1, 99, 0.002f, 1, 0.8f, 0.3f) }),
        mk ("DX Bajo solido (Solid Bass)", 1, 5, { op (1, 0.5f, 99, 0.001f, 1.2f, 0.6f, 0.08f), op (2, 0.5f, 82, 0.001f, 0.35f, 0.25f, 0.1f, 0.6f),
                                                  op (3, 1, 70, 0.001f, 0.25f, 0.1f, 0.1f), op (4, 1, 64, 0.001f, 0.3f, 0.2f, 0.1f) }, { { "mono", 1 }, { "glide", 0.02f } }),
        mk ("Bajo Lately (TX)", 5, 6, { op (1, 0.5f, 99, 0.001f, 0.9f, 0.5f, 0.06f), op (2, 0.5f, 85, 0.001f, 0.18f, 0.0f, 0.06f, 0.7f),
                                        op (3, 1, 90, 0.001f, 1.0f, 0.5f, 0.06f), op (4, 1, 74, 0.001f, 0.12f, 0.0f, 0.06f, 0.7f) }, { { "mono", 1 } }),
        mk ("Sub FM (seno grave)", 1, 0, { op (1, 0.5f, 99, 0.002f, 3, 0.9f, 0.15f), op (2, 0.5f, 55, 0.001f, 0.1f, 0.0f, 0.1f, 0.5f) }, { { "mono", 1 }, { "glide", 0.04f } }),
        mk ("Bajo slap FM", 1, 4, { op (1, 1, 99, 0.001f, 0.8f, 0.3f, 0.08f), op (2, 3, 80, 0.001f, 0.08f, 0.0f, 0.08f, 0.9f),
                                    op (3, 1, 60, 0.001f, 0.3f, 0.0f, 0.1f), op (4, 7, 55, 0.001f, 0.03f, 0.0f, 0.05f) }, { { "mono", 1 } }),
        mk ("Bajo funk de goma", 2, 3, { op (1, 0.5f, 99, 0.001f, 0.6f, 0.5f, 0.06f), op (2, 0.5f, 78, 0.001f, 0.25f, 0.1f, 0.06f, 0.8f),
                                         op (3, 1.5f, 60, 0.001f, 0.2f, 0.0f, 0.06f), op (4, 1, 66, 0.001f, 0.3f, 0.1f, 0.06f) }, { { "mono", 1 }, { "glide", 0.03f } }),
        mk ("Piano electrico FM", 5, 2, { op (1, 1, 99, 0.001f, 2.5f, 0.0f, 0.4f, 0.5f), op (2, 14, 62, 0.001f, 0.4f, 0.0f, 0.3f, 0.9f),
                                          op (3, 1, 92, 0.001f, 3.0f, 0.0f, 0.5f, 0.5f), op (4, 1, 70, 0.001f, 1.5f, 0.0f, 0.4f, 0.8f) }),
        mk ("Campana FM", 5, 0, { op (1, 1, 99, 0.001f, 4, 0, 2), op (2, 3.5f, 80, 0.001f, 3, 0, 2), op (3, 1, 85, 0.001f, 3, 0, 2), op (4, 5.19f, 70, 0.001f, 2, 0, 2) }),
        mk ("Marimba FM", 5, 0, { op (1, 1, 99, 0.001f, 0.6f, 0, 0.3f), op (2, 4, 75, 0.001f, 0.08f, 0, 0.1f, 0.8f), op (3, 3, 70, 0.001f, 0.3f, 0, 0.2f), op (4, 10, 50, 0.001f, 0.05f, 0, 0.05f) }),
        mk ("Metales FM (Brass)", 2, 6, { op (1, 1, 99, 0.05f, 0.5f, 0.85f, 0.2f), op (2, 1, 82, 0.08f, 0.6f, 0.7f, 0.2f, 0.6f), op (3, 1, 70, 0.1f, 0.4f, 0.6f, 0.2f), op (4, 1, 72, 0.06f, 0.5f, 0.5f, 0.2f) }, { { "vibd", 8 } }),
        mk ("Organo FM", 8, 0, { op (1, 1, 99, 0.005f, 1, 1, 0.08f), op (2, 2, 88, 0.005f, 1, 1, 0.08f), op (3, 3, 80, 0.005f, 1, 1, 0.08f), op (4, 4, 75, 0.005f, 1, 1, 0.08f) }, { { "vibd", 10 } }),
        mk ("Clavinet FM", 1, 5, { op (1, 1, 99, 0.001f, 0.9f, 0.2f, 0.06f), op (2, 3, 78, 0.001f, 0.5f, 0.2f, 0.06f), op (3, 1, 66, 0.001f, 0.3f, 0.0f, 0.05f), op (4, 2, 60, 0.001f, 0.2f, 0.0f, 0.05f) }),
        mk ("Pluck FM", 1, 3, { op (1, 1, 99, 0.001f, 0.5f, 0, 0.2f), op (2, 2, 80, 0.001f, 0.15f, 0, 0.1f, 0.7f), op (3, 1, 60, 0.001f, 0.1f, 0, 0.1f), op (4, 3, 55, 0.001f, 0.05f, 0, 0.05f) }),
        mk ("Pad FM etereo", 6, 2, { op (1, 1, 92, 1.5f, 3, 0.8f, 2.5f, 0.1f), op (2, 2, 85, 2.0f, 3, 0.7f, 2.5f, 0.1f), op (3, 0.5f, 85, 1.8f, 3, 0.8f, 2.5f, 0.1f), op (4, 3, 55, 2.5f, 4, 0.5f, 2.5f, 0.1f) }, { { "vibd", 6 }, { "vibr", 4 } }),
    };
}

FMSynth::FMSynth() { initParams(); presetName = "Init (seno)"; }

void FMSynth::noteOn (int note, int velocity, int tuneSemis)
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
        if (! legato)
        {
            v->on = true;
            for (auto& e : v->env) e.stage = 1;
        }
        lastMonoNote = note;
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

void FMSynth::noteOff (int note)
{
    for (auto& v : voices)
        if (v.on && v.held && v.note == note)
        {
            v.held = false;
            for (auto& e : v.env) if (e.stage != 0) e.stage = 4;
        }
}

void FMSynth::allNotesOff() { for (auto& v : voices) v = Voice(); }

void FMSynth::render (AudioBuffer<float>& out, int start, int n)
{
    const auto& alg = fmAlg ((int) get ("alg"));
    const float fbv = get ("fb");
    const float beta = fbv <= 0.0f ? 0.0f : (float) (MathConstants<double>::pi * std::pow (2.0, fbv - 7.0));
    float ratio[4], det[4], lvl[4], A[4], D[4], S[4], R[4], vs[4];
    for (int o = 0; o < 4; ++o)
    {
        const String k (o + 1);
        ratio[o] = get ("r" + k); det[o] = get ("d" + k); lvl[o] = get ("l" + k);
        A[o] = get ("a" + k); D[o] = get ("dc" + k); S[o] = get ("s" + k); R[o] = get ("rl" + k); vs[o] = get ("v" + k);
    }
    bool isCarrier[4] {};
    for (int c : alg.carriers) isCarrier[c] = true;
    const float carrierNorm = 0.7f / std::sqrt ((float) alg.carriers.size());
    const float vol = get ("vol");
    const float mw = modWheel.load();
    const double vibInc = (mw > 0.01f ? jmax (5.5f, get ("vibr")) : get ("vibr")) / sr;
    const float vibDepth = get ("vibd") + mw * 60.0f;  // rueda de modulacion = vibrato
    const double bendMul = bendRatio();
    const float glide = get ("glide");
    const float glideCoef = glide > 0 ? (float) std::exp (-1.0 / (glide * sr)) : 0.0f;
    float* L = out.getWritePointer (0) + start;
    float* Rr = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    int count = 0;
    const double lfo0 = lfo;
    // coeficientes de envolvente por muestra
    float attInc[4], decK[4], relK[4];
    for (int o = 0; o < 4; ++o)
    {
        attInc[o] = 1.0f / (float) jmax (1.0, A[o] * sr);
        decK[o] = (float) std::exp (-4.6 / jmax (1.0, D[o] * sr));
        relK[o] = (float) std::exp (-6.9 / jmax (1.0, R[o] * sr));
    }
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        float gain[4];
        for (int o = 0; o < 4; ++o)
            gain[o] = dxLevel (lvl[o]) * (1.0f - vs[o] + vs[o] * v.vel);
        double lph = lfo0;
        for (int i = 0; i < n; ++i)
        {
            v.freq = v.target + (v.freq - v.target) * glideCoef;
            const double vib = vibDepth > 0 ? std::pow (2.0, vibDepth / 1200.0 * std::sin (twoPi * lph)) : 1.0;
            lph += vibInc;
            bool alive = false;
            float env[4];
            for (int o = 0; o < 4; ++o)
            {
                auto& e = v.env[o];
                switch (e.stage)
                {
                    case 1: e.v += attInc[o]; if (e.v >= 1.0f) { e.v = 1.0f; e.stage = 2; } break;
                    case 2: e.v = S[o] + (e.v - S[o]) * decK[o]; break;
                    case 4: e.v *= relK[o]; if (e.v < 1.0e-5f) { e.v = 0; e.stage = 0; } break;
                    default: break;
                }
                env[o] = e.v;
                if (isCarrier[o] && e.stage != 0) alive = true;
            }
            if (! alive) { v.on = false; break; }
            float sample = 0.0f;
            for (int o = 3; o >= 0; --o)
            {
                double mod = 0.0;
                for (int m : alg.mods[o]) mod += v.out[m] * 4.0 * MathConstants<double>::pi;  // indice maximo ~4*pi
                if (o == 3 && beta > 0.0f) mod += beta * 0.5f * (v.fb1 + v.fb2);
                const double f = v.freq * bendMul * vib * ratio[o] * std::pow (2.0, det[o] / 1200.0);
                v.ph[o] += f / sr;
                v.ph[o] -= std::floor (v.ph[o]);
                v.out[o] = (float) std::sin (twoPi * v.ph[o] + mod) * env[o] * gain[o];
                if (o == 3) { v.fb2 = v.fb1; v.fb1 = v.out[3]; }
            }
            for (int c : alg.carriers) sample += v.out[c];
            sample *= carrierNorm * vol;
            L[i] += sample;
            Rr[i] += sample;
        }
    }
    lfo = lfo0 + vibInc * n;
    lfo -= std::floor (lfo);
    active = count;
}

// ============================================================================
// Pluck (Karplus-Strong)
// ============================================================================
const std::vector<SynthParamInfo>& PluckSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info {
        P ("decay", "Decaimiento", 0.05f, 12, 1.5f, "s", 1.5f, 2),
        P ("tone", "Tono (brillo)", 0, 1, 0.6f, "", 0, 2),
        P ("veltone", "Velocidad -> brillo", 0, 1, 0.5f, "", 0, 2),
        P ("pick", "Posicion de pulsacion", 0.02f, 0.5f, 0.15f, "", 0, 2),
        C ("exc", "Excitacion", { "Ruido (cuerda)", "Sierra (sinte)", "Suave (dedo)" }, 0),
        P ("body", "Cuerpo (filtro)", 300, 16000, 7000, "Hz", 3000, 0),
        P ("detune", "Doble cuerda / estereo", 0, 30, 6, "cents", 0, 1),
        P ("width", "Anchura estereo", 0, 1, 0.6f, "", 0, 2),
        P ("rel", "Liberacion (al soltar)", 0.01f, 5, 0.25f, "s", 0.5f, 2),
        C ("hold", "Al soltar la tecla", { "Apagar (liberacion)", "Dejar sonar" }, 1),
        P ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2),
    };
    return info;
}

std::vector<SynthPresetValues> PluckSynth::getPresets() const
{
    return {
        { "Pluck clasico (FL)", { { "decay", 0.9f }, { "tone", 0.55f }, { "exc", 1 }, { "body", 6000 }, { "detune", 8 }, { "hold", 1 } } },
        { "Pluck de house tropical", { { "decay", 0.45f }, { "tone", 0.8f }, { "exc", 1 }, { "body", 9000 }, { "detune", 12 }, { "width", 0.9f }, { "hold", 1 } } },
        { "Guitarra de nylon", { { "decay", 3.0f }, { "tone", 0.45f }, { "pick", 0.18f }, { "exc", 2 }, { "body", 4500 }, { "detune", 2 }, { "hold", 1 } } },
        { "Cuatro (doble cuerda)", { { "decay", 2.2f }, { "tone", 0.8f }, { "pick", 0.1f }, { "exc", 0 }, { "body", 9000 }, { "detune", 14 }, { "width", 0.8f }, { "hold", 1 } } },
        { "Arpa", { { "decay", 4.0f }, { "tone", 0.5f }, { "pick", 0.3f }, { "exc", 2 }, { "body", 7000 }, { "detune", 3 }, { "hold", 1 } } },
        { "Koto", { { "decay", 2.5f }, { "tone", 0.9f }, { "pick", 0.07f }, { "exc", 0 }, { "body", 10000 }, { "detune", 4 }, { "hold", 1 } } },
        { "Pizzicato", { { "decay", 0.35f }, { "tone", 0.4f }, { "pick", 0.25f }, { "exc", 2 }, { "body", 3500 }, { "detune", 6 }, { "hold", 0 }, { "rel", 0.1f } } },
        { "Bajo pulsado", { { "decay", 1.8f }, { "tone", 0.3f }, { "pick", 0.2f }, { "exc", 2 }, { "body", 1800 }, { "detune", 0 }, { "width", 0 }, { "hold", 0 }, { "rel", 0.12f } } },
        { "Banjo", { { "decay", 1.2f }, { "tone", 0.95f }, { "pick", 0.05f }, { "exc", 0 }, { "body", 12000 }, { "detune", 5 }, { "hold", 1 } } },
        { "Campanita pulsada", { { "decay", 2.5f }, { "tone", 1.0f }, { "pick", 0.5f }, { "exc", 1 }, { "body", 14000 }, { "detune", 20 }, { "width", 1 }, { "hold", 1 } } },
    };
}

PluckSynth::PluckSynth()
{
    initParams();
    presetName = "Pluck clasico (FL)";
    applyPreset (presetName);
    for (auto& v : voices)
        for (auto& s : v.s)
            s.line.assign (8192, 0.0f);
}

void PluckSynth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) { noteOff (note); return; }
    Voice* v = nullptr;
    for (auto& c : voices) if (! c.on) { v = &c; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& c : voices) if (c.age < v->age) v = &c;
    }
    v->on = v->held = true;
    v->note = note;
    v->vel = velocity / 127.0f;
    v->age = ++counter;
    v->rel = 1.0f;
    v->silent = 0;
    v->bodyL = v->bodyR = 0;
    const float tone = jlimit (0.0f, 1.0f, get ("tone") + get ("veltone") * (v->vel - 0.7f));
    const int exc = (int) get ("exc");
    const float pick = get ("pick");
    const float det = get ("detune");
    for (int k = 0; k < 2; ++k)
    {
        auto& s = v->s[k];
        const double f = mtof (note + tuneSemis + (k == 0 ? -det : det) / 200.0);
        const double L = jlimit (4.0, (double) s.line.size() - 4, sr / f);
        s.len = L;
        const int N = (int) std::floor (L - 0.5);
        const double frac = L - N - 0.5;
        s.apCoef = (float) ((1.0 - frac) / (1.0 + frac));
        s.apState = 0;
        s.last = 0;
        s.pos = 0;
        std::fill (s.line.begin(), s.line.end(), 0.0f);
        // Excitacion: rafaga filtrada (mas oscura con tono bajo) con filtro de peine de la posicion de pulsacion
        float lp = 0.0f;
        const float a = 0.05f + 0.95f * tone * tone;
        std::vector<float> ex ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            float x;
            if (exc == 1) x = 2.0f * (float) i / N - 1.0f;
            else if (exc == 2) x = (float) std::sin (MathConstants<double>::pi * i / N) * (rng.nextFloat() * 0.6f + 0.4f);
            else x = rng.nextFloat() * 2.0f - 1.0f;
            lp += a * (x - lp);
            ex[(size_t) i] = lp;
        }
        const int P = jmax (1, (int) (pick * N));
        float mean = 0;
        for (int i = 0; i < N; ++i)
        {
            const float y = ex[(size_t) i] - (i >= P ? ex[(size_t) (i - P)] : 0.0f);
            s.line[(size_t) i] = y;
            mean += y;
        }
        mean /= N;
        for (int i = 0; i < N; ++i) s.line[(size_t) i] = (s.line[(size_t) i] - mean) * v->vel;
    }
}

void PluckSynth::noteOff (int note)
{
    const bool letRing = get ("hold") > 0.5f;
    for (auto& v : voices)
        if (v.on && v.held && v.note == note)
        {
            v.held = false;
            if (! letRing)
                v.rel = (float) std::exp (-6.9 / jmax (1.0, get ("rel") * sr));
        }
}

void PluckSynth::allNotesOff() { for (auto& v : voices) { v.on = false; v.held = false; } }

void PluckSynth::render (AudioBuffer<float>& out, int start, int n)
{
    const float decay = get ("decay"), tone = get ("tone");
    const float damp = 0.5f * (1.0f - 0.9f * tone);            // 0.05 (brillante) .. 0.5 (oscuro)
    const float bodyA = (float) std::exp (-twoPi * get ("body") / sr);
    const float width = get ("width"), vol = get ("vol") * 0.8f;
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    int count = 0;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        float gains[2];
        for (int k = 0; k < 2; ++k)
            gains[k] = (float) std::pow (10.0, -3.0 / (jmax (0.02f, decay) * (sr / v.s[k].len)));
        float peak = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            float o[2];
            for (int k = 0; k < 2; ++k)
            {
                auto& s = v.s[k];
                const int N = (int) std::floor (s.len - 0.5);
                const float x = s.line[(size_t) s.pos];
                float y = ((1.0f - damp) * x + damp * s.last) * gains[k] * v.rel;
                s.last = x;
                // pasa-todo de afinacion fina
                const float ap = s.apCoef * y + s.apState;
                s.apState = y - s.apCoef * ap;
                s.line[(size_t) s.pos] = ap;
                s.pos = (s.pos + 1) % jmax (2, N);
                o[k] = x;
            }
            v.bodyL = o[0] + bodyA * (v.bodyL - o[0]);
            v.bodyR = o[1] + bodyA * (v.bodyR - o[1]);
            const float m = 0.5f * (v.bodyL + v.bodyR), sd = 0.5f * (v.bodyL - v.bodyR) * width;
            L[i] += (m + sd) * vol;
            R[i] += (m - sd) * vol;
            peak = jmax (peak, std::abs (m));
        }
        if (peak < 1.0e-4f) { if (++v.silent > 8) v.on = false; }
        else v.silent = 0;
    }
    active = count;
}

// ============================================================================
// Bajo 303
// ============================================================================
const std::vector<SynthParamInfo>& Bass303::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info {
        C ("wave", "Onda", { "Sierra", "Cuadrada" }, 0),
        C ("poly", "Modo de voces", { "Mono (303 original)", "POLIFONICO" }, 0),
        P ("tune", "Afinacion", -12, 12, 0, "st", 0, 1),
        P ("cutoff", "Corte (cutoff)", 30, 8000, 600, "Hz", 500, 0),
        P ("reso", "Resonancia", 0, 1, 0.6f, "", 0, 2),
        P ("envmod", "Env mod", 0, 1, 0.5f, "", 0, 2),
        P ("decay", "Decaimiento (decay)", 0.03f, 3, 0.3f, "s", 0.4f, 2),
        P ("accent", "Acento (velocidad >= 110)", 0, 1, 0.6f, "", 0, 2),
        P ("slide", "Tiempo de slide (legato)", 0.01f, 0.5f, 0.06f, "s", 0.1f, 3),
        P ("drive", "Distorsion", 0, 1, 0.2f, "", 0, 2),
        P ("sub", "Sub-oscilador (octava abajo)", 0, 1, 0, "", 0, 2),
        P ("subwave", "Sub: seno / cuadrada", 0, 1, 0, "", 0, 2),
        P ("adecay", "Decaimiento de volumen", 0.1f, 8, 4, "s", 1.5f, 2),
        P ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2),
    };
    return info;
}

std::vector<SynthPresetValues> Bass303::getPresets() const
{
    return {
        { "Acid clasico", { { "cutoff", 500 }, { "reso", 0.7f }, { "envmod", 0.6f }, { "decay", 0.3f }, { "accent", 0.7f }, { "drive", 0.25f } } },
        { "Acid chillon (squelch)", { { "cutoff", 350 }, { "reso", 0.92f }, { "envmod", 0.85f }, { "decay", 0.22f }, { "accent", 0.9f }, { "drive", 0.5f } } },
        { "Acid cuadrado", { { "wave", 1 }, { "cutoff", 600 }, { "reso", 0.75f }, { "envmod", 0.55f }, { "decay", 0.35f }, { "accent", 0.6f } } },
        { "Bajo profundo (con sub)", { { "cutoff", 300 }, { "reso", 0.3f }, { "envmod", 0.3f }, { "decay", 0.5f }, { "sub", 0.6f }, { "drive", 0.15f } } },
        { "Sub 808 (seno puro)", { { "cutoff", 60 }, { "reso", 0 }, { "envmod", 0 }, { "sub", 1.0f }, { "subwave", 0 }, { "adecay", 2.5f }, { "slide", 0.08f }, { "drive", 0.3f } } },
        { "Sub reggaeton", { { "cutoff", 140 }, { "reso", 0.1f }, { "envmod", 0.15f }, { "decay", 0.2f }, { "sub", 0.9f }, { "adecay", 1.2f }, { "drive", 0.45f }, { "slide", 0.05f } } },
        { "Bajo techno oscuro", { { "cutoff", 220 }, { "reso", 0.55f }, { "envmod", 0.45f }, { "decay", 0.18f }, { "accent", 0.5f }, { "drive", 0.6f } } },
        { "Bajo house redondo", { { "wave", 1 }, { "cutoff", 420 }, { "reso", 0.35f }, { "envmod", 0.35f }, { "decay", 0.25f }, { "sub", 0.4f }, { "drive", 0.1f } } },
        { "Reese / distorsionado", { { "cutoff", 900 }, { "reso", 0.4f }, { "envmod", 0.2f }, { "decay", 0.8f }, { "drive", 0.85f }, { "sub", 0.3f } } },
        { "Acordes acid (polifonico)", { { "poly", 1 }, { "cutoff", 700 }, { "reso", 0.6f }, { "envmod", 0.5f }, { "decay", 0.4f }, { "accent", 0.5f }, { "drive", 0.2f }, { "adecay", 3.0f } } },
        { "Stab rave (polifonico)", { { "poly", 1 }, { "wave", 1 }, { "cutoff", 900 }, { "reso", 0.75f }, { "envmod", 0.7f }, { "decay", 0.18f }, { "accent", 0.8f }, { "drive", 0.45f }, { "adecay", 0.8f } } },
    };
}

Bass303::Bass303() { initParams(); presetName = "Acid clasico"; applyPreset (presetName); held.reserve (32); }

void Bass303::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) { noteOff (note); return; }
    const double f = mtof (note + tuneSemis + get ("tune"));
    const bool acc = velocity >= 110;
    syncMode();
    if (isPoly())
    {
        // POLIFONICO: cada nota toma una voz libre (o la mas antigua); sin slide entre voces
        Voice* v = nullptr;
        for (auto& x : voices) if (x.gate && x.note == note) { v = &x; break; }   // misma nota: se reataca
        if (v == nullptr) for (auto& x : voices) if (! x.sounding()) { v = &x; break; }
        if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
        v->note = note;
        v->freq = v->targetFreq = f;
        v->fenv = 1.0f; v->ampTarget = 1.0f; v->gate = true; v->accent = acc;
        if (acc) v->accentEnv = 1.0f;
        v->age = ++counter;
        return;
    }
    auto& v = voices[0];
    const bool legato = ! held.empty() && v.gate;
    if (held.size() < 32) held.push_back (note);
    v.targetFreq = f;
    v.accent = acc;
    v.note = note;
    if (! legato)
    {
        v.freq = f;          // sin slide: salto directo y nueva envolvente
        v.fenv = 1.0f;
        v.ampTarget = 1.0f;
        if (acc) v.accentEnv = 1.0f;
        v.gate = true;
    }
}

void Bass303::syncMode()
{
    const bool poly = isPoly();
    if (poly == wasPoly) return;
    // cambio de modo: lo que sonaba se suelta suavemente y se empieza de cero
    wasPoly = poly;
    held.clear();
    for (auto& v : voices) v.gate = false;
}

void Bass303::noteOff (int note)
{
    if (isPoly())
    {
        for (auto& v : voices) if (v.gate && v.note == note) v.gate = false;
        held.clear();
        return;
    }
    auto& v = voices[0];
    held.erase (std::remove (held.begin(), held.end(), note), held.end());
    if (! held.empty())
        v.targetFreq = mtof (held.back() + get ("tune")); // vuelve con slide a la nota mantenida
    else
        v.gate = false;
}

void Bass303::allNotesOff()
{
    held.clear();
    for (auto& v : voices) { v.gate = false; v.amp = 0; v.note = -1; }
    active = 0;
}

void Bass303::render (AudioBuffer<float>& out, int start, int n)
{
    syncMode();
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    int count = 0;
    for (auto& v : voices)
        if (v.sounding()) { renderVoice (v, L, R, n); if (v.sounding()) ++count; }
    active = count;
}

void Bass303::renderVoice (Voice& v, float* L, float* R, int n)
{
    const int wave = (int) get ("wave");
    const float cutoff = get ("cutoff"), reso = get ("reso"), envmod = get ("envmod");
    const float accAmt = get ("accent");
    const float decay = v.accent ? jmin (0.2f, get ("decay")) : get ("decay"); // el acento acorta el decay (como la 303)
    const float fenvK = (float) std::exp (-4.6 / (jmax (0.01f, decay) * sr));
    const float accK = (float) std::exp (-4.6 / (0.2 * sr));
    const float slideK = (float) std::exp (-1.0 / (jmax (0.005f, get ("slide")) * sr));
    const float aDecK = (float) std::exp (-4.6 / (jmax (0.05f, get ("adecay")) * sr));
    const float relK = (float) std::exp (-1.0 / (0.006 * sr));
    const float attStep = 1.0f / (float) (0.003 * sr);
    const float drive = get ("drive"), sub = get ("sub"), subWave = get ("subwave"), vol = get ("vol");
    const float k = reso * 3.9f;
    const float accBoost = v.accent ? 1.0f + accAmt * 0.6f : 1.0f;
    const float polyGain = isPoly() ? 0.6f : 1.0f;   // margen para acordes
    const double bendMul = bendRatio();
    for (int i = 0; i < n; ++i)
    {
        v.freq = v.targetFreq + (v.freq - v.targetFreq) * slideK;
        // Envolventes
        v.fenv *= fenvK;
        v.accentEnv *= accK;
        if (v.gate)
        {
            if (v.amp < v.ampTarget) v.amp = jmin (v.ampTarget, v.amp + attStep);
            else v.amp = v.ampTarget;
            v.ampTarget *= aDecK;
        }
        else
            v.amp *= relK;
        // Oscilador con anti-alias polyBLEP
        const double dt = v.freq * bendMul / sr;
        v.phase += dt;
        if (v.phase >= 1.0) v.phase -= 1.0;
        auto blep = [dt] (double t) {
            if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
            if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
            return 0.0;
        };
        double osc;
        if (wave == 0) osc = 2.0 * v.phase - 1.0 - blep (v.phase);
        else
        {
            osc = v.phase < 0.5 ? 1.0 : -1.0;
            osc += blep (v.phase);
            double p2 = v.phase + 0.5; if (p2 >= 1.0) p2 -= 1.0;
            osc -= blep (p2);
        }
        // Filtro escalera de 4 polos con saturacion
        const double fcOct = envmod * v.fenv * 4.5 + (v.accent ? accAmt * v.accentEnv * 2.0 : 0.0);
        const double fc = jlimit (20.0, sr * 0.3, cutoff * std::pow (2.0, fcOct));
        const float g = (float) (1.0 - std::exp (-twoPi * fc / sr));
        auto& z = v.z;
        const float u = std::tanh ((float) osc * 0.8f - k * z[3]);
        z[0] += g * (u - z[0]);
        z[1] += g * (z[0] - z[1]);
        z[2] += g * (z[1] - z[2]);
        z[3] += g * (z[2] - z[3]);
        float y = z[3] * (1.0f + k * 0.35f);
        // Sub-oscilador (sin filtrar, para subs limpios)
        v.subPhase += dt * 0.5;
        if (v.subPhase >= 1.0) v.subPhase -= 1.0;
        const float sSin = (float) std::sin (twoPi * v.subPhase);
        const float sSq = v.subPhase < 0.5 ? 0.7f : -0.7f;
        y = y * (1.0f - 0.5f * sub) + sub * (sSin * (1.0f - subWave) + sSq * subWave);
        // Distorsion
        if (drive > 0.0f)
        {
            const float d = 1.0f + drive * 8.0f;
            y = std::tanh (y * d) / std::tanh (d) * (1.0f - drive * 0.3f);
        }
        const float s = y * v.amp * accBoost * vol * 0.8f * polyGain;
        L[i] += s;
        R[i] += s;
    }
}

// ============================================================================
std::unique_ptr<ParamInstrument> createNativeSynth (const String& id)
{
    if (id == "fm4") return std::make_unique<FMSynth>();
    if (id == "pluck") return std::make_unique<PluckSynth>();
    if (id == "bass303") return std::make_unique<Bass303>();
    return createExtraSynth (id);
}

StringArray nativeSynthIds()
{
    StringArray ids { "fm4", "pluck", "bass303" };
    ids.addArray (extraSynthIds());
    return ids;
}

String nativeSynthName (const String& id)
{
    if (id == "fm4") return "FM 4-OP (estilo DX100)";
    if (id == "pluck") return "Pluck (cuerda pulsada)";
    if (id == "bass303") return "Bajo 303 / Sub";
    return extraSynthName (id);
}
}
