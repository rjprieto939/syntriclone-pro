#include "seq/AcousticKits.h"

namespace syntri::seq
{
using namespace juce;

namespace
{
    struct Kit
    {
        const char* name;
        float kickF, kickDecay, kickClick, kickPunch;     // Hz, s, 0..1, 0..1
        float snareF, snareDecay, snareWires, snareCrack;  // Hz, s, 0..1, 0..1
        float tomF, tomDecay;                              // tom agudo (Hz), s
        float hatBright, cymDecay;                         // 0..1, s
        float room, drive;                                 // 0..1
        float level = 1.0f;
    };

    const Kit kits[] = {
        { "ROCK - Estudio",             56, 0.42f, 0.55f, 0.55f, 188, 0.24f, 0.65f, 0.55f, 210, 0.55f, 0.55f, 1.9f, 0.30f, 0.25f },
        { "METAL - Doble bombo",        60, 0.30f, 0.95f, 0.80f, 215, 0.20f, 0.55f, 0.85f, 230, 0.45f, 0.70f, 1.6f, 0.18f, 0.35f },
        { "PUNK / SKA - Garaje",        62, 0.32f, 0.60f, 0.45f, 232, 0.22f, 0.80f, 0.70f, 240, 0.40f, 0.75f, 1.4f, 0.42f, 0.30f },
        { "FUNK - Seco",                64, 0.26f, 0.50f, 0.40f, 245, 0.16f, 0.60f, 0.75f, 250, 0.32f, 0.60f, 1.2f, 0.08f, 0.15f },
        { "BALADA - Suave",             50, 0.48f, 0.25f, 0.30f, 178, 0.30f, 0.70f, 0.25f, 190, 0.65f, 0.40f, 2.3f, 0.38f, 0.05f },
        { "JAZZ / BOSSA - Pequena",     68, 0.30f, 0.20f, 0.20f, 205, 0.26f, 0.55f, 0.35f, 270, 0.50f, 0.50f, 2.8f, 0.30f, 0.0f },
        { "ROCK 80s - Sala grande",     54, 0.45f, 0.60f, 0.65f, 182, 0.34f, 0.65f, 0.60f, 200, 0.70f, 0.55f, 2.2f, 0.65f, 0.20f },
        { "NU METAL - Afinada grave",   52, 0.34f, 1.00f, 0.75f, 205, 0.22f, 0.55f, 0.90f, 170, 0.50f, 0.65f, 1.7f, 0.22f, 0.45f },
    };
    constexpr int numKits = (int) std::size (kits);

    const char* soundNames[16] = { "Bombo", "Caja", "Charles cerrado", "Charles abierto", "Palmas", "Aro (cross-stick)", "Tom grave",
                                   "Tom medio", "Tom agudo", "Crash", "Ride", "Cencerro", "Campana ride", "Shaker", "Pandereta", "Charles pedal" };

    struct BQ
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void set (double sr, double f, double q, int type) // 0 lp 1 hp 2 bp
        {
            const double w = MathConstants<double>::twoPi * jlimit (20.0, sr * 0.45, f) / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w), a0 = 1.0 + al;
            if (type == 0) { b0 = (float) ((1 - c) / 2 / a0); b1 = (float) ((1 - c) / a0); b2 = b0; }
            else if (type == 1) { b0 = (float) ((1 + c) / 2 / a0); b1 = (float) (-(1 + c) / a0); b2 = b0; }
            else { b0 = (float) (al / a0); b1 = 0; b2 = (float) (-al / a0); }
            a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - al) / a0);
        }
        float operator() (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };

    inline float sat (float x, float d) { return d <= 0.0f ? x : std::tanh (x * (1.0f + d * 3.0f)) / std::tanh (1.0f + d * 3.0f); }
    inline float ex (double t, double d) { return (float) std::exp (-t / jmax (1.0e-4, d)); }
    inline float att (double t, double a) { return t >= a ? 1.0f : (float) (t / a); }

    /** Banco de 6 osciladores cuadrados inarmonicos (platos / charles). */
    struct Metal
    {
        double ph[6] {}, fr[6] {};
        explicit Metal (double mul)
        {
            const double base[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
            for (int i = 0; i < 6; ++i) fr[i] = base[i] * mul;
        }
        float next (double dt)
        {
            float s = 0;
            for (int i = 0; i < 6; ++i)
            {
                ph[i] += fr[i] * dt;
                ph[i] -= std::floor (ph[i]);
                s += ph[i] < 0.5 ? 1.0f : -1.0f;
            }
            return s / 6.0f;
        }
    };

    AudioBuffer<float> renderMono (const Kit& k, int slot, double sr, Random& rng)
    {
        auto white = [&rng] { return rng.nextFloat() * 2.0f - 1.0f; };
        const double dt = 1.0 / sr;
        const double tau = MathConstants<double>::twoPi;
        float len = 0.6f;
        switch (slot)
        {
            case 0: len = k.kickDecay * 3.2f + 0.05f; break;
            case 1: len = k.snareDecay * 3.0f + 0.05f; break;
            case 3: len = 1.4f; break;
            case 6: case 7: case 8: len = k.tomDecay * 3.0f + 0.05f; break;
            case 9: len = k.cymDecay * 2.6f; break;
            case 10: len = k.cymDecay * 2.2f; break;
            case 12: len = 2.2f; break;
            default: break;
        }
        const int n = jmax (64, (int) (len * sr));
        AudioBuffer<float> out (1, n);
        out.clear();
        float* y = out.getWritePointer (0);
        switch (slot)
        {
            case 0: // bombo: parche con barrido, segundo modo, mazo y golpe de aire
            {
                double p1 = 0, p2 = 0;
                BQ beater; beater.set (sr, 3200, 0.9, 2);
                BQ thump; thump.set (sr, 180, 0.7, 0);
                const double sweep = 1.7 + k.kickPunch * 1.6;
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const double f = k.kickF * (1.0 + (sweep - 1.0) * std::exp (-t / 0.016));
                    p1 += f * dt; p2 += f * 1.47 * dt;
                    float s = (float) std::sin (tau * p1) * ex (t, k.kickDecay) * att (t, 0.0008)
                            + (float) std::sin (tau * p2) * 0.22f * ex (t, k.kickDecay * 0.3);
                    s += beater (white()) * k.kickClick * 1.4f * ex (t, 0.0025);
                    s += thump (white()) * 1.6f * ex (t, 0.012);
                    y[i] = sat (s, k.drive * 0.6f + 0.1f);
                }
                break;
            }
            case 1: // caja: modos del parche + bordonera + chasquido
            {
                const double modes[5] = { 1.0, 1.59, 2.14, 2.30, 2.65 };
                const float amps[5] = { 1.0f, 0.5f, 0.32f, 0.22f, 0.18f };
                double ph[5] {};
                BQ wHp; wHp.set (sr, 1700, 0.7, 1);
                BQ wLp; wLp.set (sr, 9500, 0.7, 0);
                BQ crack; crack.set (sr, 5200, 0.8, 2);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const double bend = 1.0 + 0.12 * std::exp (-t / 0.008);
                    float tone = 0;
                    for (int m = 0; m < 5; ++m)
                    {
                        ph[m] += k.snareF * modes[m] * bend * dt;
                        tone += (float) std::sin (tau * ph[m]) * amps[m] * ex (t, k.snareDecay * (m == 0 ? 0.45 : 0.25));
                    }
                    const float wires = wLp (wHp (white())) * ex (t, k.snareDecay) * att (t, 0.0006);
                    const float cr = crack (white()) * ex (t, 0.005) * k.snareCrack * 2.0f;
                    y[i] = sat (tone * 0.55f * (1.1f - k.snareWires * 0.5f) + wires * k.snareWires * 1.3f + cr, k.drive * 0.5f + 0.1f);
                }
                break;
            }
            case 2: case 3: case 15: // charles cerrado / abierto / pedal
            {
                Metal m (1.0 + k.hatBright * 0.35);
                BQ bp; bp.set (sr, 8500 + k.hatBright * 2500, 0.9, 2);
                BQ hp; hp.set (sr, 6200, 0.7, 1);
                BQ chick; chick.set (sr, 900, 0.8, 2);
                const double d = slot == 2 ? 0.048 : slot == 3 ? 0.42 : 0.03;
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const float body = hp (bp (m.next (dt) * 0.8f + white() * 0.35f));
                    float s = body * ex (t, d) * att (t, 0.0004) * 2.2f;
                    if (slot == 3) s *= 0.8f + 0.2f * ex (t, 0.03);
                    if (slot == 15) s = s * 0.6f + chick (white()) * ex (t, 0.012) * 0.8f;
                    y[i] = s;
                }
                break;
            }
            case 4: // palmas
            {
                BQ bp; bp.set (sr, 1150, 1.1, 2);
                BQ room; room.set (sr, 2500, 0.7, 0);
                const double bursts[4] = { 0.0, 0.010, 0.021, 0.033 };
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float e = 0;
                    for (double b : bursts) if (t >= b) e = jmax (e, ex (t - b, 0.006));
                    if (t >= 0.033) e = jmax (e, ex (t - 0.033, 0.16) * 0.55f);
                    y[i] = bp (white()) * e * 2.4f + room (white()) * ex (t, 0.09) * 0.15f;
                }
                break;
            }
            case 5: // aro / cross-stick: madera + aro metalico
            {
                BQ r1; r1.set (sr, 1750, 9, 2);
                BQ r2; r2.set (sr, 520, 5, 2);
                BQ r3; r3.set (sr, 3900, 12, 2);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const float e = (i < 48 ? white() : 0.0f) + (i == 0 ? 1.0f : 0.0f);
                    y[i] = (r1 (e) * 5.0f + r2 (e) * 3.5f + r3 (e) * 2.0f) * ex (t, 0.045) + white() * 0.25f * ex (t, 0.004);
                }
                break;
            }
            case 6: case 7: case 8: // toms con caida de afinacion
            {
                const double f0 = k.tomF * (slot == 8 ? 1.0 : slot == 7 ? 0.78 : 0.58);
                const double modes[3] = { 1.0, 1.5, 1.98 };
                const float amps[3] = { 1.0f, 0.35f, 0.18f };
                double ph[3] {};
                BQ stick; stick.set (sr, 2800, 0.9, 2);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const double bend = 1.0 + 0.14 * std::exp (-t / 0.07);
                    float s = 0;
                    for (int m = 0; m < 3; ++m)
                    {
                        ph[m] += f0 * modes[m] * bend * dt;
                        s += (float) std::sin (tau * ph[m]) * amps[m] * ex (t, k.tomDecay * (m == 0 ? 1.0 : 0.35));
                    }
                    s += stick (white()) * ex (t, 0.004) * 0.9f;
                    y[i] = sat (s * 0.8f, k.drive * 0.4f + 0.1f);
                }
                break;
            }
            case 9: // crash
            {
                Metal m (1.62);
                BQ hp; hp.set (sr, 3200, 0.7, 1);
                BQ bp; bp.set (sr, 6500, 0.5, 2);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const float wash = hp (m.next (dt) * 0.55f + white() * 0.6f);
                    const float shimmer = bp (white()) * (1.0f - ex (t, 0.25f));
                    y[i] = (wash * ex (t, k.cymDecay) + shimmer * ex (t, k.cymDecay * 0.7) * 0.3f) * att (t, 0.0015) * 1.3f
                         + white() * ex (t, 0.003) * 0.3f;
                }
                break;
            }
            case 10: // ride: golpe + pico + lavado
            {
                Metal m (1.05);
                BQ bp; bp.set (sr, 5200, 1.4, 2);
                BQ hp; hp.set (sr, 2500, 0.7, 1);
                double pp1 = 0, pp2 = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    pp1 += 4150.0 * dt; pp2 += 6120.0 * dt;
                    const float ping = (float) (std::sin (tau * pp1) * 0.6 + std::sin (tau * pp2) * 0.4) * ex (t, 0.35) * 0.25f;
                    const float wash = hp (bp (m.next (dt) + white() * 0.25f)) * ex (t, k.cymDecay) * 0.8f;
                    y[i] = ping + wash + white() * ex (t, 0.002) * 0.25f;
                }
                break;
            }
            case 11: // cencerro
            {
                double a = 0, b = 0;
                BQ bp; bp.set (sr, 2600, 0.9, 2);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    a += 562.0 * dt; b += 845.0 * dt;
                    const float sq = (std::fmod (a, 1.0) < 0.5 ? 0.5f : -0.5f) + (std::fmod (b, 1.0) < 0.5 ? 0.5f : -0.5f);
                    y[i] = bp (sq) * (ex (t, 0.06) * 0.6f + ex (t, 0.3) * 0.4f) * 1.6f;
                }
                break;
            }
            case 12: // campana del ride
            {
                const double parts[4] = { 1.0, 2.31, 3.42, 4.93 };
                const float amps[4] = { 1.0f, 0.6f, 0.4f, 0.25f };
                double ph[4] {};
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float s = 0;
                    for (int p = 0; p < 4; ++p) { ph[p] += 760.0 * parts[p] * dt; s += (float) std::sin (tau * ph[p]) * amps[p] * ex (t, 1.1 / (1 + p * 0.4)); }
                    y[i] = s * 0.45f + white() * ex (t, 0.002) * 0.2f;
                }
                break;
            }
            case 13: // shaker
            {
                BQ bp; bp.set (sr, 7200, 1.2, 2);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    const float env = t < 0.018 ? (float) (t / 0.018) : ex (t - 0.018, 0.035);
                    y[i] = bp (white()) * env * 1.8f;
                }
                break;
            }
            case 14: // pandereta: sonajas + golpe
            {
                Metal m (2.7);
                BQ hp; hp.set (sr, 6000, 0.7, 1);
                for (int i = 0; i < n; ++i)
                {
                    const double t = i * dt;
                    float e = ex (t, 0.16);
                    if (t > 0.012) e = jmax (e, ex (t - 0.012, 0.12) * 0.6f);
                    y[i] = hp (m.next (dt) * 0.6f + white() * 0.5f) * e * 1.8f;
                }
                break;
            }
            default: break;
        }
        return out;
    }
}

StringArray acousticKitNames()
{
    StringArray s;
    for (auto& k : kits) s.add (k.name);
    return s;
}

StringArray acousticSoundNames()
{
    StringArray s;
    for (auto* n : soundNames) s.add (n);
    return s;
}

AudioBuffer<float> renderAcousticSound (int kit, int slot, double sr)
{
    const auto& k = kits[(size_t) jlimit (0, numKits - 1, kit)];
    slot = jlimit (0, 15, slot);
    Random rng ((int64) (kit * 131 + slot * 17 + 7));
    auto mono = renderMono (k, slot, sr, rng);
    // normaliza la pieza (el nivel relativo lo da la mezcla) y deja margen
    const float pk = mono.getMagnitude (0, 0, mono.getNumSamples());
    static const float levels[16] = { 0.95f, 0.9f, 0.55f, 0.55f, 0.75f, 0.7f, 0.85f, 0.85f, 0.85f, 0.6f, 0.55f, 0.6f, 0.55f, 0.45f, 0.5f, 0.45f };
    if (pk > 0) mono.applyGain (levels[slot] * k.level / pk);

    // sala: reflexiones tempranas alternadas izquierda / derecha (da cuerpo y ancho estereo)
    const int n = mono.getNumSamples();
    const double tapsMs[6] = { 6.1, 9.7, 13.3, 17.9, 23.9, 31.1 };
    const float tapGain[6] = { 0.42f, 0.36f, 0.30f, 0.25f, 0.20f, 0.15f };
    const int tail = (int) (0.04 * sr);
    AudioBuffer<float> st (2, n + tail);
    st.clear();
    const float* x = mono.getReadPointer (0);
    // la pieza seca esta centrada (los charles y el ride, un poco hacia su lado como en una bateria real)
    const float pan = slot == 2 || slot == 3 || slot == 15 ? -0.25f : slot == 10 || slot == 12 ? 0.3f : slot == 8 ? -0.2f : slot == 6 ? 0.25f : 0.0f;
    const float gl = std::cos ((pan + 1.0f) * MathConstants<float>::pi * 0.25f) * 1.41421f, gr = std::sin ((pan + 1.0f) * MathConstants<float>::pi * 0.25f) * 1.41421f;
    st.addFrom (0, 0, x, n, gl);
    st.addFrom (1, 0, x, n, gr);
    if (k.room > 0)
    {
        BQ lpL, lpR;
        lpL.set (sr, 5500, 0.7, 0);
        lpR.set (sr, 5000, 0.7, 0);
        AudioBuffer<float> wet (2, n + tail);
        wet.clear();
        for (int tp = 0; tp < 6; ++tp)
        {
            const int d = (int) (tapsMs[tp] * 0.001 * sr);
            wet.addFrom (tp % 2, d, x, n, tapGain[tp] * k.room);
        }
        auto* wl = wet.getWritePointer (0);
        auto* wr = wet.getWritePointer (1);
        for (int i = 0; i < wet.getNumSamples(); ++i) { wl[i] = lpL (wl[i]); wr[i] = lpR (wr[i]); }
        st.addFrom (0, 0, wet, 0, 0, wet.getNumSamples());
        st.addFrom (1, 0, wet, 1, 0, wet.getNumSamples());
    }
    const float pk2 = st.getMagnitude (0, st.getNumSamples());
    if (pk2 > 0.98f) st.applyGain (0.98f / pk2);
    return st;
}

void loadAcousticKit (SequencerEngine& eng, int kit, int firstPad)
{
    auto& s = eng.getDrumSampler();
    for (int i = 0; i < 16 && firstPad + i < PadSampler::numPads; ++i)
    {
        const int pad = firstPad + i;
        s.setPadSample (pad, renderAcousticSound (kit, i, 44100.0), 44100.0, soundNames[i]);
        auto p = s.getPad (pad);
        p.sourcePath = {};
        p.muteGroup = (i == 2 || i == 3 || i == 15) ? 1 : 0;   // el charles cerrado / pedal corta al abierto
        s.setPad (pad, p);
    }
}
}
