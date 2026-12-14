#pragma once
#include <vector>
#include <cmath>
#include <algorithm>

/** Deteccion de tono (algoritmo YIN, de Cheveigne y Kawahara) para el afinador.
    Devuelve 0 si no hay un tono claro (silencio, ruido o acorde). */
namespace syntri
{
    struct PitchResult { double hz = 0; double clarity = 0; double level = 0; };

    inline PitchResult detectPitch (const float* x, int n, double sr, double minHz = 27.0, double maxHz = 1600.0, double threshold = 0.15)
    {
        PitchResult r;
        double e = 0;
        for (int i = 0; i < n; ++i) e += (double) x[i] * x[i];
        r.level = std::sqrt (e / std::max (1, n));
        if (r.level < 1.0e-4) return r;
        const int maxLag = std::min (n / 2, (int) (sr / minHz) + 2);
        const int minLag = std::max (2, (int) (sr / maxHz));
        const int W = n - maxLag;
        if (W < 64 || maxLag <= minLag) return r;
        std::vector<double> d ((size_t) maxLag + 1, 0.0), cm ((size_t) maxLag + 1, 1.0);
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            double s = 0;
            for (int i = 0; i < W; ++i) { const double df = (double) x[i] - x[i + tau]; s += df * df; }
            d[(size_t) tau] = s;
        }
        double run = 0;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            run += d[(size_t) tau];
            cm[(size_t) tau] = run > 0 ? d[(size_t) tau] * tau / run : 1.0;
        }
        int best = -1;
        for (int tau = minLag; tau < maxLag; ++tau)
            if (cm[(size_t) tau] < threshold)
            {
                while (tau + 1 < maxLag && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        if (best < 0)
        {
            // sin cruce del umbral: el minimo global, si es razonable
            best = minLag;
            for (int tau = minLag; tau < maxLag; ++tau) if (cm[(size_t) tau] < cm[(size_t) best]) best = tau;
            if (cm[(size_t) best] > 0.35) return r;
        }
        // interpolacion parabolica del minimo
        double t = best;
        if (best > 1 && best < maxLag)
        {
            const double a = cm[(size_t) best - 1], b = cm[(size_t) best], c = cm[(size_t) best + 1];
            const double den = a - 2 * b + c;
            if (std::abs (den) > 1e-12) t = best + 0.5 * (a - c) / den;
        }
        r.hz = sr / t;
        r.clarity = 1.0 - std::min (1.0, cm[(size_t) best]);
        return r;
    }

    /** Nota mas cercana: numero MIDI y desviacion en cents, con La4 = refA (Hz). */
    inline void nearestNote (double hz, double refA, int& midi, double& cents)
    {
        const double m = 69.0 + 12.0 * std::log2 (hz / refA);
        midi = (int) std::lround (m);
        cents = (m - midi) * 100.0;
    }
}
