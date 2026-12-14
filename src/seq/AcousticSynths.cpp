#include "seq/AcousticSynths.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    constexpr double twoPi = MathConstants<double>::twoPi;
    inline double mtof (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }
    SynthParamInfo P (const char* id, const char* name, float mn, float mx, float def, const char* unit = "", float skew = 0, int dec = 2, const char* group = "")
    {
        SynthParamInfo p; p.id = id; p.name = name; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; p.decimals = dec; p.group = group;
        return p;
    }
    SynthParamInfo C (const char* id, const char* name, StringArray items, int def = 0, const char* group = "")
    {
        SynthParamInfo p; p.id = id; p.name = name; p.min = 0; p.max = (float) jmax (1, items.size() - 1); p.def = (float) def; p.choices = items; p.decimals = 0; p.group = group;
        return p;
    }
    inline float panL (float p) { return std::cos ((p + 1.0f) * 0.25f * MathConstants<float>::pi); }
    inline float panR (float p) { return std::sin ((p + 1.0f) * 0.25f * MathConstants<float>::pi); }
    inline double polyBlep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    inline float sawBlep (double ph, double dt) { return (float) (2.0 * ph - 1.0 - polyBlep (ph, dt)); }
    inline float pulseBlep (double ph, double dt, double w)
    {
        double y = ph < w ? 1.0 : -1.0;
        y += polyBlep (ph, dt);
        double p2 = ph - w; if (p2 < 0) p2 += 1.0;
        y -= polyBlep (p2, dt);
        return (float) (y - (2.0 * w - 1.0));
    }
}

// ============================================================================
void Biq::peak (double sr, double f, double q, double db)
{
    f = jlimit (10.0, sr * 0.45, f);
    const double A = std::pow (10.0, db / 40.0), w = twoPi * f / sr, al = std::sin (w) / (2.0 * q), cw = std::cos (w);
    const double a0 = 1 + al / A;
    b0 = (float) ((1 + al * A) / a0); b1 = (float) (-2 * cw / a0); b2 = (float) ((1 - al * A) / a0);
    a1 = (float) (-2 * cw / a0); a2 = (float) ((1 - al / A) / a0);
}
void Biq::lowpass (double sr, double f, double q)
{
    f = jlimit (10.0, sr * 0.45, f);
    const double w = twoPi * f / sr, al = std::sin (w) / (2.0 * q), cw = std::cos (w), a0 = 1 + al;
    b0 = (float) ((1 - cw) / 2 / a0); b1 = (float) ((1 - cw) / a0); b2 = b0;
    a1 = (float) (-2 * cw / a0); a2 = (float) ((1 - al) / a0);
}
void Biq::highpass (double sr, double f, double q)
{
    f = jlimit (10.0, sr * 0.45, f);
    const double w = twoPi * f / sr, al = std::sin (w) / (2.0 * q), cw = std::cos (w), a0 = 1 + al;
    b0 = (float) ((1 + cw) / 2 / a0); b1 = (float) (-(1 + cw) / a0); b2 = b0;
    a1 = (float) (-2 * cw / a0); a2 = (float) ((1 - al) / a0);
}
void Biq::bandpass (double sr, double f, double q)
{
    f = jlimit (10.0, sr * 0.45, f);
    const double w = twoPi * f / sr, al = std::sin (w) / (2.0 * q), cw = std::cos (w), a0 = 1 + al;
    b0 = (float) (al / a0); b1 = 0; b2 = (float) (-al / a0);
    a1 = (float) (-2 * cw / a0); a2 = (float) ((1 - al) / a0);
}

// ============================================================================
// CUERDAS PULSADAS
// ============================================================================
const std::vector<SynthParamInfo>& CuerdasSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info {
        C ("model", "Instrumento (cuerpo)", { "Guitarra de nylon", "Guitarra de acero", "Guitarra electrica", "Bajo electrico", "Contrabajo / baby bass", "Tres / cuatro / requinto" }, 0, "Cuerda"),
        C ("courses", "Ordenes de cuerdas", { "Simple", "Doble al unisono", "Doble a la octava" }, 0, "Cuerda"),
        C ("attack", "Pulsacion", { "Dedo / yema", "Pua", "Slap (pulgar)", "Una (nylon)" }, 0, "Cuerda"),
        P ("decay", "Sustain de la cuerda", 0.1f, 12, 3, "s", 2, 1, "Cuerda"),
        P ("bright", "Brillo", 0, 1, 0.5f, "", 0, 2, "Cuerda"),
        P ("pick", "Posicion de pulsacion (puente..centro)", 0.03f, 0.5f, 0.14f, "", 0, 2, "Cuerda"),
        P ("mute", "Apagado con la palma", 0, 1, 0, "", 0, 2, "Cuerda"),
        P ("detune", "Desafinacion entre ordenes", 0, 25, 6, "cents", 0, 1, "Cuerda"),
        P ("glide", "Deslizamiento (fretless)", 0, 0.3f, 0, "s", 0, 2, "Cuerda"),
        P ("drive", "Amplificador (saturacion)", 0, 1, 0, "", 0, 2, "Ampli"),
        P ("amptone", "Tono del ampli", 800, 9000, 4500, "Hz", 3000, 0, "Ampli"),
        P ("width", "Anchura estereo", 0, 1, 0.4f, "", 0, 2, "Salida"),
        P ("rel", "Al soltar (apagado)", 0.03f, 3, 0.2f, "s", 0.5f, 2, "Salida"),
        C ("hold", "Al soltar la tecla", { "Apagar la cuerda", "Dejar sonar" }, 1, "Salida"),
        P ("vol", "Volumen", 0, 1, 0.75f, "", 0, 2, "Salida"),
    };
    return info;
}

std::vector<SynthPresetValues> CuerdasSynth::getPresets() const
{
    return {
        { "Guitarra de nylon", { { "model", 0 }, { "attack", 3 }, { "decay", 3.5f }, { "bright", 0.42f }, { "pick", 0.16f }, { "hold", 1 } } },
        { "Guitarra acustica (acero)", { { "model", 1 }, { "attack", 1 }, { "decay", 4.5f }, { "bright", 0.68f }, { "pick", 0.12f }, { "width", 0.5f }, { "hold", 1 } } },
        { "Guitarra electrica limpia", { { "model", 2 }, { "attack", 1 }, { "decay", 4.0f }, { "bright", 0.6f }, { "pick", 0.1f }, { "drive", 0.08f }, { "amptone", 5500 }, { "hold", 1 } } },
        { "Guitarra electrica crunch", { { "model", 2 }, { "attack", 1 }, { "decay", 3.0f }, { "bright", 0.62f }, { "pick", 0.1f }, { "drive", 0.5f }, { "amptone", 4200 }, { "hold", 0 }, { "rel", 0.12f } } },
        { "Guitarra electrica distorsionada", { { "model", 2 }, { "attack", 1 }, { "decay", 6.0f }, { "bright", 0.7f }, { "pick", 0.09f }, { "drive", 0.92f }, { "amptone", 3800 }, { "hold", 0 }, { "rel", 0.1f } } },
        { "Guitarra electrica (palm mute)", { { "model", 2 }, { "attack", 1 }, { "decay", 2.0f }, { "bright", 0.55f }, { "mute", 0.75f }, { "drive", 0.85f }, { "amptone", 3500 }, { "hold", 0 }, { "rel", 0.06f } } },
        { "Bajo electrico (dedos)", { { "model", 3 }, { "attack", 0 }, { "decay", 3.0f }, { "bright", 0.32f }, { "pick", 0.22f }, { "width", 0 }, { "hold", 0 }, { "rel", 0.08f } } },
        { "Bajo electrico (pua)", { { "model", 3 }, { "attack", 1 }, { "decay", 2.6f }, { "bright", 0.55f }, { "pick", 0.1f }, { "width", 0 }, { "hold", 0 }, { "rel", 0.07f } } },
        { "Bajo electrico (slap)", { { "model", 3 }, { "attack", 2 }, { "decay", 2.2f }, { "bright", 0.85f }, { "pick", 0.06f }, { "width", 0 }, { "hold", 0 }, { "rel", 0.06f } } },
        { "Bajo electrico (fretless)", { { "model", 3 }, { "attack", 0 }, { "decay", 4.0f }, { "bright", 0.38f }, { "pick", 0.25f }, { "glide", 0.08f }, { "width", 0 }, { "hold", 0 }, { "rel", 0.12f } } },
        { "Contrabajo (pizzicato)", { { "model", 4 }, { "attack", 0 }, { "decay", 1.4f }, { "bright", 0.25f }, { "pick", 0.3f }, { "width", 0 }, { "hold", 0 }, { "rel", 0.1f } } },
        { "Baby bass (salsa)", { { "model", 4 }, { "attack", 0 }, { "decay", 2.2f }, { "bright", 0.2f }, { "pick", 0.28f }, { "glide", 0.02f }, { "width", 0 }, { "hold", 0 }, { "rel", 0.09f } } },
        { "Tres cubano", { { "model", 5 }, { "courses", 1 }, { "attack", 1 }, { "decay", 2.2f }, { "bright", 0.72f }, { "pick", 0.09f }, { "detune", 9 }, { "width", 0.6f }, { "hold", 1 } } },
        { "Cuatro puertorriqueno", { { "model", 5 }, { "courses", 2 }, { "attack", 1 }, { "decay", 2.6f }, { "bright", 0.78f }, { "pick", 0.08f }, { "detune", 5 }, { "width", 0.7f }, { "hold", 1 } } },
        { "Requinto", { { "model", 0 }, { "attack", 1 }, { "decay", 3.0f }, { "bright", 0.62f }, { "pick", 0.1f }, { "hold", 1 } } },
        { "Guitarra de 12 cuerdas", { { "model", 1 }, { "courses", 2 }, { "attack", 1 }, { "decay", 4.5f }, { "bright", 0.75f }, { "pick", 0.11f }, { "detune", 4 }, { "width", 0.8f }, { "hold", 1 } } },
    };
}

CuerdasSynth::CuerdasSynth()
{
    initParams();
    presetName = "Guitarra de nylon";
    applyPreset (presetName);
    for (auto& v : voices)
        for (auto& s : v.s) { s.line.assign (lineLen, 0.0f); s.exc.assign (4096, 0.0f); }
}

void CuerdasSynth::setupModel (int model)
{
    lastModel = model;
    // resonancias del cuerpo (o del pastillaje) de cada instrumento
    struct B { float f1, g1, f2, g2, lp; };
    static const B tbl[] = {
        { 105, 6, 220, 3, 7000 },     // nylon: caja grande, calida
        { 115, 5, 2600, 3, 11000 },   // acero: brillante
        { 900, 2, 2800, 2, 6500 },    // electrica: pastilla
        { 90, 3, 800, -2, 3200 },     // bajo electrico
        { 75, 7, 220, 3, 2600 },      // contrabajo / baby bass: caja grande
        { 230, 4, 3000, 4, 10000 },   // tres / cuatro: caja pequena y brillante
    };
    const auto& b = tbl[jlimit (0, 5, model)];
    for (int c = 0; c < 2; ++c)
    {
        body[c][0].peak (sr, b.f1, 1.2, b.g1);
        body[c][1].peak (sr, b.f2, 1.0, b.g2);
        body[c][2].lowpass (sr, b.lp);
        for (auto& f : body[c]) f.reset();
    }
}

void CuerdasSynth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) { noteOff (note); return; }
    Voice* v = nullptr;
    for (auto& x : voices) if (x.on && x.note == note) { v = &x; break; }   // misma nota: se vuelve a pulsar la cuerda
    if (v == nullptr) for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
    const int courses = (int) get ("courses");
    const int attack = (int) get ("attack");
    const float pick = get ("pick"), det = get ("detune");
    const double f = mtof (note + tuneSemis);
    const float glide = get ("glide");
    v->on = true; v->held = true; v->released = false;
    v->note = note; v->vel = velocity / 127.0f; v->age = ++counter; v->level = 1.0f; v->silent = 0;
    for (int k = 0; k < 2; ++k)
    {
        auto& s = v->s[k];
        if (k == 1 && courses == 0) { s.excLen = 0; s.excPos = 0; std::fill (s.line.begin(), s.line.end(), 0.0f); continue; }
        double fk = f;
        if (k == 1) fk = courses == 2 ? f * 2.0 * std::pow (2.0, det / 1200.0) : f * std::pow (2.0, det / 1200.0);
        else if (courses > 0) fk = f * std::pow (2.0, -det / 2400.0);
        const double target = jlimit (2.0, (double) lineLen - 4.0, sr / fk);
        s.target = target;
        s.delay = (glide > 0.001f && lastFreq > 0 && k == 0) ? jlimit (2.0, (double) lineLen - 4.0, sr / lastFreq) : target;
        if (k == 1 && glide > 0.001f && lastFreq > 0) s.delay = jlimit (2.0, (double) lineLen - 4.0, s.target * (f / lastFreq));
        s.pan = courses > 0 ? (k == 0 ? -0.5f : 0.5f) : 0.0f;
        // excitacion: un periodo de ruido (pua), suavizado (dedo), impulso (slap) o mixto (una)
        const int N = jmin ((int) s.exc.size(), jmax (4, (int) target));
        const int pickN = jmax (1, (int) (pick * N));
        float lp = 0;
        const float softness = attack == 0 ? 0.25f : attack == 3 ? 0.5f : 1.0f;
        for (int i = 0; i < N; ++i)
        {
            float x = rnd.nextFloat() * 2.0f - 1.0f;
            if (attack == 2) x = i < N / 8 ? (1.0f - (float) i / (N / 8.0f)) * 1.6f + x * 0.35f : x * 0.25f;   // slap: golpe seco
            lp += softness * (x - lp);
            s.exc[(size_t) i] = lp;
        }
        for (int i = N - 1; i >= pickN; --i) s.exc[(size_t) i] -= s.exc[(size_t) (i - pickN)];   // filtro peine de la posicion de pulsacion
        const float velAmp = 0.35f + 0.65f * v->vel;
        for (int i = 0; i < N; ++i) s.exc[(size_t) i] *= velAmp * (k == 1 ? 0.8f : 1.0f);
        s.excLen = N; s.excPos = 0;
        s.lp = 0; s.dcx = s.dcy = 0;
    }
    lastFreq = f;
}

void CuerdasSynth::noteOff (int note)
{
    for (auto& v : voices)
        if (v.on && v.held && v.note == note)
        {
            v.held = false;
            if (get ("hold") < 0.5f) v.released = true;
        }
}

void CuerdasSynth::allNotesOff()
{
    for (auto& v : voices)
    {
        v.on = false; v.held = false;
        for (auto& s : v.s) { std::fill (s.line.begin(), s.line.end(), 0.0f); s.excLen = 0; }
    }
    active = 0;
}

void CuerdasSynth::render (AudioBuffer<float>& out, int start, int n)
{
    const int model = (int) get ("model");
    if (model != lastModel) setupModel (model);
    const float bright = get ("bright"), mute = get ("mute"), vol = get ("vol"), width = get ("width");
    const float decay = get ("decay") * (1.0f - 0.85f * mute);
    const float rel = get ("rel"), drive = get ("drive");
    const float glide = get ("glide");
    const float glideK = glide > 0.001f ? (float) std::exp (-1.0 / (glide * sr)) : 0.0f;
    const bool slapAtt = (int) get ("attack") == 2;
    const float loopA = jlimit (0.05f, 0.98f, 0.18f + 0.78f * bright * (1.0f - 0.7f * mute) + (slapAtt ? 0.1f : 0.0f));
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    if (drive > 0.0f)
        for (int c = 0; c < 2; ++c)
        {
            amp[c][0].highpass (sr, 90.0);
            amp[c][1].lowpass (sr, get ("amptone"), 0.9);
            amp[c][2].lowpass (sr, 5200.0, 0.7);   // altavoz
        }
    int count = 0;
    HeapBlock<float> tmpL (n, true), tmpR (n, true);
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        float peak = 0;
        for (int k = 0; k < 2; ++k)
        {
            auto& s = v.s[k];
            if (k == 1 && (int) get ("courses") == 0) continue;
            const double f = sr / jmax (2.0, s.target);
            const float T60 = v.released ? rel : decay;
            const float g = (float) std::pow (10.0, -3.0 / (jmax (0.02f, T60) * f));
            const float gL = panL (s.pan * width), gR = panR (s.pan * width);
            for (int i = 0; i < n; ++i)
            {
                if (glideK > 0.0f) s.delay = s.target + (s.delay - s.target) * glideK;
                else s.delay = s.target;
                double rp = (double) s.w - s.delay;
                while (rp < 0) rp += lineLen;
                const int i0 = (int) rp;
                const float fr = (float) (rp - i0);
                const float y = s.line[(size_t) i0] + fr * (s.line[(size_t) ((i0 + 1) % lineLen)] - s.line[(size_t) i0]);
                s.lp += loopA * (y - s.lp);
                float in = s.lp * g;
                if (s.excPos < s.excLen) in += s.exc[(size_t) s.excPos++];
                s.line[(size_t) s.w] = in;
                s.w = (s.w + 1) % lineLen;
                // bloqueo de continua
                const float o = y - s.dcx + 0.995f * s.dcy;
                s.dcx = y; s.dcy = o;
                tmpL[i] += o * gL;
                tmpR[i] += o * gR;
                peak = jmax (peak, std::abs (o));
            }
        }
        if (peak < 1.0e-4f) { if ((v.silent += (float) n) > sr * 0.05) { v.on = false; for (auto& s : v.s) std::fill (s.line.begin(), s.line.end(), 0.0f); } }
        else v.silent = 0;
    }
    active = count;
    if (count == 0 && drive <= 0.0f) return;
    const float pre = 1.0f + drive * 30.0f;
    for (int i = 0; i < n; ++i)
    {
        float l = tmpL[i], r = tmpR[i];
        for (auto& f : body[0]) l = f.process (l);
        for (auto& f : body[1]) r = f.process (r);
        if (drive > 0.0f)
        {
            // ampli: preganancia, valvula asimetrica, tono y altavoz
            l = amp[0][0].process (l); r = amp[1][0].process (r);
            l = std::tanh (l * pre + 0.1f) - std::tanh (0.1f); r = std::tanh (r * pre + 0.1f) - std::tanh (0.1f);
            l = amp[0][2].process (amp[0][1].process (l)) * (0.9f / (1.0f + drive * 2.0f));
            r = amp[1][2].process (amp[1][1].process (r)) * (0.9f / (1.0f + drive * 2.0f));
        }
        L[i] += l * vol * 0.9f;
        R[i] += r * vol * 0.9f;
    }
}

// ============================================================================
// ARCO (cuerdas frotadas)
// ============================================================================
const std::vector<SynthParamInfo>& ArcoSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info {
        P ("players", "Musicos por nota (seccion)", 1, 6, 5, "", 0, 0, "Seccion"),
        P ("spread", "Desafinacion de la seccion", 0, 30, 10, "cents", 0, 1, "Seccion"),
        C ("layer", "Capa", { "Sola", "+ octava abajo (violas / celli)", "+ octava arriba" }, 1, "Seccion"),
        P ("width", "Anchura estereo", 0, 1, 0.8f, "", 0, 2, "Seccion"),
        P ("attack", "Ataque del arco", 0.005f, 2.5f, 0.25f, "s", 0.4f, 3, "Arco"),
        P ("release", "Liberacion", 0.03f, 4, 0.6f, "s", 0.8f, 2, "Arco"),
        P ("bow", "Ruido del arco", 0, 1, 0.25f, "", 0, 2, "Arco"),
        P ("bright", "Brillo", 0, 1, 0.5f, "", 0, 2, "Arco"),
        P ("vibrato", "Vibrato (profundidad)", 0, 40, 12, "cents", 0, 1, "Vibrato"),
        P ("vibrate", "Vibrato (velocidad)", 3, 8, 5.2f, "Hz", 0, 1, "Vibrato"),
        P ("vibdelay", "Retardo del vibrato", 0, 1.5f, 0.35f, "s", 0, 2, "Vibrato"),
        P ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2, "Salida"),
    };
    return info;
}

std::vector<SynthPresetValues> ArcoSynth::getPresets() const
{
    return {
        { "Ensemble de cuerdas", {} },
        { "Cuerdas legato lentas", { { "attack", 0.8f }, { "release", 1.6f }, { "bright", 0.4f }, { "vibrato", 10 }, { "players", 6 } } },
        { "Cuerdas staccato", { { "attack", 0.008f }, { "release", 0.09f }, { "bright", 0.62f }, { "bow", 0.45f }, { "vibrato", 0 }, { "players", 5 } } },
        { "Cuerdas de bolero", { { "attack", 0.35f }, { "release", 1.0f }, { "bright", 0.48f }, { "vibrato", 16 }, { "vibrate", 5.6f }, { "layer", 1 } } },
        { "Cuerdas disco (orquesta)", { { "attack", 0.04f }, { "release", 0.35f }, { "bright", 0.7f }, { "layer", 2 }, { "players", 5 }, { "spread", 12 } } },
        { "Violin solo", { { "players", 1 }, { "layer", 0 }, { "attack", 0.12f }, { "release", 0.3f }, { "bright", 0.62f }, { "bow", 0.35f }, { "vibrato", 22 }, { "vibrate", 5.8f }, { "width", 0.2f } } },
        { "Cello solo", { { "players", 1 }, { "layer", 0 }, { "attack", 0.15f }, { "release", 0.45f }, { "bright", 0.32f }, { "bow", 0.3f }, { "vibrato", 18 }, { "vibrate", 5.0f }, { "width", 0.2f } } },
        { "Tremolo de cuerdas (oscuro)", { { "attack", 1.5f }, { "release", 2.5f }, { "bright", 0.25f }, { "vibrato", 6 }, { "layer", 1 } } },
    };
}

ArcoSynth::ArcoSynth()
{
    initParams();
    presetName = "Ensemble de cuerdas";
    applyPreset (presetName);
}

void ArcoSynth::prepare (double rate, int)
{
    sr = rate;
    allNotesOff();
    for (int c = 0; c < 2; ++c)
    {
        body[c][0].peak (sr, 280, 1.0, 3.0);    // cuerpo de madera
        body[c][1].peak (sr, 1100, 1.2, -2.0);
        body[c][2].peak (sr, 3000, 1.0, 2.5);   // brillo del puente
    }
}

void ArcoSynth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) { noteOff (note); return; }
    Voice* v = nullptr;
    for (auto& x : voices) if (x.on && x.note == note) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
    const bool wasOn = v->on && v->note == note;
    v->on = true; v->held = true; v->note = note; v->vel = velocity / 127.0f;
    v->freq = mtof (note + tuneSemis); v->age = ++counter;
    if (! wasOn)
    {
        v->env = 0; v->t = 0;
        for (int k = 0; k < maxPlayers; ++k) { v->ph[k] = rnd.nextDouble(); v->vph[k] = rnd.nextDouble(); }
        v->s1L = v->s2L = v->s1R = v->s2R = v->s3L = v->s4L = v->s3R = v->s4R = 0;
    }
}

void ArcoSynth::noteOff (int note) { for (auto& v : voices) if (v.on && v.note == note) v.held = false; }
void ArcoSynth::allNotesOff() { for (auto& v : voices) { v.on = false; v.held = false; v.env = 0; } active = 0; }

void ArcoSynth::render (AudioBuffer<float>& out, int start, int n)
{
    const int players = jlimit (1, maxPlayers, (int) std::round (get ("players")));
    const int layer = (int) get ("layer");
    const float spread = get ("spread"), width = get ("width"), bow = get ("bow"), bright = get ("bright");
    const float attK = (float) (1.0 / (jmax (0.003f, get ("attack")) * sr));
    const float relK = (float) std::exp (-4.6 / (jmax (0.02f, get ("release")) * sr));
    const float vibD = get ("vibrato"), vibR = get ("vibrate"), vibDel = get ("vibdelay"), vol = get ("vol");
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    const double bend = bendRatio();
    const float mw = modWheel.load();
    const float dt1 = (float) (1.0 / sr);
    int count = 0;
    HeapBlock<float> tL (n, true), tR (n, true);
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        // cuerdas reales: casi nada por encima de 4-6 kHz (filtro de 4 polos)
        const float cut = (float) jlimit (200.0, 9000.0, v.freq * (1.6 + bright * 5.0) * (0.75 + 0.4 * v.vel) + 900.0 * bright);
        const float g = (float) (1.0 - std::exp (-twoPi * cut / sr));
        for (int i = 0; i < n; ++i)
        {
            if (v.held) v.env = jmin (1.0f, v.env + attK);
            else v.env *= relK;
            v.t += dt1;
            const float vibAmt = (vibD + mw * 25.0f) * jlimit (0.0f, 1.0f, (v.t - vibDel) / 0.4f);
            float sl = 0, srr = 0;
            for (int k = 0; k < players; ++k)
            {
                const float detC = players > 1 ? spread * ((float) k / (players - 1) - 0.5f) * 2.0f : 0.0f;
                v.vph[k] += vibR * (1.0 + 0.07 * k) / sr;
                if (v.vph[k] >= 1.0) v.vph[k] -= 1.0;
                const double cents = detC + vibAmt * std::sin (twoPi * v.vph[k]);
                double f = v.freq * bend * std::pow (2.0, cents / 1200.0);
                if (layer == 1 && (k % 3) == 2) f *= 0.5;          // un tercio de la seccion una octava abajo
                if (layer == 2 && (k % 3) == 2) f *= 2.0;
                const double dt = f / sr;
                v.ph[k] += dt;
                if (v.ph[k] >= 1.0) v.ph[k] -= 1.0;
                const float s = sawBlep (v.ph[k], dt);
                const float p = players > 1 ? ((float) k / (players - 1) * 2.0f - 1.0f) * width : 0.0f;
                sl += s * panL (p); srr += s * panR (p);
            }
            // ruido del arco (filtrado) que sigue al ataque
            v.nz += 0.2f * ((rnd.nextFloat() * 2.0f - 1.0f) - v.nz);
            const float bowN = v.nz * bow * (0.4f + 0.6f * (1.0f - v.env)) * 0.6f;
            sl += bowN; srr += bowN;
            // filtro de 2 polos por canal
            v.s1L += g * (sl - v.s1L); v.s2L += g * (v.s1L - v.s2L); v.s3L += g * (v.s2L - v.s3L); v.s4L += g * (v.s3L - v.s4L);
            v.s1R += g * (srr - v.s1R); v.s2R += g * (v.s1R - v.s2R); v.s3R += g * (v.s2R - v.s3R); v.s4R += g * (v.s3R - v.s4R);
            const float a = v.env * (0.45f + 0.55f * v.vel) / std::sqrt ((float) players) * 1.4f;
            tL[i] += v.s4L * a;
            tR[i] += v.s4R * a;
        }
        if (! v.held && v.env < 1.0e-4f) v.on = false;
    }
    active = count;
    if (count == 0) return;
    for (int i = 0; i < n; ++i)
    {
        float l = tL[i], r = tR[i];
        for (auto& f : body[0]) l = f.process (l);
        for (auto& f : body[1]) r = f.process (r);
        L[i] += l * vol * 0.5f;
        R[i] += r * vol * 0.5f;
    }
}

// ============================================================================
// VIENTOS
// ============================================================================
const std::vector<SynthParamInfo>& VientosSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info {
        C ("model", "Instrumento", { "Metal (trompeta / trombon)", "Trompas (metal suave)", "Saxo", "Flauta", "Acordeon (lengueta)", "Bandoneon", "Armonica" }, 0, "Instrumento"),
        P ("players", "Musicos (seccion)", 1, 4, 1, "", 0, 0, "Seccion"),
        C ("layer", "Voces de la seccion", { "Unisono", "+ octava abajo (trombon)", "+ octava arriba" }, 0, "Seccion"),
        P ("detune", "Desafinacion de la seccion", 0, 25, 7, "cents", 0, 1, "Seccion"),
        P ("width", "Anchura estereo", 0, 1, 0.6f, "", 0, 2, "Seccion"),
        P ("bright", "Brillo", 0, 1, 0.55f, "", 0, 2, "Soplido"),
        P ("breath", "Aire / soplido", 0, 1, 0.2f, "", 0, 2, "Soplido"),
        P ("attack", "Ataque", 0.005f, 0.6f, 0.04f, "s", 0.1f, 3, "Soplido"),
        P ("release", "Liberacion", 0.02f, 2, 0.12f, "s", 0.3f, 2, "Soplido"),
        P ("scoop", "Entrada desde abajo", 0, 100, 20, "cents", 0, 0, "Expresion"),
        P ("growl", "Growl / rugido", 0, 1, 0, "", 0, 2, "Expresion"),
        P ("vibrato", "Vibrato", 0, 40, 8, "cents", 0, 1, "Expresion"),
        P ("vibrate", "Vibrato (velocidad)", 3, 8, 5.5f, "Hz", 0, 1, "Expresion"),
        P ("vol", "Volumen", 0, 1, 0.7f, "", 0, 2, "Salida"),
    };
    return info;
}

std::vector<SynthPresetValues> VientosSynth::getPresets() const
{
    return {
        { "Trompeta", { { "model", 0 }, { "bright", 0.65f }, { "attack", 0.03f }, { "scoop", 25 }, { "vibrato", 8 } } },
        { "Trombon", { { "model", 0 }, { "bright", 0.42f }, { "attack", 0.05f }, { "scoop", 35 }, { "vibrato", 6 } } },
        { "Trompas", { { "model", 1 }, { "bright", 0.3f }, { "attack", 0.12f }, { "release", 0.35f }, { "players", 3 }, { "scoop", 10 }, { "vibrato", 4 } } },
        { "Seccion de metales (salsa)", { { "model", 0 }, { "players", 4 }, { "layer", 1 }, { "detune", 8 }, { "bright", 0.78f }, { "attack", 0.015f }, { "release", 0.08f }, { "scoop", 15 }, { "vibrato", 5 } } },
        { "Seccion de metales (ska)", { { "model", 0 }, { "players", 3 }, { "layer", 1 }, { "detune", 9 }, { "bright", 0.62f }, { "attack", 0.02f }, { "release", 0.1f }, { "breath", 0.3f }, { "scoop", 20 } } },
        { "Seccion de metales (funk)", { { "model", 0 }, { "players", 4 }, { "layer", 2 }, { "detune", 7 }, { "bright", 0.85f }, { "attack", 0.008f }, { "release", 0.06f }, { "scoop", 10 }, { "growl", 0.1f } } },
        { "Saxo tenor", { { "model", 2 }, { "bright", 0.5f }, { "breath", 0.35f }, { "attack", 0.04f }, { "scoop", 30 }, { "growl", 0.15f }, { "vibrato", 12 } } },
        { "Saxo alto", { { "model", 2 }, { "bright", 0.62f }, { "breath", 0.3f }, { "attack", 0.03f }, { "scoop", 25 }, { "vibrato", 14 } } },
        { "Flauta", { { "model", 3 }, { "bright", 0.4f }, { "breath", 0.45f }, { "attack", 0.06f }, { "release", 0.15f }, { "scoop", 0 }, { "vibrato", 14 }, { "vibrate", 5.0f } } },
        { "Acordeon", { { "model", 4 }, { "detune", 14 }, { "bright", 0.6f }, { "breath", 0.05f }, { "attack", 0.03f }, { "release", 0.06f }, { "scoop", 0 }, { "vibrato", 0 } } },
        { "Bandoneon", { { "model", 5 }, { "detune", 4 }, { "bright", 0.45f }, { "breath", 0.12f }, { "attack", 0.05f }, { "release", 0.1f }, { "scoop", 0 }, { "vibrato", 0 } } },
        { "Armonica", { { "model", 6 }, { "bright", 0.6f }, { "breath", 0.3f }, { "attack", 0.02f }, { "scoop", 60 }, { "vibrato", 18 }, { "vibrate", 6.5f } } },
    };
}

VientosSynth::VientosSynth()
{
    initParams();
    presetName = "Trompeta";
    applyPreset (presetName);
}

void VientosSynth::setupModel (int model)
{
    lastModel = model;
    struct F { float f[3], g[3], q[3]; };
    static const F tbl[] = {
        { { 1200, 2500, 120 }, { 3, 2, -4 }, { 0.9f, 1.2f, 0.7f } },      // metal
        { { 500, 1000, 3000 }, { 3, 1, -5 }, { 0.9f, 1.0f, 0.7f } },      // trompas: oscuras
        { { 550, 1500, 2700 }, { 6, 4, 3 }, { 1.4f, 1.6f, 1.8f } },       // saxo: formantes de la lengueta
        { { 300, 2200, 7000 }, { -6, 2, -4 }, { 0.7f, 1.0f, 0.7f } },     // flauta
        { { 1000, 2400, 6000 }, { 3, 2, -6 }, { 1.0f, 1.2f, 0.7f } },     // acordeon
        { { 700, 1600, 5000 }, { 4, 1, -7 }, { 1.0f, 1.2f, 0.7f } },      // bandoneon
        { { 1200, 2600, 5500 }, { 7, 3, -6 }, { 1.6f, 1.6f, 0.7f } },     // armonica
    };
    const auto& t = tbl[jlimit (0, 6, model)];
    for (int c = 0; c < 2; ++c)
        for (int k = 0; k < 3; ++k) { form[c][k].peak (sr, t.f[k], t.q[k], t.g[k]); form[c][k].reset(); }
}

void VientosSynth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) { noteOff (note); return; }
    Voice* v = nullptr;
    for (auto& x : voices) if (x.on && x.note == note) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
    v->on = true; v->held = true; v->note = note; v->vel = velocity / 127.0f;
    v->freq = mtof (note + tuneSemis); v->age = ++counter;
    v->env = 0; v->t = 0;
    for (int k = 0; k < maxPlayers; ++k)
    {
        for (auto& p : v->ph[k]) p = rnd.nextDouble();
        v->lp1[k] = v->lp2[k] = 0;
        v->delay[k] = k == 0 ? 0.0f : rnd.nextFloat() * 0.018f;   // los musicos no entran exactamente juntos
    }
}

void VientosSynth::noteOff (int note) { for (auto& v : voices) if (v.on && v.note == note) v.held = false; }
void VientosSynth::allNotesOff() { for (auto& v : voices) { v.on = false; v.held = false; v.env = 0; } active = 0; }

void VientosSynth::render (AudioBuffer<float>& out, int start, int n)
{
    const int model = (int) get ("model");
    if (model != lastModel) setupModel (model);
    const int players = jlimit (1, maxPlayers, (int) std::round (get ("players")));
    const int layer = (int) get ("layer");
    const float det = get ("detune"), width = get ("width"), bright = get ("bright"), breath = get ("breath");
    const float att = jmax (0.003f, get ("attack"));
    const float relK = (float) std::exp (-4.6 / (jmax (0.01f, get ("release")) * sr));
    const float scoop = get ("scoop"), growl = get ("growl"), vibD = get ("vibrato"), vibR = get ("vibrate"), vol = get ("vol");
    const float mw = modWheel.load();
    const double bend = bendRatio();
    const float dt1 = (float) (1.0 / sr);
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    HeapBlock<float> tL (n, true), tR (n, true);
    int count = 0;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        for (int i = 0; i < n; ++i)
        {
            v.t += dt1;
            if (v.held) v.env += (1.0f - v.env) * jmin (1.0f, dt1 / (att * 0.35f));
            else v.env *= relK;
            const float vib = (vibD + mw * 30.0f) * jlimit (0.0f, 1.0f, (v.t - 0.25f) / 0.3f) * (float) std::sin (twoPi * vibR * v.t);
            const float scoopC = -scoop * std::exp (-v.t / 0.06f);
            const float gr = growl > 0 ? 1.0f + growl * 0.6f * (float) std::sin (twoPi * 31.0 * v.t) * (0.6f + 0.4f * rnd.nextFloat()) : 1.0f;
            v.nz += 0.3f * ((rnd.nextFloat() * 2.0f - 1.0f) - v.nz);
            v.nz2 += 0.05f * (v.nz - v.nz2);
            float sl = 0, srr = 0;
            for (int k = 0; k < players; ++k)
            {
                if (v.t < v.delay[k]) continue;
                double f = v.freq * bend * std::pow (2.0, (scoopC + vib + (players > 1 ? det * ((float) k / (players - 1) - 0.5f) * 2.0f : 0.0f)) / 1200.0);
                if (layer == 1 && k % 2 == 1) f *= 0.5;
                if (layer == 2 && k % 2 == 1) f *= 2.0;
                const double dt = f / sr;
                float s = 0;
                auto adv = [&] (int j, double mul) { v.ph[k][j] += dt * mul; if (v.ph[k][j] >= 1.0) v.ph[k][j] -= std::floor (v.ph[k][j]); return v.ph[k][j]; };
                // brillo del metal: el filtro se abre con el soplido (mas fuerte = mas brillante)
                const float blow = v.env * (0.4f + 0.6f * v.vel);
                float cut = (float) (f * (1.2 + bright * 10.0 * blow * blow));
                switch (model)
                {
                    case 0: case 1: s = sawBlep (adv (0, 1.0), dt); if (model == 1) cut *= 0.55f; break;
                    case 2: s = 0.6f * sawBlep (adv (0, 1.0), dt) + 0.5f * pulseBlep (adv (1, 1.0), dt, 0.42); cut *= 1.2f; break;
                    case 3: { const double p = adv (0, 1.0); s = (float) (std::sin (twoPi * p) + 0.18 * std::sin (2 * twoPi * p)); cut = (float) (f * 8.0); break; }
                    case 4: { // tres lenguetas: centro y musette (una arriba y otra abajo)
                        s = pulseBlep (adv (0, 1.0), dt, 0.35) + 0.8f * pulseBlep (adv (1, std::pow (2.0, det * 1.2 / 1200.0)), dt, 0.35)
                            + 0.8f * pulseBlep (adv (2, std::pow (2.0, -det * 1.2 / 1200.0)), dt, 0.35);
                        s *= 0.45f; cut = (float) (f * (3.0 + bright * 8.0)); break; }
                    case 5: { // bandoneon: dos lenguetas a la octava (la nota y su octava, mas suave)
                        s = 0.75f * pulseBlep (adv (0, 1.0), dt, 0.3) + 0.35f * pulseBlep (adv (1, 2.0 * std::pow (2.0, det / 1200.0)), dt * 2.0, 0.4);
                        cut = (float) (f * (2.5 + bright * 6.0)); break; }
                    default: s = pulseBlep (adv (0, 1.0), dt, 0.16); cut = (float) (f * (3.0 + bright * 7.0)); break;   // armonica
                }
                const float g = (float) (1.0 - std::exp (-twoPi * jlimit (60.0, sr * 0.42, (double) cut) / sr));
                v.lp1[k] += g * (s - v.lp1[k]);
                v.lp2[k] += g * (v.lp1[k] - v.lp2[k]);
                float y = v.lp2[k] * gr;
                const float p = players > 1 ? ((float) k / (players - 1) * 2.0f - 1.0f) * width : 0.0f;
                sl += y * panL (p); srr += y * panR (p);
            }
            const float air = (model == 3 ? v.nz : v.nz - v.nz2) * breath * (model == 3 ? 0.35f : 0.18f) * (0.5f + v.env);
            const float a = v.env * (0.35f + 0.65f * v.vel) / std::sqrt ((float) players);
            tL[i] += (sl + air) * a;
            tR[i] += (srr + air) * a;
        }
        if (! v.held && v.env < 1.0e-4f) v.on = false;
    }
    active = count;
    if (count == 0) return;
    for (int i = 0; i < n; ++i)
    {
        float l = tL[i], r = tR[i];
        for (auto& f : form[0]) l = f.process (l);
        for (auto& f : form[1]) r = f.process (r);
        L[i] += l * vol * 0.55f;
        R[i] += r * vol * 0.55f;
    }
}

// ============================================================================
// PERCUSION
// ============================================================================
StringArray PercusSynth::modelNames()
{
    return { "Congas", "Bongos", "Timbales", "Tambora", "Surdo", "Panderos de plena", "Barriles de bomba", "Djembe", "Claves",
             "Campana de mano", "Agogo", "Maracas", "Guiro", "Guira", "Chekere", "Pandereta", "Steel drum", "Cajon" };
}

String PercusSynth::strokeName (int model, int stroke)
{
    static const char* names[][4] = {
        { "Tumbadora abierta", "Slap", "Tumba (grave)", "Apagado (talon)" },
        { "Macho abierto", "Hembra abierta", "Slap macho", "Apagado" },
        { "Macho", "Hembra", "Paila (cascara)", "Rimshot" },
        { "Parche grave", "Palo en el aro", "Mano abierta", "Apagado" },
        { "Abierto", "Apagado", "Surdo agudo", "Aro" },
        { "Seguidor", "Requinto (slap)", "Punteador", "Apagado" },
        { "Buleador", "Subidor abierto", "Subidor slap", "Cua (palitos)" },
        { "Bajo", "Tono", "Slap", "Apagado" },
        { "Golpe", "Acento", "Agudo", "Apagado" },
        { "Campana abierta", "Boca (apagada)", "Agudo", "Apagado" },
        { "Campana aguda", "Campana grave", "Aguda apagada", "Grave apagada" },
        { "Sacudida", "Acento", "Suave", "Doble" },
        { "Raspado largo", "Raspado corto", "Raspado de subida", "Golpe" },
        { "Raspado largo", "Raspado corto", "Raspado rapido", "Golpe metalico" },
        { "Sacudida", "Golpe grave", "Sacudida corta", "Golpe" },
        { "Golpe", "Sonajas", "Slap", "Redoble de pulgar" },
        { "Nota", "Nota", "Nota", "Nota apagada" },
        { "Bajo", "Slap (bordones)", "Punta", "Fantasma" },
    };
    return names[jlimit (0, 17, model)][jlimit (0, 3, stroke)];
}

PercusSynth::Stroke PercusSynth::strokeFor (int model, int k)
{
    Stroke s;
    auto modes = [&s] (float f0, std::initializer_list<Mode> m) { s.f0 = f0; int i = 0; for (auto& x : m) if (i < 4) s.modes[i++] = x; };
    auto noise = [&s] (float a, float f, float q, float d) { s.nAmp = a; s.nFreq = f; s.nQ = q; s.nDecay = d; };
    switch (model)
    {
        case 0: // congas
            if (k == 0) { modes (210, { { 1, 1, 0.26f }, { 1.52f, 0.3f, 0.1f }, { 2.2f, 0.15f, 0.06f } }); s.bend = 1.2f; noise (0.18f, 2000, 1, 0.03f); s.pan = 0.2f; }
            if (k == 1) { modes (330, { { 1, 0.4f, 0.07f }, { 2.3f, 0.4f, 0.05f }, { 3.6f, 0.3f, 0.04f } }); noise (0.9f, 3500, 0.8f, 0.06f); s.pan = 0.2f; }
            if (k == 2) { modes (145, { { 1, 1, 0.38f }, { 1.6f, 0.25f, 0.12f } }); s.bend = 1.5f; noise (0.15f, 1500, 1, 0.03f); s.pan = -0.25f; }
            if (k == 3) { modes (190, { { 1, 0.6f, 0.04f } }); noise (0.35f, 800, 1, 0.02f); s.pan = 0.2f; }
            break;
        case 1: // bongos
            if (k == 0) { modes (430, { { 1, 1, 0.14f }, { 1.7f, 0.35f, 0.06f } }); s.bend = 1.0f; noise (0.22f, 4000, 1, 0.02f); s.pan = 0.3f; }
            if (k == 1) { modes (300, { { 1, 1, 0.2f }, { 1.6f, 0.3f, 0.07f } }); s.bend = 1.2f; noise (0.2f, 3000, 1, 0.02f); s.pan = -0.2f; }
            if (k == 2) { modes (520, { { 1, 0.4f, 0.05f }, { 2.6f, 0.3f, 0.03f } }); noise (0.8f, 5000, 0.8f, 0.04f); s.pan = 0.3f; }
            if (k == 3) { modes (390, { { 1, 0.7f, 0.03f } }); noise (0.25f, 2500, 1, 0.015f); s.pan = 0.3f; }
            break;
        case 2: // timbales
            if (k == 0) { modes (520, { { 1, 1, 0.35f }, { 1.6f, 0.5f, 0.25f }, { 2.4f, 0.35f, 0.2f }, { 3.1f, 0.2f, 0.15f } }); noise (0.35f, 3000, 1, 0.04f); s.pan = 0.25f; }
            if (k == 1) { modes (380, { { 1, 1, 0.4f }, { 1.6f, 0.5f, 0.28f }, { 2.4f, 0.3f, 0.2f } }); noise (0.3f, 2500, 1, 0.04f); s.pan = -0.15f; }
            if (k == 2) { modes (1800, { { 1, 0.6f, 0.05f }, { 1.48f, 0.4f, 0.04f } }); noise (0.6f, 3000, 1.5f, 0.04f); s.pan = 0.35f; }
            if (k == 3) { modes (600, { { 1, 0.8f, 0.16f }, { 2.7f, 0.6f, 0.1f } }); noise (1.0f, 2500, 0.7f, 0.08f); s.gain = 1.2f; s.pan = 0.25f; }
            break;
        case 3: // tambora
            if (k == 0) { modes (115, { { 1, 1, 0.3f }, { 1.6f, 0.3f, 0.1f } }); s.bend = 2.0f; noise (0.15f, 600, 1, 0.03f); }
            if (k == 1) { modes (1500, { { 1, 0.8f, 0.03f }, { 2.1f, 0.4f, 0.02f } }); noise (0.45f, 2500, 2, 0.02f); s.pan = 0.3f; }
            if (k == 2) { modes (185, { { 1, 0.8f, 0.12f } }); noise (0.55f, 1500, 1, 0.05f); s.pan = -0.3f; }
            if (k == 3) { modes (150, { { 1, 0.6f, 0.05f } }); noise (0.2f, 700, 1, 0.02f); }
            break;
        case 4: // surdo
            if (k == 0) { modes (62, { { 1, 1, 0.65f }, { 1.5f, 0.3f, 0.25f } }); s.bend = 3.0f; s.bendTau = 0.02f; noise (0.1f, 300, 1, 0.03f); s.gain = 1.2f; }
            if (k == 1) { modes (62, { { 1, 1, 0.1f } }); s.bend = 2.0f; noise (0.1f, 300, 1, 0.02f); }
            if (k == 2) { modes (90, { { 1, 1, 0.5f }, { 1.5f, 0.25f, 0.2f } }); s.bend = 2.5f; noise (0.1f, 400, 1, 0.03f); }
            if (k == 3) { modes (1100, { { 1, 0.7f, 0.03f } }); noise (0.4f, 2500, 1.5f, 0.015f); }
            break;
        case 5: // panderos de plena
            if (k == 0) { modes (150, { { 1, 1, 0.18f }, { 1.7f, 0.3f, 0.07f } }); s.bend = 1.0f; noise (0.35f, 1800, 1, 0.04f); s.pan = -0.3f; }
            if (k == 1) { modes (320, { { 1, 0.5f, 0.08f } }); noise (0.75f, 3500, 0.8f, 0.05f); s.pan = 0.35f; }
            if (k == 2) { modes (230, { { 1, 1, 0.12f } }); noise (0.3f, 2500, 1, 0.03f); }
            if (k == 3) { modes (200, { { 1, 0.5f, 0.03f } }); noise (0.2f, 1500, 1, 0.015f); }
            break;
        case 6: // barriles de bomba
            if (k == 0) { modes (120, { { 1, 1, 0.35f }, { 1.55f, 0.35f, 0.12f } }); s.bend = 1.5f; noise (0.2f, 900, 1, 0.03f); s.pan = -0.2f; }
            if (k == 1) { modes (260, { { 1, 1, 0.2f } }); noise (0.4f, 2500, 1, 0.03f); s.pan = 0.25f; }
            if (k == 2) { modes (320, { { 1, 0.4f, 0.05f } }); noise (0.9f, 4000, 0.8f, 0.05f); s.pan = 0.25f; }
            if (k == 3) { modes (1700, { { 1, 0.8f, 0.025f }, { 2.3f, 0.4f, 0.02f } }); noise (0.5f, 3000, 2, 0.015f); s.pan = 0.4f; }
            break;
        case 7: // djembe
            if (k == 0) { modes (85, { { 1, 1, 0.3f } }); s.bend = 2.0f; noise (0.15f, 500, 1, 0.03f); }
            if (k == 1) { modes (280, { { 1, 1, 0.18f }, { 1.6f, 0.3f, 0.07f } }); noise (0.25f, 2500, 1, 0.03f); }
            if (k == 2) { modes (400, { { 1, 0.4f, 0.05f }, { 2.4f, 0.3f, 0.03f } }); noise (0.9f, 4500, 0.8f, 0.06f); }
            if (k == 3) { modes (250, { { 1, 0.5f, 0.03f } }); noise (0.2f, 1500, 1, 0.015f); }
            break;
        case 8: // claves
            modes (k == 2 ? 2700.0f : k == 3 ? 1800.0f : 2500.0f, { { 1, 1, k == 3 ? 0.02f : 0.08f }, { 2.76f, 0.15f, 0.03f } });
            noise (0.1f, 3000, 2, 0.005f); s.gain = k == 1 ? 1.2f : 0.9f; s.pan = 0.3f;
            break;
        case 9: // campana de mano (mambo)
            modes (k == 2 ? 1050.0f : k == 1 ? 720.0f : 800.0f, { { 1, 1, k == 3 ? 0.04f : k == 1 ? 0.08f : 0.35f }, { 1.51f, 0.7f, k == 3 ? 0.03f : 0.28f }, { 2.31f, 0.25f, 0.15f } });
            noise (0.2f, 3000, 1, 0.01f); s.gain = 0.7f; s.pan = 0.25f;
            break;
        case 10: // agogo
            modes (k == 0 || k == 2 ? 1250.0f : 900.0f, { { 1, 1, k >= 2 ? 0.05f : 0.4f }, { 2.67f, 0.3f, 0.2f }, { 4.2f, 0.15f, 0.1f } });
            noise (0.1f, 4000, 1, 0.005f); s.gain = 0.6f; s.pan = k % 2 == 0 ? 0.35f : -0.1f;
            break;
        case 11: // maracas
            noise (k == 2 ? 0.5f : 1.0f, 6500, 0.8f, k == 1 ? 0.1f : k == 3 ? 0.12f : 0.07f); s.shake = k == 3 ? 0.03f : 0.008f; s.gain = 0.6f; s.pan = 0.4f;
            break;
        case 12: // guiro
            if (k < 3) { noise (1.0f, k == 2 ? 4500.0f : 3500.0f, 1.5f, 1.0f); s.scrape = k == 2 ? 70.0f : 55.0f; s.scrapeDur = k == 1 ? 0.06f : k == 2 ? 0.12f : 0.18f; }
            else { modes (900, { { 1, 0.5f, 0.02f } }); noise (0.6f, 3000, 1.5f, 0.015f); }
            s.gain = 0.7f; s.pan = -0.35f;
            break;
        case 13: // guira (metal)
            if (k < 3) { noise (1.0f, 7000, 1.2f, 1.0f); s.scrape = k == 2 ? 85.0f : 45.0f; s.scrapeDur = k == 1 ? 0.05f : k == 2 ? 0.1f : 0.16f; }
            else { modes (3000, { { 1, 0.6f, 0.08f }, { 1.4f, 0.4f, 0.06f }, { 2.3f, 0.3f, 0.05f } }); noise (0.5f, 7000, 1, 0.02f); }
            s.gain = 0.55f; s.pan = -0.35f;
            break;
        case 14: // chekere
            if (k == 0 || k == 2) { noise (1.0f, 4500, 0.7f, k == 2 ? 0.04f : 0.09f); s.shake = 0.01f; modes (180, { { 1, 0.3f, 0.05f } }); }
            if (k == 1) { modes (150, { { 1, 0.8f, 0.08f } }); noise (0.6f, 4000, 0.7f, 0.06f); }
            if (k == 3) { modes (220, { { 1, 0.5f, 0.03f } }); noise (0.4f, 3500, 0.8f, 0.03f); }
            s.gain = 0.7f; s.pan = 0.3f;
            break;
        case 15: // pandereta
            if (k == 0) { modes (300, { { 1, 0.5f, 0.06f } }); noise (0.6f, 8500, 0.9f, 0.22f); }
            if (k == 1) { noise (0.9f, 9000, 0.9f, 0.18f); s.shake = 0.006f; }
            if (k == 2) { modes (350, { { 1, 0.8f, 0.07f } }); noise (0.8f, 8000, 0.9f, 0.25f); s.gain = 1.2f; }
            if (k == 3) { noise (0.8f, 9000, 1, 1.0f); s.scrape = 22; s.scrapeDur = 0.35f; }
            s.gain *= 0.6f; s.pan = 0.3f;
            break;
        case 16: // steel drum (melodico)
            modes (0, { { 1, 1, k == 3 ? 0.2f : 1.3f }, { 2, 0.5f, k == 3 ? 0.15f : 0.8f }, { 3, 0.25f, 0.5f }, { 4.02f, 0.1f, 0.3f } });
            noise (0.1f, 2000, 1, 0.01f); s.gain = 0.5f;
            break;
        default: // cajon
            if (k == 0) { modes (90, { { 1, 1, 0.2f } }); s.bend = 1.0f; noise (0.2f, 400, 1, 0.03f); }
            if (k == 1) { modes (300, { { 1, 0.3f, 0.04f } }); noise (0.9f, 3000, 0.6f, 0.12f); }
            if (k == 2) { modes (220, { { 1, 0.6f, 0.06f } }); noise (0.4f, 2500, 0.8f, 0.04f); }
            if (k == 3) { modes (200, { { 1, 0.2f, 0.03f } }); noise (0.3f, 2500, 0.8f, 0.03f); s.gain = 0.4f; }
            break;
    }
    return s;
}

const std::vector<SynthParamInfo>& PercusSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info {
        C ("model", "Instrumento", modelNames(), 0, "Instrumento"),
        P ("tune", "Afinacion", -12, 12, 0, "st", 0, 1, "Instrumento"),
        P ("decay", "Duracion", 0.3f, 3, 1, "x", 1, 2, "Instrumento"),
        P ("bright", "Brillo (piel / sonajas)", 0, 1, 0.6f, "", 0, 2, "Instrumento"),
        P ("human", "Variacion humana", 0, 1, 0.3f, "", 0, 2, "Instrumento"),
        P ("width", "Anchura estereo", 0, 1, 0.6f, "", 0, 2, "Salida"),
        P ("vol", "Volumen", 0, 1, 0.8f, "", 0, 2, "Salida"),
    };
    return info;
}

std::vector<SynthPresetValues> PercusSynth::getPresets() const
{
    std::vector<SynthPresetValues> p;
    const auto names = modelNames();
    for (int i = 0; i < names.size(); ++i) p.push_back ({ names[i], { { "model", (float) i } } });
    p.push_back ({ "Congas (afinadas altas)", { { "model", 0 }, { "tune", 3 } } });
    p.push_back ({ "Timbales (secos)", { { "model", 2 }, { "decay", 0.6f } } });
    return p;
}

PercusSynth::PercusSynth()
{
    initParams();
    presetName = "Congas";
    applyPreset (presetName);
}

void PercusSynth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) return;
    const int model = (int) get ("model");
    // Do4 / Re4 / Mi4 / Fa4 = los cuatro golpes; el resto de notas se reparte por la octava
    int k;
    switch (note) { case 60: k = 0; break; case 62: k = 1; break; case 64: k = 2; break; case 65: k = 3; break;
                    default: { const int pc = ((note % 12) + 12) % 12; k = pc < 2 ? 0 : pc < 4 ? 1 : pc < 5 ? 2 : pc < 7 ? 3 : (pc - 7) % 4; } }
    auto st = strokeFor (model, k);
    const float human = get ("human");
    float semis = get ("tune") + (float) tuneSemis + (rnd.nextFloat() - 0.5f) * 0.3f * human;
    if (model == 16) st.f0 = (float) mtof (note + tuneSemis);   // steel drum: melodico
    else if (note < 58 || note > 67) semis += (float) ((note - 60) / 12) * 3.0f;   // otras octavas: un poco mas grave o agudo
    // apagado: el golpe apagado corta los golpes abiertos del mismo instrumento
    if (k == 3 && model != 16)
        for (auto& v : voices) if (v.on && v.life > 0.02f) v.life = jmin (v.life, v.t + 0.02f);
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
    v->st = st;
    v->on = true; v->t = 0; v->age = ++counter;
    v->vel = jlimit (0.05f, 1.0f, velocity / 127.0f * (1.0f + (rnd.nextFloat() - 0.5f) * 0.15f * human));
    v->freqMul = std::pow (2.0f, semis / 12.0f);
    const float dec = get ("decay");
    float longest = st.nDecay * (st.scrape > 0 ? 0.0f : 1.0f) + st.scrapeDur + st.shake;
    for (int i = 0; i < 4; ++i)
    {
        v->ph[i] = 0;
        v->m[i] = st.modes[i].amp;
        v->mk[i] = st.modes[i].amp > 0 ? (float) std::exp (-1.0 / (jmax (0.003f, st.modes[i].decay * dec) * sr / 6.9)) : 0.0f;
        if (st.modes[i].amp > 0) longest = jmax (longest, st.modes[i].decay * dec);
    }
    v->n = st.nAmp;
    v->nk = st.nDecay > 0 ? (float) std::exp (-1.0 / (jmax (0.002f, st.nDecay * dec) * sr / 6.9)) : 0.0f;
    v->life = longest * 1.2f + 0.05f;
    const float bright = get ("bright");
    v->bp.bandpass (sr, st.nFreq * (0.6f + 0.8f * bright) * (st.scrape > 0 ? 1.0f : v->freqMul), st.nQ);
    v->bp.reset();
}

void PercusSynth::allNotesOff() { for (auto& v : voices) v.on = false; active = 0; }

void PercusSynth::render (AudioBuffer<float>& out, int start, int n)
{
    const float vol = get ("vol"), width = get ("width"), bright = get ("bright");
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    const float dt1 = (float) (1.0 / sr);
    const float nb = 0.4f + 0.9f * bright;
    int count = 0;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        const auto& st = v.st;
        const float gL = panL (st.pan * width), gR = panR (st.pan * width);
        const float amp = st.gain * (0.2f + 0.8f * v.vel * v.vel) * vol;
        for (int i = 0; i < n; ++i)
        {
            const float t = v.t;
            const float bendMul = st.bend > 0 ? std::pow (2.0f, st.bend * std::exp (-t / st.bendTau) / 12.0f) : 1.0f;
            float y = 0;
            for (int m = 0; m < 4; ++m)
            {
                if (v.m[m] < 1.0e-5f) continue;
                v.ph[m] += st.f0 * st.modes[m].ratio * v.freqMul * bendMul / sr;
                if (v.ph[m] >= 1.0) v.ph[m] -= 1.0;
                y += (float) std::sin (twoPi * v.ph[m]) * v.m[m];
                v.m[m] *= v.mk[m];
            }
            if (v.n > 1.0e-5f)
            {
                float nz = v.bp.process (rnd.nextFloat() * 2.0f - 1.0f) * 2.5f;
                float env;
                if (st.scrape > 0)
                {
                    // raspado: dientes del guiro / guira a la velocidad del raspado
                    const float within = t < st.scrapeDur ? 1.0f : std::exp (-(t - st.scrapeDur) / 0.01f);
                    const float teeth = std::pow (0.5f + 0.5f * (float) std::sin (twoPi * st.scrape * t), 6.0f);
                    env = within * (0.25f + 0.75f * teeth) * jmin (1.0f, t / 0.004f);
                    if (t > st.scrapeDur + 0.06f) v.n = 0;
                }
                else
                {
                    env = st.shake > 0 ? jmin (1.0f, t / st.shake) : 1.0f;
                    v.n *= v.nk;
                }
                y += nz * v.n * env * nb;
            }
            v.t += dt1;
            if (v.t > v.life)
            {
                // cola corta para no hacer clic al cortar
                const float fade = jmax (0.0f, 1.0f - (v.t - v.life) / 0.01f);
                y *= fade;
                if (fade <= 0.0f) { v.on = false; break; }
            }
            L[i] += y * amp * gL;
            R[i] += y * amp * gR;
        }
    }
    active = count;
}


// ============================================================================
// KARATE (efectos de pelea)
// ============================================================================
StringArray KarateSynth::soundNames()
{
    return { "Punetazo", "Punetazo fuerte", "Patada", "Bofetada", "Golpe al cuerpo", "Bloqueo", "Barrido rapido (aire)", "Barrido largo (aire)",
             "Espada desenvainada", "Choque de espadas", "Nunchaku girando", "Caida al suelo", "Grito KIAI", "Grito HA", "Impacto de cine", "Gong" };
}

const std::vector<SynthParamInfo>& KarateSynth::getParamInfo() const
{
    static const std::vector<SynthParamInfo> info {
        P ("weight", "Peso de los golpes (graves)", 0, 1, 0.6f, "", 0, 2, "Golpes"),
        P ("snap", "Chasquido (agudos)", 0, 1, 0.5f, "", 0, 2, "Golpes"),
        P ("size", "Tamano (afinacion)", -12, 12, 0, "st", 0, 1, "Golpes"),
        P ("whoosh", "Duracion de los barridos", 0.5f, 2, 1, "x", 1, 2, "Aire"),
        P ("voice", "Voz de los gritos", 0, 1, 0.3f, "", 0, 2, "Gritos"),
        P ("vary", "Variacion en cada golpe", 0, 1, 0.4f, "", 0, 2, "Salida"),
        P ("width", "Anchura estereo", 0, 1, 0.5f, "", 0, 2, "Salida"),
        P ("vol", "Volumen", 0, 1, 0.8f, "", 0, 2, "Salida"),
    };
    return info;
}

std::vector<SynthPresetValues> KarateSynth::getPresets() const
{
    return {
        { "Kung-fu de cine clasico (70s)", { { "weight", 0.55f }, { "snap", 0.75f }, { "vary", 0.5f } } },
        { "Pelea moderna (pesada)", { { "weight", 0.9f }, { "snap", 0.45f }, { "size", -3 }, { "vary", 0.3f } } },
        { "Videojuego de pelea", { { "weight", 0.7f }, { "snap", 0.9f }, { "size", 2 }, { "whoosh", 0.7f }, { "vary", 0.2f } } },
        { "Espadas y samurai", { { "weight", 0.4f }, { "snap", 0.8f }, { "whoosh", 1.4f }, { "vary", 0.4f } } },
        { "Gritos agudos", { { "voice", 0.9f } } },
    };
}

KarateSynth::KarateSynth()
{
    initParams();
    presetName = "Kung-fu de cine clasico (70s)";
    applyPreset (presetName);
}

void KarateSynth::noteOn (int note, int velocity, int tuneSemis)
{
    if (velocity <= 0) return;
    const int rel = note - 48;
    const int type = ((rel % 16) + 16) % 16;
    const int oct = (int) std::floor (rel / 16.0);
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) for (auto& x : voices) if (v == nullptr || x.age < v->age) v = &x;
    const float vary = get ("vary");
    *v = Voice();
    v->on = true; v->type = type; v->age = ++counter; v->vel = velocity / 127.0f;
    v->pm = std::pow (2.0f, (get ("size") + (float) tuneSemis + oct * 7.0f + (rnd.nextFloat() - 0.5f) * 3.0f * vary) / 12.0f);
    v->pan = (rnd.nextFloat() - 0.5f) * get ("width");
    v->seed = rnd.nextFloat();
    const float wl = get ("whoosh");
    static const float durs[16] = { 0.35f, 0.6f, 0.45f, 0.25f, 0.4f, 0.3f, 0.22f, 0.5f, 1.2f, 1.6f, 0.9f, 1.0f, 0.55f, 0.45f, 2.5f, 5.0f };
    v->dur = durs[type] * ((type == 6 || type == 7 || type == 10) ? wl : 1.0f);
    for (auto& p : v->ph) p = rnd.nextDouble();
}

void KarateSynth::allNotesOff() { for (auto& v : voices) v.on = false; active = 0; }

float KarateSynth::renderVoice (Voice& v)
{
    const float t = v.t, d = v.dur;
    const float weight = get ("weight"), snap = get ("snap");
    auto noise = [this] { return rnd.nextFloat() * 2.0f - 1.0f; };
    auto sine = [&v, this] (int i, double hz) { v.ph[i] += hz / sr; if (v.ph[i] >= 1.0) v.ph[i] -= std::floor (v.ph[i]); return (float) std::sin (twoPi * v.ph[i]); };
    auto lp1 = [&v, this] (int i, float x, float hz) { const float a = (float) (1.0 - std::exp (-twoPi * hz / sr)); v.lp[i] += a * (x - v.lp[i]); return v.lp[i]; };
    auto thump = [&] (float f0, float drop, float dec) { return sine (0, f0 * v.pm * (1.0f + drop * std::exp (-t / 0.015f))) * std::exp (-t / dec); };
    auto crack = [&] (float hz, float dec) {
        if ((v.counter++ & 31) == 0) v.f[0].bandpass (sr, hz * v.pm, 0.9);
        return v.f[0].process (noise()) * std::exp (-t / dec) * 3.0f; };
    auto whoosh = [&] (float lo, float hi, float len) {
        // barrido de aire: ruido filtrado cuya frecuencia sube y baja (pasa el brazo o la pierna)
        const float x = jlimit (0.0f, 1.0f, t / len);
        const float bell = std::sin (MathConstants<float>::pi * x);
        if ((v.counter++ & 15) == 0) v.f[1].bandpass (sr, (lo + (hi - lo) * bell) * v.pm, 1.8);
        return v.f[1].process (noise()) * bell * bell * 2.5f; };
    switch (v.type)
    {
        case 0: return thump (95, 2.0f, 0.09f) * (0.5f + weight) + crack (1800, 0.012f) * snap + lp1 (0, noise(), 600) * std::exp (-t / 0.03f) * 0.8f;
        case 1: return thump (70, 2.5f, 0.16f) * (0.7f + weight) * 1.2f + crack (1400, 0.02f) * snap * 1.2f + lp1 (0, noise(), 400) * std::exp (-t / 0.06f)
                       + whoosh (500, 1800, 0.08f) * (t < 0.08f ? 0.5f : 0.0f);
        case 2: { const float pre = 0.09f;   // patada: aire y luego golpe
                  if (t < pre) return whoosh (400, 2200, pre) * 0.8f;
                  const float tt = t - pre; v.t = tt; const float h = thump (85, 2.2f, 0.12f) * (0.6f + weight) + crack (2200, 0.015f) * snap; v.t = tt + pre; return h; }
        case 3: return crack (2800, 0.02f) * (0.6f + snap) + thump (240, 1.0f, 0.03f) * 0.5f;
        case 4: return thump (65, 1.5f, 0.12f) * (0.6f + weight) + lp1 (0, noise(), 900) * std::exp (-t / 0.08f) * 1.2f;   // golpe sordo con ropa
        case 5: return (sine (0, 420 * v.pm) * 0.6f + sine (1, 1130 * v.pm) * 0.3f) * std::exp (-t / 0.05f) + crack (3000, 0.01f) * 0.6f + thump (130, 1.0f, 0.05f) * 0.5f;
        case 6: return whoosh (600, 3000, d);
        case 7: return whoosh (300, 2000, d) * 1.1f;
        case 8: { // espada desenvainada: raspado metalico y luego resonancia
            const float scr = t < 0.35f ? (0.3f + 0.7f * std::pow (0.5f + 0.5f * std::sin ((float) twoPi * 90.0f * t), 4.0f)) : 0.0f;
            if ((v.counter++ & 31) == 0) v.f[0].bandpass (sr, (4500 + 3000 * t) * v.pm, 2.0);
            const float ring = (sine (2, 2637 * v.pm) * 0.5f + sine (3, 3951 * v.pm) * 0.35f + sine (4, 5612 * v.pm) * 0.25f) * (t > 0.3f ? std::exp (-(t - 0.3f) / 0.35f) : t / 0.3f * 0.3f);
            return v.f[0].process (noise()) * scr * 2.0f + ring * 0.5f; }
        case 9: { // choque de espadas: modos metalicos inarmonicos
            const float m = sine (0, 1870 * v.pm) * 0.5f * std::exp (-t / 0.6f) + sine (1, 2731 * v.pm) * 0.4f * std::exp (-t / 0.45f)
                          + sine (2, 4127 * v.pm) * 0.3f * std::exp (-t / 0.3f) + sine (3, 5293 * v.pm) * 0.25f * std::exp (-t / 0.25f) + sine (4, 7210 * v.pm) * 0.2f * std::exp (-t / 0.15f);
            return m + crack (5000, 0.01f) * 0.8f; }
        case 10: { // nunchaku: vueltas rapidas
            const float rate = 7.0f / jmax (0.3f, get ("whoosh"));
            const float ph = std::fmod (t * rate, 1.0f);
            if ((v.counter++ & 15) == 0) v.f[1].bandpass (sr, (700 + 1800 * std::sin (MathConstants<float>::pi * ph)) * v.pm, 2.0);
            const float env = std::pow (std::sin (MathConstants<float>::pi * ph), 2.0f) * (t > d - 0.2f ? (d - t) / 0.2f : 1.0f);
            return v.f[1].process (noise()) * env * 2.5f; }
        case 11: { // caida: golpe grave y retumbo
            const float h = thump (55, 1.5f, 0.25f) * (0.7f + weight) + lp1 (0, noise(), 250) * std::exp (-t / 0.35f) * 2.0f;
            const float h2 = t > 0.12f ? lp1 (1, noise(), 500) * std::exp (-(t - 0.12f) / 0.1f) * 1.2f : 0.0f;   // rebote
            return h + h2; }
        case 12: case 13: { // gritos: voz por formantes (i -> a para KIAI, a para HA)
            const float vo = get ("voice");
            const float f0 = (float) ((150.0 + vo * 170.0) * (1.25 - 0.35 * jmin (1.0f, t / d)) * (1.0 + 0.02 * std::sin (twoPi * 6.0 * t)));
            v.ph[0] += f0 / sr; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
            const float src = (float) (1.0 - 2.0 * v.ph[0]) + noise() * 0.25f;   // pulso glotal + aire
            const float x = v.type == 12 ? jlimit (0.0f, 1.0f, (t - 0.06f) / 0.07f) : 1.0f;
            const float F1 = 300 + 450 * x, F2 = 2250 - 1100 * x, F3 = 2950 - 450 * x;
            const float fs = 1.0f + vo * 0.18f;
            if ((v.counter++ & 31) == 0) { v.f[0].bandpass (sr, F1 * fs, 6); v.f[1].bandpass (sr, F2 * fs, 8); v.f[2].bandpass (sr, F3 * fs, 9); }
            const float y = v.f[0].process (src) * 1.0f + v.f[1].process (src) * 0.6f + v.f[2].process (src) * 0.35f;
            const float env = jmin (1.0f, t / 0.012f) * (t > d * 0.6f ? jmax (0.0f, (d - t) / (d * 0.4f)) : 1.0f);
            const float breath = (v.type == 13 && t < 0.05f) ? lp1 (0, noise(), 3000) * 0.6f : 0.0f;
            return (std::tanh (y * 3.0f) * 0.7f + breath) * env; }
        case 14: { // impacto de cine: golpe + caida grave larga
            const float sub = sine (1, 45 * v.pm * (1.0f + 1.5f * std::exp (-t / 0.05f))) * std::exp (-t / 0.9f) * (0.8f + weight);
            return thump (80, 2.0f, 0.2f) * 0.8f + crack (1500, 0.03f) * (0.4f + snap) + sub + lp1 (0, noise(), 200) * std::exp (-t / 0.6f) * 1.5f; }
        default: { // gong
            const float b = std::exp (-t / 2.2f);
            const float sw = 1.0f + 0.004f * std::sin ((float) twoPi * 0.7f * t);
            return (sine (0, 110 * v.pm * sw) * 0.5f + sine (1, 165.3 * v.pm) * 0.35f + sine (2, 232.7 * v.pm * sw) * 0.3f + sine (3, 318.1 * v.pm) * 0.22f
                    + sine (4, 455.9 * v.pm) * 0.15f) * b * jmin (1.0f, t / 0.02f) + crack (900, 0.04f) * 0.3f; }
    }
}

void KarateSynth::render (AudioBuffer<float>& out, int start, int n)
{
    float* L = out.getWritePointer (0) + start;
    float* R = out.getWritePointer (out.getNumChannels() > 1 ? 1 : 0) + start;
    const float vol = get ("vol");
    const float dt1 = (float) (1.0 / sr);
    int count = 0;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++count;
        const float g = (0.25f + 0.75f * v.vel) * vol * 0.6f;
        const float gl = panL (v.pan), gr = panR (v.pan);
        for (int i = 0; i < n; ++i)
        {
            float y = renderVoice (v);
            if (v.t > v.dur - 0.01f) y *= jmax (0.0f, (v.dur - v.t) / 0.01f);
            y = std::tanh (y * g * 1.2f);
            L[i] += y * gl;
            R[i] += y * gr;
            v.t += dt1;
            if (v.t >= v.dur) { v.on = false; break; }
        }
    }
    active = count;
}

// ============================================================================
std::unique_ptr<ParamInstrument> createAcousticSynth (const String& id)
{
    if (id == "cuerdas") return std::make_unique<CuerdasSynth>();
    if (id == "arco") return std::make_unique<ArcoSynth>();
    if (id == "vientos") return std::make_unique<VientosSynth>();
    if (id == "percus") return std::make_unique<PercusSynth>();
    if (id == "karate") return std::make_unique<KarateSynth>();
    return nullptr;
}

StringArray acousticSynthIds() { return { "cuerdas", "arco", "vientos", "percus", "karate" }; }

String acousticSynthName (const String& id)
{
    if (id == "cuerdas") return "CUERDAS: guitarras, bajos, tres, cuatro, requinto (modelo de cuerda)";
    if (id == "arco") return "ARCO: seccion de cuerdas (ensemble, staccato, legato, solistas)";
    if (id == "vientos") return "VIENTOS: trompeta, trombon, saxo, flauta, acordeon, bandoneon, armonica";
    if (id == "percus") return "PERCUSION: congas, bongos, timbales, tambora, guiro, guira, steel drum...";
    if (id == "karate") return "KARATE: efectos de pelea (golpes, patadas, barridos, espadas, gritos, gong)";
    return {};
}
}
