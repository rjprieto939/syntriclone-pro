#include "VSDSP.h"

namespace vs
{
using namespace juce;

namespace
{
    constexpr double pi = MathConstants<double>::pi;
    inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
    inline float gainToDb (double g) { return (float) (20.0 * std::log10 (std::max (1.0e-9, g))); }
}

// ============================================================================ biquads (RBJ)
void Biquad::lowpass (double sr, double f, double q)
{
    const double w = 2 * pi * jlimit (5.0, sr * 0.49, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
    setNorm ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
}
void Biquad::highpass (double sr, double f, double q)
{
    const double w = 2 * pi * jlimit (5.0, sr * 0.49, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
    setNorm ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}
void Biquad::bandpass (double sr, double f, double q)
{
    const double w = 2 * pi * jlimit (5.0, sr * 0.49, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
    setNorm (al, 0, -al, 1 + al, -2 * c, 1 - al);
}
void Biquad::allpass (double sr, double f, double q)
{
    const double w = 2 * pi * jlimit (5.0, sr * 0.49, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
    setNorm (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al);
}
void Biquad::peak (double sr, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2 * pi * jlimit (5.0, sr * 0.49, f) / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
    setNorm (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}
void Biquad::lowShelf (double sr, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2 * pi * jlimit (5.0, sr * 0.49, f) / sr, c = std::cos (w), s = std::sin (w), al = s / (2 * q), r = 2 * std::sqrt (A) * al;
    setNorm (A * ((A + 1) - (A - 1) * c + r), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r),
             (A + 1) + (A - 1) * c + r, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r);
}
void Biquad::highShelf (double sr, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2 * pi * jlimit (5.0, sr * 0.49, f) / sr, c = std::cos (w), s = std::sin (w), al = s / (2 * q), r = 2 * std::sqrt (A) * al;
    setNorm (A * ((A + 1) + (A - 1) * c + r), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - r),
             (A + 1) - (A - 1) * c + r, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - r);
}

// ============================================================================ puerta / expansor
void Gate::prepare (double s)
{
    sr = s; det = 0; g = 1; open = false; hold = 0;
    detC = std::exp (-1.0 / (0.005 * sr));
    holdLen = (int) (0.05 * sr);
}

void Gate::set (float t, float r, float h, float att, float rel)
{
    th = t; range = r; hyst = h;
    attC = std::exp (-1.0 / (std::max (0.05f, att) * 0.001 * sr));
    relC = std::exp (-1.0 / (std::max (5.0f, rel) * 0.001 * sr));
}

void Gate::process (float* L, float* R, int n)
{
    const double floorG = dbToGain (-range);
    double maxGr = 0;
    for (int i = 0; i < n; ++i)
    {
        const double x = std::max (std::abs (L[i]), std::abs (R[i]));
        det = x * x + detC * (det - x * x);
        const float db = gainToDb (std::sqrt (det));
        // histeresis: abre por encima del umbral y cierra por debajo de (umbral - histeresis)
        if (db > th) { open = true; hold = holdLen; }
        else if (db < th - hyst) { if (hold > 0) --hold; else open = false; }
        const double target = open ? 1.0 : floorG;
        g = target + (target > g ? attC : relC) * (g - target);
        L[i] = (float) (L[i] * g); R[i] = (float) (R[i] * g);
        maxGr = std::max (maxGr, (double) -gainToDb (g));
    }
    gr = (float) maxGr;
}

// ============================================================================ paso alto
void HighPass::set (float hz, bool st)
{
    steep = st;
    if (std::abs (hz - lastHz) < 0.01f && st == lastSteep) return;
    lastHz = hz; lastSteep = st;
    if (st)
    {
        // Butterworth de 4 polos: Q 0.5412 y 1.3066
        f[0].highpass (sr, hz, 0.5412); f[1].highpass (sr, hz, 0.5412);
        f[2].highpass (sr, hz, 1.3066); f[3].highpass (sr, hz, 1.3066);
    }
    else { f[0].highpass (sr, hz, 0.7071); f[1].highpass (sr, hz, 0.7071); }
}

void HighPass::process (float* L, float* R, int n)
{
    for (int i = 0; i < n; ++i)
    {
        double l = f[0].process (L[i]), r = f[1].process (R[i]);
        if (steep) { l = f[2].process (l); r = f[3].process (r); }
        L[i] = (float) l; R[i] = (float) r;
    }
}

// ============================================================================ preamplificador
void Preamp::prepare (double s, int maxBlock)
{
    sr = s;
    os2 = std::make_unique<dsp::Oversampling<float>> (2, 1, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os4 = std::make_unique<dsp::Oversampling<float>> (2, 2, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os2->initProcessing ((size_t) maxBlock);
    os4->initProcessing ((size_t) maxBlock);
    tmp.setSize (2, maxBlock);
    lastType = -1;
    reset();
}

void Preamp::reset()
{
    if (os2) os2->reset();
    if (os4) os4->reset();
    for (auto* a : { &pre, &post, &post2 }) for (auto& b : *a) b.reset();
    dcx[0] = dcx[1] = dcy[0] = dcy[1] = 0;
}

int Preamp::latency() const { return 0; }

void Preamp::set (int t, float d, float o, int f)
{
    drive = d; out = o; factor = f;
    if (t != lastType)
    {
        type = t; lastType = t;
        for (int c = 0; c < 2; ++c)
        {
            if (type == british)       // cuerpo en medios-graves, transformador que redondea los agudos
            { pre[c].lowShelf (sr, 160, 0.7, 1.5); post[c].peak (sr, 1600, 0.8, 0.8); post2[c].lowpass (sr, 18000, 0.6); }
            else if (type == american) // limpio y con pegada: presencia
            { pre[c].highpass (sr, 30, 0.7); post[c].peak (sr, 3000, 0.9, 1.2); post2[c].peak (sr, 120, 1.0, 0.8); }
            else                       // valvula: brillo sedoso
            { pre[c].peak (sr, 250, 0.8, 0.5); post[c].highShelf (sr, 9000, 0.6, 1.5); post2[c].lowpass (sr, 20000, 0.7); }
        }
    }
}

void Preamp::process (float* L, float* R, int n)
{
    const float g = dbToGain (drive * 3.0f);              // 0..30 dB de ganancia de entrada
    const float comp = 1.0f / std::sqrt (g);                // compensacion aproximada de nivel
    const float outG = dbToGain (out);
    for (int i = 0; i < n; ++i) { L[i] = (float) pre[0].process (L[i]) * g; R[i] = (float) pre[1].process (R[i]) * g; }
    float* ch[2] = { L, R };
    dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
    auto& os = factor >= 4 ? *os4 : *os2;
    auto up = os.processSamplesUp (blk);
    const int m = (int) up.getNumSamples();
    for (int c = 0; c < 2; ++c)
    {
        float* x = up.getChannelPointer ((size_t) c);
        for (int i = 0; i < m; ++i)
        {
            float v = x[i];
            if (type == british)
            {
                // transformador + clase A: asimetria suave (pares e impares)
                const float a = v + 0.12f * v * v;
                v = std::tanh (a * 0.9f) / 0.9f;
            }
            else if (type == american)
            {
                // op-amp discreto: rodilla mas dura, armonicos impares
                v = v / std::pow (1.0f + std::pow (std::abs (v), 2.5f), 1.0f / 2.5f);
            }
            else
            {
                // triodo: curva asimetrica con polarizacion (armonicos pares)
                const float b = v + 0.25f;
                v = (b > 0 ? 1.0f - std::exp (-b * 1.2f) : -(1.0f - std::exp (b * 1.6f)) * 0.8f) - (1.0f - std::exp (-0.25f * 1.2f));
            }
            x[i] = v;
        }
    }
    os.processSamplesDown (blk);
    for (int c = 0; c < 2; ++c)
    {
        float* x = ch[c];
        for (int i = 0; i < n; ++i)
        {
            float v = (float) post2[c].process (post[c].process (x[i])) * comp * outG;
            const float y = v - dcx[c] + 0.9995f * dcy[c]; dcx[c] = v; dcy[c] = y;   // quita la continua de la asimetria
            x[i] = y;
        }
    }
}

// ============================================================================ de-esser
void DeEsser::set (float hz, float t, float r, bool l)
{
    th = t; range = r; listen = l;
    if (std::abs (hz - lastF) > 1.0f)
    {
        lastF = hz;
        bp[0].bandpass (sr, hz, 1.4); bp[1].bandpass (sr, hz, 1.4);
        sc.highpass (sr, hz * 0.7, 0.7);
    }
}

void DeEsser::process (float* L, float* R, int n)
{
    float maxGr = 0;
    for (int i = 0; i < n; ++i)
    {
        const double bl = bp[0].process (L[i]), br = bp[1].process (R[i]);
        const double s = sc.process ((L[i] + R[i]) * 0.5);
        const double e = env.process (std::abs (s));
        const float over = gainToDb (e) - th;
        const float red = over > 0 ? std::min (range, over * 0.75f) : 0.0f;   // ~4:1 sobre el umbral
        const double g = dbToGain (-red);
        maxGr = std::max (maxGr, red);
        if (listen) { L[i] = (float) bl; R[i] = (float) br; continue; }
        // EQ dinamica: resta la banda de sibilancia en la medida de la reduccion
        L[i] = (float) (L[i] - bl * (1.0 - g)); R[i] = (float) (R[i] - br * (1.0 - g));
    }
    gr = maxGr;
}

// ============================================================================ compresor FET (rapido, para picos)
void FetComp::set (float inputDb, float outputDb, float attMs, float relMs, int ri)
{
    inG = dbToGain (inputDb); outG = dbToGain (outputDb);
    att = std::exp (-1.0 / (std::max (0.01f, attMs) * 0.001 * sr));
    rel = std::exp (-1.0 / (std::max (20.0f, relMs) * 0.001 * sr));
    static const float ratios[5] = { 4, 8, 12, 20, 20 };
    ratio = ratios[jlimit (0, 4, ri)];
    allButtons = ri == 4;
}

void FetComp::process (float* L, float* R, int n)
{
    const float thDb = -18.0f;   // umbral fijo: la perilla INPUT empuja la senal contra el
    float maxGr = 0;
    for (int i = 0; i < n; ++i)
    {
        const float l = L[i] * inG, r = R[i] * inG;
        const double x = std::max (std::abs (l), std::abs (r));
        env = x + (x > env ? att : rel) * (env - x);
        const float over = gainToDb (env) - thDb;
        float red = 0;
        if (allButtons) red = over > -6 ? (over + 6) * 0.9f + (over > 0 ? over * 0.2f : 0) : 0;   // "todos los botones": rodilla rara y agresiva
        else if (over > -2) { const float o = over + 2; red = over > 2 ? over * (1 - 1 / ratio) : o * o / 8 * (1 - 1 / ratio); }
        maxGr = std::max (maxGr, red);
        const float g = dbToGain (-red) * outG;
        // la etapa FET colorea un poco
        L[i] = std::tanh (l * g * 0.95f) / 0.95f; R[i] = std::tanh (r * g * 0.95f) / 0.95f;
    }
    gr = maxGr;
}

// ============================================================================ compresor optico (lento, nivelador)
void OptoComp::set (float peakRed, float gainDb, bool limit)
{
    th = -peakRed * 0.4f;          // 0..100 -> 0..-40 dB
    gain = dbToGain (gainDb);
    ratio = limit ? 12.0f : 3.0f;
}

void OptoComp::process (float* L, float* R, int n)
{
    // celda optica: ataque ~10 ms; liberacion en dos etapas (rapida ~60 ms y lenta 0.5-5 s segun el tiempo comprimido)
    const double att = std::exp (-1.0 / (0.010 * sr));
    const double fastRel = std::exp (-1.0 / (0.060 * sr));
    float maxGr = 0;
    for (int i = 0; i < n; ++i)
    {
        const double x = std::sqrt (0.5 * (L[i] * L[i] + R[i] * R[i])) * 1.414;
        const float over = gainToDb (x) - th;
        const double target = over > 0 ? over * (1.0 - 1.0 / ratio) : 0.0;
        held = target > 0.5 ? std::min (1.0, held + 1.0 / (2.0 * sr)) : std::max (0.0, held - 1.0 / (4.0 * sr));
        const double slowRel = std::exp (-1.0 / ((0.5 + 4.5 * held) * sr));
        if (target > e1) e1 = target + att * (e1 - target); else e1 = target + fastRel * (e1 - target);
        if (target > e2) e2 = target + att * (e2 - target); else e2 = target + slowRel * (e2 - target);
        const double red = 0.5 * e1 + 0.5 * e2;
        maxGr = std::max (maxGr, (float) red);
        const float g = dbToGain ((float) -red) * gain;
        L[i] *= g; R[i] *= g;
    }
    gr = maxGr;
}

// ============================================================================ EQ vocal
void VocalEq::set (const std::array<Band, 5>& b, float airDb, float airHz)
{
    bool ch = std::abs (airDb - air) > 1e-4f || std::abs (airHz - airF) > 0.5f;
    for (int i = 0; i < 5; ++i) ch = ch || std::abs (b[(size_t) i].f - cur[(size_t) i].f) > 0.5f || std::abs (b[(size_t) i].g - cur[(size_t) i].g) > 1e-4f || std::abs (b[(size_t) i].q - cur[(size_t) i].q) > 1e-4f;
    if (! ch && ! dirty) return;
    cur = b; air = airDb; airF = airHz; dirty = false;
    for (int c = 0; c < 2; ++c)
    {
        bq[(size_t) (0 * 2 + c)].lowShelf (sr, cur[0].f, cur[0].q, cur[0].g);
        for (int k = 1; k < 4; ++k) bq[(size_t) (k * 2 + c)].peak (sr, cur[(size_t) k].f, cur[(size_t) k].q, cur[(size_t) k].g);
        bq[(size_t) (4 * 2 + c)].highShelf (sr, cur[4].f, cur[4].q, cur[4].g);
        bq[(size_t) (5 * 2 + c)].highShelf (sr, airF, 0.5, air);   // estante de aire suave (Q baja)
    }
}

void VocalEq::process (float* L, float* R, int n)
{
    for (int i = 0; i < n; ++i)
    {
        double l = L[i], r = R[i];
        for (int k = 0; k < 6; ++k) { l = bq[(size_t) (k * 2)].process (l); r = bq[(size_t) (k * 2 + 1)].process (r); }
        L[i] = (float) l; R[i] = (float) r;
    }
}

// ============================================================================ EQ de igualacion
void MatchEq::setGains (const std::array<float, bands>& dB, float amount, int ver)
{
    if (ver == version && std::abs (amount - lastAmount) < 1e-4f) return;
    version = ver; lastAmount = amount;
    active = false;
    for (int i = 0; i < bands; ++i)
    {
        const double g = jlimit (-12.0, 12.0, (double) dB[(size_t) i] * amount);
        if (std::abs (g) > 0.05) active = true;
        const double f = centre (i);
        if (f > sr * 0.45) { bq[(size_t) (i * 2)].setNorm (1, 0, 0, 1, 0, 0); bq[(size_t) (i * 2 + 1)].setNorm (1, 0, 0, 1, 0, 0); continue; }
        bq[(size_t) (i * 2)].peak (sr, f, 4.32, g);
        bq[(size_t) (i * 2 + 1)].peak (sr, f, 4.32, g);
    }
}

void MatchEq::process (float* L, float* R, int n)
{
    if (! active) return;
    for (int i = 0; i < n; ++i)
    {
        double l = L[i], r = R[i];
        for (int k = 0; k < bands; ++k) { l = bq[(size_t) (k * 2)].process (l); r = bq[(size_t) (k * 2 + 1)].process (r); }
        L[i] = (float) l; R[i] = (float) r;
    }
}

// ============================================================================ doblador / ensanchador
void Doubler::prepare (double s) { sr = s; d1.prepare ((int) (0.08 * sr)); d2.prepare ((int) (0.08 * sr)); }

void Doubler::process (float* L, float* R, int n)
{
    // dos copias con retardo modulado (desafinacion de pocas centesimas) en la senal lateral:
    // L = M + S, R = M - S  ->  al sumar en mono el lateral se cancela (100% compatible con mono)
    const double rate1 = 0.21, rate2 = 0.33;
    // excursion del retardo que produce ~'detune' centesimas de desviacion de tono
    const double dep1 = std::min (0.02 * sr, detune / 1731.0 * sr / (2 * pi * rate1));
    const double dep2 = std::min (0.02 * sr, detune / 1731.0 * sr / (2 * pi * rate2));
    for (int i = 0; i < n; ++i)
    {
        const float m = 0.5f * (L[i] + R[i]);
        d1.push (m); d2.push (m);
        ph1 += rate1 / sr; if (ph1 >= 1) ph1 -= 1;
        ph2 += rate2 / sr; if (ph2 >= 1) ph2 -= 1;
        const float a = d1.read (0.013 * sr + dep1 * (1 + std::sin (2 * pi * ph1)));
        const float b = d2.read (0.021 * sr + dep2 * (1 + std::sin (2 * pi * ph2)));
        const float side = (a - b) * 0.5f * width * mix * 1.6f;
        L[i] += side; R[i] -= side;
    }
}

// ============================================================================ eco / delay
void EchoDelay::prepare (double s)
{
    sr = s; dl.prepare ((int) (4.2 * sr)); dr.prepare ((int) (4.2 * sr));
    duckEnv.set (sr, 5, 250);
    lc = hc = -1;
    for (auto& f : filt) f.reset();
}

void EchoDelay::set (double t, float f, bool p, float lowCut, float highCut, float d, float m, float tp)
{
    time = jlimit (0.01, 4.0, t); fb = f; ping = p; duck = d; mix = m; tape = tp;
    if (std::abs (lowCut - lc) > 0.5f || std::abs (highCut - hc) > 1.0f)
    {
        lc = lowCut; hc = highCut;
        filt[0].highpass (sr, lc, 0.7); filt[1].highpass (sr, lc, 0.7);
        filt[2].lowpass (sr, hc, 0.7); filt[3].lowpass (sr, hc, 0.7);
    }
}

void EchoDelay::process (const float* in, float* L, float* R, int n)
{
    for (int i = 0; i < n; ++i)
    {
        timeS += (time - timeS) * 0.0005;                    // cambios de tiempo suaves (efecto cinta)
        wow += 0.6 / sr; if (wow >= 1) wow -= 1;
        const double d = timeS * sr * (1.0 + tape * 0.002 * std::sin (2 * pi * wow));
        float el = dl.read (d), er = dr.read (d);
        // filtro de cinta y saturacion dentro de la realimentacion
        float fl = (float) filt[2].process (filt[0].process (el)), fr = (float) filt[3].process (filt[1].process (er));
        if (tape > 0.001f) { const float k = 1.0f + tape * 2.0f; fl = std::tanh (fl * k) / k; fr = std::tanh (fr * k) / k; }
        const float x = in[i];
        if (ping) { dl.push (x + fr * fb); dr.push (fl * fb); }
        else { dl.push (x + fl * fb); dr.push (x + fr * fb); }
        // ducking: el eco baja mientras la voz suena
        const double e = duckEnv.process (std::abs (x));
        const float dg = (float) (1.0 - duck * jlimit (0.0, 1.0, e * 8.0));
        L[i] += fl * mix * dg; R[i] += fr * mix * dg;
    }
}

// ============================================================================ reverb (FDN de 8 lineas)
void Reverb::prepare (double s)
{
    sr = s;
    for (auto& l : lines) l.prepare ((int) (0.25 * sr));
    for (auto& d : diff) d.prepare ((int) (0.03 * sr));
    for (auto& a : springAp) a.prepare (64);
    preDly.prepare ((int) (0.25 * sr));
    duckEnv.set (sr, 5, 300);
    type = -1;
    reset();
}

void Reverb::reset()
{
    for (auto& l : lines) l.reset();
    for (auto& d : diff) d.reset();
    for (auto& a : springAp) a.reset();
    preDly.reset();
    lp.fill (0);
}

void Reverb::configure()
{
    // longitudes (ms) por tipo: placa densa, sala grande, cuarto corto, camara media, muelle
    static const double base[5][N] = {
        { 23.1, 27.7, 31.9, 36.7, 41.3, 45.1, 49.7, 53.3 },
        { 47.3, 56.9, 63.1, 71.3, 79.7, 87.1, 95.9, 103.3 },
        { 11.3, 13.7, 15.1, 17.9, 19.3, 21.7, 23.9, 26.1 },
        { 29.3, 33.1, 37.9, 42.7, 46.1, 51.3, 55.7, 61.1 },
        { 31.1, 34.7, 39.3, 43.9, 47.3, 52.1, 57.7, 61.9 } };
    static const double dl[5][6] = {
        { 4.7, 3.6, 12.7, 9.3, 2.1, 1.3 }, { 6.1, 4.3, 14.9, 11.3, 3.1, 2.3 }, { 2.3, 1.7, 5.9, 4.1, 1.1, 0.7 },
        { 4.1, 3.1, 9.7, 7.3, 2.3, 1.5 }, { 3.3, 2.7, 7.1, 5.3, 1.9, 1.1 } };
    const int t = jlimit (0, 4, type);
    for (int i = 0; i < N; ++i) len[(size_t) i] = base[t][i] * 0.001 * sr;
    for (int i = 0; i < 6; ++i) diffLen[(size_t) i] = dl[t][i] * 0.001 * sr;
    diffG = t == plate ? 0.72f : t == room ? 0.55f : 0.62f;
    bandLo.highpass (sr, t == spring ? 180.0 : 60.0, 0.7);
    bandHi.lowpass (sr, t == spring ? 4500.0 : t == plate ? 14000.0 : 11000.0, 0.7);
}

void Reverb::set (int t, float preMs, float dec, float dmp, float dk, float m)
{
    pre = preMs; decay = dec; damp = dmp; duck = dk; mix = m;
    if (t != type) { type = t; configure(); }
    for (int i = 0; i < N; ++i) gain[(size_t) i] = std::pow (10.0, -3.0 * len[(size_t) i] / (std::max (0.1f, decay) * sr));
}

void Reverb::process (const float* in, float* L, float* R, int n)
{
    const double preS = jlimit (1.0, 0.24 * sr, pre * 0.001 * sr);
    const float dampC = 0.05f + damp * 0.7f;
    const bool isSpring = type == spring;
    for (int i = 0; i < n; ++i)
    {
        preDly.push (in[i]);
        double x = bandHi.process (bandLo.process (preDly.read (preS)));
        // difusores en serie (allpass de Schroeder)
        for (int k = 0; k < 6; ++k)
        {
            const double d = diff[(size_t) k].read (diffLen[(size_t) k]);
            const double v = x + diffG * d;
            diff[(size_t) k].push ((float) v);
            x = d - diffG * v;
        }
        // muelle: cadena dispersiva (el "chirrido" metalico)
        if (isSpring)
            for (auto& a : springAp)
            {
                const double d = a.read (3.0);
                const double v = x + 0.65 * d;
                a.push ((float) v);
                x = d - 0.65 * v;
            }
        // FDN con matriz de Hadamard y amortiguacion por linea
        modPh += 0.7 / sr; if (modPh >= 1) modPh -= 1;
        std::array<double, N> o;
        for (int k = 0; k < N; ++k)
        {
            const double mod = (k & 1 ? 1 : -1) * std::sin (2 * pi * (modPh + k * 0.125)) * 0.0004 * sr;
            double v = lines[(size_t) k].read (len[(size_t) k] + mod);
            lp[(size_t) k] += dampC * ((float) v - lp[(size_t) k]);
            o[(size_t) k] = (v + (lp[(size_t) k] - v) * damp) * gain[(size_t) k];
        }
        // Hadamard 8x8 rapido
        for (int h = 1; h < N; h <<= 1)
            for (int a = 0; a < N; a += h * 2)
                for (int b = a; b < a + h; ++b) { const double u = o[(size_t) b], w = o[(size_t) (b + h)]; o[(size_t) b] = u + w; o[(size_t) (b + h)] = u - w; }
        const double norm = 1.0 / std::sqrt ((double) N);
        for (int k = 0; k < N; ++k) lines[(size_t) k].push ((float) (o[(size_t) k] * norm + x * (k < 4 ? 0.5 : -0.5)));
        double l = 0, r = 0;
        for (int k = 0; k < N; ++k) { const double v = o[(size_t) k] * norm; if (k & 1) r += v; else l += v; }
        const double e = duckEnv.process (std::abs (in[i]));
        const float dg = (float) (1.0 - duck * jlimit (0.0, 1.0, e * 8.0));
        L[i] += (float) (l * 0.35) * mix * dg; R[i] += (float) (r * 0.35) * mix * dg;
    }
}
}
