#include "VSEngine.h"

namespace vs
{
using namespace juce;

// ============================================================================ parametros
const std::vector<ParamSpec>& paramSpecs()
{
    static const std::vector<ParamSpec> s = [] {
        std::vector<ParamSpec> v;
        String mod;
        auto f = [&] (const char* id, const char* name, float mn, float mx, float def, const char* unit = "", float skew = 0) {
            ParamSpec p; p.id = id; p.name = name; p.module = mod; p.min = mn; p.max = mx; p.def = def; p.unit = unit; p.skewMid = skew; v.push_back (p); };
        auto c = [&] (const char* id, const char* name, StringArray items, int def) {
            ParamSpec p; p.id = id; p.name = name; p.module = mod; p.min = 0; p.max = (float) items.size() - 1; p.def = (float) def; p.choices = items; v.push_back (p); };
        const StringArray onOff { "Off", "On" };
        mod = "GLOBAL";
        f ("inGain", "Input Gain", -24, 24, 0, "dB");
        f ("outGain", "Output Gain", -24, 24, 0, "dB");
        f ("mix", "Dry/Wet", 0, 100, 100, "%");
        c ("oversampling", "Oversampling", { "2x", "4x" }, 0);
        mod = "GATE";
        c ("gateOn", "Gate On", onOff, 1);
        f ("gateThresh", "Gate Threshold", -80, 0, -55, "dB");
        f ("gateRange", "Gate Range", 0, 80, 25, "dB");
        f ("gateHyst", "Gate Hysteresis", 0, 12, 4, "dB");
        f ("gateAttack", "Gate Attack", 0.1f, 50, 1, "ms", 5);
        f ("gateRelease", "Gate Release", 10, 1000, 150, "ms", 200);
        mod = "HPF";
        c ("hpfOn", "HPF On", onOff, 1);
        f ("hpfFreq", "HPF Frequency", 20, 250, 80, "Hz", 80);
        c ("hpfSlope", "HPF Slope", { "12 dB/oct", "24 dB/oct" }, 0);
        mod = "TUNE";
        c ("tuneOn", "Tune On", onOff, 0);
        c ("tuneKey", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
        c ("tuneScale", "Scale", PitchCorrector::scaleNames(), 0);
        f ("tuneSpeed", "Retune Speed", 0, 100, 20, "ms", 20);
        f ("tuneHumanize", "Humanize", 0, 100, 0, "%");
        f ("tuneFormant", "Formant Shift", -12, 12, 0, "st");
        f ("tuneAmount", "Correction Amount", 0, 100, 100, "%");
        c ("tuneRange", "Voice Range", { "Soprano", "Alto / Tenor", "Bajo" }, 1);
        mod = "PREAMP";
        c ("preOn", "Preamp On", onOff, 1);
        c ("preType", "Preamp Type", { "British Console", "American Punch", "Warm Tube" }, 0);
        f ("preDrive", "Preamp Drive", 0, 10, 3);
        f ("preOut", "Preamp Output", -12, 12, 0, "dB");
        mod = "DEESS";
        c ("desOn", "De-Esser On", onOff, 1);
        f ("desFreq", "De-Esser Frequency", 4000, 10000, 6500, "Hz");
        f ("desThresh", "De-Esser Threshold", -60, 0, -28, "dB");
        f ("desRange", "De-Esser Range", 0, 20, 8, "dB");
        c ("desListen", "De-Esser Listen", onOff, 0);
        mod = "FET";
        c ("fetOn", "FET On", onOff, 1);
        f ("fetInput", "FET Input", 0, 30, 10, "dB");
        f ("fetOutput", "FET Output", -20, 20, 0, "dB");
        f ("fetAttack", "FET Attack", 0.02f, 0.8f, 0.2f, "ms");
        f ("fetRelease", "FET Release", 50, 1100, 200, "ms", 300);
        c ("fetRatio", "FET Ratio", { "4:1", "8:1", "12:1", "20:1", "ALL" }, 0);
        mod = "OPTO";
        c ("optoOn", "Opto On", onOff, 1);
        f ("optoPeak", "Peak Reduction", 0, 100, 35);
        f ("optoGain", "Opto Gain", 0, 30, 3, "dB");
        c ("optoMode", "Opto Mode", { "Compress", "Limit" }, 0);
        mod = "EQ";
        c ("eqOn", "EQ On", onOff, 1);
        f ("eq1Freq", "Low Freq", 40, 400, 100, "Hz", 120);   f ("eq1Gain", "Low Gain", -15, 15, 0, "dB");   f ("eq1Q", "Low Q", 0.3f, 2, 0.7f);
        f ("eq2Freq", "Low-Mid Freq", 100, 1500, 300, "Hz", 400); f ("eq2Gain", "Low-Mid Gain", -15, 15, 0, "dB"); f ("eq2Q", "Low-Mid Q", 0.3f, 6, 1);
        f ("eq3Freq", "Mid Freq", 400, 5000, 1500, "Hz", 1500); f ("eq3Gain", "Mid Gain", -15, 15, 0, "dB"); f ("eq3Q", "Mid Q", 0.3f, 6, 1);
        f ("eq4Freq", "High-Mid Freq", 1500, 10000, 4000, "Hz", 4000); f ("eq4Gain", "High-Mid Gain", -15, 15, 0, "dB"); f ("eq4Q", "High-Mid Q", 0.3f, 6, 1);
        f ("eq5Freq", "High Freq", 3000, 15000, 8000, "Hz", 7000); f ("eq5Gain", "High Gain", -15, 15, 0, "dB"); f ("eq5Q", "High Q", 0.3f, 2, 0.7f);
        f ("airGain", "Air", 0, 12, 0, "dB");
        f ("airFreq", "Air Freq", 10000, 16000, 12000, "Hz");
        mod = "MATCH";
        c ("matchOn", "Match EQ On", onOff, 0);
        f ("matchAmount", "Match Amount", 0, 100, 70, "%");
        mod = "SLOTS";
        c ("slotAOn", "Insert A On", onOff, 1);
        c ("slotBOn", "Insert B On", onOff, 1);
        mod = "DOUBLER";
        c ("dblOn", "Doubler On", onOff, 0);
        f ("dblWidth", "Width", 0, 100, 60, "%");
        f ("dblDetune", "Detune", 0, 30, 8, "ct");
        f ("dblMix", "Doubler Mix", 0, 100, 50, "%");
        mod = "DELAY";
        c ("dlyOn", "Delay On", onOff, 0);
        c ("dlySync", "Delay Sync", { "Free", "Sync" }, 1);
        c ("dlyDiv", "Delay Division", { "1/4", "1/8", "1/8 D", "1/16", "1/4 D", "1/8 T", "1/2" }, 1);
        f ("dlyTime", "Delay Time", 20, 2000, 350, "ms", 400);
        f ("dlyFeedback", "Feedback", 0, 95, 30, "%");
        c ("dlyPing", "Ping-Pong", onOff, 0);
        f ("dlyLowCut", "Tape Low Cut", 20, 1000, 200, "Hz", 200);
        f ("dlyHighCut", "Tape High Cut", 1000, 20000, 6000, "Hz", 5000);
        f ("dlyDuck", "Delay Ducking", 0, 100, 50, "%");
        f ("dlyMix", "Delay Send", 0, 100, 20, "%");
        f ("dlyTape", "Tape Saturation", 0, 100, 20, "%");
        mod = "REVERB";
        c ("revOn", "Reverb On", onOff, 0);
        c ("revType", "Reverb Type", { "Plate", "Hall", "Room", "Chamber", "Spring" }, 0);
        f ("revPre", "Pre-Delay", 0, 200, 30, "ms");
        f ("revDecay", "Decay", 0.2f, 10, 1.6f, "s", 2);
        f ("revDamp", "Damping", 0, 100, 50, "%");
        f ("revMix", "Reverb Send", 0, 100, 15, "%");
        f ("revDuck", "Reverb Ducking", 0, 100, 30, "%");
        return v;
    }();
    return s;
}

int paramIndex (const String& id)
{
    static const std::map<String, int> m = [] {
        std::map<String, int> r;
        const auto& s = paramSpecs();
        for (int i = 0; i < (int) s.size(); ++i) r[s[(size_t) i].id] = i;
        return r;
    }();
    auto it = m.find (id);
    return it == m.end() ? -1 : it->second;
}

String moduleName (int m)
{
    static const char* n[numModules] = { "NOISE GATE", "HIGH-PASS", "VOCAL TUNE", "PREAMP", "DE-ESSER", "FET COMP", "OPTO COMP", "VOCAL EQ", "MATCH EQ",
                                         "INSERT A", "INSERT B", "DOUBLER", "TAPE ECHO", "REVERB" };
    return n[jlimit (0, numModules - 1, m)];
}

String moduleOnParam (int m)
{
    static const char* n[numModules] = { "gateOn", "hpfOn", "tuneOn", "preOn", "desOn", "fetOn", "optoOn", "eqOn", "matchOn", "slotAOn", "slotBOn", "dblOn", "dlyOn", "revOn" };
    return n[jlimit (0, numModules - 1, m)];
}

// ============================================================================ motor
namespace
{
    struct Ix
    {
        int inGain = paramIndex ("inGain"), outGain = paramIndex ("outGain"), mix = paramIndex ("mix"), os = paramIndex ("oversampling");
    };
    const double divBeats[7] = { 1.0, 0.5, 0.75, 0.25, 1.5, 1.0 / 3, 2.0 };
}

Engine::Engine()
{
    for (int i = 0; i < numChain; ++i) order[(size_t) i] = i;
    matchDb.fill (0);
}

void Engine::prepare (double s, int maxBlock)
{
    sr = s; block = jmax (32, maxBlock);
    gate.prepare (sr); hpf.prepare (sr); pre.prepare (sr, block); des.prepare (sr); fet.prepare (sr); opto.prepare (sr);
    eq.prepare (sr); match.prepare (sr); dbl.prepare (sr); dly.prepare (sr); rev.prepare (sr); tune.prepare (sr);
    wet.setSize (2, block); mono.setSize (1, block); dryDelayBuf.setSize (2, block);
    const int L = tune.latencySamples();
    for (auto& r : dryRing) r.assign ((size_t) (L + block + 8), 0.0f);
    sideRing.assign ((size_t) (L + 8), 0.0f);
    dryW = 0; sideW = 0;
    reset();
}

void Engine::reset()
{
    hpf.reset(); pre.reset(); des.reset(); dly.reset(); rev.reset(); tune.reset();
    for (auto& r : dryRing) std::fill (r.begin(), r.end(), 0.0f);
    std::fill (sideRing.begin(), sideRing.end(), 0.0f);
}

void Engine::setOrder (const std::array<int, numChain>& o)
{
    // valida que sea una permutacion
    std::array<bool, numChain> seen {};
    for (int m : o) { if (m < 0 || m >= numChain || seen[(size_t) m]) return; seen[(size_t) m] = true; }
    for (int i = 0; i < numChain; ++i) order[(size_t) i] = o[(size_t) i];
}

std::array<int, numChain> Engine::getOrder() const
{
    std::array<int, numChain> o {};
    for (int i = 0; i < numChain; ++i) o[(size_t) i] = order[(size_t) i].load();
    return o;
}

void Engine::moveModule (int module, int delta)
{
    auto o = getOrder();
    const int pos = (int) (std::find (o.begin(), o.end(), module) - o.begin());
    const int to = pos + delta;
    if (pos >= numChain || to < 0 || to >= numChain) return;
    std::swap (o[(size_t) pos], o[(size_t) to]);
    setOrder (o);
}

void Engine::setMatchCurve (const std::array<float, MatchEq::bands>& dB)
{
    const SpinLock::ScopedLockType sl (matchLock);
    matchDb = dB;
    ++matchVersion;
}

std::array<float, MatchEq::bands> Engine::getMatchCurve() const
{
    const SpinLock::ScopedLockType sl (const_cast<SpinLock&> (matchLock));
    return matchDb;
}

void Engine::runModule (int m, float* L, float* R, int n, const float* v, AudioBuffer<float>& buf)
{
    auto P = [v] (const char* id) { return v[paramIndex (id)]; };
    switch (m)
    {
        case mGate:
            gate.set (P ("gateThresh"), P ("gateRange"), P ("gateHyst"), P ("gateAttack"), P ("gateRelease"));
            gate.process (L, R, n); gr[mGate] = gate.gr; break;
        case mHpf: hpf.set (P ("hpfFreq"), P ("hpfSlope") > 0.5f); hpf.process (L, R, n); break;
        case mPre: pre.set ((int) std::round (P ("preType")), P ("preDrive"), P ("preOut"), P ("oversampling") > 0.5f ? 4 : 2); pre.process (L, R, n); break;
        case mDeEss: des.set (P ("desFreq"), P ("desThresh"), P ("desRange"), P ("desListen") > 0.5f); des.process (L, R, n); gr[mDeEss] = des.gr; break;
        case mFet: fet.set (P ("fetInput"), P ("fetOutput"), P ("fetAttack"), P ("fetRelease"), (int) std::round (P ("fetRatio"))); fet.process (L, R, n); gr[mFet] = fet.gr; break;
        case mOpto: opto.set (P ("optoPeak"), P ("optoGain"), P ("optoMode") > 0.5f); opto.process (L, R, n); gr[mOpto] = opto.gr; break;
        case mEq:
        {
            std::array<VocalEq::Band, 5> b;
            const char* fid[5] = { "eq1Freq", "eq2Freq", "eq3Freq", "eq4Freq", "eq5Freq" };
            const char* gid[5] = { "eq1Gain", "eq2Gain", "eq3Gain", "eq4Gain", "eq5Gain" };
            const char* qid[5] = { "eq1Q", "eq2Q", "eq3Q", "eq4Q", "eq5Q" };
            for (int i = 0; i < 5; ++i) b[(size_t) i] = { P (fid[i]), P (gid[i]), P (qid[i]) };
            eq.set (b, P ("airGain"), P ("airFreq"));
            eq.process (L, R, n);
            break;
        }
        case mMatch:
        {
            std::array<float, MatchEq::bands> d;
            int ver;
            { const SpinLock::ScopedTryLockType sl (matchLock); if (! sl.isLocked()) break; d = matchDb; ver = matchVersion.load(); }
            match.setGains (d, P ("matchAmount") / 100.0f, ver);
            match.process (L, R, n);
            break;
        }
        case mSlotA: case mSlotB:
            if (slots != nullptr) slots->processSlot (m == mSlotA ? 0 : 1, buf, n);
            break;
        default: break;
    }
}

void Engine::process (AudioBuffer<float>& buffer, const float* v)
{
    const int total = buffer.getNumSamples();
    const int chs = buffer.getNumChannels();
    if (total <= 0 || chs <= 0) return;
    if (total > block)
    {
        for (int o = 0; o < total; o += block)
        {
            AudioBuffer<float> part (buffer.getArrayOfWritePointers(), chs, o, jmin (block, total - o));
            process (part, v);
        }
        return;
    }
    const int n = total;
    static const Ix ix;
    auto P = [v] (const char* id) { return v[paramIndex (id)]; };
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (chs > 1 ? 1 : 0);
    if (chs == 1) { wet.copyFrom (1, 0, L, n); R = wet.getWritePointer (1); }

    // ---- entrada
    const float inT = Decibels::decibelsToGain (v[ix.inGain]);
    float ip = 0; double is = 0;
    for (int i = 0; i < n; ++i)
    {
        inS += 0.002f * (inT - inS);
        L[i] *= inS; R[i] *= inS;
        ip = jmax (ip, jmax (std::abs (L[i]), std::abs (R[i])));
        is += 0.5 * (L[i] * L[i] + R[i] * R[i]);
    }
    inPeak = jmax (inPeak.load(), ip);
    inRms = (float) std::sqrt (is / n);
    if (captureInput.load())
    {
        int s1, z1, s2, z2;
        inFifo.prepareToWrite (n, s1, z1, s2, z2);
        for (int i = 0; i < z1; ++i) inBuf[(size_t) (s1 + i)] = 0.5f * (L[i] + R[i]);
        for (int i = 0; i < z2; ++i) inBuf[(size_t) (s2 + i)] = 0.5f * (L[z1 + i] + R[z1 + i]);
        inFifo.finishedWrite (z1 + z2);
    }

    // ---- camino seco retrasado la misma latencia (para DRY/WET)
    const int lat = tune.latencySamples();
    const int ringN = (int) dryRing[0].size();
    float* dL = dryDelayBuf.getWritePointer (0); float* dR = dryDelayBuf.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        dryRing[0][(size_t) dryW] = L[i]; dryRing[1][(size_t) dryW] = R[i];
        const int rd = (dryW - lat + ringN) % ringN;
        dL[i] = dryRing[0][(size_t) rd]; dR[i] = dryRing[1][(size_t) rd];
        dryW = (dryW + 1) % ringN;
    }

    // ---- cadena
    const int so = solo.load();
    float* chP[2] = { L, R };
    AudioBuffer<float> view (chP, 2, n);
    for (auto& g : gr) g = 0.0f;
    bool tuneDone = false;
    for (int k = 0; k < numChain; ++k)
    {
        const int m = order[(size_t) k].load();
        const bool on = so >= 0 ? (m == so) : P (moduleOnParam (m).toRawUTF8()) > 0.5f;
        if (m == mTune)
        {
            // la afinacion siempre corre (latencia constante); apagada solo retrasa
            PitchCorrector::Settings st;
            st.enabled = on;
            st.key = (int) std::round (P ("tuneKey")); st.scale = (int) std::round (P ("tuneScale"));
            st.speedMs = P ("tuneSpeed"); st.humanize = P ("tuneHumanize"); st.formantSemis = P ("tuneFormant"); st.amount = P ("tuneAmount") / 100.0f;
            const int range = (int) std::round (P ("tuneRange"));
            st.minHz = range == 0 ? 150.0f : range == 1 ? 80.0f : 60.0f;
            st.maxHz = range == 0 ? 1200.0f : range == 1 ? 900.0f : 500.0f;
            tune.set (st);
            float* mo = mono.getWritePointer (0);
            for (int i = 0; i < n; ++i) mo[i] = 0.5f * (L[i] + R[i]);
            // el lateral (diferencia) se retrasa igual y se suma: con la afinacion apagada la salida es identica a la entrada
            for (int i = 0; i < n; ++i) wet.setSample (0, i, 0.5f * (L[i] - R[i]));
            tune.process (mo, n);
            for (int i = 0; i < n; ++i)
            {
                const float side = sideDelay (wet.getSample (0, i));
                L[i] = mo[i] + side; R[i] = mo[i] - side;
            }
            tuneDone = true;
            continue;
        }
        if (on) runModule (m, L, R, n, v, view);
    }
    (void) tuneDone;

    // ---- envios espaciales
    float* mo = mono.getWritePointer (0);
    for (int i = 0; i < n; ++i) mo[i] = 0.5f * (L[i] + R[i]);
    auto fxOn = [&] (int m) { return so >= 0 ? (m == so) : P (moduleOnParam (m).toRawUTF8()) > 0.5f; };
    if (fxOn (mDoubler)) { dbl.set (P ("dblWidth") / 100.0f, P ("dblDetune"), P ("dblMix") / 100.0f); dbl.process (L, R, n); }
    if (fxOn (mDelay))
    {
        const double bpm = hostBpm > 0 ? hostBpm : 120.0;
        const double t = P ("dlySync") > 0.5f ? divBeats[jlimit (0, 6, (int) std::round (P ("dlyDiv")))] * 60.0 / bpm : P ("dlyTime") / 1000.0;
        dly.set (t, P ("dlyFeedback") / 100.0f, P ("dlyPing") > 0.5f, P ("dlyLowCut"), P ("dlyHighCut"), P ("dlyDuck") / 100.0f, P ("dlyMix") / 100.0f, P ("dlyTape") / 100.0f);
        dly.process (mo, L, R, n);
    }
    if (fxOn (mReverb))
    {
        rev.set ((int) std::round (P ("revType")), P ("revPre"), P ("revDecay"), P ("revDamp") / 100.0f, P ("revDuck") / 100.0f, P ("revMix") / 100.0f);
        rev.process (mo, L, R, n);
    }

    // ---- mezcla, salida y medidores
    const float mixT = v[ix.mix] / 100.0f, outT = Decibels::decibelsToGain (v[ix.outGain]);
    float op = 0; double os = 0;
    for (int i = 0; i < n; ++i)
    {
        mixS += 0.002f * (mixT - mixS); outS += 0.002f * (outT - outS);
        L[i] = (dL[i] * (1 - mixS) + L[i] * mixS) * outS;
        R[i] = (dR[i] * (1 - mixS) + R[i] * mixS) * outS;
        op = jmax (op, jmax (std::abs (L[i]), std::abs (R[i])));
        os += 0.5 * (L[i] * L[i] + R[i] * R[i]);
    }
    outPeak = jmax (outPeak.load(), op);
    outRms = (float) std::sqrt (os / n);
    {
        int s1, z1, s2, z2;
        specFifo.prepareToWrite (n, s1, z1, s2, z2);
        for (int i = 0; i < z1; ++i) specBuf[(size_t) (s1 + i)] = 0.5f * (L[i] + R[i]);
        for (int i = 0; i < z2; ++i) specBuf[(size_t) (s2 + i)] = 0.5f * (L[z1 + i] + R[z1 + i]);
        specFifo.finishedWrite (z1 + z2);
    }
    if (chs == 1) for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + R[i]);
}

// ============================================================================ referencia
namespace
{
    std::array<float, MatchEq::bands> typicalVoice()
    {
        // espectro medio de una voz grabada sin procesar (1/3 de octava, relativo a 500 Hz - 2 kHz)
        std::array<float, MatchEq::bands> v {};
        for (int i = 0; i < MatchEq::bands; ++i)
        {
            const double f = MatchEq::centre (i);
            double d = 0;
            if (f < 150) d = -12.0 * std::log2 (150.0 / f);
            else if (f < 400) d = 2.0;
            else if (f < 2500) d = 0.0;
            else d = -4.5 * std::log2 (f / 2500.0);
            v[(size_t) i] = (float) d;
        }
        return v;
    }
    float meanBands (const std::array<float, MatchEq::bands>& s, double lo, double hi)
    {
        double sum = 0; int c = 0;
        for (int i = 0; i < MatchEq::bands; ++i) { const double f = MatchEq::centre (i); if (f >= lo && f <= hi) { sum += s[(size_t) i]; ++c; } }
        return c ? (float) (sum / c) : 0.0f;
    }
}

ReferenceProfile analyseBuffer (const AudioBuffer<float>& b, double rate)
{
    ReferenceProfile p;
    const int n = b.getNumSamples();
    if (n < 8192) return p;
    std::vector<float> mono ((size_t) n);
    for (int i = 0; i < n; ++i) { float s = 0; for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i); mono[(size_t) i] = s / (float) b.getNumChannels(); }
    // espectro medio (Welch, FFT 4096, Hann)
    constexpr int order = 12, N = 1 << order;
    dsp::FFT fft (order);
    std::vector<float> win (N), data (2 * N), acc (N / 2 + 1, 0.0f);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * i / (N - 1));
    int frames = 0;
    for (int pos = 0; pos + N <= n; pos += N / 2)
    {
        double e = 0;
        for (int i = 0; i < N; ++i) { data[(size_t) i] = mono[(size_t) (pos + i)] * win[(size_t) i]; e += data[(size_t) i] * data[(size_t) i]; }
        if (e < 1.0e-6) continue;   // silencios fuera
        std::fill (data.begin() + N, data.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (data.data());
        for (int k = 0; k <= N / 2; ++k) acc[(size_t) k] += data[(size_t) k] * data[(size_t) k];
        ++frames;
    }
    if (frames == 0) return p;
    for (int i = 0; i < MatchEq::bands; ++i)
    {
        const double c = MatchEq::centre (i), lo = c * std::pow (2.0, -1.0 / 6), hi = c * std::pow (2.0, 1.0 / 6);
        double e = 1e-20; int cnt = 0;
        for (int k = 1; k <= N / 2; ++k) { const double f = k * rate / N; if (f >= lo && f < hi) { e += acc[(size_t) k]; ++cnt; } }
        p.spectrumDb[(size_t) i] = (float) (10.0 * std::log10 (e / jmax (1, cnt)));
    }
    const float ref = meanBands (p.spectrumDb, 500, 2000);
    for (auto& d : p.spectrumDb) d -= ref;
    // dinamica: niveles en tramos de 50 ms (rango entre el percentil 95 y el 30)
    const int hop = (int) (0.05 * rate);
    std::vector<float> lv;
    for (int pos = 0; pos + hop <= n; pos += hop)
    {
        double e = 0; for (int i = 0; i < hop; ++i) e += mono[(size_t) (pos + i)] * mono[(size_t) (pos + i)];
        lv.push_back ((float) (10.0 * std::log10 (e / hop + 1e-12)));
    }
    auto sorted = lv; std::sort (sorted.begin(), sorted.end());
    auto pct = [&] (double q) { return sorted[(size_t) jlimit (0, (int) sorted.size() - 1, (int) (q * sorted.size()))]; };
    float peakDb = -100; for (int i = 0; i < n; ++i) peakDb = jmax (peakDb, Decibels::gainToDecibels (std::abs (mono[(size_t) i])));
    p.crestDb = jlimit (3.0f, 30.0f, pct (0.95) - pct (0.30));
    // cola espacial: cuanto cae el nivel 200 ms despues de los tramos fuertes
    double drop = 0; int cnt = 0;
    const float loud = pct (0.85);
    for (size_t i = 0; i + 4 < lv.size(); ++i)
        if (lv[i] >= loud && lv[i + 1] < lv[i] - 3) { drop += lv[i + 4] - lv[i]; ++cnt; }
    const double avgDrop = cnt ? drop / cnt : -20.0;
    p.tail = (float) jlimit (0.0, 1.0, (avgDrop + 30.0) / 25.0);
    p.brightness = meanBands (p.spectrumDb, 4000, 10000);
    p.lowMid = meanBands (p.spectrumDb, 150, 400);
    (void) peakDb;
    p.valid = true;
    return p;
}

ReferenceProfile analyseReference (const File& f, String& error)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { error = "No se pudo abrir el archivo (WAV, AIFF, FLAC, OGG o MP3)."; return {}; }
    const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 120.0));
    AudioBuffer<float> b ((int) jmin (2u, r->numChannels), len);
    r->read (&b, 0, len, 0, true, b.getNumChannels() > 1);
    auto p = analyseBuffer (b, r->sampleRate);
    if (! p.valid) error = "El archivo es demasiado corto o esta en silencio.";
    p.name = f.getFileNameWithoutExtension();
    return p;
}

std::array<float, MatchEq::bands> matchCurve (const ReferenceProfile& ref, const ReferenceProfile* voice)
{
    const auto v = voice != nullptr && voice->valid ? voice->spectrumDb : typicalVoice();
    std::array<float, MatchEq::bands> d {}, out {};
    for (int i = 0; i < MatchEq::bands; ++i) d[(size_t) i] = ref.spectrumDb[(size_t) i] - v[(size_t) i];
    // suavizado entre bandas vecinas y limite de +-9 dB; sin cambiar el nivel medio
    double mean = 0;
    for (int i = 0; i < MatchEq::bands; ++i)
    {
        const float a = d[(size_t) jmax (0, i - 1)], b = d[(size_t) i], c = d[(size_t) jmin (MatchEq::bands - 1, i + 1)];
        out[(size_t) i] = jlimit (-9.0f, 9.0f, 0.25f * a + 0.5f * b + 0.25f * c);
        mean += out[(size_t) i];
    }
    mean /= MatchEq::bands;
    for (auto& x : out) x = jlimit (-9.0f, 9.0f, x - (float) mean);
    return out;
}

std::map<String, float> matchSettings (const ReferenceProfile& ref, const ReferenceProfile* voice)
{
    std::map<String, float> s;
    const float crest = ref.crestDb;
    s["matchOn"] = 1; s["matchAmount"] = 70;
    s["optoOn"] = 1; s["optoPeak"] = jlimit (15.0f, 75.0f, 70.0f - (crest - 6.0f) * 4.0f);
    s["fetOn"] = 1; s["fetInput"] = jlimit (4.0f, 24.0f, 22.0f - (crest - 6.0f) * 1.2f);
    const float vb = voice != nullptr && voice->valid ? voice->brightness : meanBands (typicalVoice(), 4000, 10000);
    s["airGain"] = jlimit (0.0f, 9.0f, (ref.brightness - vb) * 0.5f + 1.5f);
    s["preOn"] = 1; s["preDrive"] = jlimit (1.0f, 8.0f, 3.0f + (8.0f - crest) * 0.3f + ref.lowMid * 0.15f);
    if (ref.tail > 0.25f)
    {
        s["revOn"] = 1; s["revMix"] = jlimit (5.0f, 40.0f, ref.tail * 35.0f); s["revDecay"] = jlimit (0.6f, 4.0f, 0.8f + ref.tail * 3.0f);
    }
    else { s["revMix"] = 6; s["revDecay"] = 0.8f; }
    return s;
}
}
