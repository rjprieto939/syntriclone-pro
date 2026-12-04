#include "fx/VintageInserts.h"
#include "fx/ProInserts.h"

namespace syntri::fx
{
using namespace juce;

// ============================================================================
// Reverb FDN
// ============================================================================
void FdnReverb::prepare (double sampleRate)
{
    sr = sampleRate;
    const int maxLine = (int) (sr * 0.2) + 8;   // hasta 200 ms por linea (escala 2.0)
    for (auto& l : lines) l.assign ((size_t) maxLine, 0.0f);
    static const double diffMs[] = { 4.77, 3.59, 12.73, 9.31 };
    for (int i = 0; i < 4; ++i) diff[(size_t) i].assign ((size_t) (diffMs[i] * 0.001 * sr * 2.0) + 4, 0.0f);
    pre.assign ((size_t) (sr * 0.25) + 4, 0.0f);
    erBuf.assign ((size_t) (sr * 0.2) + 4, 0.0f);
    for (int i = 0; i < numLines; ++i) lfoPh[(size_t) i] = i * 0.137;
    reset();
}

void FdnReverb::reset()
{
    for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
    for (auto& d : diff) std::fill (d.begin(), d.end(), 0.0f);
    std::fill (pre.begin(), pre.end(), 0.0f);
    std::fill (erBuf.begin(), erBuf.end(), 0.0f);
    writePos.fill (0); diffPos.fill (0); lpState.fill (0); hpState.fill (0);
    prePos = erPos = 0;
    inLp = gateEnv = gateTimer = lastIn = 0;
}

void FdnReverb::process (const float* inL, const float* inR, float* wetL, float* wetR, int n, const Settings& s)
{
    static const double lineMs[numLines] = { 29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.3, 73.1 };
    static const double diffMs[] = { 4.77, 3.59, 12.73, 9.31 };
    static const double erMs[8] = { 7.1, 11.3, 17.9, 23.3, 29.1, 37.7, 43.1, 53.9 };
    const float size = jlimit (0.2f, 2.0f, s.size);
    float len[numLines], gHi[numLines], gLo[numLines];
    for (int i = 0; i < numLines; ++i)
    {
        len[i] = (float) jmin ((double) lines[(size_t) i].size() - 4, lineMs[i] * size * 0.001 * sr);
        const float rt = jmax (0.05f, s.decay);
        gHi[i] = std::pow (10.0f, -3.0f * len[i] / (rt * (float) sr));
        gLo[i] = std::pow (10.0f, -3.0f * len[i] / (rt * jmax (0.2f, s.lowMult) * (float) sr));
    }
    const float dampC = 1.0f - std::exp (-MathConstants<float>::twoPi * jlimit (500.0f, 20000.0f, s.dampHz) / (float) sr);
    const float lowC = 1.0f - std::exp (-MathConstants<float>::twoPi * 250.0f / (float) sr);
    const float inC = 1.0f - std::exp (-MathConstants<float>::twoPi * jlimit (1000.0f, 20000.0f, s.inputLpHz) / (float) sr);
    const int preLen = jlimit (1, (int) pre.size() - 2, (int) (s.predelayMs * 0.001 * sr) + 1);
    const float dg = jlimit (0.0f, 0.75f, s.diffusion * 0.75f);
    const float modSamp = (float) (s.modDepth * 0.001 * sr);
    const double modInc = s.modRate / sr;
    const float gateLen = (float) (s.gateMs * 0.001 * sr);
    for (int k = 0; k < n; ++k)
    {
        float x = 0.5f * (inL[k] + (inR != nullptr ? inR[k] : inL[k]));
        inLp += (x - inLp) * inC;
        x = inLp;
        // predelay
        pre[(size_t) prePos] = x;
        int rp = prePos - preLen;
        if (rp < 0) rp += (int) pre.size();
        float y = pre[(size_t) rp];
        if (++prePos >= (int) pre.size()) prePos = 0;
        // reflexiones tempranas
        erBuf[(size_t) erPos] = y;
        float erL = 0, erR = 0;
        for (int t = 0; t < 8; ++t)
        {
            int p = erPos - (int) (erMs[t] * size * 0.001 * sr);
            while (p < 0) p += (int) erBuf.size();
            const float v = erBuf[(size_t) p] * (0.9f - t * 0.08f);
            if (t & 1) erR += v; else erL += v;
        }
        if (++erPos >= (int) erBuf.size()) erPos = 0;
        // difusores (allpass en serie)
        for (int d = 0; d < 4; ++d)
        {
            auto& buf = diff[(size_t) d];
            const int dl = jlimit (1, (int) buf.size() - 2, (int) (diffMs[d] * jmin (1.5f, size) * 0.001 * sr));
            int r = diffPos[(size_t) d] - dl;
            if (r < 0) r += (int) buf.size();
            const float delayed = buf[(size_t) r];
            const float v = y + dg * delayed;
            buf[(size_t) diffPos[(size_t) d]] = v;
            y = delayed - dg * v;
            if (++diffPos[(size_t) d] >= (int) buf.size()) diffPos[(size_t) d] = 0;
        }
        // lectura de las lineas (con modulacion)
        float o[numLines];
        for (int i = 0; i < numLines; ++i)
        {
            auto& l = lines[(size_t) i];
            lfoPh[(size_t) i] += modInc * (1.0 + i * 0.07);
            if (lfoPh[(size_t) i] >= 1.0) lfoPh[(size_t) i] -= 1.0;
            const float d = len[i] + modSamp * (float) std::sin (lfoPh[(size_t) i] * MathConstants<double>::twoPi);
            float rpos = (float) writePos[(size_t) i] - d;
            while (rpos < 0) rpos += (float) l.size();
            const int i0 = (int) rpos;
            const float fr = rpos - (float) i0;
            const int i1 = (i0 + 1) % (int) l.size();
            float v = l[(size_t) i0] + fr * (l[(size_t) i1] - l[(size_t) i0]);
            // absorcion: graves y agudos con su propio tiempo, y filtro de amortiguacion
            hpState[(size_t) i] += (v - hpState[(size_t) i]) * lowC;
            const float lo = hpState[(size_t) i];
            v = lo * gLo[i] + (v - lo) * gHi[i];
            lpState[(size_t) i] += (v - lpState[(size_t) i]) * dampC;
            o[i] = lpState[(size_t) i];
        }
        // matriz de Hadamard 8x8 (rapida)
        float h[numLines];
        for (int i = 0; i < numLines; ++i) h[i] = o[i];
        for (int w = 1; w < numLines; w <<= 1)
            for (int i = 0; i < numLines; i += w * 2)
                for (int j = i; j < i + w; ++j)
                {
                    const float a = h[j], b = h[j + w];
                    h[j] = a + b; h[j + w] = a - b;
                }
        const float norm = 0.35355339f;   // 1/sqrt(8)
        for (int i = 0; i < numLines; ++i)
        {
            auto& l = lines[(size_t) i];
            l[(size_t) writePos[(size_t) i]] = h[i] * norm + y * 0.5f;
            if (++writePos[(size_t) i] >= (int) l.size()) writePos[(size_t) i] = 0;
        }
        float L = o[0] - o[2] + o[4] - o[6] + 0.5f * (o[1] + o[5]);
        float R = o[1] - o[3] + o[5] - o[7] + 0.5f * (o[2] + o[6]);
        const float mid = 0.5f * (L + R), side = 0.5f * (L - R) * s.width;
        L = (mid + side) * 0.5f + erL * s.early * 0.5f;
        R = (mid - side) * 0.5f + erR * s.early * 0.5f;
        // envolvente nonlinear (gated / reverse)
        if (s.gate != 0)
        {
            const float a = std::abs (x);
            if (a > 0.02f && lastIn <= 0.02f) gateTimer = gateLen;   // golpe nuevo
            lastIn = a > 0.02f ? a : lastIn * 0.999f;
            float g;
            if (gateTimer > 0.0f)
            {
                const float t = 1.0f - gateTimer / jmax (1.0f, gateLen);
                g = s.gate == 2 ? t * t : 1.0f;
                gateTimer -= 1.0f;
                gateEnv = g;
            }
            else
                g = gateEnv = gateEnv * 0.995f;   // corte rapido al acabar la ventana
            L *= g; R *= g;
        }
        wetL[k] = L;
        wetR[k] = R;
    }
}

namespace
{
    // ========================================================================
    /** Compresor optico estilo LA-3A: celda T4 (ataque ~1,5 ms dependiente del programa, liberacion en
        dos etapas: ~60 ms hasta el 50 % y luego 0,5-5 s segun cuanto se ha comprimido), realimentado,
        modos Compress / Limit, etapa de salida de estado solido. Sin controles de ataque ni liberacion,
        como el original. */
    class Opto3A : public NativeInsert
    {
    public:
        Opto3A() : NativeInsert ("opto3a", "Opto 3A (compresor optico estilo LA-3A)", "Dinamica")
        {
            addFloat ("peak", "Peak Reduction", 0, 100, 40, 0, "");
            addFloat ("gain", "Gain", -10, 30, 0, 0, "dB");
            addChoice ("mode", "Modo", { "Compress", "Limit" }, 0);
            addFloat ("mix", "Mezcla (paralelo)", 0, 100, 100, 0, "%");
            addChoice ("link", "Estereo", { "Enlazado", "Doble mono" }, 0);
        }
        float getGainReductionDb() const { return grDb.load(); }

    private:
        std::array<float, 2> fast {}, slow {}, lastOut {};
        std::array<float, 2> dcX {}, dcY {};
        std::atomic<float> grDb { 0.0f };
        void prepare() override { fast.fill (0); slow.fill (0); lastOut.fill (0); dcX.fill (0); dcY.fill (0); }
        void process (AudioBuffer<float>& b) override
        {
            const int n = b.getNumSamples(), chans = jmin (2, b.getNumChannels());
            const float peak = v ("peak") / 100.0f;
            const bool limit = v ("mode") > 0.5f;
            const float makeup = dbToGain (v ("gain"));
            const float mix = v ("mix") / 100.0f;
            const bool linked = v ("link") < 0.5f;
            const float sens = std::pow (peak, 1.6f) * 30.0f;        // cantidad de luz por voltio del detector
            const float atkBase = (float) (1.0 / (0.0015 * rate));   // ~1,5 ms
            const float relFast = (float) std::exp (-std::log (2.0) / (0.060 * rate));   // 60 ms al 50 %
            const float chargeSlow = (float) (1.0 / (0.35 * rate));  // la "memoria" se carga al comprimir
            const float ratioExp = limit ? 2.4f : 1.3f;
            float maxGr = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                float det[2];
                for (int c = 0; c < chans; ++c) det[c] = std::abs (lastOut[(size_t) c]);   // realimentacion: mira la salida
                if (linked && chans == 2) det[0] = det[1] = jmax (det[0], det[1]);
                for (int c = 0; c < chans; ++c)
                {
                    float* d = b.getWritePointer (c);
                    const float drive = det[c] * sens;
                    auto& f = fast[(size_t) c];
                    auto& s = slow[(size_t) c];
                    const float light = f + s;
                    if (drive > light)
                    {
                        // ataque mas rapido cuanto mayor es el transitorio (estado solido del 3A)
                        const float a = jmin (1.0f, atkBase * (1.0f + 4.0f * (drive - light)));
                        f += (drive - light) * a;
                        s += (f - s) * chargeSlow;
                    }
                    else
                    {
                        f *= relFast;
                        // segunda etapa: la memoria de la celda tarda mas cuanto mas cargada esta (0,5 - 5 s)
                        const float relSlowSec = 0.5f + 4.5f * jlimit (0.0f, 1.0f, s * 0.8f);
                        s *= (float) std::exp (-1.0 / (relSlowSec * rate));
                    }
                    const float gr = 1.0f / (1.0f + std::pow (jmax (0.0f, f + s), ratioExp));
                    maxGr = jmax (maxGr, -Decibels::gainToDecibels (gr, -60.0f));
                    const float dry = d[i];
                    float y = dry * gr * makeup;
                    // etapa de salida de estado solido: armonicos suaves y bloqueo de continua
                    y = y - 0.04f * y * y * y + 0.015f * y * y;
                    const float yb = y - dcX[(size_t) c] + 0.9995f * dcY[(size_t) c];
                    dcX[(size_t) c] = y; dcY[(size_t) c] = yb;
                    lastOut[(size_t) c] = yb / jmax (0.1f, makeup);
                    d[i] = dry * (1.0f - mix) * makeup + yb * mix;
                }
            }
            grDb = maxGr;
        }
    };

    // ========================================================================
    /** Reverb compacta estilo NanoVerb: 16 programas (halls, salas, placas, nonlinear, chorus, flanger,
        rotativo, delays y combinaciones) con un mando ADJUST por programa, entrada, mezcla y salida.
        El original trabaja a 46,875 kHz con convertidores de 18 bits: la parte procesada se limita en
        banda y se cuantiza a 18 bits. */
    class NanoVerb : public NativeInsert
    {
    public:
        static StringArray programs()
        {
            return { "1 Concert Hall (brillante)", "2 Concert Hall (calida)", "3 Real Room (pequena)", "4 Real Room (grande)", "5 Plate 1", "6 Plate 2 (larga)",
                     "7 Nonlinear (gated)", "8 Nonlinear (reverse)", "9 Chorus + Room", "10 Flange + Room", "11 Chorus", "12 Flanger", "13 Rotativo",
                     "14 Delay mono", "15 Delay estereo (ping-pong)", "16 Delay + Reverb" };
        }
        NanoVerb() : NativeInsert ("nanoverb", "Nano Verb (estilo Alesis NanoVerb)", "Espacio")
        {
            addChoice ("prog", "Programa", programs(), 0);
            addFloat ("adjust", "Adjust", 0, 100, 50, 0, "");
            addFloat ("input", "Entrada", -24, 12, 0, 0, "dB");
            addFloat ("mix", "Mezcla", 0, 100, 35, 0, "%");
            addFloat ("output", "Salida", -24, 12, 0, 0, "dB");
            tail = 8.0;
        }

    private:
        FdnReverb verb;
        AudioBuffer<float> wet;
        std::vector<float> dl[2];
        int dpos = 0;
        double lfo = 0, rot = 0;
        float bandL = 0, bandR = 0;
        void prepare() override
        {
            verb.prepare (rate);
            wet.setSize (2, jmax (block, 4096));
            for (auto& d : dl) d.assign ((size_t) (rate * 1.4) + 8, 0.0f);   // memoria de delay ~1270 ms
            dpos = 0;
        }
        float readDelay (int ch, float samples) const
        {
            const auto& d = dl[ch];
            float p = (float) dpos - samples;
            while (p < 0) p += (float) d.size();
            const int i0 = (int) p;
            const float f = p - (float) i0;
            return d[(size_t) i0] + f * (d[(size_t) ((i0 + 1) % (int) d.size())] - d[(size_t) i0]);
        }
        void process (AudioBuffer<float>& b) override
        {
            const int n = b.getNumSamples();
            if (wet.getNumSamples() < n) wet.setSize (2, n, false, false, true);
            const int prog = (int) v ("prog");
            const float adj = v ("adjust") / 100.0f;
            const float in = dbToGain (v ("input")), out = dbToGain (v ("output")), mix = v ("mix") / 100.0f;
            float* L = b.getWritePointer (0);
            float* R = b.getWritePointer (jmin (1, b.getNumChannels() - 1));
            for (int i = 0; i < n; ++i) { L[i] *= in; if (R != L) R[i] *= in; }
            float* wl = wet.getWritePointer (0);
            float* wr = wet.getWritePointer (1);
            FdnReverb::Settings s;
            bool useVerb = true;
            float verbAmt = 1.0f;
            switch (prog)
            {
                case 0: s.size = 1.6f; s.decay = 1.0f + adj * 6.0f; s.dampHz = 11000; s.predelayMs = 25; s.diffusion = 0.8f; s.early = 0.2f; break;
                case 1: s.size = 1.7f; s.decay = 1.2f + adj * 7.0f; s.dampHz = 5000; s.lowMult = 1.3f; s.predelayMs = 30; s.diffusion = 0.85f; s.early = 0.2f; break;
                case 2: s.size = 0.45f; s.decay = 0.2f + adj * 1.2f; s.dampHz = 7000; s.predelayMs = 4; s.early = 0.7f; s.diffusion = 0.6f; break;
                case 3: s.size = 0.9f; s.decay = 0.5f + adj * 2.5f; s.dampHz = 7500; s.predelayMs = 10; s.early = 0.55f; s.diffusion = 0.7f; break;
                case 4: s.size = 0.8f; s.decay = 0.8f + adj * 3.5f; s.dampHz = 12000; s.predelayMs = 0; s.early = 0.0f; s.diffusion = 0.95f; s.modDepth = 0.15f; break;
                case 5: s.size = 1.0f; s.decay = 1.5f + adj * 6.0f; s.dampHz = 10000; s.predelayMs = 0; s.early = 0.0f; s.diffusion = 0.95f; s.modDepth = 0.2f; break;
                case 6: s.size = 0.9f; s.decay = 3.0f; s.dampHz = 9000; s.gate = 1; s.gateMs = 120 + adj * 500; s.early = 0.4f; break;
                case 7: s.size = 0.9f; s.decay = 3.0f; s.dampHz = 9000; s.gate = 2; s.gateMs = 120 + adj * 500; s.early = 0.0f; break;
                case 8: case 9: s.size = 0.7f; s.decay = 0.9f; s.dampHz = 8000; s.early = 0.5f; verbAmt = 0.6f; break;
                case 15: s.size = 1.2f; s.decay = 1.8f; s.dampHz = 7000; verbAmt = 0.5f; break;
                default: useVerb = false; break;
            }
            for (int i = 0; i < n; ++i) { wl[i] = 0; wr[i] = 0; }
            if (useVerb) verb.process (L, R, wl, wr, n, s);
            if (useVerb && verbAmt != 1.0f) for (int i = 0; i < n; ++i) { wl[i] *= verbAmt; wr[i] *= verbAmt; }
            // modulacion y delays
            const int dsz = (int) dl[0].size();
            for (int i = 0; i < n; ++i)
            {
                const float xl = L[i], xr = R[i];
                float ml = 0, mr = 0;
                if (prog == 8 || prog == 10)        // chorus
                {
                    const float rate2 = prog == 10 ? 0.2f + adj * 3.0f : 0.8f;
                    const float depth = (prog == 10 ? (1.0f - adj) * 6.0f + 1.0f : 4.0f) * 0.001f * (float) this->rate;   // el ADJUST equilibra velocidad y profundidad
                    lfo += rate2 / this->rate;
                    const float m1 = (float) std::sin (lfo * MathConstants<double>::twoPi), m2 = (float) std::cos (lfo * MathConstants<double>::twoPi);
                    ml = readDelay (0, (float) (0.012 * this->rate) + depth * (0.5f + 0.5f * m1));
                    mr = readDelay (1, (float) (0.014 * this->rate) + depth * (0.5f + 0.5f * m2));
                    dl[0][(size_t) dpos] = xl; dl[1][(size_t) dpos] = xr;
                }
                else if (prog == 9 || prog == 11)   // flanger
                {
                    const float rate2 = prog == 11 ? 0.05f + adj * 2.0f : 0.25f;
                    lfo += rate2 / this->rate;
                    const float m = 0.5f + 0.5f * (float) std::sin (lfo * MathConstants<double>::twoPi);
                    const float d = (0.0005f + m * 0.006f) * (float) this->rate;
                    ml = readDelay (0, d); mr = readDelay (1, d * 1.05f);
                    dl[0][(size_t) dpos] = xl + ml * 0.6f; dl[1][(size_t) dpos] = xr + mr * 0.6f;
                }
                else if (prog == 12)                // rotativo (Leslie): vibrato + amplitud cruzada
                {
                    const float speed = 0.8f + adj * 6.0f;
                    rot += speed / this->rate;
                    const float m = (float) std::sin (rot * MathConstants<double>::twoPi);
                    const float d = (0.002f + 0.0012f * (1.0f + m)) * (float) this->rate;
                    const float mono = 0.5f * (xl + xr);
                    dl[0][(size_t) dpos] = mono; dl[1][(size_t) dpos] = mono;
                    const float s0 = readDelay (0, d);
                    ml = s0 * (0.7f + 0.3f * m); mr = s0 * (0.7f - 0.3f * m);
                }
                else if (prog >= 13)                // delays
                {
                    const float t = (0.02f + adj * 1.2f) * (float) this->rate;
                    const float fb = prog == 15 ? 0.35f : 0.45f;
                    const float dLeft = readDelay (0, t), dRight = readDelay (1, prog == 14 ? t : t);
                    if (prog == 14)
                    {
                        dl[0][(size_t) dpos] = 0.5f * (xl + xr) + dRight * fb;
                        dl[1][(size_t) dpos] = dLeft * fb;
                    }
                    else
                    {
                        dl[0][(size_t) dpos] = 0.5f * (xl + xr) + dLeft * fb;
                        dl[1][(size_t) dpos] = 0.5f * (xl + xr) + dLeft * fb;
                    }
                    ml = dLeft; mr = prog == 14 ? dRight : dLeft;
                }
                else { dl[0][(size_t) dpos] = xl; dl[1][(size_t) dpos] = xr; }
                if (++dpos >= dsz) dpos = 0;
                wl[i] += ml;
                wr[i] += mr;
                // banda de 20 kHz y conversion de 18 bits de la parte procesada
                bandL += (wl[i] - bandL) * 0.85f;
                bandR += (wr[i] - bandR) * 0.85f;
                const float q = 131072.0f;
                const float el = std::round (bandL * q) / q, er = std::round (bandR * q) / q;
                L[i] = (xl * (1.0f - mix) + el * mix) * out;
                if (R != L) R[i] = (xr * (1.0f - mix) + er * mix) * out;
            }
        }
    };

    // ========================================================================
    /** Caja de efectos de las maquinas: reverbs, delays, chorus y filtros con el color de cada equipo. */
    class MachineFx : public NativeInsert
    {
    public:
        static StringArray machines() { return { "ASR-10 (ESP)", "Triton", "M1", "SP-1200 (filtro de canal)", "MPC (placa de efectos, aprox.)" }; }
        static StringArray types() { return { "Hall", "Sala (Room)", "Placa (Plate)", "Reverb + Chorus", "Delay estereo", "Chorus", "Filtro de la maquina" }; }
        MachineFx() : NativeInsert ("machinefx", "Efectos de las maquinas (ASR-10, Triton, M1, SP-1200, MPC)", "Espacio")
        {
            addChoice ("machine", "Maquina", machines(), 0);
            addChoice ("type", "Efecto", types(), 0);
            addFloat ("time", "Tiempo / tamano", 0, 100, 50, 0, "%");
            addFloat ("tone", "Tono", 0, 100, 50, 0, "%");
            addFloat ("cutoff", "Filtro: corte", 40, 20000, 2500, 1500, "Hz");
            addFloat ("reso", "Filtro: resonancia", 0, 100, 25, 0, "%");
            addFloat ("mix", "Mezcla", 0, 100, 30, 0, "%");
            tail = 8.0;
        }

    private:
        FdnReverb verb;
        AudioBuffer<float> wet;
        std::vector<float> dl[2];
        int dpos = 0;
        double lfo = 0;
        float holdL = 0, holdR = 0;
        double holdPh = 1.0;
        // filtro de escalera (4 polos, estilo SSM2044 del SP-1200) / SVF 2 polos (ASR, MPC3000)
        float lad[2][4] {}, svf1[2] {}, svf2[2] {};
        void prepare() override
        {
            verb.prepare (rate);
            wet.setSize (2, jmax (block, 4096));
            for (auto& d : dl) d.assign ((size_t) (rate * 1.6) + 8, 0.0f);
            dpos = 0;
            std::memset (lad, 0, sizeof (lad));
            svf1[0] = svf1[1] = svf2[0] = svf2[1] = 0;
        }
        float readDelay (int ch, float samples) const
        {
            const auto& d = dl[ch];
            float p = (float) dpos - samples;
            while (p < 0) p += (float) d.size();
            const int i0 = (int) p;
            const float f = p - (float) i0;
            return d[(size_t) i0] + f * (d[(size_t) ((i0 + 1) % (int) d.size())] - d[(size_t) i0]);
        }
        void process (AudioBuffer<float>& b) override
        {
            const int n = b.getNumSamples();
            if (wet.getNumSamples() < n) wet.setSize (2, n, false, false, true);
            const int m = (int) v ("machine"), t = (int) v ("type");
            const float time = v ("time") / 100.0f, tone = v ("tone") / 100.0f, mix = v ("mix") / 100.0f;
            float* L = b.getWritePointer (0);
            float* R = b.getWritePointer (jmin (1, b.getNumChannels() - 1));
            if (t == 6) { machineFilter (L, R, n, m); return; }
            // color de cada maquina: banda de la parte procesada, absorcion, densidad, modulacion y resolucion
            struct Colour { float dampHz, inputLp, diffusion, mod, early, size, wetRate, bits; };
            static const Colour colours[] = {
                { 6500.0f, 13000.0f, 0.85f, 0.45f, 0.30f, 1.25f, 0.0f, 16.0f },      // ASR-10: densa, calida y algo oscura
                { 11000.0f, 18000.0f, 0.80f, 0.25f, 0.25f, 1.10f, 0.0f, 24.0f },     // Triton: limpia y brillante
                { 5000.0f, 10000.0f, 0.70f, 0.20f, 0.35f, 1.00f, 24000.0f, 12.0f },  // M1: oscura y granulada (aprox.)
                { 4500.0f, 9000.0f, 0.60f, 0.10f, 0.50f, 0.60f, 26040.0f, 12.0f },   // SP-1200: sin reverb propia; sala corta en su cadena de 12 bits
                { 8000.0f, 15000.0f, 0.75f, 0.30f, 0.30f, 1.00f, 0.0f, 16.0f }       // MPC (placa tipo EB16, aprox.)
            };
            const auto& c = colours[jlimit (0, 4, m)];
            float* wl = wet.getWritePointer (0);
            float* wr = wet.getWritePointer (1);
            for (int i = 0; i < n; ++i) wl[i] = wr[i] = 0;
            FdnReverb::Settings s;
            s.dampHz = c.dampHz * (0.6f + 0.8f * tone);
            s.inputLpHz = c.inputLp * (0.7f + 0.6f * tone);
            s.diffusion = c.diffusion;
            s.modDepth = c.mod;
            s.early = c.early;
            if (t <= 3)
            {
                if (t == 0) { s.size = c.size * 1.4f; s.decay = 1.0f + time * 5.0f; s.predelayMs = 20; }
                else if (t == 1) { s.size = c.size * 0.5f; s.decay = 0.3f + time * 1.5f; s.predelayMs = 5; s.early = jmin (1.0f, c.early * 2.0f); }
                else if (t == 2) { s.size = c.size * 0.8f; s.decay = 0.8f + time * 4.0f; s.predelayMs = 0; s.diffusion = 0.95f; s.early = 0; }
                else { s.size = c.size * 1.1f; s.decay = 0.8f + time * 3.0f; s.predelayMs = 15; s.modDepth = c.mod * 3.0f; s.modRate = 0.9f; }
                verb.process (L, R, wl, wr, n, s);
            }
            const int dsz = (int) dl[0].size();
            const double wetStep = c.wetRate > 0 && c.wetRate < rate ? c.wetRate / rate : 1.0;
            const float q = c.bits < 24 ? (float) (1 << ((int) c.bits - 1)) : 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float xl = L[i], xr = R[i];
                if (t == 4)
                {
                    const float dt = (0.06f + time * 0.9f) * (float) rate;
                    const float a = readDelay (0, dt), bb = readDelay (1, dt * 1.5f);
                    dl[0][(size_t) dpos] = xl + a * 0.4f; dl[1][(size_t) dpos] = xr + bb * 0.4f;
                    wl[i] = a; wr[i] = bb;
                }
                else if (t == 5 || t == 3)
                {
                    lfo += (0.3f + time * 1.5f) / rate;
                    const float m1 = (float) std::sin (lfo * MathConstants<double>::twoPi), m2 = (float) std::cos (lfo * MathConstants<double>::twoPi);
                    const float d = 0.004f * (float) rate;
                    dl[0][(size_t) dpos] = xl; dl[1][(size_t) dpos] = xr;
                    wl[i] += readDelay (0, 0.010f * (float) rate + d * (0.5f + 0.5f * m1)) * (t == 3 ? 0.5f : 1.0f);
                    wr[i] += readDelay (1, 0.012f * (float) rate + d * (0.5f + 0.5f * m2)) * (t == 3 ? 0.5f : 1.0f);
                }
                else { dl[0][(size_t) dpos] = xl; dl[1][(size_t) dpos] = xr; }
                if (++dpos >= dsz) dpos = 0;
                float el = wl[i], er = wr[i];
                if (wetStep < 1.0) { holdPh += wetStep; if (holdPh >= 1.0) { holdPh -= 1.0; holdL = el; holdR = er; } el = holdL; er = holdR; }
                if (q > 0) { el = std::round (el * q) / q; er = std::round (er * q) / q; }
                L[i] = xl * (1.0f - mix) + el * mix;
                if (R != L) R[i] = xr * (1.0f - mix) + er * mix;
            }
        }
        void machineFilter (float* L, float* R, int n, int m)
        {
            const float fc = jlimit (30.0f, (float) rate * 0.45f, v ("cutoff"));
            const float res = v ("reso") / 100.0f;
            const float mix = v ("mix") / 100.0f;
            float* ch[2] = { L, R };
            const int nch = R != L ? 2 : 1;
            if (m == 3)
            {
                // escalera de 4 polos con resonancia y saturacion suave (tipo SSM2044)
                const float g = 1.0f - std::exp (-MathConstants<float>::twoPi * fc / (float) rate);
                const float k = res * 3.8f;
                for (int c = 0; c < nch; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        auto* s = lad[c];
                        const float x = ch[c][i];
                        const float in = std::tanh (x - k * s[3]);
                        s[0] += g * (in - s[0]);
                        s[1] += g * (s[0] - s[1]);
                        s[2] += g * (s[1] - s[2]);
                        s[3] += g * (s[2] - s[3]);
                        ch[c][i] = x * (1.0f - mix) + s[3] * (1.0f + k * 0.4f) * mix;
                    }
            }
            else
            {
                // SVF de 2 polos (12 dB/oct) como los filtros de voz del ASR-10 / MPC3000 / M1
                const float f = 2.0f * std::sin (MathConstants<float>::pi * jmin (fc, (float) rate * 0.2f) / (float) rate);
                const float qd = 2.0f - 1.95f * res;
                for (int c = 0; c < nch; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const float x = ch[c][i];
                        svf2[c] += f * svf1[c];
                        const float hp = x - svf2[c] - qd * svf1[c];
                        svf1[c] += f * hp;
                        ch[c][i] = x * (1.0f - mix) + svf2[c] * mix;
                    }
            }
        }
    };

    // ========================================================================
    /** Filtro por frecuencias preciso: paso alto y paso bajo Butterworth (6 a 48 dB/oct) a la frecuencia
        exacta escrita, mas una banda parametrica (campana, muesca, paso banda o shelf). */
    class PrecisionFilter : public NativeInsert
    {
    public:
        static StringArray slopes() { return { "Apagado", "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" }; }
        PrecisionFilter() : NativeInsert ("precfilter", "Filtro por frecuencias (preciso)", "Filtro")
        {
            addFloat ("hp", "Paso alto: frecuencia", 10, 20000, 80, 500, "Hz");
            addChoice ("hpslope", "Paso alto: pendiente", slopes(), 0);
            addFloat ("lp", "Paso bajo: frecuencia", 10, 20000, 12000, 500, "Hz");
            addChoice ("lpslope", "Paso bajo: pendiente", slopes(), 0);
            addChoice ("btype", "Banda: tipo", { "Apagada", "Campana", "Muesca", "Paso banda", "Shelf grave", "Shelf agudo" }, 0);
            addFloat ("bfreq", "Banda: frecuencia", 10, 20000, 1000, 500, "Hz");
            addFloat ("bgain", "Banda: ganancia", -30, 30, 0, 0, "dB");
            addFloat ("bq", "Banda: Q", 0.1f, 30, 0.707f, 2, "");
            addFloat ("out", "Salida", -24, 24, 0, 0, "dB");
        }

    private:
        static constexpr int maxSec = 4;
        std::array<std::array<RbjBiquad, maxSec>, 2> hpSec, lpSec;
        std::array<RbjBiquad, 2> band;
        std::array<float, 2> hp1 {}, lp1 {};
        int hpN = 0, lpN = 0;
        bool hpOdd = false, lpOdd = false;
        float hpA = 0, lpA = 0;
        std::array<float, 9> last { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
        void prepare() override { for (auto& c : hpSec) for (auto& s : c) s.reset(); for (auto& c : lpSec) for (auto& s : c) s.reset(); for (auto& b : band) b.reset(); hp1.fill (0); lp1.fill (0); last.fill (-1); }
        static void butter (int order, std::vector<double>& qs, bool& odd)
        {
            qs.clear();
            odd = (order % 2) == 1;
            for (int k = 0; k < order / 2; ++k)
                qs.push_back (1.0 / (2.0 * std::cos ((2.0 * k + 1.0 + (odd ? 1.0 : 0.0) * 0.0) * MathConstants<double>::pi / (2.0 * order)
                                                     + (odd ? MathConstants<double>::pi / (2.0 * order) * 0.0 : 0.0))));
            if (odd)
            {
                // orden impar: polos en angulos k*pi/N (k = 1..), mas un polo real
                qs.clear();
                for (int k = 1; k <= order / 2; ++k)
                    qs.push_back (1.0 / (2.0 * std::cos (k * MathConstants<double>::pi / order)));
            }
        }
        void design()
        {
            static const int orders[] = { 0, 1, 2, 3, 4, 6, 8 };
            const std::array<float, 9> now { v ("hp"), v ("hpslope"), v ("lp"), v ("lpslope"), v ("btype"), v ("bfreq"), v ("bgain"), v ("bq"), (float) rate };
            if (now == last) return;
            last = now;
            const double ny = rate * 0.49;
            std::vector<double> qs;
            const int ho = orders[jlimit (0, 6, (int) v ("hpslope"))], lo = orders[jlimit (0, 6, (int) v ("lpslope"))];
            butter (ho, qs, hpOdd);
            hpN = (int) qs.size();
            for (int c = 0; c < 2; ++c) for (int k = 0; k < hpN; ++k) hpSec[(size_t) c][(size_t) k].design (3, rate, jmin ((double) v ("hp"), ny), qs[(size_t) k], 0);
            hpA = (float) std::exp (-MathConstants<double>::twoPi * jmin ((double) v ("hp"), ny) / rate);
            butter (lo, qs, lpOdd);
            lpN = (int) qs.size();
            for (int c = 0; c < 2; ++c) for (int k = 0; k < lpN; ++k) lpSec[(size_t) c][(size_t) k].design (4, rate, jmin ((double) v ("lp"), ny), qs[(size_t) k], 0);
            lpA = (float) std::exp (-MathConstants<double>::twoPi * jmin ((double) v ("lp"), ny) / rate);
            const int bt = (int) v ("btype");
            static const int types[] = { 0, 0, 5, 6, 1, 2 };
            for (auto& bq : band) bq.design (types[jlimit (0, 5, bt)], rate, jmin ((double) v ("bfreq"), ny), v ("bq"), v ("bgain"));
        }
        void process (AudioBuffer<float>& b) override
        {
            design();
            const bool hpOn = v ("hpslope") > 0.5f, lpOn = v ("lpslope") > 0.5f, bandOn = v ("btype") > 0.5f;
            const float g = dbToGain (v ("out"));
            for (int c = 0; c < jmin (2, b.getNumChannels()); ++c)
            {
                float* d = b.getWritePointer (c);
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    float x = d[i];
                    if (hpOn)
                    {
                        for (int k = 0; k < hpN; ++k) x = hpSec[(size_t) c][(size_t) k].process (x);
                        if (hpOdd) { hp1[(size_t) c] = (1.0f - hpA) * x + hpA * hp1[(size_t) c]; x = x - hp1[(size_t) c]; }
                    }
                    if (lpOn)
                    {
                        for (int k = 0; k < lpN; ++k) x = lpSec[(size_t) c][(size_t) k].process (x);
                        if (lpOdd) { lp1[(size_t) c] = (1.0f - lpA) * x + lpA * lp1[(size_t) c]; x = lp1[(size_t) c]; }
                    }
                    if (bandOn) x = band[(size_t) c].process (x);
                    d[i] = x * g;
                }
            }
        }
    };

    // ========================================================================
    /** Lo-fi estilo SP-404: simulador de vinilo (FREQUENCY, NOISE, WOW/FLUTTER y COMP como el 303/404
        VinylSim) y degradacion Lo-fi (PRE FILT 1-6, LOFI TYPE 1-9, TONE, CUTOFF 200-8000 Hz, BALANCE). */
    class LoFi404 : public NativeInsert
    {
    public:
        static StringArray cutoffs() { return { "200", "250", "315", "400", "500", "630", "800", "1000", "1250", "1600", "2000", "2500", "3150", "4000", "5000", "6300", "8000", "Abierto" }; }
        LoFi404() : NativeInsert ("lofi404", "Lo-Fi 404 (vinilo + lo-fi estilo SP-404)", "Calidez")
        {
            addFloat ("vfreq", "Vinilo: FREQUENCY", 0, 100, 70, 0, "");
            addFloat ("noise", "Vinilo: NOISE", 0, 100, 25, 0, "");
            addFloat ("wow", "Vinilo: WOW FLUT", 0, 100, 20, 0, "");
            addFloat ("comp", "Vinilo: COMP", 0, 100, 40, 0, "");
            addChoice ("prefilt", "Lo-fi: PRE FILT", { "1", "2", "3", "4", "5", "6" }, 0);
            addChoice ("type", "Lo-fi: LOFI TYPE", { "1", "2", "3", "4", "5", "6", "7", "8", "9" }, 2);
            addFloat ("tone", "Lo-fi: TONE", -100, 100, 0, 0, "");
            addChoice ("cutoff", "Lo-fi: CUTOFF (Hz)", cutoffs(), 17);
            addFloat ("balance", "BALANCE (procesado)", 0, 100, 100, 0, "%");
            addFloat ("level", "LEVEL", 0, 100, 80, 0, "");
        }

    private:
        std::vector<float> wowBuf[2];
        int wpos = 0;
        double wowPh = 0, flutPh = 0;
        Random rng { 404 };
        float crackleEnv = 0, hissLp = 0, compEnv = 0, tiltLp[2] {}, holdV[2] {};
        double holdPh = 1.0;
        RbjBiquad pre[2][2], post[2][2], vin[2][2];
        std::array<float, 6> last { -1, -1, -1, -1, -1, -1 };
        void prepare() override
        {
            for (auto& w : wowBuf) w.assign ((size_t) (rate * 0.05) + 8, 0.0f);
            wpos = 0;
            last.fill (-1);
        }
        void design()
        {
            const std::array<float, 6> now { v ("vfreq"), v ("prefilt"), v ("cutoff"), (float) rate, 0, 0 };
            if (now == last) return;
            last = now;
            // FREQUENCY: ancho de banda del "tocadiscos" (100 = completo, 0 = muy estrecho)
            const float vf = v ("vfreq") / 100.0f;
            const double vHp = 20.0 + (1.0 - vf) * 380.0, vLp = 2500.0 + vf * 15500.0;
            // PRE FILT: seis caracteres de filtro previo (de mas completo a mas estrecho / medio)
            static const double preHp[6] = { 20, 60, 120, 200, 300, 80 }, preLp[6] = { 20000, 12000, 9000, 6000, 4000, 3000 };
            const int pf = jlimit (0, 5, (int) v ("prefilt"));
            static const double cut[17] = { 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000 };
            const int ci = (int) v ("cutoff");
            for (int c = 0; c < 2; ++c)
            {
                vin[c][0].design (3, rate, vHp, 0.707, 0);
                vin[c][1].design (4, rate, jmin (vLp, rate * 0.45), 0.707, 0);
                pre[c][0].design (3, rate, preHp[pf], 0.707, 0);
                pre[c][1].design (4, rate, jmin (preLp[pf], rate * 0.45), pf == 5 ? 1.2 : 0.707, 0);
                const double pc = ci < 17 ? cut[ci] : rate * 0.45;
                post[c][0].design (4, rate, jmin (pc, rate * 0.45), 0.707, 0);
                post[c][1].design (4, rate, jmin (pc, rate * 0.45), 0.707, 0);
            }
        }
        void process (AudioBuffer<float>& b) override
        {
            design();
            const int n = b.getNumSamples(), nch = jmin (2, b.getNumChannels());
            const float noise = v ("noise") / 100.0f, wow = v ("wow") / 100.0f, comp = v ("comp") / 100.0f;
            const int type = (int) v ("type");
            const float tone = v ("tone") / 100.0f, bal = v ("balance") / 100.0f, lvl = v ("level") / 100.0f * 1.25f;
            // LOFI TYPE 1..9: cada paso baja frecuencia de muestreo y bits
            static const float srs[9] = { 32000, 24000, 20000, 16000, 12000, 11025, 8000, 6000, 4000 };
            static const int bits[9] = { 16, 14, 12, 12, 10, 8, 8, 6, 5 };
            const double step = jmin (1.0, (double) srs[type] / rate);
            const float q = (float) (1 << (bits[type] - 1));
            const int wsz = (int) wowBuf[0].size();
            const float tiltC = 1.0f - std::exp (-MathConstants<float>::twoPi * 800.0f / (float) rate);
            for (int i = 0; i < n; ++i)
            {
                // wow (0,5 Hz) y flutter (6 Hz) del giro del disco
                wowPh += 0.55 / rate; flutPh += 6.3 / rate;
                const float mod = (float) (std::sin (wowPh * MathConstants<double>::twoPi) * 0.0035 + std::sin (flutPh * MathConstants<double>::twoPi) * 0.0006) * wow;
                const float delay = (float) rate * (0.006f + mod);
                // crujidos y siseo
                const float hiss = (rng.nextFloat() * 2.0f - 1.0f);
                hissLp += (hiss - hissLp) * 0.25f;
                if (rng.nextFloat() < noise * 0.0006f) crackleEnv = 0.4f + rng.nextFloat() * 0.6f;
                const float crackle = crackleEnv * (rng.nextFloat() * 2.0f - 1.0f);
                crackleEnv *= 0.6f;
                const float noiseSig = (hissLp * 0.012f + crackle * 0.25f) * noise;
                // reduccion de muestreo / bits (comun a ambos canales)
                holdPh += step;
                const bool take = holdPh >= 1.0;
                if (take) holdPh -= 1.0;
                for (int c = 0; c < nch; ++c)
                {
                    float* d = b.getWritePointer (c);
                    const float dry = d[i];
                    wowBuf[c][(size_t) wpos] = dry;
                    float rp = (float) wpos - delay;
                    while (rp < 0) rp += (float) wsz;
                    const int i0 = (int) rp;
                    const float fr = rp - (float) i0;
                    float x = wowBuf[c][(size_t) i0] + fr * (wowBuf[c][(size_t) ((i0 + 1) % wsz)] - wowBuf[c][(size_t) i0]);
                    x = vin[c][1].process (vin[c][0].process (x));
                    x = pre[c][1].process (pre[c][0].process (x));
                    if (take) holdV[c] = std::round (jlimit (-1.0f, 1.0f, x) * q) / q;
                    x = holdV[c];
                    // TONE: inclinacion grave / agudo
                    tiltLp[c] += (x - tiltLp[c]) * tiltC;
                    const float low = tiltLp[c], high = x - low;
                    x = low * (1.0f - 0.6f * jmax (0.0f, tone)) + high * (1.0f + 1.2f * tone);
                    x = post[c][1].process (post[c][0].process (x));
                    d[i] = x + noiseSig;
                }
                if (++wpos >= wsz) wpos = 0;
                // COMP: compresion "de disco" sobre la mezcla procesada
                float pk = 0;
                for (int c = 0; c < nch; ++c) pk = jmax (pk, std::abs (b.getSample (c, i)));
                compEnv = pk > compEnv ? compEnv + (pk - compEnv) * 0.3f : compEnv * 0.9995f;
                const float gr = 1.0f / (1.0f + comp * 6.0f * jmax (0.0f, compEnv - 0.1f));
                const float makeup = 1.0f + comp * 0.8f;
                for (int c = 0; c < nch; ++c)
                {
                    float* d = b.getWritePointer (c);
                    const float dry = wowBuf[c][(size_t) ((wpos - 1 + wsz) % wsz)];
                    d[i] = (dry * (1.0f - bal) + d[i] * gr * makeup * bal) * lvl;
                }
            }
        }
    };
}

std::unique_ptr<AudioPluginInstance> makeOpto3A() { return std::make_unique<Opto3A>(); }
std::unique_ptr<AudioPluginInstance> makeNanoVerb() { return std::make_unique<NanoVerb>(); }
std::unique_ptr<AudioPluginInstance> makeMachineFx() { return std::make_unique<MachineFx>(); }
std::unique_ptr<AudioPluginInstance> makePrecisionFilter() { return std::make_unique<PrecisionFilter>(); }
std::unique_ptr<AudioPluginInstance> makeLoFi404() { return std::make_unique<LoFi404>(); }

std::vector<InsertPreset> vintageInsertPresets (const String& id)
{
    if (id == "opto3a")
        return { { "Voz suave (Compress)", { { "peak", 45 }, { "gain", 6 }, { "mode", 0 }, { "mix", 100 } } },
                 { "Bajo nivelado", { { "peak", 55 }, { "gain", 8 }, { "mode", 0 }, { "mix", 100 } } },
                 { "Guitarra / piano", { { "peak", 35 }, { "gain", 4 }, { "mode", 0 }, { "mix", 100 } } },
                 { "Limitador de picos (Limit)", { { "peak", 60 }, { "gain", 6 }, { "mode", 1 }, { "mix", 100 } } },
                 { "Bateria en paralelo", { { "peak", 80 }, { "gain", 12 }, { "mode", 1 }, { "mix", 40 } } } };
    if (id == "nanoverb")
        return { { "Hall de voz", { { "prog", 0 }, { "adjust", 40 }, { "mix", 25 } } },
                 { "Hall oscuro largo", { { "prog", 1 }, { "adjust", 75 }, { "mix", 30 } } },
                 { "Sala de bateria", { { "prog", 3 }, { "adjust", 35 }, { "mix", 20 } } },
                 { "Placa de caja", { { "prog", 4 }, { "adjust", 45 }, { "mix", 25 } } },
                 { "Caja gated 80s", { { "prog", 6 }, { "adjust", 40 }, { "mix", 35 } } },
                 { "Reverse", { { "prog", 7 }, { "adjust", 60 }, { "mix", 40 } } },
                 { "Delay ping-pong", { { "prog", 14 }, { "adjust", 30 }, { "mix", 25 } } } };
    if (id == "machinefx")
        return { { "ASR-10 Hall (90s hip hop)", { { "machine", 0 }, { "type", 0 }, { "time", 55 }, { "tone", 40 }, { "mix", 30 } } },
                 { "ASR-10 Room", { { "machine", 0 }, { "type", 1 }, { "time", 40 }, { "tone", 45 }, { "mix", 25 } } },
                 { "ASR-10 Reverb + Chorus", { { "machine", 0 }, { "type", 3 }, { "time", 50 }, { "tone", 50 }, { "mix", 35 } } },
                 { "Triton Hall brillante", { { "machine", 1 }, { "type", 0 }, { "time", 60 }, { "tone", 65 }, { "mix", 25 } } },
                 { "Triton Plate", { { "machine", 1 }, { "type", 2 }, { "time", 45 }, { "tone", 60 }, { "mix", 25 } } },
                 { "M1 Hall", { { "machine", 2 }, { "type", 0 }, { "time", 50 }, { "tone", 40 }, { "mix", 30 } } },
                 { "SP-1200 filtro cerrado", { { "machine", 3 }, { "type", 6 }, { "cutoff", 900 }, { "reso", 35 }, { "mix", 100 } } },
                 { "MPC delay estereo", { { "machine", 4 }, { "type", 4 }, { "time", 35 }, { "mix", 25 } } } };
    if (id == "precfilter")
        return { { "Limpiar graves (HP 80 Hz, 24 dB)", { { "hp", 80 }, { "hpslope", 4 } } },
                 { "Telefono (300-3400 Hz)", { { "hp", 300 }, { "hpslope", 4 }, { "lp", 3400 }, { "lpslope", 4 } } },
                 { "Bajo solo (LP 150 Hz, 48 dB)", { { "lp", 150 }, { "lpslope", 6 } } },
                 { "Quitar 60 Hz (muesca)", { { "btype", 2 }, { "bfreq", 60 }, { "bq", 20 } } },
                 { "Radio vieja", { { "hp", 500 }, { "hpslope", 2 }, { "lp", 2500 }, { "lpslope", 2 }, { "btype", 1 }, { "bfreq", 1200 }, { "bgain", 6 }, { "bq", 1.2f } } } };
    if (id == "lofi404")
        return { { "Lo-fi hip hop clasico", { { "vfreq", 65 }, { "noise", 30 }, { "wow", 25 }, { "comp", 45 }, { "type", 2 }, { "tone", -20 }, { "cutoff", 15 }, { "balance", 100 } } },
                 { "Disco viejo", { { "vfreq", 40 }, { "noise", 60 }, { "wow", 45 }, { "comp", 50 }, { "type", 1 }, { "cutoff", 14 } } },
                 { "Cassette cansado", { { "vfreq", 55 }, { "noise", 20 }, { "wow", 70 }, { "comp", 30 }, { "type", 0 }, { "tone", -35 }, { "cutoff", 13 } } },
                 { "Crunch 8 bits", { { "vfreq", 80 }, { "noise", 5 }, { "wow", 0 }, { "type", 6 }, { "cutoff", 16 } } },
                 { "Telefono lo-fi", { { "prefilt", 4 }, { "type", 5 }, { "cutoff", 11 }, { "noise", 15 } } } };
    return {};
}
}
