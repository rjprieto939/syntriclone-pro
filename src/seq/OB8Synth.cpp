#include "seq/OB8Synth.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    inline double mtof (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }
    inline float polyBlep (double t, double dt)
    {
        if (t < dt) { const double x = t / dt; return (float) (x + x - x * x - 1.0); }
        if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return (float) (x * x + x + x + 1.0); }
        return 0.0f;
    }
    SynthParamInfo P (const String& id, const String& name, float mn, float mx, float def, const String& unit, float skew, int dec, const String& group, StringArray ch = {})
    {
        SynthParamInfo p;
        p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; p.decimals = dec; p.group = group; p.choices = ch;
        return p;
    }
    const StringArray onOff { "Apagado", "Encendido" };
}

OB8Synth::OB8Synth() { initParams(); presetName = "Init"; }

void OB8Synth::prepare (double rate, int)
{
    sr = rate;
    allNotesOff();
}

const std::vector<SynthParamInfo>& OB8Synth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info = [] {
        std::vector<SynthParamInfo> v;
        // VCO 1
        v.push_back (P ("saw1", "Sierra", 0, 1, 1, "", 0, 0, "VCO 1", onOff));
        v.push_back (P ("pul1", "Pulso", 0, 1, 0, "", 0, 0, "VCO 1", onOff));
        v.push_back (P ("tri1", "Triangulo", 0, 1, 0, "", 0, 0, "VCO 1", onOff));
        v.push_back (P ("oct1", "Octava", -2, 2, 0, "", 0, 0, "VCO 1"));
        v.push_back (P ("lvl1", "Nivel", 0, 1, 0.8f, "", 0, 2, "VCO 1"));
        // VCO 2
        v.push_back (P ("saw2", "Sierra", 0, 1, 1, "", 0, 0, "VCO 2", onOff));
        v.push_back (P ("pul2", "Pulso", 0, 1, 0, "", 0, 0, "VCO 2", onOff));
        v.push_back (P ("tri2", "Triangulo", 0, 1, 0, "", 0, 0, "VCO 2", onOff));
        v.push_back (P ("freq2", "Frecuencia (semitonos)", -24, 24, 0, "st", 0, 0, "VCO 2"));
        v.push_back (P ("det2", "Desafinacion fina", -50, 50, 7, "ct", 0, 0, "VCO 2"));
        v.push_back (P ("lvl2", "Nivel", 0, 1, 0.8f, "", 0, 2, "VCO 2"));
        v.push_back (P ("sync", "Sync (VCO 2 a VCO 1)", 0, 1, 0, "", 0, 0, "VCO 2", onOff));
        v.push_back (P ("fenv2", "Env. filtro -> tono VCO 2", 0, 48, 0, "st", 0, 0, "VCO 2"));
        // comunes
        v.push_back (P ("pw", "Ancho de pulso", 0.05f, 0.95f, 0.5f, "", 0, 2, "Mezcla"));
        v.push_back (P ("noise", "Ruido", 0, 1, 0, "", 0, 2, "Mezcla"));
        // VCF
        v.push_back (P ("poles", "Filtro", 0, 1, 1, "", 0, 0, "Filtro", { "2 polos (12 dB/oct)", "4 polos (24 dB/oct)" }));
        v.push_back (P ("cutoff", "Corte", 20, 18000, 3000, "Hz", 900, 0, "Filtro"));
        v.push_back (P ("reso", "Resonancia", 0, 1, 0.2f, "", 0, 2, "Filtro"));
        v.push_back (P ("fenv", "Cantidad de envolvente", -1, 1, 0.4f, "", 0, 2, "Filtro"));
        v.push_back (P ("ktrack", "Seguimiento de teclado", 0, 1, 1, "", 0, 0, "Filtro", { "Apagado", "Completo" }));
        v.push_back (P ("fa", "Ataque", 0.001f, 10, 0.005f, "s", 0.4f, 3, "Env. filtro"));
        v.push_back (P ("fd", "Caida", 0.005f, 10, 0.6f, "s", 0.8f, 3, "Env. filtro"));
        v.push_back (P ("fs", "Sostenido", 0, 1, 0.3f, "", 0, 2, "Env. filtro"));
        v.push_back (P ("fr", "Liberacion", 0.005f, 10, 0.4f, "s", 0.8f, 3, "Env. filtro"));
        v.push_back (P ("aa", "Ataque", 0.001f, 10, 0.003f, "s", 0.4f, 3, "Env. volumen"));
        v.push_back (P ("ad", "Caida", 0.005f, 10, 0.8f, "s", 0.8f, 3, "Env. volumen"));
        v.push_back (P ("as", "Sostenido", 0, 1, 0.8f, "", 0, 2, "Env. volumen"));
        v.push_back (P ("ar", "Liberacion", 0.005f, 10, 0.3f, "s", 0.8f, 3, "Env. volumen"));
        // LFO
        v.push_back (P ("lfor", "Velocidad", 0.05f, 25, 5, "Hz", 3, 2, "LFO", {}));
        v.push_back (P ("lfow", "Forma", 0, 3, 0, "", 0, 0, "LFO", { "Seno", "Cuadrada", "Triangulo", "S&H (aleatorio)" }));
        v.push_back (P ("lfo1", "-> Frecuencia VCO 1", 0, 12, 0, "st", 0, 2, "LFO"));
        v.push_back (P ("lfo2", "-> Frecuencia VCO 2", 0, 12, 0, "st", 0, 2, "LFO"));
        v.push_back (P ("lfopw", "-> Ancho de pulso", 0, 0.45f, 0, "", 0, 2, "LFO"));
        v.push_back (P ("lfof", "-> Filtro", 0, 4, 0, "oct", 0, 2, "LFO"));
        v.push_back (P ("lfodel", "Retardo (Page 2)", 0, 5, 0, "s", 1, 2, "LFO"));
        v.push_back (P ("vibr", "Vibrato: velocidad", 0.5f, 12, 5.5f, "Hz", 0, 1, "LFO"));
        v.push_back (P ("vibd", "Vibrato: profundidad (rueda)", 0, 100, 25, "ct", 0, 0, "LFO"));
        // Page 2
        v.push_back (P ("vdet", "Desafinacion entre voces", 0, 30, 4, "ct", 0, 0, "Page 2"));
        v.push_back (P ("porta", "Portamento", 0, 2, 0, "s", 0.3f, 3, "Page 2"));
        v.push_back (P ("mode", "Modo", 0, 3, 0, "", 0, 0, "Page 2", { "Simple (8 voces)", "Doble (2 capas, 4 voces)", "Unisono (todas las voces)", "Division (graves / agudos)" }));
        v.push_back (P ("split", "Punto de division", 36, 84, 60, "", 0, 0, "Page 2"));
        v.push_back (P ("l2tr", "Capa 2: transposicion", -24, 24, 12, "st", 0, 0, "Page 2"));
        v.push_back (P ("spread", "Reparto estereo", 0, 1, 0.5f, "", 0, 2, "Page 2"));
        v.push_back (P ("drift", "Inestabilidad analogica", 0, 1, 0.3f, "", 0, 2, "Page 2"));
        v.push_back (P ("vol", "Volumen", 0, 1, 0.6f, "", 0, 2, "Page 2"));
        return v;
    }();
    return info;
}

std::vector<SynthPresetValues> OB8Synth::getPresets() const
{
    using V = std::vector<std::pair<String, float>>;
    auto mk = [] (const String& n, V v) { return SynthPresetValues { n, v }; };
    return {
        mk ("Init", {}),
        mk ("METALES - Brass OB grueso", { { "saw1", 1 }, { "saw2", 1 }, { "det2", 9 }, { "poles", 0 }, { "cutoff", 900 }, { "reso", 0.15f }, { "fenv", 0.55f },
                                           { "fa", 0.06f }, { "fd", 0.7f }, { "fs", 0.45f }, { "aa", 0.03f }, { "as", 0.9f }, { "ar", 0.25f }, { "vdet", 8 } }),
        mk ("METALES - Stab de metales 80s", { { "saw1", 1 }, { "saw2", 1 }, { "freq2", 12 }, { "det2", 6 }, { "poles", 0 }, { "cutoff", 1200 }, { "fenv", 0.6f },
                                               { "fd", 0.35f }, { "fs", 0.2f }, { "ad", 0.5f }, { "as", 0.4f }, { "ar", 0.15f } }),
        mk ("POLY - Acordes OB (estilo 80s)", { { "saw1", 1 }, { "saw2", 1 }, { "pul2", 1 }, { "freq2", 0 }, { "det2", 10 }, { "poles", 0 }, { "cutoff", 2400 }, { "reso", 0.1f },
                                               { "fenv", 0.35f }, { "fd", 0.9f }, { "fs", 0.5f }, { "aa", 0.005f }, { "ad", 1.2f }, { "as", 0.75f }, { "ar", 0.5f }, { "vdet", 10 } }),
        mk ("POLY - Teclas brillantes", { { "pul1", 1 }, { "saw1", 0 }, { "saw2", 1 }, { "pw", 0.3f }, { "det2", 5 }, { "poles", 0 }, { "cutoff", 4500 }, { "fenv", 0.25f },
                                         { "fd", 0.5f }, { "fs", 0.3f }, { "ad", 0.9f }, { "as", 0.5f }, { "ar", 0.35f } }),
        mk ("CUERDAS - Strings OB", { { "saw1", 1 }, { "saw2", 1 }, { "det2", 12 }, { "poles", 0 }, { "cutoff", 3500 }, { "reso", 0.05f }, { "fenv", 0.1f },
                                      { "aa", 0.35f }, { "ad", 1.5f }, { "as", 0.9f }, { "ar", 0.9f }, { "lfopw", 0.1f }, { "lfor", 0.6f }, { "vdet", 14 }, { "spread", 0.9f } }),
        mk ("PAD - Pad calido 4 polos", { { "saw1", 1 }, { "saw2", 1 }, { "pul2", 1 }, { "det2", 8 }, { "poles", 1 }, { "cutoff", 1400 }, { "reso", 0.25f }, { "fenv", 0.25f },
                                          { "fa", 0.8f }, { "fd", 2.0f }, { "fs", 0.6f }, { "fr", 1.5f }, { "aa", 0.7f }, { "as", 0.9f }, { "ar", 1.6f }, { "lfof", 0.3f }, { "lfor", 0.3f } }),
        mk ("PAD - Pad PWM barrido", { { "saw1", 0 }, { "pul1", 1 }, { "saw2", 0 }, { "pul2", 1 }, { "det2", 6 }, { "lfopw", 0.35f }, { "lfor", 0.9f }, { "poles", 1 }, { "cutoff", 2200 },
                                       { "aa", 0.6f }, { "as", 0.9f }, { "ar", 1.4f }, { "fa", 1.5f }, { "fs", 0.7f }, { "fenv", 0.2f } }),
        mk ("LEAD - Sync lead", { { "saw1", 1 }, { "saw2", 1 }, { "sync", 1 }, { "freq2", 7 }, { "fenv2", 18 }, { "lvl1", 0.3f }, { "poles", 1 }, { "cutoff", 5000 },
                                  { "fenv", 0.3f }, { "fd", 0.6f }, { "fs", 0.4f }, { "mode", 2 }, { "vdet", 6 }, { "porta", 0.04f } }),
        mk ("LEAD - Solista unisono", { { "saw1", 1 }, { "saw2", 1 }, { "det2", 5 }, { "mode", 2 }, { "vdet", 12 }, { "poles", 1 }, { "cutoff", 2600 }, { "reso", 0.3f },
                                        { "fenv", 0.4f }, { "fd", 0.5f }, { "fs", 0.5f }, { "porta", 0.06f }, { "lfodel", 0.8f }, { "lfo1", 0.25f }, { "lfo2", 0.25f } }),
        mk ("LEAD - Silbido", { { "saw1", 0 }, { "tri1", 1 }, { "saw2", 0 }, { "tri2", 0 }, { "lvl2", 0 }, { "noise", 0.08f }, { "poles", 0 }, { "cutoff", 3000 }, { "reso", 0.6f },
                                { "aa", 0.08f }, { "as", 0.9f }, { "ar", 0.2f }, { "lfodel", 0.6f }, { "lfo1", 0.3f }, { "mode", 2 }, { "vdet", 0 }, { "porta", 0.08f } }),
        mk ("BAJO - Bajo OB 4 polos", { { "saw1", 1 }, { "oct1", -1 }, { "pul2", 1 }, { "saw2", 0 }, { "freq2", -12 }, { "poles", 1 }, { "cutoff", 400 }, { "reso", 0.35f },
                                        { "fenv", 0.55f }, { "fd", 0.3f }, { "fs", 0.1f }, { "ad", 0.6f }, { "as", 0.7f }, { "ar", 0.1f }, { "mode", 2 }, { "vdet", 3 } }),
        mk ("BAJO - Bajo funk 2 polos", { { "saw1", 1 }, { "oct1", -1 }, { "saw2", 1 }, { "oct1", -1 }, { "freq2", -12 }, { "det2", 4 }, { "poles", 0 }, { "cutoff", 600 },
                                          { "reso", 0.5f }, { "fenv", 0.7f }, { "fd", 0.18f }, { "fs", 0 }, { "ad", 0.4f }, { "as", 0.6f }, { "ar", 0.08f } }),
        mk ("BAJO - Sub con pulso", { { "saw1", 0 }, { "pul1", 1 }, { "pw", 0.5f }, { "oct1", -1 }, { "lvl2", 0 }, { "poles", 1 }, { "cutoff", 250 }, { "fenv", 0.2f },
                                      { "as", 1.0f }, { "ar", 0.12f }, { "mode", 2 }, { "vdet", 0 } }),
        mk ("ORGANO - Organo rotativo", { { "saw1", 0 }, { "pul1", 1 }, { "tri1", 1 }, { "saw2", 0 }, { "tri2", 1 }, { "freq2", 12 }, { "poles", 0 }, { "cutoff", 6000 },
                                          { "aa", 0.005f }, { "as", 1.0f }, { "ar", 0.05f }, { "lfo1", 0.1f }, { "lfo2", 0.12f }, { "lfor", 6.5f }, { "lfof", 0.1f } }),
        mk ("EFECTO - Sirena S&H", { { "saw1", 1 }, { "saw2", 1 }, { "lfow", 3 }, { "lfor", 8 }, { "lfof", 2.5f }, { "poles", 1 }, { "cutoff", 1500 }, { "reso", 0.7f },
                                     { "as", 1.0f }, { "ar", 1.0f } }),
        mk ("EFECTO - Barrido de ruido", { { "saw1", 0 }, { "lvl1", 0 }, { "lvl2", 0 }, { "noise", 1.0f }, { "poles", 0 }, { "cutoff", 300 }, { "reso", 0.6f }, { "fenv", 1.0f },
                                           { "fa", 2.0f }, { "fd", 3.0f }, { "fs", 0 }, { "aa", 0.5f }, { "ad", 4.0f }, { "as", 0 }, { "ar", 2 } }),
        mk ("DOBLE - Pad + campana", { { "mode", 1 }, { "l2tr", 12 }, { "saw1", 1 }, { "saw2", 1 }, { "det2", 9 }, { "poles", 0 }, { "cutoff", 2800 }, { "aa", 0.3f }, { "as", 0.85f },
                                       { "ar", 1.0f }, { "vdet", 10 } }),
        mk ("DIVISION - Bajo / acordes", { { "mode", 3 }, { "split", 60 }, { "l2tr", 0 }, { "saw1", 1 }, { "saw2", 1 }, { "poles", 0 }, { "cutoff", 1800 }, { "fenv", 0.4f },
                                           { "fd", 0.5f }, { "fs", 0.3f } }),
    };
}

void OB8Synth::startVoice (Voice& v, int note, int velocity, int tune, int layer, float detune, float pan)
{
    const bool keep = v.on && get ("porta") > 0.0f;
    const double f = mtof (note + tune + (layer == 1 ? get ("l2tr") : 0.0f) + detune / 100.0);
    v.on = v.held = true;
    v.note = note;
    v.layer = layer;
    v.vel = velocity / 127.0f;
    v.pan = pan;
    v.target = f;
    if (! keep) { v.freq = f; v.ph1 = rng.nextDouble(); v.ph2 = rng.nextDouble(); }
    v.fenv.stage = 1;
    v.aenv.stage = 1;
    if (! keep) { v.fenv.v = 0; v.aenv.v = 0; }
    v.driftTarget = (rng.nextFloat() * 2.0f - 1.0f);
    v.age = ++counter;
}

void OB8Synth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) { noteOff (note); return; }
    const int mode = (int) get ("mode");
    const float vdet = get ("vdet"), spread = get ("spread");
    if (heldCount == 0) lfoDelayT = 0;
    ++heldCount;
    auto freeVoice = [this] () -> Voice& {
        for (auto& v : voices) if (! v.on) return v;
        Voice* o = &voices[0];
        for (auto& v : voices) if (v.age < o->age) o = &v;
        return *o;
    };
    if (mode == 2)
    {
        // unisono: todas las voces en la misma nota, desafinadas y repartidas
        for (int i = 0; i < numVoices; ++i)
        {
            const float d = (i - (numVoices - 1) * 0.5f) / (numVoices * 0.5f);
            startVoice (voices[(size_t) i], note, velocity, tuneSemis, 0, d * vdet, d * spread);
        }
        return;
    }
    if (mode == 1)
    {
        startVoice (freeVoice(), note, velocity, tuneSemis, 0, -vdet * 0.5f, -spread);
        startVoice (freeVoice(), note, velocity, tuneSemis, 1, vdet * 0.5f, spread);
        return;
    }
    const int layer = mode == 3 && note >= (int) get ("split") ? 1 : 0;
    const float d = (rng.nextFloat() * 2.0f - 1.0f) * vdet * 0.5f;
    // reparto estereo por voz, como el "pan" por voz del original
    const int idx = (int) (counter % numVoices);
    const float pan = ((idx % 2) ? 1.0f : -1.0f) * spread * (0.3f + 0.7f * (idx % 4) / 3.0f);
    startVoice (freeVoice(), note, velocity, tuneSemis, layer == 1 ? 2 : 0, d, pan);
}

void OB8Synth::noteOff (int note)
{
    heldCount = jmax (0, heldCount - 1);
    for (auto& v : voices)
        if (v.on && v.held && v.note == note)
        {
            v.held = false;
            v.fenv.stage = 4;
            v.aenv.stage = 4;
        }
}

void OB8Synth::allNotesOff()
{
    for (auto& v : voices) v = Voice();
    heldCount = 0;
    active = 0;
}

void OB8Synth::render (AudioBuffer<float>& out, int start, int n)
{
    const bool s1 = get ("saw1") > 0.5f, p1 = get ("pul1") > 0.5f, t1 = get ("tri1") > 0.5f;
    const bool s2 = get ("saw2") > 0.5f, p2 = get ("pul2") > 0.5f, t2 = get ("tri2") > 0.5f;
    const float oct1 = std::round (get ("oct1")), freq2 = get ("freq2"), det2 = get ("det2");
    const float l1 = get ("lvl1"), l2 = get ("lvl2"), noiseL = get ("noise"), pwBase = get ("pw");
    const bool sync = get ("sync") > 0.5f;
    const float fenv2 = get ("fenv2");
    const bool four = get ("poles") > 0.5f;
    const float cutoff = get ("cutoff"), reso = get ("reso"), fenvAmt = get ("fenv");
    const bool ktrack = get ("ktrack") > 0.5f;
    auto rateOf = [this] (float sec) { return (float) (1.0 / jmax (1.0, sec * sr)); };
    auto coefOf = [this] (float sec) { return (float) std::exp (-1.0 / jmax (1.0, sec * sr * 0.3)); };
    const float fA = rateOf (get ("fa")), fD = coefOf (get ("fd")), fS = get ("fs"), fR = coefOf (get ("fr"));
    const float aA = rateOf (get ("aa")), aD = coefOf (get ("ad")), aS = get ("as"), aR = coefOf (get ("ar"));
    const double lfoInc = get ("lfor") / sr;
    const int lfoW = (int) get ("lfow");
    const float lfo1 = get ("lfo1"), lfo2 = get ("lfo2"), lfoPw = get ("lfopw"), lfoF = get ("lfof"), lfoDel = get ("lfodel");
    const double vibInc = get ("vibr") / sr;
    const float vibD = get ("vibd") * modWheel.load() / 100.0f;   // vibrato con la rueda de modulacion (en semitonos/100)
    const float porta = get ("porta");
    const float portaCoef = porta > 0 ? (float) std::exp (-1.0 / (porta * sr)) : 0.0f;
    const float driftAmt = get ("drift");
    const float vol = get ("vol");
    const double bend = bendRatio();
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (jmin (1, out.getNumChannels() - 1)) + start;
    // LFO global (comun a todas las voces, como en el original)
    float lfoBuf[2048];
    float vibBuf[2048];
    const int nn = jmin (n, 2048);
    for (int i = 0; i < nn; ++i)
    {
        const double prev = lfoPh;
        lfoPh += lfoInc;
        if (lfoPh >= 1.0) lfoPh -= 1.0;
        float val;
        switch (lfoW)
        {
            case 1: val = lfoPh < 0.5 ? 1.0f : -1.0f; break;
            case 2: val = (float) (lfoPh < 0.5 ? lfoPh * 4.0 - 1.0 : 3.0 - lfoPh * 4.0); break;
            case 3: if (lfoPh < prev) sh = rng.nextFloat() * 2.0f - 1.0f; val = sh; break;
            default: val = (float) std::sin (lfoPh * MathConstants<double>::twoPi); break;
        }
        lfoDelayT += (float) (1.0 / sr);
        const float delayGain = lfoDel > 0.0f ? jlimit (0.0f, 1.0f, lfoDelayT / lfoDel) : 1.0f;
        lfoBuf[i] = val * delayGain;
        vibPh += vibInc;
        if (vibPh >= 1.0) vibPh -= 1.0;
        vibBuf[i] = (float) std::sin (vibPh * MathConstants<double>::twoPi);
    }
    int count = 0;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        // deriva analogica lenta por voz
        v.drift += (v.driftTarget - v.drift) * 0.002f;
        if (rng.nextFloat() < 0.01f) v.driftTarget = rng.nextFloat() * 2.0f - 1.0f;
        const float driftCents = v.drift * driftAmt * 6.0f;
        const float keyOct = ktrack ? (float) (v.note - 60) / 12.0f : 0.0f;
        const float gL = jmin (1.0f, 1.0f - v.pan), gR = jmin (1.0f, 1.0f + v.pan);
        for (int i = 0; i < nn; ++i)
        {
            if (portaCoef > 0.0f) v.freq = v.target + (v.freq - v.target) * portaCoef;
            else v.freq = v.target;
            // envolventes ADSR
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
            const float lfo = lfoBuf[i];
            const double base = v.freq * bend * std::exp2 ((vibBuf[i] * vibD + driftCents / 100.0f) / 12.0);
            const double f1 = base * std::exp2 (oct1 + lfo * lfo1 / 12.0);
            const double f2 = base * std::exp2 ((freq2 + det2 / 100.0f + v.fenv.v * fenv2 + lfo * lfo2) / 12.0);
            const double dt1 = jmin (0.45, f1 / sr), dt2 = jmin (0.45, f2 / sr);
            const float pw = jlimit (0.05f, 0.95f, pwBase + lfo * lfoPw);
            // VCO 1
            v.ph1 += dt1;
            bool wrapped = false;
            if (v.ph1 >= 1.0) { v.ph1 -= 1.0; wrapped = true; }
            float o1 = 0;
            if (s1) o1 += (float) (2.0 * v.ph1 - 1.0) - polyBlep (v.ph1, dt1);
            if (p1)
            {
                float sq = v.ph1 < pw ? 1.0f : -1.0f;
                sq += polyBlep (v.ph1, dt1);
                double t2b = v.ph1 - pw; if (t2b < 0) t2b += 1.0;
                sq -= polyBlep (t2b, dt1);
                o1 += sq;
            }
            if (t1) { v.tri1 = 0.999f * v.tri1 + (v.ph1 < 0.5 ? 1.0f : -1.0f) * (float) dt1 * 4.0f; o1 += v.tri1; }
            // VCO 2 (con sync al VCO 1)
            v.ph2 += dt2;
            if (sync && wrapped) v.ph2 = v.ph1 * (dt2 / jmax (1.0e-9, dt1));
            if (v.ph2 >= 1.0) v.ph2 -= std::floor (v.ph2);
            float o2 = 0;
            if (s2) o2 += (float) (2.0 * v.ph2 - 1.0) - (sync ? 0.0f : polyBlep (v.ph2, dt2));
            if (p2)
            {
                float sq = v.ph2 < pw ? 1.0f : -1.0f;
                if (! sync) { sq += polyBlep (v.ph2, dt2); double t2b = v.ph2 - pw; if (t2b < 0) t2b += 1.0; sq -= polyBlep (t2b, dt2); }
                o2 += sq;
            }
            if (t2) { v.tri2 = 0.999f * v.tri2 + (v.ph2 < 0.5 ? 1.0f : -1.0f) * (float) dt2 * 4.0f; o2 += v.tri2; }
            float x = (o1 * l1 + o2 * l2) * 0.4f + (rng.nextFloat() * 2.0f - 1.0f) * noiseL * 0.4f;
            // VCF (estilo CEM3320): 4 polos con realimentacion o 2 polos (SVF)
            const float fc = jlimit (20.0f, (float) sr * 0.45f, cutoff * std::exp2 (fenvAmt * 7.0f * v.fenv.v + lfo * lfoF + keyOct));
            const float g = std::tan (MathConstants<float>::pi * fc / (float) sr);
            if (four)
            {
                const float G = g / (1.0f + g);
                const float k = reso * 3.6f;   // resonancia algo contenida, como el 3320 en 4 polos
                const float in = std::tanh (x - k * v.y[3]);
                float y = in;
                for (int s = 0; s < 4; ++s)
                {
                    // etapa de un polo TPT (trapezoidal): estable a cualquier corte
                    const float u = (y - v.f[s]) * G;
                    y = u + v.f[s];
                    v.f[s] = y + u;
                    v.y[s] = y;
                }
                x = y * (1.0f + reso * 0.6f);
            }
            else
            {
                const float k = 2.0f - 1.97f * reso;   // el 2 polos resuena mas
                const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
                const float v3 = std::tanh (x) - v.svfB;
                const float v1 = a1 * v.svfA + a2 * v3;
                const float v2 = v.svfB + a2 * v.svfA + a3 * v3;
                v.svfA = 2.0f * v1 - v.svfA;
                v.svfB = 2.0f * v2 - v.svfB;
                x = v2;
            }
            const float amp = v.aenv.v * (0.4f + 0.6f * v.vel) * vol;
            L[i] += x * amp * gL;
            R[i] += x * amp * gR;
        }
        if (v.on) ++count;
    }
    active = count;
}
}
