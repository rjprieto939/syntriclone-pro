#include "dsp/Xs01Presets.h"

namespace xs01
{
namespace
{
    // Mode, Feet, Wave, Cutoff, Res, VCF_EG, A, D, S, R, Gliss, LFO_Speed, LFO_Pitch, LFO_VCF
    Preset make (const char* n, bool poly, int feet, int wave, float cut, float res, float eg,
                 float a, float d, float s, float r, float gliss, float lsp = 0, float lp = 0, float lv = 0)
    {
        Params p;
        p.poly = poly; p.feet = feet; p.wave = wave;
        p.cutoff = cut; p.reso = res; p.vcfEg = eg;
        p.a = a; p.d = d; p.s = s; p.r = r;
        p.glissOn = gliss > 0.0f; p.gliss = gliss;
        p.lfoSpeed = lsp; p.lfoPitch = lp; p.lfoVcf = lv;
        return { n, p };
    }
}

const char* bankName (int b) { return b == 0 ? "A: Steely & Clevie Dancehall Legends" : "B: Clasicos XS-01"; }

const std::vector<Preset>& presets()
{
    constexpr bool M = false, P4 = true;
    static const std::vector<Preset> v = []
    {
        std::vector<Preset> b {
            make ("01. Duck Sub Bass",         M,  F32, Triangle,    0.25f, 0.10f, 0.20f, 0.00f, 0.45f, 0.60f, 0.15f, 0.0f),
            make ("02. Son Bow Duck Quack",    M,  F16, Sawtooth,    0.22f, 0.85f, 0.75f, 0.12f, 0.20f, 0.00f, 0.10f, 0.15f),
            make ("03. Nuff Man A Dead Piano", P4, F8,  NarrowPulse, 0.42f, 0.45f, 0.68f, 0.00f, 0.18f, 0.05f, 0.12f, 0.0f),
            make ("04. Rod Out Heavy Bass",    M,  F32, Square,      0.30f, 0.55f, 0.52f, 0.00f, 0.32f, 0.48f, 0.10f, 0.10f),
            make ("05. Dem Bow Deep Sub",      M,  F32, Triangle,    0.22f, 0.15f, 0.25f, 0.00f, 0.50f, 0.65f, 0.15f, 0.0f),
            make ("06. Bogle Dancehall Organ", P4, F8,  Square,      0.50f, 0.30f, 0.20f, 0.02f, 0.25f, 0.70f, 0.12f, 0.0f, 0.58f, 0.12f),
            make ("07. Murder She Wrote Pluck",M,  F16, Sawtooth,    0.28f, 0.65f, 0.60f, 0.00f, 0.24f, 0.20f, 0.10f, 0.0f),
            make ("08. The Stopper Brass Stab",P4, F8,  Sawtooth,    0.40f, 0.55f, 0.72f, 0.06f, 0.28f, 0.35f, 0.12f, 0.0f, 0.48f, 0.10f),
            make ("09. Poco Heavy Square",     M,  F32, Square,      0.32f, 0.20f, 0.40f, 0.00f, 0.35f, 0.50f, 0.10f, 0.0f),
            make ("10. Punanny Pluck Bass",    M,  F16, Square,      0.20f, 0.60f, 0.55f, 0.00f, 0.22f, 0.15f, 0.08f, 0.0f),
            make ("11. Jammys Rubber Sub",     M,  F32, Sawtooth,    0.28f, 0.70f, 0.48f, 0.05f, 0.40f, 0.45f, 0.12f, 0.0f),
            make ("12. Digital Yard Glide",    M,  F32, Square,      0.35f, 0.20f, 0.35f, 0.00f, 0.50f, 0.70f, 0.15f, 0.35f),
            // ---- banco B
            make ("01. Solo de Sierra",        M,  F8,  Sawtooth,    0.62f, 0.35f, 0.30f, 0.05f, 0.45f, 0.75f, 0.22f, 0.22f, 0.70f, 0.06f),
            make ("02. Bajo Redondo",          M,  F16, Square,      0.36f, 0.25f, 0.35f, 0.00f, 0.38f, 0.55f, 0.12f, 0.0f),
            make ("03. Flauta de Bolsillo",    M,  F8,  Triangle,    0.60f, 0.05f, 0.10f, 0.20f, 0.40f, 0.85f, 0.22f, 0.0f, 0.70f, 0.05f),
            make ("04. PWM Ancho",             P4, F8,  Pwm,         0.58f, 0.15f, 0.20f, 0.35f, 0.50f, 0.80f, 0.40f, 0.0f, 0.32f, 0.02f),
            make ("05. Metal Soplado",         M,  F8,  Sawtooth,    0.38f, 0.20f, 0.45f, 0.22f, 0.40f, 0.70f, 0.20f, 0.0f, 0.68f, 0.04f),
            make ("06. Bajo Acido",            M,  F16, Sawtooth,    0.24f, 0.88f, 0.55f, 0.00f, 0.26f, 0.10f, 0.10f, 0.12f),
            make ("07. Organo de Juguete",     P4, F4,  Square,      0.66f, 0.05f, 0.00f, 0.00f, 0.20f, 1.00f, 0.10f, 0.0f, 0.68f, 0.05f),
            make ("08. Viento",                M,  WhiteNoise, Triangle, 0.48f, 0.80f, 0.15f, 0.55f, 0.60f, 0.80f, 0.55f, 0.0f, 0.12f, 0.0f, 0.30f),
            make ("09. Caja de Ruido",         M,  WhiteNoise, Triangle, 0.70f, 0.20f, 0.30f, 0.00f, 0.22f, 0.00f, 0.20f, 0.0f),
            make ("10. Filtro que Canta",      M,  F16, Sawtooth,    0.40f, 0.70f, 0.10f, 0.05f, 0.40f, 0.90f, 0.20f, 0.0f, 0.62f, 0.0f, 0.45f),
            make ("11. Cuerdas Finas",         P4, F8,  Sawtooth,    0.56f, 0.10f, 0.15f, 0.45f, 0.50f, 0.85f, 0.45f, 0.0f, 0.66f, 0.05f),
            make ("12. Sirena",                M,  F8,  Square,      0.75f, 0.10f, 0.00f, 0.05f, 0.30f, 1.00f, 0.20f, 0.0f, 0.36f, 0.75f) };
        b[12 + 3].p.chorus = true;
        b[12 + 10].p.chorus = true;
        b[12 + 5].p.slope24 = true;
        b[12 + 9].p.slope24 = true;
        b[12 + 0].p.delay = true;  b[12 + 0].p.delayMix = 0.22f;
        b[12 + 11].p.delay = true; b[12 + 11].p.delayFeedback = 0.6f; b[12 + 11].p.delayMix = 0.45f;
        return b;
    }();
    return v;
}
}
