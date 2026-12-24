#include "dsp/Xs01Engine.h"

#include <algorithm>
#include <cmath>

namespace xs01
{
namespace
{
    constexpr float kPi = 3.14159265358979f;

    float blep (double t, double dt)
    {
        if (t < dt) { const double x = t / dt; return (float) (x + x - x * x - 1.0); }
        if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return (float) (x * x + x + x + 1.0); }
        return 0.0f;
    }
    // integral del BLEP: quita el aliasing de las esquinas del triangulo
    float blamp (double t, double dt)
    {
        if (t < dt) { const double x = t / dt - 1.0; return (float) (-x * x * x / 3.0); }
        if (t > 1.0 - dt) { const double x = (t - 1.0) / dt + 1.0; return (float) (x * x * x / 3.0); }
        return 0.0f;
    }
    double wrap (double x) { return x - std::floor (x); }

    // paso bajo de 31 coeficientes para bajar de 2x a 1x (sinc con ventana de Blackman)
    const std::array<float, 31>& halfband()
    {
        static const std::array<float, 31> h = []
        {
            std::array<float, 31> c {};
            float sum = 0;
            for (int i = 0; i < 31; ++i)
            {
                const float x = (float) (i - 15), w = 0.42f - 0.5f * std::cos (2 * kPi * (float) i / 30.0f) + 0.08f * std::cos (4 * kPi * (float) i / 30.0f);
                c[(size_t) i] = (x == 0.0f ? 0.46f : std::sin (0.46f * kPi * x) / (kPi * x)) * w;
                sum += c[(size_t) i];
            }
            for (auto& v : c) v /= sum;
            return c;
        }();
        return h;
    }
}

float cutoffHz (float v)      { return 20.0f * std::pow (900.0f, std::clamp (v, 0.0f, 1.0f)); }
float lfoHz (float v)         { return 0.1f * std::pow (300.0f, std::clamp (v, 0.0f, 1.0f)); }
float attackSeconds (float v) { return 0.001f + 5.0f * v * v * v; }
float decaySeconds (float v)  { return 0.005f + 10.0f * v * v * v; }

void Engine::prepare (double sr)
{
    rate = sr > 0 ? sr : 44100.0;
    osRate = rate * 2.0;
    smooth = 1.0f - std::exp (-1.0f / (0.004f * (float) osRate));
    chL.assign ((size_t) (rate * 0.03) + 8, 0.0f);
    dlL.assign ((size_t) (rate * 0.9) + 8, 0.0f);
    dlR.assign (dlL.size(), 0.0f);
    stack.reserve (128);
    pedal.reserve (128);
    // altavoz de 7,7 cm: sin graves (2 x paso alto), caja que resalta hacia 1,1 kHz y caida de agudos
    auto set = [this] (Biquad& b, int type, float f, float q, float db)
    {
        f = std::min (f, (float) rate * 0.45f);
        const float w = 2 * kPi * f / (float) rate, c = std::cos (w), al = std::sin (w) / (2 * q), A = std::pow (10.0f, db / 40.0f);
        float a0 = 1 + al;
        b = Biquad {};
        if (type == 0) { b.b0 = (1 + c) / 2; b.b1 = -(1 + c); b.b2 = b.b0; b.a1 = -2 * c; b.a2 = 1 - al; }
        else if (type == 1) { b.b0 = (1 - c) / 2; b.b1 = 1 - c; b.b2 = b.b0; b.a1 = -2 * c; b.a2 = 1 - al; }
        else { a0 = 1 + al / A; b.b0 = 1 + al * A; b.b1 = -2 * c; b.b2 = 1 - al * A; b.a1 = -2 * c; b.a2 = 1 - al / A; }
        for (float* k : { &b.b0, &b.b1, &b.b2, &b.a1, &b.a2 }) *k /= a0;
    };
    set (spk[0], 0, 260.0f, 0.9f, 0);
    set (spk[1], 2, 1100.0f, 0.9f, 6.0f);
    set (spk[2], 2, 2900.0f, 2.0f, 4.0f);
    set (spk[3], 1, 6500.0f, 0.7f, 0);
    reset();
    setParams (p);
}

void Engine::reset()
{
    for (size_t i = 0; i < voices.size(); ++i)
    {
        voices[i] = Voice {};
        static constexpr float kOff[kPoly] = { 0.0f, 0.045f, -0.035f, 0.02f };   // cada voz un poco distinta
        voices[i].offset = kOff[i];
    }
    stack.clear();
    pedal.clear();
    pedalDown = false;
    fir.fill (0);
    std::fill (chL.begin(), chL.end(), 0.0f);
    std::fill (dlL.begin(), dlL.end(), 0.0f);
    std::fill (dlR.begin(), dlR.end(), 0.0f);
    for (auto& b : spk) b.z1 = b.z2 = 0;
    dcX = dcY = chLpL = chLpR = dlLpL = dlLpR = 0;
}

void Engine::setParams (const Params& n)
{
    if (n.poly != p.poly) { for (auto& v : voices) { v.gate = false; if (v.stage) v.stage = 3; } stack.clear(); pedal.clear(); }
    p = n;
    auto coef = [this] (float tau) { return 1.0f - std::exp (-1.0f / std::max (1.0f, tau * (float) osRate)); };
    aCoef = coef (attackSeconds (p.a) / 1.47f);     // carga hacia 1,3: llega a 1 en el tiempo del mando
    dCoef = coef (decaySeconds (p.d) / 3.0f);
    rCoef = coef (decaySeconds (p.r) / 3.0f);
    glCoef = (p.glissOn && p.gliss > 0.0f) ? coef (0.8f * p.gliss * p.gliss + 0.002f) : 1.0f;
}

int Engine::activeVoices() const
{
    int n = 0;
    for (auto& v : voices) n += v.stage != 0;
    return n;
}

int Engine::pickMonoNote() const
{
    if (stack.empty()) return -1;
    return p.lowPriority ? *std::min_element (stack.begin(), stack.end()) : stack.back();
}

void Engine::start (Voice& v, int note, bool retrigger, bool glide)
{
    v.note = note;
    v.target = (float) note;
    if (! glide) v.pitch = v.target;
    v.gate = true;
    v.age = ++counter;
    if (retrigger) v.stage = 1;
}

void Engine::noteOn (int note)
{
    pedal.erase (std::remove (pedal.begin(), pedal.end(), note), pedal.end());
    stack.erase (std::remove (stack.begin(), stack.end(), note), stack.end());
    if (stack.size() < stack.capacity()) stack.push_back (note);
    if (! p.poly)
    {
        auto& v = voices[0];
        const int n = pickMonoNote();
        const bool legato = v.gate;                       // ligado: no vuelve a disparar la envolvente
        if (legato && n == v.note) return;
        start (v, n, ! legato, p.glissOn && counter > 0);
        return;
    }
    Voice* best = nullptr;
    for (auto& v : voices) if (v.stage != 0 && v.note == note) { best = &v; break; }
    if (! best) for (auto& v : voices) if (v.stage == 0 && (! best || v.age < best->age)) best = &v;
    if (! best) for (auto& v : voices) if (! v.gate && (! best || v.age < best->age)) best = &v;
    if (! best) for (auto& v : voices) if (! best || v.age < best->age) best = &v;
    start (*best, note, true, p.glissOn && best->age > 0);
}

void Engine::noteOff (int note)
{
    if (pedalDown) { if (std::find (pedal.begin(), pedal.end(), note) == pedal.end() && pedal.size() < pedal.capacity()) pedal.push_back (note); return; }
    stack.erase (std::remove (stack.begin(), stack.end(), note), stack.end());
    if (! p.poly)
    {
        auto& v = voices[0];
        const int n = pickMonoNote();
        if (n < 0) { v.gate = false; if (v.stage) v.stage = 3; }
        else if (n != v.note) start (v, n, false, p.glissOn);
        return;
    }
    for (auto& v : voices) if (v.gate && v.note == note) { v.gate = false; if (v.stage) v.stage = 3; }
}

void Engine::sustain (bool down)
{
    pedalDown = down;
    if (down) return;
    while (! pedal.empty()) { const int n = pedal.back(); pedal.pop_back(); noteOff (n); }
}

void Engine::allNotesOff()
{
    pedalDown = false;
    stack.clear();
    pedal.clear();
    for (auto& v : voices) { v.gate = false; if (v.stage) v.stage = 3; }
}

float Engine::noise()
{
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    return (float) (int32_t) seed / 2147483648.0f;
}

float Engine::filter (Voice& v, float x, float hz)
{
    const float g = std::tan (kPi * std::clamp (hz, 16.0f, (float) osRate * 0.40f) / (float) osRate);
    if (! p.slope24)
    {
        // 2 polos ZDF (variable de estado). La realimentacion se comprime con la amplitud: a tope oscila sin dispararse
        x = std::tanh (x * 1.1f);
        const float k = 1.8f - 1.85f * sReso + 0.35f * std::min (4.0f, v.ic1 * v.ic1);
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float v3 = x - v.ic2, v1 = a1 * v.ic1 + g * a1 * v3, v2 = v.ic2 + g * v1;
        v.ic1 = 2 * v1 - v.ic1;
        v.ic2 = 2 * v2 - v.ic2;
        return v2;
    }
    // 4 polos ZDF en escalera con saturacion en el nodo de entrada
    const float G = g / (1 + g), k = 4.5f * sReso;
    const float inv = 1.0f / (1 + g);
    const float S = ((v.lad[0] * G + v.lad[1]) * G + v.lad[2]) * G * inv + v.lad[3] * inv;
    float u = std::tanh ((x * 0.45f * (1.0f + 0.2f * k) - k * S) / (1 + k * G * G * G * G));
    for (float& s : v.lad) { const float d = (u - s) * G; u = s + d; s = u + d; }
    return u * 2.2f;
}

float Engine::voiceSample (Voice& v)
{
    if (v.stage == 0) return 0.0f;
    // envolvente (carga y descarga de condensador)
    if (v.stage == 1) { v.env += (1.3f - v.env) * aCoef; if (v.env >= 1.0f) { v.env = 1.0f; v.stage = 2; } }
    else if (v.stage == 2) v.env += (p.s - v.env) * dCoef;
    else { v.env -= v.env * rCoef; if (v.env < 1.0e-4f && v.vca < 1.0e-4f) { v.env = 0; v.stage = 0; return 0.0f; } }

    v.pitch += (v.target - v.pitch) * glCoef;
    if (--v.driftCount <= 0) { v.driftCount = (int) (osRate * 0.3); v.driftTarget = noise() * 0.03f; }
    v.drift += (v.driftTarget - v.drift) * 0.00002f;

    static constexpr float kFeet[5] = { -24.0f, -12.0f, 0.0f, 12.0f, 0.0f };
    const float wheelV = p.modToVcf ? 0.0f : sMod, wheelF = p.modToVcf ? sMod : 0.0f;
    float semis = v.pitch + kFeet[std::clamp (p.feet, 0, 4)] + (p.tune - 0.5f) * 2.0f + sBend * 2.0f
                  + lfo * (p.lfoPitch * p.lfoPitch * 12.0f + wheelV * wheelV * 4.0f) + (p.breathPitch ? sBreath * 1.0f : 0.0f);
    if (p.poly) semis += v.drift + v.offset;
    const double dt = std::min (0.45, 440.0 * std::exp2 ((semis - 69.0f) / 12.0f) / osRate);

    float x = 0.0f;
    if (p.feet == WhiteNoise) x = noise() * 0.8f;
    else
    {
        const double t = v.phase;
        if (p.wave == Triangle)
        {
            x = (float) (t < 0.5 ? 4 * t - 1 : 3 - 4 * t);
            x += (float) (4 * dt) * (blamp (t, dt) - blamp (wrap (t + 0.5), dt));
        }
        else if (p.wave == Sawtooth) x = ((float) (2 * t - 1) - blep (t, dt)) * 0.8f;
        else
        {
            const double w = p.wave == Square ? 0.5 : p.wave == NarrowPulse ? 0.2 : 0.5 + 0.38 * (double) pwm;
            x = t < w ? 1.0f : -1.0f;
            x += blep (t, dt) - blep (wrap (t - w), dt);
            x = (x - (float) (2 * w - 1)) * 0.7f;          // sin componente continua
        }
        v.phase = wrap (t + dt);
    }
    const float oct = v.env * sEg * 7.0f + lfo * (p.lfoVcf * 3.0f + wheelF * 2.0f) + (p.breathVcf ? sBreath * 6.0f : 0.0f);
    const float y = filter (v, x, cutoffHz (sCut) * std::exp2 (oct));

    // VCA: envolvente (EG DEPTH) o, con BREATH > VCA, el soplido directamente
    float amp = p.breathVca ? sBreath * std::min (1.0f, v.gate ? 1.0f : v.env * 4.0f) : v.env * sVcaEg;
    v.vca += (amp - v.vca) * 0.02f;                        // la rampa evita clics
    return y * v.vca;
}

void Engine::effects (float& l, float& r)
{
    const float x0 = l, k = 0.0008f;
    // altavoz interno (fundido para no hacer clic)
    sSpk += ((p.speaker ? 1.0f : 0.0f) - sSpk) * k;
    float s = std::tanh (x0 * 1.6f);
    for (auto& b : spk) s = b.run (s);
    float x = x0 + (s * 0.9f - x0) * sSpk;
    // chorus BBD: una linea, dos lecturas en contrafase
    const int cn = (int) chL.size();
    chL[(size_t) chPos] = std::tanh (x);
    chPhase = wrap (chPhase + 0.55 / rate);
    const float tri = (float) (chPhase < 0.5 ? 4 * chPhase - 1 : 3 - 4 * chPhase);
    auto tap = [] (const std::vector<float>& b, int pos, float d)
    {
        const int n = (int) b.size();
        d = std::clamp (d, 1.0f, (float) n - 3.0f);
        const int i = (int) d;
        const float f = d - (float) i;
        const float a = b[(size_t) ((pos - i + n) % n)], c = b[(size_t) ((pos - i - 1 + n) % n)];
        return a + (c - a) * f;
    };
    const float ms = (float) rate * 0.001f, lp = 1.0f - std::exp (-2 * kPi * 7000.0f / (float) rate);
    chLpL += (tap (chL, chPos, (9.0f + 2.6f * tri) * ms) - chLpL) * lp;
    chLpR += (tap (chL, chPos, (9.0f - 2.6f * tri) * ms) - chLpR) * lp;
    chPos = (chPos + 1) % cn;
    sCh += ((p.chorus ? p.chorusMix : 0.0f) - sCh) * k;
    l = x * (1 - 0.4f * sCh) + chLpL * sCh;
    r = x * (1 - 0.4f * sCh) + chLpR * sCh;
    // eco de cinta: la cinta cambia de velocidad poco a poco, con temblor, perdida de agudos y saturacion
    const int dn = (int) dlL.size();
    sDelay += ((0.06f + 0.74f * p.delayTime) - sDelay) * 0.0002f;
    wowPhase = wrap (wowPhase + 0.7 / rate);
    const float dt = (sDelay + 0.0006f * std::sin (2 * kPi * (float) wowPhase)) * (float) rate;
    const float tl = 1.0f - std::exp (-2 * kPi * 3200.0f / (float) rate);
    dlLpL += (tap (dlL, dlPos, dt) - dlLpL) * tl;
    dlLpR += (tap (dlR, dlPos, dt) - dlLpR) * tl;
    sDl += ((p.delay ? 1.0f : 0.0f) - sDl) * k;
    const float fb = p.delayFeedback * 0.95f;
    dlL[(size_t) dlPos] = std::tanh (l * sDl + dlLpR * fb);
    dlR[(size_t) dlPos] = std::tanh (r * sDl + dlLpL * fb);
    dlPos = (dlPos + 1) % dn;
    l += dlLpL * p.delayMix * sDl;
    r += dlLpR * p.delayMix * sDl;
}

void Engine::render (float* left, float* right, int n)
{
    const auto& h = halfband();
    const double lfoInc = lfoHz (p.lfoSpeed) / osRate, pwmInc = lfoHz (p.pwmSpeed) / osRate; const bool own = p.pwmSpeed >= 0 && std::abs (p.pwmSpeed - p.lfoSpeed) > 0.002f;
    for (int i = 0; i < n; ++i)
    {
        for (int o = 0; o < 2; ++o)
        {
            sCut += (p.cutoff - sCut) * smooth;  sReso += (p.reso - sReso) * smooth;  sEg += (p.vcfEg - sEg) * smooth;
            sVcaEg += (p.vcaEg - sVcaEg) * smooth;
            sBreath += (breath - sBreath) * smooth;  sBend += (bend - sBend) * smooth;  sMod += (mod - sMod) * smooth;
            lfoPhase = wrap (lfoPhase + lfoInc);
            lfo = std::sin (2 * kPi * (float) lfoPhase); if (own) { pwmPhase = wrap (pwmPhase + pwmInc); pwm = std::sin (2 * kPi * (float) pwmPhase); } else { pwmPhase = lfoPhase; pwm = lfo; }
            float x = 0;
            if (p.poly) for (auto& v : voices) x += voiceSample (v) * 0.6f;
            else { x = voiceSample (voices[0]); for (int v = 1; v < kPoly; ++v) if (voices[(size_t) v].stage) x += voiceSample (voices[(size_t) v]) * 0.6f; }
            fir[(size_t) firPos] = x;
            firPos = (firPos + 1) & 31;
        }
        float y = 0;
        for (int k = 0; k < 31; ++k) y += h[(size_t) k] * fir[(size_t) ((firPos - 1 - k) & 31)];
        // acoplo por condensador
        const float hp = y - dcX + 0.9985f * dcY;
        dcX = y; dcY = hp;
        float l = hp, r = hp;
        effects (l, r);
        sVol += (p.volume - sVol) * 0.002f;
        const float g = sVol * sVol * 0.9f;
        left[i] = l * g;
        right[i] = r * g;
    }
}
} // namespace xs01
