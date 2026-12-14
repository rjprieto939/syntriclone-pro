#include "seq/MixAssistant.h"

namespace syntri::seq
{
using namespace juce;

MixAnalysis analyseStem (const AudioBuffer<float>& stem, double sr)
{
    MixAnalysis a;
    const int n = stem.getNumSamples();
    if (n < 1024) return a;
    const int chs = stem.getNumChannels();
    // RMS con puerta: solo los bloques de 50 ms que suenan (> -60 dBFS)
    const int blk = jmax (256, (int) (sr * 0.05));
    double sum = 0; int used = 0; float peak = 0;
    for (int p = 0; p + blk <= n; p += blk)
    {
        double s = 0;
        for (int c = 0; c < chs; ++c)
        {
            const float* x = stem.getReadPointer (c) + p;
            for (int i = 0; i < blk; ++i) { s += (double) x[i] * x[i]; peak = jmax (peak, std::abs (x[i])); }
        }
        s /= (double) blk * chs;
        if (s > 1.0e-6) { sum += s; ++used; }
    }
    if (used == 0 || peak < 1.0e-4f) return a;
    a.silent = false;
    a.rmsDb = 10.0 * std::log10 (sum / used);
    a.peakDb = Decibels::gainToDecibels ((double) peak);
    a.crestDb = a.peakDb - a.rmsDb;
    // espectro medio (FFT de 4096 con ventana de Hann sobre los tramos que suenan)
    constexpr int order = 12, N = 1 << order;
    dsp::FFT fft (order);
    std::vector<float> w ((size_t) N * 2), win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / (N - 1));
    std::vector<double> pow ((size_t) N / 2 + 1, 0.0);
    int frames = 0;
    for (int p = 0; p + N <= n && frames < 400; p += N / 2)
    {
        double e = 0;
        for (int i = 0; i < N; ++i)
        {
            float v = 0;
            for (int c = 0; c < chs; ++c) v += stem.getSample (c, p + i);
            w[(size_t) i] = v / (float) chs * win[(size_t) i];
            e += (double) w[(size_t) i] * w[(size_t) i];
        }
        if (e / N < 1.0e-7) continue;
        std::fill (w.begin() + N, w.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (w.data());
        for (int k = 0; k <= N / 2; ++k) pow[(size_t) k] += (double) w[(size_t) k] * w[(size_t) k];
        ++frames;
    }
    if (frames == 0) return a;
    const double edges[] = { 120, 300, 800, 4000, 10000 };
    double total = 0, cen = 0;
    for (int k = 1; k <= N / 2; ++k)
    {
        const double f = k * sr / N, e = pow[(size_t) k];
        int b = 0; while (b < 5 && f >= edges[b]) ++b;
        a.bands[b] += e;
        total += e; cen += f * e;
    }
    if (total > 0) { for (auto& b : a.bands) b /= total; a.centroid = cen / total; }
    return a;
}

String guessRole (const String& name, const MixAnalysis& a)
{
    const auto s = name.toLowerCase();
    auto has = [&s] (std::initializer_list<const char*> ks) { for (auto* k : ks) if (s.contains (k)) return true; return false; };
    if (has ({ "bateria", "drum", "kit" })) return "bateria";
    if (has ({ "bombo", "kick", "bd " })) return "bombo";
    if (has ({ "808", "sub", "bajo", "bass", "baby" })) return "bajo";
    if (has ({ "caja", "snare", "rim", "aro" })) return "caja";
    if (has ({ "palma", "clap" })) return "palmas";
    if (has ({ "charles", "hat", "hh", "ride", "shaker", "maraca", "guira", "guiro", "crash", "platillo" })) return "charles";
    if (has ({ "conga", "bongo", "timbal", "tambora", "perc", "cencerro", "campana", "clave", "pandero", "barril", "djembe", "cajon", "agogo", "chekere" })) return "percusion";
    if (has ({ "voz", "vocal", "coro", "voice" })) return "voz";
    if (has ({ "pad", "cuerdas", "string", "arco", "ensemble", "choir" })) return "pad";
    if (has ({ "piano", "keys", "organo", "rhodes", "acorde", "chord", "guitarra", "tres", "cuatro", "pluck", "skank" })) return "acordes";
    if (has ({ "lead", "melod", "solo", "trompeta", "saxo", "flauta", "vientos", "metales", "brass", "sinte" })) return "melodia";
    if (has ({ "fx", "sfx", "riser", "karate", "efecto" })) return "efectos";
    // por espectro
    if (a.centroid > 0 && a.centroid < 220 && a.bands[0] + a.bands[1] > 0.7) return "bajo";
    if (a.centroid > 5000) return "charles";
    if (a.crestDb > 16 && a.bands[0] > 0.4) return "bombo";
    return "otro";
}

double roleTargetDb (const String& r)
{
    if (r == "bombo") return 0;
    if (r == "bajo") return -2;
    if (r == "bateria") return -1;
    if (r == "caja") return -3;
    if (r == "palmas") return -5;
    if (r == "voz") return -2;
    if (r == "melodia") return -5;
    if (r == "acordes") return -8;
    if (r == "pad") return -11;
    if (r == "percusion") return -10;
    if (r == "charles") return -12;
    if (r == "efectos") return -13;
    return -8;
}

void suggestMix (std::vector<MixSuggestion>& chans)
{
    // referencia: el bombo (o la bateria) a -14 dBFS RMS en su canal
    const double base = -14.0;
    int sideToggle = 0;
    for (auto& c : chans)
    {
        c.notes.clear();
        if (c.a.silent) { c.volTo = c.volFrom; c.panTo = c.panFrom; c.notes.add ("No suena: sin cambios"); continue; }
        if (c.role.isEmpty()) c.role = guessRole (c.name, c.a);
        // volumen
        const double want = base + roleTargetDb (c.role);
        const double gainDb = jlimit (-18.0, 12.0, want - c.a.rmsDb);
        // el pico tras la ganancia no debe pasar de -1 dBFS en el canal
        const double safeGain = jmin (gainDb, -1.0 - c.a.peakDb);
        c.volTo = jlimit (0.0f, 2.0f, c.volFrom * Decibels::decibelsToGain ((float) safeGain));
        if (std::abs (safeGain) >= 1.0) c.notes.add ("Volumen " + String (safeGain >= 0 ? "+" : "") + String (safeGain, 1) + " dB (papel: " + c.role + ")");
        // paneo
        const auto& r = c.role;
        if (r == "bombo" || r == "bajo" || r == "caja" || r == "voz" || r == "bateria" || r == "melodia") c.panTo = 0.0f;
        else if (r == "charles") c.panTo = 0.25f;
        else if (r == "percusion") c.panTo = (sideToggle++ % 2 == 0) ? -0.4f : 0.4f;
        else if (r == "palmas") c.panTo = 0.0f;
        else if (r == "acordes" || r == "efectos" || r == "otro") c.panTo = (sideToggle++ % 2 == 0) ? -0.2f : 0.2f;
        else c.panTo = c.panFrom;   // pads: ya son estereo
        if (std::abs (c.panTo - c.panFrom) > 0.05f) c.notes.add ("Paneo " + String (c.panTo == 0 ? "al centro" : c.panTo < 0 ? "a la izquierda" : "a la derecha"));
        // EQ
        StringArray eq;
        double hpf = 0;
        if (r == "charles") hpf = 300;
        else if (r == "percusion" || r == "palmas") hpf = 150;
        else if (r == "acordes" || r == "pad" || r == "efectos") hpf = 120;
        else if (r == "melodia" || r == "voz") hpf = 100;
        else if (r == "caja") hpf = 80;
        if (hpf > 0) { eq.add ("hpf=" + String ((int) hpf)); c.notes.add ("Filtro de graves a " + String ((int) hpf) + " Hz (deja sitio al bombo y al bajo)"); }
        const bool lowRole = r == "bombo" || r == "bajo" || r == "bateria";
        if (! lowRole && c.a.bands[2] > 0.30 && c.a.bands[2] > c.a.bands[3] * 1.2)
        {
            eq.add ("m1Freq=350"); eq.add ("m1Gain=-3");
            c.notes.add ("Quita barro en 350 Hz (-3 dB)");
        }
        else if (r == "bombo" && c.a.bands[2] > 0.18)
        {
            eq.add ("m1Freq=400"); eq.add ("m1Gain=-3");
            c.notes.add ("Bombo: -3 dB en 400 Hz (suena a carton)");
        }
        const double highShare = c.a.bands[4] + c.a.bands[5];
        if ((r == "voz" || r == "melodia" || r == "caja" || r == "acordes") && highShare < 0.04)
        {
            eq.add ("highGain=2");
            c.notes.add ("Un poco de brillo arriba (+2 dB)");
        }
        if (r == "bajo" && c.a.bands[0] < 0.25 && c.a.bands[1] > 0.3)
        {
            eq.add ("lowGain=2");
            c.notes.add ("Bajo: +2 dB de graves");
        }
        c.eqSpec = eq.isEmpty() ? String() : "eq:" + eq.joinIntoString (",");
        // compresion segun la dinamica (factor de cresta)
        c.compSpec = {};
        const double rmsAfter = c.a.rmsDb + safeGain;
        if ((r == "bombo" || r == "caja" || r == "bajo" || r == "voz" || r == "melodia" || r == "bateria") && c.a.crestDb > 12.0)
        {
            const double thr = jlimit (-40.0, -6.0, rmsAfter - safeGain + 6.0);   // el compresor va antes del fader
            const double ratio = r == "bajo" || r == "voz" ? 4.0 : 3.0;
            const int attack = r == "bombo" || r == "caja" ? 20 : 8;
            c.compSpec = "comp:thresh=" + String (thr, 1) + ",ratio=" + String (ratio, 1) + ",attack=" + String (attack) + ",release=120,makeup=2";
            c.notes.add ("Compresor " + String (ratio, 0) + ":1 (dinamica de " + String (c.a.crestDb, 0) + " dB)");
        }
        if (c.notes.isEmpty()) c.notes.add ("Ya esta bien: sin cambios");
    }
}
}
