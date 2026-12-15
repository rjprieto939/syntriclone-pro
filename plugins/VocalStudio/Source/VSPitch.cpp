#include "VSPitch.h"

namespace vs
{
using namespace juce;

namespace
{
    // escalas (semitonos desde la tonica)
    const std::vector<std::vector<int>>& scales()
    {
        static const std::vector<std::vector<int>> s {
            { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },   // cromatica
            { 0, 2, 4, 5, 7, 9, 11 },                   // mayor
            { 0, 2, 3, 5, 7, 8, 10 },                   // menor natural
            { 0, 2, 3, 5, 7, 8, 11 },                   // menor armonica
            { 0, 2, 3, 5, 7, 9, 10 },                   // dorica
            { 0, 2, 4, 7, 9 },                          // pentatonica mayor
            { 0, 3, 5, 7, 10 },                         // pentatonica menor
        };
        return s;
    }
}

StringArray PitchCorrector::scaleNames()
{
    return { "Cromatica", "Mayor", "Menor natural", "Menor armonica", "Dorica", "Pentatonica mayor", "Pentatonica menor" };
}

void PitchCorrector::prepare (double s)
{
    sr = s;
    latency = (int) std::round (0.020 * sr);
    reset();
}

void PitchCorrector::reset()
{
    in.fill (0); acc.fill (0);
    n = 0; nextMark = 0; lastEpoch = 0; T0 = 0.01 * sr;
    shiftSemis = shiftTarget = shiftNow = 0; hopCount = 0; sameNoteHops = 0; currentTarget = -1; isVoiced = false;
    detectedHz = 0; voiced = false; correctionCents = 0;
}

float PitchCorrector::chooseTarget (float midi)
{
    const auto& sc = scales()[(size_t) jlimit (0, (int) scales().size() - 1, st.scale)];
    float best = midi; float bestD = 99;
    const int base = (int) std::floor (midi) - 2;
    for (int m = base; m <= base + 4; ++m)
    {
        const int pc = ((m - st.key) % 12 + 12) % 12;
        if (std::find (sc.begin(), sc.end(), pc) == sc.end()) continue;
        const float d = std::abs ((float) m - midi);
        if (d < bestD) { bestD = d; best = (float) m; }
    }
    // histeresis: no salta a la nota vecina hasta pasar claramente la frontera
    if (currentTarget >= 0 && best != currentTarget && std::abs (midi - currentTarget) < std::abs (midi - best) + 0.15f)
        return currentTarget;
    return best;
}

void PitchCorrector::analyse()
{
    // ventana de 2048 muestras diezmada x2 (promedio de pares = paso bajo suave) -> 1024 a sr/2
    const double dsr = sr / 2.0;
    const int W = 1024;
    double energy = 0;
    for (int i = 0; i < W; ++i)
    {
        const juce::int64 p = n - 2 * W + 2 * i;
        const float v = 0.5f * (in[(size_t) (p & ringMask)] + in[(size_t) ((p + 1) & ringMask)]);
        dec[(size_t) i] = v; energy += v * v;
    }
    const float rms = (float) std::sqrt (energy / W);
    const int tauMin = jmax (2, (int) (dsr / st.maxHz)), tauMax = jmin (W / 2 - 1, (int) (dsr / st.minHz));
    const int half = W / 2;
    // diferencia normalizada acumulada (YIN)
    yinBuf[0] = 1.0f;
    double running = 0;
    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double d = 0;
        for (int i = 0; i < half; ++i) { const float df = dec[(size_t) i] - dec[(size_t) (i + tau)]; d += df * df; }
        running += d;
        yinBuf[(size_t) tau] = (float) (running > 0 ? d * tau / running : 1.0);
    }
    int best = -1;
    for (int tau = tauMin; tau <= tauMax; ++tau)
        if (yinBuf[(size_t) tau] < 0.15f)
        {
            while (tau + 1 <= tauMax && yinBuf[(size_t) (tau + 1)] < yinBuf[(size_t) tau]) ++tau;
            best = tau; break;
        }
    const bool ok = best > 0 && rms > 0.003f;
    if (! ok) { isVoiced = false; voiced = false; return; }
    // interpolacion parabolica
    double t = best;
    if (best > 1 && best < tauMax)
    {
        const double a = yinBuf[(size_t) (best - 1)], b = yinBuf[(size_t) best], c = yinBuf[(size_t) (best + 1)];
        const double den = a - 2 * b + c;
        if (std::abs (den) > 1e-9) t = best + 0.5 * (a - c) / den;
    }
    const double hz = dsr / t;
    isVoiced = true; voiced = true;
    T0 = sr / hz;
    detectedHz = (float) hz;
    const float midi = (float) (69.0 + 12.0 * std::log2 (hz / 440.0));
    detectedMidi = midi;
    const float target = chooseTarget (midi);
    if (target == currentTarget) ++sameNoteHops; else sameNoteHops = 0;
    currentTarget = target;
    targetMidi = target;
    shiftTarget = (target - midi) * st.amount;
}

void PitchCorrector::placeGrains()
{
    // coloca granos mientras la marca de sintesis este dentro de lo que ya se puede leer
    const double now = (double) n;
    const double outTime = now - latency;   // instante que sale ahora
    int guard = 0;
    while (nextMark < outTime + latency * 0.5 && guard++ < 64)
    {
        const double ratio = std::pow (2.0, shiftNow / 12.0);
        const double f = std::pow (2.0, st.formantSemis / 12.0);
        double Ta = isVoiced ? T0 : 0.01 * sr;          // periodo de analisis
        Ta = jlimit (sr / 1200.0, sr / 60.0, Ta);
        const double Ts = isVoiced ? Ta / ratio : Ta;   // periodo de sintesis
        // marca de analisis: la secuencia de periodos mas cercana a la marca de sintesis
        double a = lastEpoch;
        if (nextMark - lastEpoch > Ta * 0.5)
        {
            const double k = std::round ((nextMark - lastEpoch) / Ta);
            a = lastEpoch + k * Ta;
        }
        if (std::abs (a - nextMark) > 2 * Ta) a = nextMark;   // tras un silencio o un salto grande
        const double span = Ta * std::max (1.0, f);           // muestras de entrada que lee el grano
        a = std::min (a, now - span - 2);                      // nunca leer el futuro
        lastEpoch = a;
        // grano de Hann de 2*Ta (en tiempo de salida), normalizado por el solape Ts/Ta
        const int half = (int) Ta;
        const float norm = (float) (Ts / Ta);
        for (int d = -half; d <= half; ++d)
        {
            const double w = 0.5 + 0.5 * std::cos (MathConstants<double>::pi * d / (half + 1));
            const double src = a + d * f;
            const juce::int64 i0 = (juce::int64) std::floor (src);
            const float fr = (float) (src - i0);
            const float s = in[(size_t) (i0 & ringMask)] * (1 - fr) + in[(size_t) ((i0 + 1) & ringMask)] * fr;
            const juce::int64 o = (juce::int64) std::llround (nextMark) + d;
            acc[(size_t) (o & ringMask)] += (float) (s * w) * norm;
        }
        nextMark += Ts;
    }
}

void PitchCorrector::process (float* x, int count)
{
    const double hopSec = 256.0 / sr;
    for (int i = 0; i < count; ++i)
    {
        in[(size_t) (n & ringMask)] = x[i];
        ++n;
        if (++hopCount >= 256)
        {
            hopCount = 0;
            if (n > 4096) analyse();
            // Retune Speed (y Humanize: las notas sostenidas se corrigen mas despacio)
            double tau = st.speedMs * 0.001;
            if (sameNoteHops > (int) (0.15 / hopSec)) tau += st.humanize * 0.004;   // hasta +0.4 s
            const double c = tau <= 0.0005 ? 1.0 : 1.0 - std::exp (-hopSec / tau);
            if (! isVoiced) shiftTarget *= 0.5;
            shiftSemis += (shiftTarget - shiftSemis) * c;
            correctionCents = (float) (shiftSemis * 100.0);
        }
        shiftNow += (shiftSemis - shiftNow) * 0.01;
        if (st.enabled) placeGrains();
        const juce::int64 o = n - 1 - latency;
        float y;
        if (st.enabled) { y = acc[(size_t) (o & ringMask)]; acc[(size_t) (o & ringMask)] = 0; }
        else y = in[(size_t) (o & ringMask)];
        x[i] = y;
    }
}
}
